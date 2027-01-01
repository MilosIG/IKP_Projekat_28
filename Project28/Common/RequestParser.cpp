#include "RequestParser.h"

// Decode a complete payload. Publish fields only after validation succeeds.
static uint8_t ParsePayload(const uint8_t* payload, size_t size, ParsedRequest* request)
{
    uint8_t code = request->header.functionCode;
    size_t total;
    size_t limit;
    switch (code)
    {
    case READ_COILS:
    case READ_REGISTERS:
        if (size != READ_REQUEST_PAYLOAD_SIZE)
            return INVALID_REQUEST_FORMAT;
        total = code == READ_COILS ? TOTAL_COILS : TOTAL_REGISTERS;
        limit = code == READ_COILS ? MAX_READ_COILS : MAX_READ_REGISTERS;
        break;
    case WRITE_SINGLE_COIL:
        if (size != WRITE_COIL_PAYLOAD_SIZE)
            return INVALID_REQUEST_FORMAT;
        total = TOTAL_COILS;
        limit = 1;
        break;
    case WRITE_MULTIPLE_REGISTERS:
        if (size < WRITE_REGISTERS_PREFIX_SIZE)
            return INVALID_REQUEST_FORMAT;
        total = TOTAL_REGISTERS;
        limit = MAX_WRITE_REGISTERS;
        break;
    default:
        return ILLEGAL_FUNCTION;
    }

    uint16_t start, second;
    if (!ReadUInt16(payload, size, &start) ||
        !ReadUInt16(payload + ADDRESS_SIZE, size - ADDRESS_SIZE, &second))
        return INVALID_REQUEST_FORMAT;

    uint16_t quantity = second;
    if (code == WRITE_SINGLE_COIL)
    {
        if (second != COIL_OFF && second != COIL_ON)
            return ILLEGAL_DATA_VALUE;
        quantity = 1;
    }

    if (quantity < MIN_QUANTITY || quantity > limit)
        return ILLEGAL_DATA_VALUE;
    if (code == WRITE_MULTIPLE_REGISTERS &&
        size != WRITE_REGISTERS_PREFIX_SIZE + quantity * REGISTER_SIZE)
        return INVALID_REQUEST_FORMAT;
    if (start >= total || quantity > total - start)
        return ILLEGAL_DATA_ADDRESS;

    if (code == WRITE_MULTIPLE_REGISTERS)
    {
        size_t offset = WRITE_REGISTERS_PREFIX_SIZE;
        for (size_t i = 0; i < quantity; ++i)
        {
            if (!ReadUInt16(payload + offset, size - offset, &request->registerValues[i]))
                return INVALID_REQUEST_FORMAT;
            offset += REGISTER_SIZE;
        }
    }
    request->startAddress = start;
    if (code == WRITE_SINGLE_COIL)
        request->coilValue = second;
    else
        request->quantity = quantity;
    return 0;
}

RequestResult InspectRequest(const RingBuffer* buffer, ParsedRequest* output)
{
    if (buffer == NULL || output == NULL)
        return REQUEST_INVALID_ARGUMENT;

    size_t used = RingBufferGetUsed(buffer);
    if (used < FIXED_PREFIX_SIZE)
        return REQUEST_INCOMPLETE_PREFIX;

    uint8_t frame[MAX_FRAME_SIZE];
    size_t size;
    if (!RingBufferPeek(buffer, frame, FIXED_PREFIX_SIZE) ||
        InspectFramePrefix(frame, FIXED_PREFIX_SIZE, &size) != FRAME_PREFIX_VALID)
        return REQUEST_INVALID_FRAMING;
    if (used < size)
        return REQUEST_INCOMPLETE_FRAME;

    ParsedRequest request = {};
    if (!RingBufferPeek(buffer, frame, size) ||
        !DeserializeProtocolHeader(frame, size, &request.header))
        return REQUEST_INVALID_FRAMING;

    request.frameSize = size;
    request.errorCode = ParsePayload(frame + PAYLOAD_OFFSET, size - PAYLOAD_OFFSET, &request);
    *output = request;
    return request.errorCode == 0 ? REQUEST_VALID : REQUEST_SEMANTIC_ERROR;
}
