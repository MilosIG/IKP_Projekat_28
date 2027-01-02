#include "ClientProtocol.h"
#include <string.h>

bool BuildRequestFrame(uint16_t transactionId, uint8_t functionCode,
    const uint8_t* payload, size_t payloadSize,
    uint8_t* buffer, size_t capacity, size_t* frameSize)
{
    if (buffer == NULL || frameSize == NULL || payloadSize > MAX_PAYLOAD_SIZE ||
        (payload == NULL && payloadSize != 0) ||
        capacity < PROTOCOL_HEADER_SIZE + payloadSize)
        return false;

    ProtocolHeader header;
    header.transactionId = transactionId;
    header.length = (uint16_t)(FUNCTION_CODE_SIZE + payloadSize);
    header.functionCode = functionCode;
    if (!SerializeProtocolHeader(&header, buffer, capacity))
        return false;

    if (payloadSize > 0)
        memcpy(buffer + PAYLOAD_OFFSET, payload, payloadSize);
    *frameSize = PROTOCOL_HEADER_SIZE + payloadSize;
    return true;
}

// Payload of both read requests: start address and quantity.
static bool BuildReadRequest(uint16_t transactionId, uint8_t functionCode,
    uint16_t startAddress, uint16_t quantity,
    uint16_t maxQuantity, uint16_t deviceSize,
    uint8_t* buffer, size_t capacity, size_t* frameSize)
{
    if (quantity < MIN_QUANTITY || quantity > maxQuantity ||
        (uint32_t)startAddress + quantity > deviceSize)
        return false;

    uint8_t payload[READ_REQUEST_PAYLOAD_SIZE];
    WriteUInt16(payload, ADDRESS_SIZE, startAddress);
    WriteUInt16(payload + ADDRESS_SIZE, QUANTITY_SIZE, quantity);
    return BuildRequestFrame(transactionId, functionCode, payload, sizeof(payload),
        buffer, capacity, frameSize);
}

bool BuildReadCoilsRequest(uint16_t transactionId, uint16_t startAddress, uint16_t quantity,
    uint8_t* buffer, size_t capacity, size_t* frameSize)
{
    return BuildReadRequest(transactionId, READ_COILS, startAddress, quantity,
        MAX_READ_COILS, TOTAL_COILS, buffer, capacity, frameSize);
}

bool BuildReadRegistersRequest(uint16_t transactionId, uint16_t startAddress, uint16_t quantity,
    uint8_t* buffer, size_t capacity, size_t* frameSize)
{
    return BuildReadRequest(transactionId, READ_REGISTERS, startAddress, quantity,
        MAX_READ_REGISTERS, TOTAL_REGISTERS, buffer, capacity, frameSize);
}

bool BuildWriteCoilRequest(uint16_t transactionId, uint16_t address, bool on,
    uint8_t* buffer, size_t capacity, size_t* frameSize)
{
    if (address > MAX_DEVICE_ADDRESS)
        return false;

    uint8_t payload[WRITE_COIL_PAYLOAD_SIZE];
    WriteUInt16(payload, ADDRESS_SIZE, address);
    WriteUInt16(payload + ADDRESS_SIZE, COIL_VALUE_SIZE, on ? COIL_ON : COIL_OFF);
    return BuildRequestFrame(transactionId, WRITE_SINGLE_COIL, payload, sizeof(payload),
        buffer, capacity, frameSize);
}

bool BuildWriteRegistersRequest(uint16_t transactionId, uint16_t startAddress,
    const uint16_t* values, uint16_t quantity,
    uint8_t* buffer, size_t capacity, size_t* frameSize)
{
    if (values == NULL || quantity < MIN_QUANTITY || quantity > MAX_WRITE_REGISTERS ||
        (uint32_t)startAddress + quantity > TOTAL_REGISTERS)
        return false;

    uint8_t payload[MAX_PAYLOAD_SIZE];
    WriteUInt16(payload, ADDRESS_SIZE, startAddress);
    WriteUInt16(payload + ADDRESS_SIZE, QUANTITY_SIZE, quantity);
    for (size_t i = 0; i < quantity; ++i)
        WriteUInt16(payload + WRITE_REGISTERS_PREFIX_SIZE + i * REGISTER_SIZE, REGISTER_SIZE, values[i]);
    return BuildRequestFrame(transactionId, WRITE_MULTIPLE_REGISTERS, payload,
        WRITE_REGISTERS_PREFIX_SIZE + (size_t)quantity * REGISTER_SIZE,
        buffer, capacity, frameSize);
}

ResponseFrameResult InspectResponseFrame(const RingBuffer* buffer,
    uint16_t* transactionId, size_t* frameSize)
{
    if (buffer == NULL || transactionId == NULL || frameSize == NULL)
        return RESPONSE_FRAME_INVALID;

    size_t used = RingBufferGetUsed(buffer);
    if (used < FIXED_PREFIX_SIZE)
        return RESPONSE_FRAME_INCOMPLETE_PREFIX;

    uint8_t prefix[FIXED_PREFIX_SIZE];
    size_t size = 0;
    uint16_t id = 0;
    if (!RingBufferPeek(buffer, prefix, sizeof(prefix)) ||
        InspectFramePrefix(prefix, sizeof(prefix), &size) != FRAME_PREFIX_VALID ||
        !ReadUInt16(prefix + TRANSACTION_ID_OFFSET, TRANSACTION_ID_SIZE, &id))
        return RESPONSE_FRAME_INVALID;

    *transactionId = id;
    *frameSize = size;
    return used < size ? RESPONSE_FRAME_INCOMPLETE : RESPONSE_FRAME_COMPLETE;
}

// Error frame: Length is 2, the function code has the 0x80 flag, then one error code.
static bool DecodeError(const uint8_t* frame, size_t frameSize, const PendingRequest* request,
    ParsedResponse* out)
{
    if (frameSize != FIXED_PREFIX_SIZE + ERROR_RESPONSE_LENGTH ||
        out->header.length != ERROR_RESPONSE_LENGTH ||
        (out->header.functionCode & ~ERROR_RESPONSE_FLAG) != request->functionCode)
        return false;

    uint8_t code = frame[PAYLOAD_OFFSET];
    if (code < ILLEGAL_FUNCTION || code > INVALID_REQUEST_FORMAT)
        return false;

    out->isError = true;
    out->errorCode = code;
    out->requestFunction = request->functionCode;
    return true;
}

// Byte Count, then ceil(Q / 8) bytes with the first coil in bit 0. Unused high bits must be zero.
static bool DecodeCoils(const uint8_t* payload, size_t payloadSize, const PendingRequest* request,
    ParsedResponse* out)
{
    size_t quantity = request->quantity;
    if (quantity < MIN_QUANTITY || quantity > MAX_READ_COILS)
        return false;

    size_t byteCount = (quantity + COILS_PER_BYTE - 1) / COILS_PER_BYTE;
    if (payloadSize != BYTE_COUNT_SIZE + byteCount || payload[0] != byteCount)
        return false;

    const uint8_t* bits = payload + BYTE_COUNT_SIZE;
    for (size_t i = 0; i < byteCount * COILS_PER_BYTE; ++i)
    {
        uint8_t bit = (uint8_t)((bits[i / COILS_PER_BYTE] >> (i % COILS_PER_BYTE)) & 1u);
        if (i < quantity)
            out->coils[i] = bit;
        else if (bit != 0)
            return false;
    }
    out->quantity = (uint16_t)quantity;
    return true;
}

// Byte Count equal to 2Q, then Q big-endian values.
static bool DecodeRegisters(const uint8_t* payload, size_t payloadSize, const PendingRequest* request,
    ParsedResponse* out)
{
    size_t quantity = request->quantity;
    if (quantity < MIN_QUANTITY || quantity > MAX_READ_REGISTERS)
        return false;

    size_t byteCount = quantity * REGISTER_SIZE;
    if (payloadSize != BYTE_COUNT_SIZE + byteCount || payload[0] != byteCount)
        return false;

    for (size_t i = 0; i < quantity; ++i)
    {
        if (!ReadUInt16(payload + BYTE_COUNT_SIZE + i * REGISTER_SIZE, REGISTER_SIZE, &out->registers[i]))
            return false;
    }
    out->quantity = (uint16_t)quantity;
    return true;
}

// Echo of address and value. The value must be a valid coil encoding.
static bool DecodeWriteCoil(const uint8_t* payload, size_t payloadSize, const PendingRequest* request,
    ParsedResponse* out)
{
    if (payloadSize != WRITE_COIL_PAYLOAD_SIZE)
        return false;

    uint16_t address, value;
    if (!ReadUInt16(payload, ADDRESS_SIZE, &address) ||
        !ReadUInt16(payload + ADDRESS_SIZE, COIL_VALUE_SIZE, &value) ||
        address != request->address || (value != COIL_ON && value != COIL_OFF))
        return false;

    out->address = address;
    out->coilValue = value;
    return true;
}

// Echo of start address and quantity.
static bool DecodeWriteRegisters(const uint8_t* payload, size_t payloadSize, const PendingRequest* request,
    ParsedResponse* out)
{
    if (payloadSize != WRITE_REGISTERS_RESPONSE_PAYLOAD_SIZE)
        return false;

    uint16_t address, quantity;
    if (!ReadUInt16(payload, ADDRESS_SIZE, &address) ||
        !ReadUInt16(payload + ADDRESS_SIZE, QUANTITY_SIZE, &quantity) ||
        address != request->address || quantity != request->quantity)
        return false;

    out->address = address;
    out->quantity = quantity;
    return true;
}

bool DecodeResponse(const uint8_t* frame, size_t frameSize,
    const PendingRequest* request, ParsedResponse* response)
{
    if (frame == NULL || request == NULL || response == NULL)
        return false;

    ParsedResponse decoded;
    memset(&decoded, 0, sizeof(decoded));
    if (!DeserializeProtocolHeader(frame, frameSize, &decoded.header) ||
        frameSize != (size_t)(FIXED_PREFIX_SIZE + decoded.header.length) ||
        decoded.header.transactionId != request->transactionId)
        return false;

    const uint8_t* payload = frame + PAYLOAD_OFFSET;
    size_t payloadSize = decoded.header.length - FUNCTION_CODE_SIZE;
    bool ok;
    if ((decoded.header.functionCode & ERROR_RESPONSE_FLAG) != 0)
        ok = DecodeError(frame, frameSize, request, &decoded);
    else if (decoded.header.functionCode != request->functionCode)
        ok = false;
    else
    {
        decoded.requestFunction = request->functionCode;
        switch (request->functionCode)
        {
        case READ_COILS:                ok = DecodeCoils(payload, payloadSize, request, &decoded); break;
        case READ_REGISTERS:            ok = DecodeRegisters(payload, payloadSize, request, &decoded); break;
        case WRITE_SINGLE_COIL:         ok = DecodeWriteCoil(payload, payloadSize, request, &decoded); break;
        case WRITE_MULTIPLE_REGISTERS:  ok = DecodeWriteRegisters(payload, payloadSize, request, &decoded); break;
        default:                        ok = false; break;
        }
    }
    if (!ok)
        return false;

    *response = decoded;
    return true;
}
