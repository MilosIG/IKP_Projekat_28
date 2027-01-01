#include "RequestProcessor.h"
#include <string.h>

// Pack logical coils into the zero-initialized payload, least significant bit first.
static bool PackCoils(const DeviceModel* device, const ParsedRequest* request, uint8_t* payload)
{
    uint8_t coils[MAX_READ_COILS];
    if (!DeviceReadCoils(device, request->startAddress, request->quantity, coils, MAX_READ_COILS))
        return false;

    payload[0] = (uint8_t)((request->quantity + COILS_PER_BYTE - 1) / COILS_PER_BYTE);
    for (size_t i = 0; i < request->quantity; ++i)
    {
        if (coils[i] != 0)
            payload[BYTE_COUNT_SIZE + i / COILS_PER_BYTE] |= (uint8_t)(1u << (i % COILS_PER_BYTE));
    }
    return true;
}

// Keep host-order values in the device and serialize each register separately.
static bool PackRegisters(const DeviceModel* device, const ParsedRequest* request, uint8_t* payload)
{
    uint16_t values[MAX_READ_REGISTERS];
    if (!DeviceReadRegisters(device, request->startAddress, request->quantity, values, MAX_READ_REGISTERS))
        return false;

    payload[0] = (uint8_t)(request->quantity * REGISTER_SIZE);
    for (size_t i = 0; i < request->quantity; ++i)
    {
        if (!WriteUInt16(payload + BYTE_COUNT_SIZE + i * REGISTER_SIZE, REGISTER_SIZE, values[i]))
            return false;
    }
    return true;
}

// Prepare a success payload without modifying the device.
static bool PreparePayload(const DeviceModel* device, const ParsedRequest* request,
                           uint8_t* payload, size_t* payloadSize)
{
    size_t inputSize = request->header.length - FUNCTION_CODE_SIZE;
    uint16_t echo;
    switch (request->header.functionCode)
    {
    case READ_COILS:
    case READ_REGISTERS:
        if (inputSize != READ_REQUEST_PAYLOAD_SIZE)
            return false;
        if (request->header.functionCode == READ_COILS)
        {
            if (!PackCoils(device, request, payload))
                return false;
        }
        else if (!PackRegisters(device, request, payload))
            return false;
        *payloadSize = BYTE_COUNT_SIZE + payload[0];
        return true;

    case WRITE_SINGLE_COIL:
        if (inputSize != WRITE_COIL_PAYLOAD_SIZE || request->quantity != 0 ||
            (request->coilValue != COIL_ON && request->coilValue != COIL_OFF))
            return false;
        echo = request->coilValue;
        *payloadSize = WRITE_COIL_PAYLOAD_SIZE;
        break;

    case WRITE_MULTIPLE_REGISTERS:
        if (request->quantity < MIN_QUANTITY || request->quantity > MAX_WRITE_REGISTERS ||
            request->coilValue != 0 ||
            inputSize != WRITE_REGISTERS_PREFIX_SIZE + request->quantity * REGISTER_SIZE)
            return false;
        echo = request->quantity;
        *payloadSize = WRITE_REGISTERS_RESPONSE_PAYLOAD_SIZE;
        break;

    default:
        return false;
    }

    return WriteUInt16(payload, ADDRESS_SIZE, request->startAddress) &&
           WriteUInt16(payload + ADDRESS_SIZE, *payloadSize - ADDRESS_SIZE, echo);
}

bool ProcessRequest(DeviceModel* device, RequestResult result, const ParsedRequest* request,
                    uint8_t* responseBuffer, size_t responseCapacity, size_t* responseSize)
{
    if (device == NULL || request == NULL || responseBuffer == NULL || responseSize == NULL)
        return false;
    if (result != REQUEST_VALID && result != REQUEST_SEMANTIC_ERROR)
        return false;
    if (request->header.length < MIN_LENGTH || request->header.length > MAX_LENGTH ||
        request->frameSize != FIXED_PREFIX_SIZE + request->header.length)
        return false;

    uint8_t frame[MAX_FRAME_SIZE] = {};
    uint8_t* payload = frame + PAYLOAD_OFFSET;
    ProtocolHeader header = request->header;
    if (result == REQUEST_SEMANTIC_ERROR)
    {
        uint8_t error = request->errorCode;
        if (error != ILLEGAL_FUNCTION && error != ILLEGAL_DATA_ADDRESS &&
            error != ILLEGAL_DATA_VALUE && error != INVALID_REQUEST_FORMAT)
            return false;

        header.functionCode |= ERROR_RESPONSE_FLAG;
        header.length = ERROR_RESPONSE_LENGTH;
        payload[0] = error;
    }
    else
    {
        size_t payloadSize;
        if (request->errorCode != 0 || !PreparePayload(device, request, payload, &payloadSize))
            return false;
        header.length = (uint16_t)(FUNCTION_CODE_SIZE + payloadSize);
    }

    size_t size = FIXED_PREFIX_SIZE + header.length;
    if (responseCapacity < size || !SerializeProtocolHeader(&header, frame, sizeof(frame)))
        return false;

    // Device operations validate the whole destination before changing any value.
    // After a successful write only the prepared byte copy and size assignment remain.
    if (header.functionCode == WRITE_SINGLE_COIL)
    {
        uint8_t logical = request->coilValue == COIL_ON ? 1 : 0;
        if (!DeviceWriteCoil(device, request->startAddress, logical))
            return false;
    }
    else if (header.functionCode == WRITE_MULTIPLE_REGISTERS)
    {
        if (!DeviceWriteRegisters(device, request->startAddress, request->quantity,
                                  request->registerValues, request->quantity))
            return false;
    }

    memcpy(responseBuffer, frame, size);
    *responseSize = size;
    return true;
}
