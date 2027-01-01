#include "RequestParserTests.h"
#include "RequestParser.h"
#include <stdio.h>
#include <string.h>

static int passed;
static int failed;

static void Check(bool success, const char* name, size_t index)
{
    if (success)
        ++passed;
    else
    {
        ++failed;
        printf("FAIL %s (case %zu)\n", name, index);
    }
}

// Check all stored bytes and indices, including unread trailing frames.
static bool InspectUnchanged(const RingBuffer* buffer, ParsedRequest* request, RequestResult expected)
{
    RingBuffer before = *buffer;
    return InspectRequest(buffer, request) == expected &&
           before.popIdx == buffer->popIdx && before.pushIdx == buffer->pushIdx &&
           before.count == buffer->count &&
           memcmp(before.data, buffer->data, sizeof(before.data)) == 0;
}

static void TestStream(void)
{
    const uint8_t stream[] = { 0xAB, 0xCD, 0, 5, 3, 0, 0, 0, 2, 0, 2, 0, 1, 0x77 };
    RingBuffer buffer = {};
    InitializeRingBuffer(&buffer);
    ParsedRequest request = {};
    request.frameSize = 777;
    Check(InspectRequest(NULL, &request) == REQUEST_INVALID_ARGUMENT && request.frameSize == 777,
          "null buffer", 0);
    Check(InspectUnchanged(&buffer, NULL, REQUEST_INVALID_ARGUMENT), "null output", 0);
    for (size_t i = 0; i < 9; ++i)
    {
        RequestResult result = i < FIXED_PREFIX_SIZE ? REQUEST_INCOMPLETE_PREFIX : REQUEST_INCOMPLETE_FRAME;
        Check(InspectUnchanged(&buffer, &request, result) && request.frameSize == 777,
              "fragmented input", i);
        RingBufferWrite(&buffer, stream + i, 1);
    }
    Check(InspectUnchanged(&buffer, &request, REQUEST_VALID) && request.frameSize == 9 &&
          request.header.transactionId == 0xABCD && request.quantity == 2, "complete", 0);
    Check(RingBufferWrite(&buffer, stream + 9, sizeof(stream) - 9) &&
          InspectUnchanged(&buffer, &request, REQUEST_VALID) && request.frameSize == 9 &&
          request.header.transactionId == 0xABCD, "two frames, first only", 0);

    // An empty ring may start anywhere. Cross the end at every field boundary.
    for (size_t i = 1; i < 9; ++i)
    {
        InitializeRingBuffer(&buffer);
        buffer.popIdx = buffer.pushIdx = RING_BUFFER_CAPACITY - i;
        Check(RingBufferWrite(&buffer, stream, sizeof(stream)) &&
              InspectUnchanged(&buffer, &request, REQUEST_VALID) && request.frameSize == 9 &&
              request.header.transactionId == 0xABCD && request.header.functionCode == READ_REGISTERS &&
              request.startAddress == 0 && request.quantity == 2, "wrapped stream", i);
    }

    const uint8_t invalid[][4] = { {0,1,0,0}, {0,1,1,1}, {0,1,255,255} };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i)
    {
        InitializeRingBuffer(&buffer);
        request.frameSize = 777;
        Check(RingBufferWrite(&buffer, invalid[i], FIXED_PREFIX_SIZE) &&
              InspectUnchanged(&buffer, &request, REQUEST_INVALID_FRAMING) &&
              request.frameSize == 777, "bad prefix alone", i);
    }
}

static void TestValid(void)
{
    const uint8_t frames[][9] = {
        {0,1,0,5,1, 3,231,0,1},
        {0,1,0,5,1, 0,0,3,232},
        {0,1,0,5,3, 3,231,0,1},
        {0,1,0,5,3, 3,107,0,125},
        {0,1,0,5,5, 0,0,0,0},
        {0,1,0,5,5, 3,231,255,0}
    };
    const uint16_t starts[] = { 999, 0, 999, 875, 0, 999 };
    const uint16_t quantities[] = { 1, 1000, 1, 125, 0, 0 };
    RingBuffer buffer = {};
    ParsedRequest request = {};
    for (size_t i = 0; i < sizeof(frames) / sizeof(frames[0]); ++i)
    {
        InitializeRingBuffer(&buffer);
        memset(&request, 0xFF, sizeof(request));
        Check(RingBufferWrite(&buffer, frames[i], sizeof(frames[i])) &&
              InspectUnchanged(&buffer, &request, REQUEST_VALID) &&
              request.header.functionCode == frames[i][FUNCTION_CODE_OFFSET] &&
              request.frameSize == 9 && request.errorCode == 0 &&
              request.startAddress == starts[i] && request.quantity == quantities[i] &&
              request.coilValue == (i == 5 ? COIL_ON : COIL_OFF) &&
              request.registerValues[0] == 0, "valid fixed request", i);
    }

    const uint8_t single[] = { 0,1,0,7,0x10,3,231,0,1,0x12,0x34 };
    InitializeRingBuffer(&buffer);
    Check(RingBufferWrite(&buffer, single, sizeof(single)) &&
          InspectUnchanged(&buffer, &request, REQUEST_VALID) && request.startAddress == 999 &&
          request.quantity == 1 && request.registerValues[0] == 0x1234 &&
          request.registerValues[1] == 0, "single register", 0);

    uint8_t large[] = { 0,1,0,255,0x10,3,107,0,125 };
    uint8_t frame[MAX_FRAME_SIZE] = {};
    memcpy(frame, large, sizeof(large));
    uint16_t expected[MAX_WRITE_REGISTERS];
    for (size_t i = 0; i < MAX_WRITE_REGISTERS; ++i)
    {
        expected[i] = (uint16_t)i;
        if (i == 1)
            expected[i] = 0x1234;
        if (i == MAX_WRITE_REGISTERS - 1)
            expected[i] = 0xFFFF;
        frame[sizeof(large) + 2 * i] = (uint8_t)(expected[i] >> 8);
        frame[sizeof(large) + 2 * i + 1] = (uint8_t)expected[i];
    }
    InitializeRingBuffer(&buffer);
    buffer.popIdx = buffer.pushIdx = RING_BUFFER_CAPACITY - 20;
    Check(RingBufferWrite(&buffer, frame, 259) &&
          InspectUnchanged(&buffer, &request, REQUEST_VALID) && request.frameSize == 259 &&
          request.startAddress == 875 && request.quantity == 125 &&
          memcmp(request.registerValues, expected, sizeof(expected)) == 0, "wrapped 125 registers", 0);
}

// Each row describes a complete frame. Payload sizes exclude the function byte.
static void TestErrors(void)
{
    const struct ErrorCase
    {
        uint8_t code;
        uint16_t address;
        uint16_t second;
        size_t payloadSize;
        ProtocolError error;
    } cases[] = {
        {0x77,0,0,0,ILLEGAL_FUNCTION},
        {0xFF,0,0,255,ILLEGAL_FUNCTION},
        {READ_COILS,0,1,3,INVALID_REQUEST_FORMAT},
        {READ_COILS,0,1,5,INVALID_REQUEST_FORMAT},
        {READ_REGISTERS,0,1,0,INVALID_REQUEST_FORMAT},
        {READ_REGISTERS,0,1,5,INVALID_REQUEST_FORMAT},
        {WRITE_SINGLE_COIL,999,COIL_ON,3,INVALID_REQUEST_FORMAT},
        {WRITE_SINGLE_COIL,1000,2,5,INVALID_REQUEST_FORMAT},
        {READ_COILS,0,0,4,ILLEGAL_DATA_VALUE},
        {READ_COILS,0,1001,4,ILLEGAL_DATA_VALUE},
        {READ_COILS,1,1000,4,ILLEGAL_DATA_ADDRESS},
        {READ_REGISTERS,0,126,4,ILLEGAL_DATA_VALUE},
        {READ_REGISTERS,65535,0,4,ILLEGAL_DATA_VALUE},
        {READ_REGISTERS,65535,2,4,ILLEGAL_DATA_ADDRESS},
        {READ_REGISTERS,876,125,4,ILLEGAL_DATA_ADDRESS},
        {WRITE_SINGLE_COIL,1000,COIL_OFF,4,ILLEGAL_DATA_ADDRESS},
        {WRITE_SINGLE_COIL,0,1,4,ILLEGAL_DATA_VALUE},
        {WRITE_SINGLE_COIL,65535,0xFFFF,4,ILLEGAL_DATA_VALUE},
        {WRITE_MULTIPLE_REGISTERS,0,0,3,INVALID_REQUEST_FORMAT},
        {WRITE_MULTIPLE_REGISTERS,0,0,4,ILLEGAL_DATA_VALUE},
        {WRITE_MULTIPLE_REGISTERS,1000,126,4,ILLEGAL_DATA_VALUE},
        {WRITE_MULTIPLE_REGISTERS,0,65535,4,ILLEGAL_DATA_VALUE},
        {WRITE_MULTIPLE_REGISTERS,999,2,8,ILLEGAL_DATA_ADDRESS},
        {WRITE_MULTIPLE_REGISTERS,999,2,6,INVALID_REQUEST_FORMAT},
        {WRITE_MULTIPLE_REGISTERS,0,1,7,INVALID_REQUEST_FORMAT},
        {WRITE_MULTIPLE_REGISTERS,0,125,255,INVALID_REQUEST_FORMAT}
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i)
    {
        uint8_t frame[MAX_FRAME_SIZE] = {};
        const ErrorCase* test = &cases[i];
        size_t size = PROTOCOL_HEADER_SIZE + test->payloadSize;
        ProtocolHeader header = { 0xF123, (uint16_t)(size - FIXED_PREFIX_SIZE), test->code };
        SerializeProtocolHeader(&header, frame, sizeof(frame));
        uint8_t* payload = frame + PAYLOAD_OFFSET;
        WriteUInt16(payload, ADDRESS_SIZE, test->address);
        WriteUInt16(payload + ADDRESS_SIZE, QUANTITY_SIZE, test->second);
        if (test->payloadSize == 7)
            payload[WRITE_REGISTERS_PREFIX_SIZE] = 2; // Unexpected byte count.
        RingBuffer buffer = {};
        InitializeRingBuffer(&buffer);
        ParsedRequest request = {};
        Check(RingBufferWrite(&buffer, frame, size) &&
              InspectUnchanged(&buffer, &request, REQUEST_SEMANTIC_ERROR) &&
              request.header.transactionId == header.transactionId &&
              request.header.functionCode == header.functionCode && request.header.length == header.length &&
              request.frameSize == size && request.errorCode == test->error &&
              request.startAddress == 0 && request.quantity == 0 && request.coilValue == 0,
              "semantic error and original header", i);
    }
}

int RunRequestParserTests(void)
{
    passed = failed = 0;
    TestStream();
    TestValid();
    TestErrors();
    printf("RequestParser tests: %d passed, %d failed\n", passed, failed);
    return failed;
}
