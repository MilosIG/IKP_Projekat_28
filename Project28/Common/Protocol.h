#pragma once

#include <stddef.h>
#include <stdint.h>

// Wire sizes and offsets in bytes. Length includes the function code.
#define TRANSACTION_ID_SIZE                    2
#define LENGTH_FIELD_SIZE                      2
#define FUNCTION_CODE_SIZE                     1
#define TRANSACTION_ID_OFFSET                  0
#define LENGTH_OFFSET                          (TRANSACTION_ID_OFFSET + TRANSACTION_ID_SIZE)
#define FIXED_PREFIX_SIZE                      (TRANSACTION_ID_SIZE + LENGTH_FIELD_SIZE)
#define FUNCTION_CODE_OFFSET                   FIXED_PREFIX_SIZE
#define PROTOCOL_HEADER_SIZE                   (FIXED_PREFIX_SIZE + FUNCTION_CODE_SIZE)
#define PAYLOAD_OFFSET                         PROTOCOL_HEADER_SIZE
#define MIN_LENGTH                             FUNCTION_CODE_SIZE
#define MAX_LENGTH                             256
#define MAX_PAYLOAD_SIZE                       (MAX_LENGTH - FUNCTION_CODE_SIZE)
#define MAX_FRAME_SIZE                         (FIXED_PREFIX_SIZE + MAX_LENGTH)

// Device limits and single-coil wire values.
#define TOTAL_COILS                            1000
#define TOTAL_REGISTERS                        1000
#define MIN_DEVICE_ADDRESS                     0
#define MAX_DEVICE_ADDRESS                     999
#define REGISTER_SIZE                          2
#define MIN_QUANTITY                           1
#define MAX_READ_COILS                         1000
#define MAX_READ_REGISTERS                     125
#define MAX_WRITE_REGISTERS                    125
#define COILS_PER_BYTE                         8
#define COIL_OFF                               0x0000
#define COIL_ON                                0xFF00

// Payload fields and fixed portions. See Documentation/Protocol.md.
#define ADDRESS_SIZE                           2
#define QUANTITY_SIZE                          2
#define BYTE_COUNT_SIZE                        1
#define COIL_VALUE_SIZE                        2
#define READ_REQUEST_PAYLOAD_SIZE              (ADDRESS_SIZE + QUANTITY_SIZE)
#define WRITE_COIL_PAYLOAD_SIZE                (ADDRESS_SIZE + COIL_VALUE_SIZE)
#define WRITE_REGISTERS_PREFIX_SIZE            (ADDRESS_SIZE + QUANTITY_SIZE)
#define WRITE_REGISTERS_RESPONSE_PAYLOAD_SIZE  WRITE_REGISTERS_PREFIX_SIZE
#define ERROR_RESPONSE_FLAG                    0x80
#define ERROR_CODE_SIZE                        1
#define ERROR_RESPONSE_LENGTH                  (FUNCTION_CODE_SIZE + ERROR_CODE_SIZE)

typedef enum FunctionCode
{
    READ_COILS = 0x01,
    READ_REGISTERS = 0x03,
    WRITE_SINGLE_COIL = 0x05,
    WRITE_MULTIPLE_REGISTERS = 0x10
} FunctionCode;

typedef enum ProtocolError
{
    ILLEGAL_FUNCTION = 0x01,
    ILLEGAL_DATA_ADDRESS = 0x02,
    ILLEGAL_DATA_VALUE = 0x03,
    INVALID_REQUEST_FORMAT = 0x04
} ProtocolError;

// Decoded host values only. Never send this struct or use sizeof for wire size.
// Encode each multi-byte field separately in network byte order.
typedef struct ProtocolHeader
{
    uint16_t transactionId;
    uint16_t length;
    uint8_t functionCode;
} ProtocolHeader;

typedef enum FramePrefixResult
{
    FRAME_PREFIX_INCOMPLETE,
    FRAME_PREFIX_INVALID,
    FRAME_PREFIX_VALID
} FramePrefixResult;

// All helpers leave outputs unchanged on failure.
// Transfer one unsigned 16-bit value in network byte order.
bool WriteUInt16(uint8_t* buffer, size_t bufferSize, uint16_t value);
bool ReadUInt16(const uint8_t* buffer, size_t bufferSize, uint16_t* value);

// Transfer only the header. Check Length but preserve any function code.
bool SerializeProtocolHeader(const ProtocolHeader* header, uint8_t* buffer, size_t bufferSize);
bool DeserializeProtocolHeader(const uint8_t* buffer, size_t bufferSize, ProtocolHeader* header);

// VALID gives the expected size even when the frame has not fully arrived.
// Null arguments are INVALID. A short prefix is INCOMPLETE.
FramePrefixResult InspectFramePrefix(const uint8_t* buffer, size_t availableBytes, size_t* frameSize);
