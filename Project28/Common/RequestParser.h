#pragma once

#include "Protocol.h"
#include "RingBuffer.h"

typedef enum RequestResult
{
    REQUEST_INVALID_ARGUMENT,
    REQUEST_INCOMPLETE_PREFIX,
    REQUEST_INVALID_FRAMING,
    REQUEST_INCOMPLETE_FRAME,
    REQUEST_SEMANTIC_ERROR,
    REQUEST_VALID
} RequestResult;

typedef struct ParsedRequest
{
    ProtocolHeader header;
    size_t frameSize;
    uint8_t errorCode; // Zero on success, otherwise a ProtocolError code.
    uint16_t startAddress;
    uint16_t quantity;
    uint16_t coilValue; // Host-order COIL_OFF or COIL_ON, not a logical byte.
    uint16_t registerValues[MAX_WRITE_REGISTERS];
} ParsedRequest;

// Peek the head only. No bytes are consumed. The caller owns the output copy.
// VALID and SEMANTIC_ERROR return the original header and full frame size.
// Only VALID supplies decoded fields. Unused fields are zero. Other results
// leave output untouched. INVALID_FRAMING requires closing this connection.
// Error precedence: unsupported function, fixed size or missing prefix,
// quantity or coil value, variable size, then address range.
RequestResult InspectRequest(const RingBuffer* buffer, ParsedRequest* output);
