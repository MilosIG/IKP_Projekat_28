#pragma once
#pragma once

#include "Protocol.h"
#include "RingBuffer.h"
#include "PendingTable.h"

// Client side of the Project 28 protocol: build request frames and decode
// response frames. All multi-byte fields are written and read one by one in
// network byte order. See Documentation/Protocol.md.

// ---------------------------------------------------------------------------
// Request building
// ---------------------------------------------------------------------------
// All builders write one complete frame (header and payload) into buffer and
// store its size in frameSize. They return false for NULL arguments, values
// outside the protocol limits, or a buffer that is too small. On failure the
// buffer contents and frameSize are unchanged. MAX_FRAME_SIZE bytes are always
// enough.

// Low level builder. It checks only framing (payload of at most
// MAX_PAYLOAD_SIZE bytes) and does not check device limits, so a test can send
// an invalid request on purpose and receive a protocol error from the server.
// Payload may be NULL only when payloadSize is zero.
bool BuildRequestFrame(uint16_t transactionId, uint8_t functionCode,
    const uint8_t* payload, size_t payloadSize,
    uint8_t* buffer, size_t capacity, size_t* frameSize);

// 0x01 Read Coils: 1 to 1000 coils, startAddress + quantity <= 1000.
bool BuildReadCoilsRequest(uint16_t transactionId, uint16_t startAddress, uint16_t quantity,
    uint8_t* buffer, size_t capacity, size_t* frameSize);

// 0x03 Read Registers: 1 to 125 registers, startAddress + quantity <= 1000.
bool BuildReadRegistersRequest(uint16_t transactionId, uint16_t startAddress, uint16_t quantity,
    uint8_t* buffer, size_t capacity, size_t* frameSize);

// 0x05 Write Single Coil: address 0 to 999. Value on is sent as 0xFF00, off as 0x0000.
bool BuildWriteCoilRequest(uint16_t transactionId, uint16_t address, bool on,
    uint8_t* buffer, size_t capacity, size_t* frameSize);

// 0x10 Write Multiple Registers: 1 to 125 host-order values, startAddress + quantity <= 1000.
bool BuildWriteRegistersRequest(uint16_t transactionId, uint16_t startAddress,
    const uint16_t* values, uint16_t quantity,
    uint8_t* buffer, size_t capacity, size_t* frameSize);

// ---------------------------------------------------------------------------
// Response decoding
// ---------------------------------------------------------------------------
typedef enum ResponseFrameResult
{
    RESPONSE_FRAME_INCOMPLETE_PREFIX,   // fewer than four bytes are available
    RESPONSE_FRAME_INVALID,             // NULL argument or Length outside 1..256
    RESPONSE_FRAME_INCOMPLETE,          // prefix is valid, the rest has not arrived
    RESPONSE_FRAME_COMPLETE             // the whole frame is in the buffer
} ResponseFrameResult;

// Decoded host values. Fields that do not apply to a response are zero.
typedef struct ParsedResponse
{
    ProtocolHeader header;
    bool isError;                       // true for an error frame
    uint8_t errorCode;                  // ProtocolError code, only if isError
    uint8_t requestFunction;            // function code without the 0x80 flag
    uint16_t address;                   // echoed address of 0x05 and 0x10
    uint16_t quantity;                  // values in a read, or echoed quantity of 0x10
    uint16_t coilValue;                 // echoed COIL_OFF or COIL_ON of 0x05
    uint8_t coils[MAX_READ_COILS];      // one logical byte (0 or 1) per coil of 0x01
    uint16_t registers[MAX_READ_REGISTERS]; // host-order values of 0x03
} ParsedResponse;

// Peek at the start of the receive buffer without consuming anything. Once four
// bytes are available, the Transaction ID and the full frame size are stored
// (also for INCOMPLETE), so the client can look up the pending request.
// Outputs are untouched for INCOMPLETE_PREFIX and INVALID.
// INVALID means the server sent a broken frame: close the connection.
ResponseFrameResult InspectResponseFrame(const RingBuffer* buffer,
    uint16_t* transactionId, size_t* frameSize);

// Decode one complete frame (read it out of the ring buffer first) against the
// request that is pending under the same Transaction ID. Return false if the
// frame does not fit the request: wrong length, byte count, function code,
// echoed values or error code. The response is unchanged on failure.
bool DecodeResponse(const uint8_t* frame, size_t frameSize,
    const PendingRequest* request, ParsedResponse* response);
