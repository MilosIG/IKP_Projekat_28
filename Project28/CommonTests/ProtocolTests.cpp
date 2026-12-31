#include "ProtocolTests.h"
#include "Protocol.h"
#include <stdio.h>
#include <string.h>

static int passed;
static int failed;

// Print the input value or byte count to identify failed cases.
static void Check(bool success, const char* name, size_t input)
{
    if (success)
        ++passed;
    else
    {
        ++failed;
        printf("FAIL %s (input %zu)\n", name, input);
    }
}

// Compare both directions with independent big-endian byte pairs.
static void TestUInt16(void)
{
    const uint16_t values[] = { 0, 1, 0x1234, 0xFFFF };
    const uint8_t bytes[][2] = { {0, 0}, {0, 1}, {0x12, 0x34}, {0xFF, 0xFF} };
    uint8_t buffer[2];
    uint16_t value;

    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i)
    {
        memset(buffer, 0xAA, sizeof(buffer));
        Check(WriteUInt16(buffer, sizeof(buffer), values[i]) &&
              memcmp(buffer, bytes[i], sizeof(buffer)) == 0, "write", values[i]);
        Check(ReadUInt16(bytes[i], sizeof(bytes[i]), &value) && value == values[i],
              "read", values[i]);
        value = 42;
        Check(ReadUInt16(buffer, sizeof(buffer), &value) && value == values[i],
              "round trip", values[i]);
    }

    value = 42;
    buffer[0] = buffer[1] = 7;
    for (size_t n = 0; n < sizeof(buffer); ++n)
    {
        Check(!WriteUInt16(buffer, n, 0) && buffer[0] == 7 && buffer[1] == 7, "short write", n);
        Check(!ReadUInt16(buffer, n, &value) && value == 42, "short read", n);
    }
    Check(!WriteUInt16(NULL, 2, 1), "null write", 2);
    Check(!ReadUInt16(NULL, 2, &value) && value == 42, "null read", 2);
    Check(!ReadUInt16(buffer, 2, NULL), "null value", 2);
}

// Compare decoded fields without comparing struct padding.
static bool SameHeader(const ProtocolHeader* a, const ProtocolHeader* b)
{
    return a->transactionId == b->transactionId && a->length == b->length &&
           a->functionCode == b->functionCode;
}

// Check valid and invalid lengths across all three framing helpers.
static void TestLengths(void)
{
    const uint16_t lengths[] = { 1, 5, 256, 0, 257, 65535 };
    const size_t sizes[] = { 5, 9, 260, 0, 0, 0 };
    const ProtocolHeader original = { 42, 8, 1 };

    for (size_t i = 0; i < sizeof(lengths) / sizeof(lengths[0]); ++i)
    {
        uint16_t length = lengths[i];
        ProtocolHeader source = { 0x1234, length, 0x77 };
        ProtocolHeader decoded = original;
        uint8_t wire[] = { 0x12, 0x34, (uint8_t)(length >> 8), (uint8_t)length, 0x77 };
        uint8_t copy[sizeof(wire)];
        memcpy(copy, wire, sizeof(wire));
        uint8_t output[PROTOCOL_HEADER_SIZE + 2];
        uint8_t expected[sizeof(output)];
        memset(output, 0xAA, sizeof(output));
        memset(expected, 0xAA, sizeof(expected));
        bool valid = sizes[i] != 0;
        if (valid)
            memcpy(expected + 1, wire, sizeof(wire));

        Check(SerializeProtocolHeader(&source, output + 1, sizeof(output) - 1) == valid &&
              memcmp(output, expected, sizeof(output)) == 0, "serialize with guards", length);
        Check(DeserializeProtocolHeader(wire, sizeof(wire), &decoded) == valid &&
              SameHeader(&decoded, valid ? &source : &original), "decode unknown code", length);
        size_t size = 99;
        FramePrefixResult result = InspectFramePrefix(wire, FIXED_PREFIX_SIZE, &size);
        Check(result == (valid ? FRAME_PREFIX_VALID : FRAME_PREFIX_INVALID) &&
              size == (valid ? sizes[i] : 99), "four-byte prefix", length);
        Check(memcmp(copy, wire, sizeof(wire)) == 0, "unchanged input", length);
        if (valid)
        {
            decoded = original;
            Check(DeserializeProtocolHeader(output + 1, PROTOCOL_HEADER_SIZE, &decoded) &&
                  SameHeader(&decoded, &source), "header round trip", length);
        }
    }
}

// Exercise every truncated size and each null argument.
static void TestInvalidArguments(void)
{
    const ProtocolHeader original = { 123, 5, READ_REGISTERS };
    ProtocolHeader header = original;
    const uint8_t wire[] = { 0, 1, 0, 5, 3 };
    uint8_t output[sizeof(wire)] = {};
    const uint8_t empty[sizeof(wire)] = {};
    size_t size = 99;
    for (size_t n = 0; n < sizeof(wire); ++n)
    {
        Check(!SerializeProtocolHeader(&header, output, n) &&
              memcmp(output, empty, sizeof(output)) == 0, "short output", n);
        Check(!DeserializeProtocolHeader(wire, n, &header) &&
              SameHeader(&header, &original), "short header", n);
        if (n < FIXED_PREFIX_SIZE)
            Check(InspectFramePrefix(wire, n, &size) == FRAME_PREFIX_INCOMPLETE &&
                  size == 99, "short prefix", n);
    }
    Check(!SerializeProtocolHeader(NULL, output, sizeof(output)) &&
          memcmp(output, empty, sizeof(output)) == 0, "null header", 0);
    Check(!SerializeProtocolHeader(&header, NULL, sizeof(output)), "null destination", 0);
    Check(!DeserializeProtocolHeader(NULL, sizeof(wire), &header) &&
          SameHeader(&header, &original), "null input", 0);
    Check(!DeserializeProtocolHeader(wire, sizeof(wire), NULL), "null decoded header", 0);
    Check(InspectFramePrefix(NULL, sizeof(wire), &size) == FRAME_PREFIX_INVALID &&
          size == 99, "null prefix", 0);
    Check(InspectFramePrefix(wire, sizeof(wire), NULL) == FRAME_PREFIX_INVALID, "null size", 0);
}

// STEP 1 request followed by the first byte of another frame.
static void TestExample(void)
{
    const uint8_t stream[] = { 0, 1, 0, 5, 3, 0, 0, 0, 2, 0xFF };
    const ProtocolHeader header = { 1, 5, READ_REGISTERS };
    uint8_t bytes[PROTOCOL_HEADER_SIZE];
    ProtocolHeader decoded;
    Check(SerializeProtocolHeader(&header, bytes, sizeof(bytes)) &&
          memcmp(bytes, stream, sizeof(bytes)) == 0, "example bytes", 5);
    Check(DeserializeProtocolHeader(stream, sizeof(bytes), &decoded) &&
          SameHeader(&decoded, &header), "example header", 5);
    for (size_t n = FIXED_PREFIX_SIZE; n <= sizeof(stream); ++n)
    {
        size_t size = 0;
        Check(InspectFramePrefix(stream, n, &size) == FRAME_PREFIX_VALID && size == 9,
              "example frame size", n);
    }
}

int RunProtocolTests(void)
{
    passed = failed = 0;
    TestUInt16();
    TestLengths();
    TestInvalidArguments();
    TestExample();
    printf("Protocol tests: %d passed, %d failed\n", passed, failed);
    return failed;
}
