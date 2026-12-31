#include "Protocol.h"
#include <winsock2.h>
#include <string.h>

bool WriteUInt16(uint8_t* buffer, size_t bufferSize, uint16_t value)
{
    if (buffer == NULL || bufferSize < sizeof(value))
        return false;

    uint16_t networkValue = htons(value);
    memcpy(buffer, &networkValue, sizeof(networkValue));
    return true;
}

bool ReadUInt16(const uint8_t* buffer, size_t bufferSize, uint16_t* value)
{
    uint16_t networkValue;
    if (buffer == NULL || value == NULL || bufferSize < sizeof(networkValue))
        return false;

    memcpy(&networkValue, buffer, sizeof(networkValue));
    *value = ntohs(networkValue);
    return true;
}

bool SerializeProtocolHeader(const ProtocolHeader* header, uint8_t* buffer, size_t bufferSize)
{
    if (header == NULL || buffer == NULL || bufferSize < PROTOCOL_HEADER_SIZE)
        return false;
    if (header->length < MIN_LENGTH || header->length > MAX_LENGTH)
        return false;

    // The size check guarantees space for both fields before the first write.
    WriteUInt16(buffer + TRANSACTION_ID_OFFSET, TRANSACTION_ID_SIZE, header->transactionId);
    WriteUInt16(buffer + LENGTH_OFFSET, LENGTH_FIELD_SIZE, header->length);
    buffer[FUNCTION_CODE_OFFSET] = header->functionCode;
    return true;
}

bool DeserializeProtocolHeader(const uint8_t* buffer, size_t bufferSize, ProtocolHeader* header)
{
    if (buffer == NULL || header == NULL || bufferSize < PROTOCOL_HEADER_SIZE)
        return false;

    ProtocolHeader decoded;
    if (!ReadUInt16(buffer + LENGTH_OFFSET, LENGTH_FIELD_SIZE, &decoded.length) ||
        decoded.length < MIN_LENGTH || decoded.length > MAX_LENGTH)
        return false;

    if (!ReadUInt16(buffer + TRANSACTION_ID_OFFSET, TRANSACTION_ID_SIZE, &decoded.transactionId))
        return false;

    decoded.functionCode = buffer[FUNCTION_CODE_OFFSET];
    *header = decoded;
    return true;
}

FramePrefixResult InspectFramePrefix(const uint8_t* buffer, size_t availableBytes, size_t* frameSize)
{
    if (buffer == NULL || frameSize == NULL)
        return FRAME_PREFIX_INVALID;
    if (availableBytes < FIXED_PREFIX_SIZE)
        return FRAME_PREFIX_INCOMPLETE;

    uint16_t length;
    if (!ReadUInt16(buffer + LENGTH_OFFSET, LENGTH_FIELD_SIZE, &length) ||
        length < MIN_LENGTH || length > MAX_LENGTH)
        return FRAME_PREFIX_INVALID;

    *frameSize = FIXED_PREFIX_SIZE + length;
    return FRAME_PREFIX_VALID;
}
