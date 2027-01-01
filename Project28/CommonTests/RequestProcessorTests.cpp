#include "RequestProcessorTests.h"
#include "RequestProcessor.h"
#include <stdio.h>
#include <string.h>

static int passed;
static int failed;

static void Check(bool success, const char* name)
{
    if (success)
        ++passed;
    else
    {
        ++failed;
        printf("FAIL %s\n", name);
    }
}

static bool SameDevice(const DeviceModel* a, const DeviceModel* b)
{
    return memcmp(a->coils, b->coils, sizeof(a->coils)) == 0 &&
           memcmp(a->registers, b->registers, sizeof(a->registers)) == 0;
}

// Use a fresh stream for each request. Check exact capacity and surrounding guards.
static bool Exchange(DeviceModel* device, const uint8_t* input, size_t inputSize,
                     const uint8_t* expected, size_t expectedSize)
{
    RingBuffer buffer = {};
    InitializeRingBuffer(&buffer);
    if (!RingBufferWrite(&buffer, input, inputSize))
        return false;

    ParsedRequest request;
    RequestResult result = InspectRequest(&buffer, &request);
    uint8_t output[MAX_FRAME_SIZE + 2];
    memset(output, 0xCC, sizeof(output));
    size_t size = 0;
    if (!ProcessRequest(device, result, &request, output + 1, expectedSize, &size))
        return false;

    return size == expectedSize && output[0] == 0xCC && output[size + 1] == 0xCC &&
           memcmp(output + 1, expected, size) == 0 && buffer.popIdx == 0 &&
           buffer.pushIdx == inputSize && buffer.count == inputSize &&
           memcmp(buffer.data, input, inputSize) == 0;
}

static void TestReads(void)
{
    DeviceModel device;
    InitializeDeviceModel(&device);
    const uint8_t pattern[] = { 1,0,1,1,0,0,0,1,1,0 };
    memcpy(device.coils + 990, pattern, sizeof(pattern));
    device.registers[997] = 0x1234;
    device.registers[998] = 0xABCD;
    device.registers[999] = 0xFFFF;
    DeviceModel before = device;
    const uint8_t ten[] = { 0xAB,0xCD,0,5,1,3,222,0,10 };
    const uint8_t packed[] = { 0xAB,0xCD,0,4,1,2,0x8D,1 };
    Check(Exchange(&device, ten, sizeof(ten), packed, sizeof(packed)), "ten coils ending at 999");
    const uint8_t eight[] = { 0,2,0,5,1,3,222,0,8 };
    const uint8_t aligned[] = { 0,2,0,3,1,1,0x8D };
    Check(Exchange(&device, eight, sizeof(eight), aligned, sizeof(aligned)), "exact byte");
    const uint8_t pair[] = { 0,3,0,5,3,3,229,0,2 };
    const uint8_t words[] = { 0,3,0,6,3,4,0x12,0x34,0xAB,0xCD };
    Check(Exchange(&device, pair, sizeof(pair), words, sizeof(words)), "big endian pair");
    Check(SameDevice(&device, &before), "reads preserve all values");

    memset(device.coils, 1, sizeof(device.coils));
    before = device;
    const uint8_t all[] = { 0,4,0,5,1,0,0,3,232 };
    uint8_t allReply[131] = { 0,4,0,127,1,125 };
    memset(allReply + 6, 0xFF, 125);
    Check(Exchange(&device, all, sizeof(all), allReply, sizeof(allReply)) &&
          SameDevice(&device, &before), "1000 coils");
    const uint8_t maxRead[] = { 0,5,0,5,3,3,107,0,125 };
    uint8_t maxReply[256] = { 0,5,0,252,3,250 };
    const uint8_t last[] = { 0x12,0x34,0xAB,0xCD,0xFF,0xFF };
    memcpy(maxReply + 250, last, sizeof(last));
    Check(Exchange(&device, maxRead, sizeof(maxRead), maxReply, sizeof(maxReply)) &&
          SameDevice(&device, &before), "125 registers ending at 999");
}

// Independent receive buffers share one device. Expected bytes are wire fixtures.
static void TestSharedDevice(void)
{
    DeviceModel device;
    InitializeDeviceModel(&device);
    device.registers[20] = 42;
    device.coils[1] = 1;
    DeviceModel expected = device;
    const uint8_t on[] = { 0x12,0x34,0,5,5,3,231,0xFF,0 };
    expected.coils[999] = 1;
    Check(Exchange(&device, on, sizeof(on), on, sizeof(on)) && SameDevice(&device, &expected),
          "ON echo and logical state");
    const uint8_t read[] = { 0,2,0,5,1,3,231,0,1 };
    const uint8_t bit[] = { 0,2,0,3,1,1,1 };
    Check(Exchange(&device, read, sizeof(read), bit, sizeof(bit)) && SameDevice(&device, &expected),
          "read one coil after write");
    const uint8_t off[] = { 0,3,0,5,5,0,0,0,0 };
    device.coils[0] = 1;
    Check(Exchange(&device, off, sizeof(off), off, sizeof(off)) && SameDevice(&device, &expected),
          "OFF at zero");

    const uint8_t one[] = { 0,4,0,7,16,0,0,0,1,0xFF,0xFF };
    const uint8_t ack[] = { 0,4,0,5,16,0,0,0,1 };
    expected.registers[0] = 0xFFFF;
    Check(Exchange(&device, one, sizeof(one), ack, sizeof(ack)) && SameDevice(&device, &expected),
          "write one register");
    const uint8_t get[] = { 0,5,0,5,3,0,0,0,1 };
    const uint8_t value[] = { 0,5,0,4,3,2,0xFF,0xFF };
    Check(Exchange(&device, get, sizeof(get), value, sizeof(value)) && SameDevice(&device, &expected),
          "read one register after write");
    const uint8_t write[] = { 0,6,0,11,16,0,0,0,3,0,0,0x12,0x34,0xFF,0xFF };
    const uint8_t echo[] = { 0,6,0,5,16,0,0,0,3 };
    expected.registers[0] = 0;
    expected.registers[1] = 0x1234;
    expected.registers[2] = 0xFFFF;
    Check(Exchange(&device, write, sizeof(write), echo, sizeof(echo)) && SameDevice(&device, &expected),
          "multiple register acknowledgement");
    const uint8_t getThree[] = { 0,7,0,5,3,0,0,0,3 };
    const uint8_t three[] = { 0,7,0,8,3,6,0,0,0x12,0x34,0xFF,0xFF };
    Check(Exchange(&device, getThree, sizeof(getThree), three, sizeof(three)) &&
          SameDevice(&device, &expected), "read back three registers");

    uint8_t maximum[259] = { 0,8,0,255,16,3,107,0,125 };
    const uint8_t maxAck[] = { 0,8,0,5,16,3,107,0,125 };
    for (size_t i = 0; i < 125; ++i)
    {
        maximum[9 + 2*i] = 0xAB;
        maximum[10 + 2*i] = (uint8_t)i;
        expected.registers[875 + i] = (uint16_t)(0xAB00 + i);
    }
    Check(Exchange(&device, maximum, sizeof(maximum), maxAck, sizeof(maxAck)) &&
          SameDevice(&device, &expected), "write 125 through address 999");
}

static void TestErrors(void)
{
    DeviceModel device;
    InitializeDeviceModel(&device);
    device.coils[0] = 1;
    device.registers[999] = 0xFFFF;
    const DeviceModel before = device;
    const uint8_t inputs[][9] = {
        {0xAB,0xCD,0,5,0x77,0,0,0,1},
        {0xAB,0xCD,0,5,3,3,231,0,2},
        {0xAB,0xCD,0,5,5,0,0,0,1},
        {0xAB,0xCD,0,5,16,0,0,0,1}
    };
    const uint8_t errors[][6] = {
        {0xAB,0xCD,0,2,0xF7,1},
        {0xAB,0xCD,0,2,0x83,2},
        {0xAB,0xCD,0,2,0x85,3},
        {0xAB,0xCD,0,2,0x90,4}
    };
    for (size_t i = 0; i < sizeof(inputs) / sizeof(inputs[0]); ++i)
        Check(Exchange(&device, inputs[i], sizeof(inputs[i]), errors[i], sizeof(errors[i])) &&
              SameDevice(&device, &before), "parsed protocol error");
}

// All rejected calls must leave every output byte and device element untouched.
static void Reject(const ParsedRequest* request, RequestResult result, size_t capacity,
                   const char* name)
{
    DeviceModel device;
    InitializeDeviceModel(&device);
    device.registers[999] = 42;
    const DeviceModel before = device;
    uint8_t output[MAX_FRAME_SIZE];
    uint8_t original[MAX_FRAME_SIZE];
    memset(output, 0x55, sizeof(output));
    memcpy(original, output, sizeof(output));
    size_t size = 777;
    Check(!ProcessRequest(&device, result, request, output, capacity, &size) &&
          size == 777 && memcmp(output, original, sizeof(output)) == 0 &&
          SameDevice(&device, &before), name);
}

static void TestProtection(void)
{
    ParsedRequest r = {};
    r.header.transactionId = 1;
    r.header.functionCode = WRITE_SINGLE_COIL;
    r.header.length = 5;
    r.frameSize = 9;
    r.coilValue = COIL_ON;
    DeviceModel device;
    InitializeDeviceModel(&device);
    const DeviceModel before = device;
    size_t size = 777;
    uint8_t output[16] = {};
    const uint8_t empty[16] = {};
    Check(!ProcessRequest(NULL, REQUEST_VALID, &r, output, sizeof(output), &size), "null device");
    Check(!ProcessRequest(&device, REQUEST_VALID, &r, NULL, sizeof(output), &size), "null output");
    Check(!ProcessRequest(&device, REQUEST_VALID, &r, output, sizeof(output), NULL), "null size");
    Check(size == 777 && memcmp(output, empty, sizeof(output)) == 0 &&
          SameDevice(&device, &before), "null failures preserved state");
    Reject(NULL, REQUEST_VALID, 9, "null request");
    Reject(&r, REQUEST_INVALID_ARGUMENT, 9, "invalid parser arguments");
    Reject(&r, REQUEST_INCOMPLETE_PREFIX, 9, "incomplete prefix");
    Reject(&r, REQUEST_INCOMPLETE_FRAME, 9, "incomplete frame");
    Reject(&r, REQUEST_INVALID_FRAMING, 9, "invalid framing");
    Reject(&r, REQUEST_SEMANTIC_ERROR, 9, "missing error");
    Reject(&r, REQUEST_VALID, 8, "short coil echo");
    r.errorCode = ILLEGAL_DATA_VALUE;
    Reject(&r, REQUEST_VALID, 9, "unexpected error");
    Reject(&r, REQUEST_SEMANTIC_ERROR, 5, "short error");
    r.errorCode = 99;
    Reject(&r, REQUEST_SEMANTIC_ERROR, 9, "unknown error");
    r.errorCode = 0;
    r.coilValue = 1;
    Reject(&r, REQUEST_VALID, 9, "invalid coil");
    r.coilValue = COIL_ON;
    r.startAddress = 1000;
    Reject(&r, REQUEST_VALID, 9, "invalid coil address");
    r.startAddress = 0;
    r.frameSize = 8;
    Reject(&r, REQUEST_VALID, 9, "wrong frame size");
    r.header.length = 4;
    Reject(&r, REQUEST_VALID, 9, "wrong coil payload");
    r.header.length = 5;
    r.frameSize = 9;
    r.header.functionCode = 0x77;
    Reject(&r, REQUEST_VALID, 9, "unsupported success");
    r.coilValue = 0;
    r.header.functionCode = READ_COILS;
    r.quantity = 1001;
    Reject(&r, REQUEST_VALID, MAX_FRAME_SIZE, "too many coils");
    r.quantity = 1;
    Reject(&r, REQUEST_VALID, 6, "short packed output");
    r.header.functionCode = READ_REGISTERS;
    r.quantity = 126;
    Reject(&r, REQUEST_VALID, MAX_FRAME_SIZE, "too many registers");
    r.quantity = 125;
    Reject(&r, REQUEST_VALID, 255, "short register output");
    r.header.functionCode = WRITE_MULTIPLE_REGISTERS;
    r.quantity = 0;
    Reject(&r, REQUEST_VALID, 9, "zero write count");
    r.quantity = 126;
    Reject(&r, REQUEST_VALID, 9, "oversized write");
    r.quantity = 2;
    r.registerValues[0] = 0xABCD;
    Reject(&r, REQUEST_VALID, 9, "missing register bytes");
    r.header.length = 9;
    r.frameSize = 13;
    Reject(&r, REQUEST_VALID, 8, "short register echo");
    r.startAddress = 999;
    Reject(&r, REQUEST_VALID, 9, "invalid destination range");
    r.startAddress = 0;
    Check(ProcessRequest(&device, REQUEST_VALID, &r, output, sizeof(output), &size) &&
          size == 9 && memcmp(output + size, empty, sizeof(output) - size) == 0,
          "larger output preserves trailing bytes");
}

int RunRequestProcessorTests(void)
{
    passed = failed = 0;
    TestReads();
    TestSharedDevice();
    TestErrors();
    TestProtection();
    printf("RequestProcessor tests: %d passed, %d failed\n", passed, failed);
    return failed;
}
