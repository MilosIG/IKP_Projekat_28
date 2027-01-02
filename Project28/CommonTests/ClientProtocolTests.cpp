#include "ClientProtocolTests.h"
#include "ClientProtocol.h"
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

static bool SameBytes(const uint8_t* actual, size_t actualSize, const uint8_t* expected, size_t expectedSize)
{
    return actualSize == expectedSize && memcmp(actual, expected, expectedSize) == 0;
}

// ---------------------------------------------------------------------------
// Request building
// ---------------------------------------------------------------------------
static void TestBuildRequests(void)
{
    uint8_t frame[MAX_FRAME_SIZE];
    size_t size = 0;

    // Worked example from Protocol.md: read two registers from address 0, TID 1.
    const uint8_t example[] = { 0x00, 0x01, 0x00, 0x05, 0x03, 0x00, 0x00, 0x00, 0x02 };
    Check(BuildReadRegistersRequest(1, 0, 2, frame, sizeof(frame), &size) &&
        SameBytes(frame, size, example, sizeof(example)), "read registers example");

    const uint8_t coils[] = { 0x01, 0x02, 0x00, 0x05, 0x01, 0x00, 0x0A, 0x00, 0x0D };
    Check(BuildReadCoilsRequest(0x0102, 10, 13, frame, sizeof(frame), &size) &&
        SameBytes(frame, size, coils, sizeof(coils)), "read coils bytes");

    const uint8_t coilOn[] = { 0xFF, 0xFF, 0x00, 0x05, 0x05, 0x03, 0xE7, 0xFF, 0x00 };
    Check(BuildWriteCoilRequest(0xFFFF, 999, true, frame, sizeof(frame), &size) &&
        SameBytes(frame, size, coilOn, sizeof(coilOn)), "write coil on");
    const uint8_t coilOff[] = { 0x00, 0x07, 0x00, 0x05, 0x05, 0x00, 0x00, 0x00, 0x00 };
    Check(BuildWriteCoilRequest(7, 0, false, frame, sizeof(frame), &size) &&
        SameBytes(frame, size, coilOff, sizeof(coilOff)), "write coil off");

    const uint16_t values[] = { 0x0001, 0xABCD, 0xFFFF };
    const uint8_t regs[] = { 0x00, 0x09, 0x00, 0x0B, 0x10, 0x00, 0x14, 0x00, 0x03,
                             0x00, 0x01, 0xAB, 0xCD, 0xFF, 0xFF };
    Check(BuildWriteRegistersRequest(9, 20, values, 3, frame, sizeof(frame), &size) &&
        SameBytes(frame, size, regs, sizeof(regs)), "write registers bytes");

    // Largest request: 125 registers is a 259 byte frame with Length 255.
    uint16_t many[MAX_WRITE_REGISTERS];
    for (size_t i = 0; i < MAX_WRITE_REGISTERS; ++i)
        many[i] = (uint16_t)(i * 3);
    uint16_t length = 0;
    Check(BuildWriteRegistersRequest(5, 875, many, 125, frame, sizeof(frame), &size) && size == 259 &&
        ReadUInt16(frame + LENGTH_OFFSET, LENGTH_FIELD_SIZE, &length) && length == 255, "write 125 registers");
    Check(BuildReadCoilsRequest(1, 0, 1000, frame, sizeof(frame), &size) && size == 9 &&
        BuildReadRegistersRequest(1, 875, 125, frame, sizeof(frame), &size) && size == 9, "maximum reads");
}

static void TestBuildRejections(void)
{
    uint8_t frame[MAX_FRAME_SIZE];
    size_t size = 1234;
    memset(frame, 0x5A, sizeof(frame));
    uint8_t reference[MAX_FRAME_SIZE];
    memset(reference, 0x5A, sizeof(reference));
    uint16_t values[126] = {};

    bool rejected =
        !BuildReadCoilsRequest(1, 0, 0, frame, sizeof(frame), &size) &&
        !BuildReadCoilsRequest(1, 0, 1001, frame, sizeof(frame), &size) &&
        !BuildReadCoilsRequest(1, 999, 2, frame, sizeof(frame), &size) &&
        !BuildReadCoilsRequest(1, 1000, 1, frame, sizeof(frame), &size) &&
        !BuildReadRegistersRequest(1, 0, 0, frame, sizeof(frame), &size) &&
        !BuildReadRegistersRequest(1, 0, 126, frame, sizeof(frame), &size) &&
        !BuildReadRegistersRequest(1, 876, 125, frame, sizeof(frame), &size) &&
        !BuildWriteCoilRequest(1, 1000, true, frame, sizeof(frame), &size) &&
        !BuildWriteRegistersRequest(1, 0, values, 0, frame, sizeof(frame), &size) &&
        !BuildWriteRegistersRequest(1, 0, values, 126, frame, sizeof(frame), &size) &&
        !BuildWriteRegistersRequest(1, 876, values, 125, frame, sizeof(frame), &size) &&
        !BuildWriteRegistersRequest(1, 0, NULL, 1, frame, sizeof(frame), &size);
    Check(rejected, "limits rejected");
    Check(size == 1234 && memcmp(frame, reference, sizeof(frame)) == 0, "outputs unchanged on failure");

    Check(!BuildReadCoilsRequest(1, 0, 1, NULL, sizeof(frame), &size) &&
        !BuildReadCoilsRequest(1, 0, 1, frame, sizeof(frame), NULL), "NULL outputs");
    Check(!BuildReadRegistersRequest(1, 0, 1, frame, 8, &size) &&
        BuildReadRegistersRequest(1, 0, 1, frame, 9, &size) && size == 9, "exact capacity");
    Check(!BuildWriteRegistersRequest(1, 0, values, 3, frame, 14, &size) &&
        BuildWriteRegistersRequest(1, 0, values, 3, frame, 15, &size) && size == 15, "register capacity");

    // Raw frames: only framing is checked, so an invalid request can be sent on purpose.
    uint8_t payload[MAX_PAYLOAD_SIZE + 1] = {};
    Check(BuildRequestFrame(1, 0x99, NULL, 0, frame, sizeof(frame), &size) && size == 5 &&
        frame[3] == 1 && frame[4] == 0x99, "raw frame without payload");
    Check(BuildRequestFrame(1, 0x03, payload, MAX_PAYLOAD_SIZE, frame, sizeof(frame), &size) &&
        size == MAX_FRAME_SIZE, "raw maximum frame");
    Check(!BuildRequestFrame(1, 0x03, payload, MAX_PAYLOAD_SIZE + 1, frame, sizeof(frame), &size) &&
        !BuildRequestFrame(1, 0x03, NULL, 1, frame, sizeof(frame), &size), "raw frame limits");
    const uint8_t outOfRange[] = { 0x03, 0xE7, 0x00, 0x02 };
    Check(BuildRequestFrame(2, READ_REGISTERS, outOfRange, sizeof(outOfRange), frame, sizeof(frame), &size) &&
        size == 9, "raw out of range request");
}

// ---------------------------------------------------------------------------
// Response framing
// ---------------------------------------------------------------------------
static void TestInspectFrame(void)
{
    RingBuffer buffer = {};
    InitializeRingBuffer(&buffer);
    uint16_t tid = 0x7777;
    size_t size = 0x7777;
    Check(InspectResponseFrame(&buffer, &tid, &size) == RESPONSE_FRAME_INCOMPLETE_PREFIX &&
        tid == 0x7777 && size == 0x7777, "empty buffer");
    Check(InspectResponseFrame(NULL, &tid, &size) == RESPONSE_FRAME_INVALID &&
        InspectResponseFrame(&buffer, NULL, &size) == RESPONSE_FRAME_INVALID &&
        InspectResponseFrame(&buffer, &tid, NULL) == RESPONSE_FRAME_INVALID, "NULL arguments");

    const uint8_t reply[] = { 0x01, 0x02, 0x00, 0x05, 0x05, 0x00, 0x0A, 0xFF, 0x00 };
    RingBufferWrite(&buffer, reply, 3);
    Check(InspectResponseFrame(&buffer, &tid, &size) == RESPONSE_FRAME_INCOMPLETE_PREFIX, "three bytes");
    RingBufferWrite(&buffer, reply + 3, 2);
    Check(InspectResponseFrame(&buffer, &tid, &size) == RESPONSE_FRAME_INCOMPLETE &&
        tid == 0x0102 && size == 9, "prefix only");
    Check(RingBufferGetUsed(&buffer) == 5, "peek consumes nothing");
    RingBufferWrite(&buffer, reply + 5, 4);
    Check(InspectResponseFrame(&buffer, &tid, &size) == RESPONSE_FRAME_COMPLETE && size == 9, "complete");

    // A second frame behind the first stays untouched.
    const uint8_t next[] = { 0x00, 0x09, 0x00, 0x02, 0x83, 0x02 };
    RingBufferWrite(&buffer, next, sizeof(next));
    Check(InspectResponseFrame(&buffer, &tid, &size) == RESPONSE_FRAME_COMPLETE &&
        tid == 0x0102 && size == 9, "first frame of two");
    RingBufferDiscard(&buffer, 9);
    Check(InspectResponseFrame(&buffer, &tid, &size) == RESPONSE_FRAME_COMPLETE &&
        tid == 9 && size == 6, "second frame");

    // Length zero and 257 are invalid framing.
    InitializeRingBuffer(&buffer);
    const uint8_t zero[] = { 0x00, 0x01, 0x00, 0x00, 0x03 };
    RingBufferWrite(&buffer, zero, sizeof(zero));
    Check(InspectResponseFrame(&buffer, &tid, &size) == RESPONSE_FRAME_INVALID, "length zero");
    InitializeRingBuffer(&buffer);
    const uint8_t tooLong[] = { 0x00, 0x01, 0x01, 0x01 };
    RingBufferWrite(&buffer, tooLong, sizeof(tooLong));
    Check(InspectResponseFrame(&buffer, &tid, &size) == RESPONSE_FRAME_INVALID, "length 257");

    // The frame wraps around the end of the ring buffer.
    InitializeRingBuffer(&buffer);
    uint8_t filler[RING_BUFFER_CAPACITY - 4] = {};
    RingBufferWrite(&buffer, filler, sizeof(filler));
    RingBufferDiscard(&buffer, sizeof(filler));
    RingBufferWrite(&buffer, reply, sizeof(reply));
    uint8_t out[9] = {};
    Check(buffer.pushIdx < buffer.popIdx, "frame wraps");
    Check(InspectResponseFrame(&buffer, &tid, &size) == RESPONSE_FRAME_COMPLETE &&
        tid == 0x0102 && size == 9 && RingBufferRead(&buffer, out, size) &&
        SameBytes(out, size, reply, sizeof(reply)), "wrapped frame");
}

// ---------------------------------------------------------------------------
// Response decoding
// ---------------------------------------------------------------------------
static bool Decode(const uint8_t* frame, size_t size, const PendingRequest* req, ParsedResponse* out)
{
    return DecodeResponse(frame, size, req, out);
}

static void TestDecodeSuccess(void)
{
    ParsedResponse r;
    PendingRequest req = { 0x0102, READ_COILS, 3, 10, 0, NULL };

    // 10 coils: 1,0,1,1,0,0,0,1 and 1,0 -> 0x8D, 0x01.
    const uint8_t coils[] = { 0x01, 0x02, 0x00, 0x04, 0x01, 0x02, 0x8D, 0x01 };
    const uint8_t expected[10] = { 1, 0, 1, 1, 0, 0, 0, 1, 1, 0 };
    Check(Decode(coils, sizeof(coils), &req, &r) && !r.isError && r.quantity == 10 &&
        r.requestFunction == READ_COILS && r.header.transactionId == 0x0102 &&
        memcmp(r.coils, expected, 10) == 0 && r.coils[10] == 0, "coils decoded");

    req.functionCode = READ_REGISTERS; req.quantity = 3;
    const uint8_t regs[] = { 0x01, 0x02, 0x00, 0x08, 0x03, 0x06, 0x00, 0x01, 0xAB, 0xCD, 0xFF, 0xFF };
    Check(Decode(regs, sizeof(regs), &req, &r) && r.quantity == 3 && r.registers[0] == 1 &&
        r.registers[1] == 0xABCD && r.registers[2] == 0xFFFF, "registers decoded");

    req.functionCode = WRITE_SINGLE_COIL; req.address = 10; req.quantity = 0;
    const uint8_t coil[] = { 0x01, 0x02, 0x00, 0x05, 0x05, 0x00, 0x0A, 0xFF, 0x00 };
    Check(Decode(coil, sizeof(coil), &req, &r) && r.address == 10 && r.coilValue == COIL_ON, "write coil echo");

    req.functionCode = WRITE_MULTIPLE_REGISTERS; req.address = 20; req.quantity = 3;
    const uint8_t write[] = { 0x01, 0x02, 0x00, 0x05, 0x10, 0x00, 0x14, 0x00, 0x03 };
    Check(Decode(write, sizeof(write), &req, &r) && r.address == 20 && r.quantity == 3, "write registers echo");

    for (uint8_t code = ILLEGAL_FUNCTION; code <= INVALID_REQUEST_FORMAT; ++code)
    {
        const uint8_t error[] = { 0x01, 0x02, 0x00, 0x02, 0x90, code };
        Check(Decode(error, sizeof(error), &req, &r) && r.isError && r.errorCode == code &&
            r.requestFunction == WRITE_MULTIPLE_REGISTERS, "error frame");
    }

    // Maximum read: 125 registers is a 256 byte response.
    req.functionCode = READ_REGISTERS; req.address = 0; req.quantity = 125;
    uint8_t big[256] = { 0x01, 0x02, 0x00, 0xFC, 0x03, 250 };
    big[6 + 248] = 0x12; big[6 + 249] = 0x34;
    Check(Decode(big, sizeof(big), &req, &r) && r.registers[124] == 0x1234, "125 registers");
    req.functionCode = READ_COILS; req.quantity = 1000;
    uint8_t all[131] = { 0x01, 0x02, 0x00, 0x7F, 0x01, 125 };
    all[6] = 0x01;
    all[130] = 0x80;
    Check(Decode(all, sizeof(all), &req, &r) && r.coils[0] == 1 && r.coils[999] == 1, "1000 coils");
}

static void TestDecodeRejections(void)
{
    ParsedResponse r;
    memset(&r, 0x11, sizeof(r));
    ParsedResponse unchanged = r;
    PendingRequest coilsReq = { 0x0102, READ_COILS, 0, 10, 0, NULL };
    PendingRequest regsReq = { 0x0102, READ_REGISTERS, 0, 3, 0, NULL };
    PendingRequest coilReq = { 0x0102, WRITE_SINGLE_COIL, 10, 0, 0, NULL };
    PendingRequest writeReq = { 0x0102, WRITE_MULTIPLE_REGISTERS, 20, 3, 0, NULL };

    const uint8_t okCoils[] = { 0x01, 0x02, 0x00, 0x04, 0x01, 0x02, 0x8D, 0x01 };
    const uint8_t highBits[] = { 0x01, 0x02, 0x00, 0x04, 0x01, 0x02, 0x8D, 0x04 };
    const uint8_t badCount[] = { 0x01, 0x02, 0x00, 0x04, 0x01, 0x03, 0x8D, 0x01 };
    const uint8_t shortCoils[] = { 0x01, 0x02, 0x00, 0x03, 0x01, 0x01, 0x8D };
    Check(Decode(okCoils, sizeof(okCoils), &coilsReq, &r), "control frame");
    r = unchanged;
    Check(!Decode(highBits, sizeof(highBits), &coilsReq, &r), "unused high bits");
    Check(!Decode(badCount, sizeof(badCount), &coilsReq, &r), "wrong byte count");
    Check(!Decode(shortCoils, sizeof(shortCoils), &coilsReq, &r), "wrong quantity of bytes");

    const uint8_t wrongId[] = { 0x01, 0x03, 0x00, 0x04, 0x01, 0x02, 0x8D, 0x01 };
    Check(!Decode(wrongId, sizeof(wrongId), &coilsReq, &r), "wrong transaction ID");
    Check(!Decode(okCoils, sizeof(okCoils), &regsReq, &r), "wrong function code");
    Check(!Decode(okCoils, sizeof(okCoils) - 1, &coilsReq, &r) &&
        !Decode(okCoils, 4, &coilsReq, &r), "truncated frame");
    uint8_t extra[sizeof(okCoils) + 1];
    memcpy(extra, okCoils, sizeof(okCoils));
    extra[sizeof(okCoils)] = 0;
    Check(!Decode(extra, sizeof(extra), &coilsReq, &r), "extra bytes after frame");

    const uint8_t oddRegs[] = { 0x01, 0x02, 0x00, 0x07, 0x03, 0x05, 0, 1, 0, 2, 0 };
    Check(!Decode(oddRegs, sizeof(oddRegs), &regsReq, &r), "odd register bytes");
    const uint8_t fewRegs[] = { 0x01, 0x02, 0x00, 0x06, 0x03, 0x04, 0, 1, 0, 2 };
    Check(!Decode(fewRegs, sizeof(fewRegs), &regsReq, &r), "fewer registers than requested");

    const uint8_t wrongAddr[] = { 0x01, 0x02, 0x00, 0x05, 0x05, 0x00, 0x0B, 0xFF, 0x00 };
    const uint8_t badValue[] = { 0x01, 0x02, 0x00, 0x05, 0x05, 0x00, 0x0A, 0x12, 0x34 };
    Check(!Decode(wrongAddr, sizeof(wrongAddr), &coilReq, &r), "write coil wrong address");
    Check(!Decode(badValue, sizeof(badValue), &coilReq, &r), "write coil bad value");
    const uint8_t wrongQty[] = { 0x01, 0x02, 0x00, 0x05, 0x10, 0x00, 0x14, 0x00, 0x04 };
    const uint8_t wrongStart[] = { 0x01, 0x02, 0x00, 0x05, 0x10, 0x00, 0x15, 0x00, 0x03 };
    Check(!Decode(wrongQty, sizeof(wrongQty), &writeReq, &r), "write registers wrong quantity");
    Check(!Decode(wrongStart, sizeof(wrongStart), &writeReq, &r), "write registers wrong address");

    const uint8_t errorWrongFn[] = { 0x01, 0x02, 0x00, 0x02, 0x83, 0x02 };
    const uint8_t errorCode0[] = { 0x01, 0x02, 0x00, 0x02, 0x90, 0x00 };
    const uint8_t errorCode5[] = { 0x01, 0x02, 0x00, 0x02, 0x90, 0x05 };
    const uint8_t errorLong[] = { 0x01, 0x02, 0x00, 0x03, 0x90, 0x02, 0x00 };
    Check(!Decode(errorWrongFn, sizeof(errorWrongFn), &writeReq, &r), "error for another function");
    Check(!Decode(errorCode0, sizeof(errorCode0), &writeReq, &r) &&
        !Decode(errorCode5, sizeof(errorCode5), &writeReq, &r), "unknown error code");
    Check(!Decode(errorLong, sizeof(errorLong), &writeReq, &r), "error frame too long");

    PendingRequest zeroQty = { 0x0102, READ_COILS, 0, 0, 0, NULL };
    Check(!Decode(okCoils, sizeof(okCoils), &zeroQty, &r), "pending request without quantity");
    PendingRequest unknown = { 0x0102, 0x2B, 0, 0, 0, NULL };
    const uint8_t unknownFrame[] = { 0x01, 0x02, 0x00, 0x01, 0x2B };
    Check(!Decode(unknownFrame, sizeof(unknownFrame), &unknown, &r), "unknown function");
    Check(!DecodeResponse(NULL, 8, &coilsReq, &r) && !DecodeResponse(okCoils, 8, NULL, &r) &&
        !DecodeResponse(okCoils, 8, &coilsReq, NULL), "NULL arguments");
    Check(memcmp(&r, &unchanged, sizeof(r)) == 0, "response unchanged on failure");
}

// ---------------------------------------------------------------------------
// Whole exchange with the real server logic from Common
// ---------------------------------------------------------------------------
// Build request -> server parses and executes -> client inspects and decodes the reply.
static bool Exchange(DeviceModel* device, const uint8_t* request, size_t requestSize,
    const PendingRequest* pending, ParsedResponse* response)
{
    RingBuffer serverInput = {};
    InitializeRingBuffer(&serverInput);
    if (!RingBufferWrite(&serverInput, request, requestSize))
        return false;

    ParsedRequest parsed;
    RequestResult result = InspectRequest(&serverInput, &parsed);
    uint8_t reply[MAX_FRAME_SIZE];
    size_t replySize = 0;
    if (!ProcessRequest(device, result, &parsed, reply, sizeof(reply), &replySize))
        return false;

    RingBuffer clientInput = {};
    InitializeRingBuffer(&clientInput);
    RingBufferWrite(&clientInput, reply, replySize);
    uint16_t tid = 0;
    size_t size = 0;
    uint8_t frame[MAX_FRAME_SIZE];
    return InspectResponseFrame(&clientInput, &tid, &size) == RESPONSE_FRAME_COMPLETE &&
        tid == pending->transactionId && RingBufferRead(&clientInput, frame, size) &&
        DecodeResponse(frame, size, pending, response);
}

static void TestRoundTrip(void)
{
    DeviceModel device;
    InitializeDeviceModel(&device);
    uint8_t frame[MAX_FRAME_SIZE];
    size_t size = 0;
    ParsedResponse r;

    const uint16_t values[] = { 11, 22, 65535, 0 };
    PendingRequest writeRegs = { 100, WRITE_MULTIPLE_REGISTERS, 40, 4, 0, NULL };
    Check(BuildWriteRegistersRequest(100, 40, values, 4, frame, sizeof(frame), &size) &&
        Exchange(&device, frame, size, &writeRegs, &r) && !r.isError && r.address == 40 &&
        r.quantity == 4 && device.registers[42] == 65535, "write registers on server");

    PendingRequest readRegs = { 101, READ_REGISTERS, 40, 4, 0, NULL };
    Check(BuildReadRegistersRequest(101, 40, 4, frame, sizeof(frame), &size) &&
        Exchange(&device, frame, size, &readRegs, &r) && !r.isError && r.quantity == 4 &&
        r.registers[0] == 11 && r.registers[1] == 22 && r.registers[2] == 65535 && r.registers[3] == 0,
        "read registers back");

    PendingRequest writeCoil = { 102, WRITE_SINGLE_COIL, 17, 0, 0, NULL };
    Check(BuildWriteCoilRequest(102, 17, true, frame, sizeof(frame), &size) &&
        Exchange(&device, frame, size, &writeCoil, &r) && r.coilValue == COIL_ON && device.coils[17] == 1,
        "write coil on server");
    PendingRequest readCoils = { 103, READ_COILS, 10, 12, 0, NULL };
    Check(BuildReadCoilsRequest(103, 10, 12, frame, sizeof(frame), &size) &&
        Exchange(&device, frame, size, &readCoils, &r) && r.quantity == 12 &&
        r.coils[7] == 1 && r.coils[0] == 0 && r.coils[11] == 0, "read coils back");

    // Invalid requests built on purpose: the server answers with error frames.
    const uint8_t outOfRange[] = { 0x03, 0xE7, 0x00, 0x02 };
    PendingRequest bad = { 104, READ_REGISTERS, 999, 2, 0, NULL };
    Check(BuildRequestFrame(104, READ_REGISTERS, outOfRange, sizeof(outOfRange), frame, sizeof(frame), &size) &&
        Exchange(&device, frame, size, &bad, &r) && r.isError && r.errorCode == ILLEGAL_DATA_ADDRESS,
        "server error: address");
    const uint8_t badCoil[] = { 0x00, 0x05, 0x12, 0x34 };
    PendingRequest badCoilReq = { 105, WRITE_SINGLE_COIL, 5, 0, 0, NULL };
    Check(BuildRequestFrame(105, WRITE_SINGLE_COIL, badCoil, sizeof(badCoil), frame, sizeof(frame), &size) &&
        Exchange(&device, frame, size, &badCoilReq, &r) && r.isError && r.errorCode == ILLEGAL_DATA_VALUE &&
        device.coils[5] == 0, "server error: coil value");
    PendingRequest unsupported = { 106, 0x2B, 0, 0, 0, NULL };
    Check(BuildRequestFrame(106, 0x2B, NULL, 0, frame, sizeof(frame), &size) &&
        Exchange(&device, frame, size, &unsupported, &r) && r.isError && r.errorCode == ILLEGAL_FUNCTION,
        "server error: function");

    // Whole range of both kinds, including the maximum sizes.
    uint16_t many[MAX_WRITE_REGISTERS];
    for (size_t i = 0; i < MAX_WRITE_REGISTERS; ++i)
        many[i] = (uint16_t)(1000 + i);
    PendingRequest writeMax = { 107, WRITE_MULTIPLE_REGISTERS, 875, 125, 0, NULL };
    PendingRequest readMax = { 108, READ_REGISTERS, 875, 125, 0, NULL };
    Check(BuildWriteRegistersRequest(107, 875, many, 125, frame, sizeof(frame), &size) &&
        Exchange(&device, frame, size, &writeMax, &r) &&
        BuildReadRegistersRequest(108, 875, 125, frame, sizeof(frame), &size) &&
        Exchange(&device, frame, size, &readMax, &r) && r.registers[0] == 1000 &&
        r.registers[124] == 1124, "125 registers round trip");
    PendingRequest readAll = { 109, READ_COILS, 0, 1000, 0, NULL };
    Check(BuildReadCoilsRequest(109, 0, 1000, frame, sizeof(frame), &size) &&
        Exchange(&device, frame, size, &readAll, &r) && r.quantity == 1000 && r.coils[17] == 1 &&
        r.coils[999] == 0, "1000 coils round trip");
}

int RunClientProtocolTests(void)
{
    passed = failed = 0;
    TestBuildRequests();
    TestBuildRejections();
    TestInspectFrame();
    TestDecodeSuccess();
    TestDecodeRejections();
    TestRoundTrip();
    printf("ClientProtocol tests: %d passed, %d failed (response %zu bytes)\n",
        passed, failed, sizeof(ParsedResponse));
    return failed;
}
