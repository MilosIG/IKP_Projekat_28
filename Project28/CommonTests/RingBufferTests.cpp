#include "RingBufferTests.h"
#include "RingBuffer.h"
#include "Protocol.h"
#include <stdio.h>
#include <string.h>

static int passed;
static int failed;

// Count each check separately, including repeated wrap cycles.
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

// Check both indices, occupancy and the relation between the indices.
static bool HasState(const RingBuffer* buffer, size_t start, size_t count)
{
    return buffer->popIdx == start && start < RING_BUFFER_CAPACITY &&
           buffer->pushIdx == (start + count) % RING_BUFFER_CAPACITY &&
           buffer->count == count && RingBufferGetUsed(buffer) == count &&
           RingBufferGetFree(buffer) == RING_BUFFER_CAPACITY - count;
}

// Exercise FIFO ordering and binary values, including embedded zeros.
static void TestBasic(void)
{
    RingBuffer buffer = {};
    buffer.pushIdx = buffer.count = 1;
    const uint8_t data[] = { 0xFF, 0, 0x12, 0, 0xFF };
    uint8_t out[sizeof(data)] = {};
    Check(InitializeRingBuffer(&buffer) && HasState(&buffer, 0, 0), "initialize");
    Check(RingBufferWrite(&buffer, data, 1) && HasState(&buffer, 0, 1), "one byte write");
    Check(RingBufferRead(&buffer, out, 1) && out[0] == 0xFF &&
          HasState(&buffer, 1, 0), "one byte read");
    Check(RingBufferWrite(&buffer, data, sizeof(data)) &&
          HasState(&buffer, 1, sizeof(data)), "binary write");
    Check(RingBufferDiscard(&buffer, 1) && HasState(&buffer, 2, 4), "partial discard");
    Check(RingBufferRead(&buffer, out, 4) && memcmp(out, data + 1, 4) == 0 &&
          HasState(&buffer, 6, 0), "binary FIFO read");
}

// Verify rejected operations leave both stored bytes and caller output intact.
static void TestFailures(void)
{
    RingBuffer buffer = {};
    InitializeRingBuffer(&buffer);
    uint8_t out[] = { 7, 8, 9 };
    const uint8_t original[] = { 7, 8, 9 };
    const uint8_t input[] = { 1, 2 };
    Check(!InitializeRingBuffer(NULL) && RingBufferGetUsed(NULL) == 0 &&
          RingBufferGetFree(NULL) == 0, "null initialization and counts");
    Check(!RingBufferWrite(NULL, input, 1) && !RingBufferRead(NULL, out, 1) &&
          !RingBufferPeek(NULL, out, 1) && !RingBufferDiscard(NULL, 1), "null buffer");
    Check(!RingBufferRead(&buffer, out, 1) && !RingBufferPeek(&buffer, out, 1) &&
          HasState(&buffer, 0, 0) && memcmp(out, original, sizeof(out)) == 0, "empty");
    Check(RingBufferWrite(&buffer, input, sizeof(input)), "seed failure checks");
    Check(!RingBufferWrite(&buffer, NULL, 1) && !RingBufferRead(&buffer, NULL, 1) &&
          !RingBufferPeek(&buffer, NULL, 1), "null data");
    Check(RingBufferWrite(&buffer, NULL, 0) && RingBufferRead(&buffer, NULL, 0) &&
          RingBufferPeek(&buffer, NULL, 0) && RingBufferDiscard(&buffer, 0), "zero length");
    Check(!RingBufferRead(&buffer, out, sizeof(out)) &&
          memcmp(out, original, sizeof(out)) == 0, "excess read");
    Check(!RingBufferPeek(&buffer, out, sizeof(out)) &&
          memcmp(out, original, sizeof(out)) == 0, "excess peek");
    Check(!RingBufferDiscard(&buffer, 3) && HasState(&buffer, 0, 2) &&
          memcmp(buffer.data, input, sizeof(input)) == 0, "unchanged after rejection");
}

// Start each full transfer at a different position and cross the boundary.
static void TestWrap(void)
{
    RingBuffer buffer;
    InitializeRingBuffer(&buffer);
    uint8_t data[RING_BUFFER_CAPACITY];
    uint8_t out[RING_BUFFER_CAPACITY];
    for (size_t i = 0; i < sizeof(data); ++i)
        data[i] = (uint8_t)(i % 251);

    size_t nearEnd = RING_BUFFER_CAPACITY - 2;
    Check(RingBufferWrite(&buffer, data, nearEnd), "write near end");
    Check(!RingBufferWrite(&buffer, data, 3) && HasState(&buffer, 0, nearEnd),
          "insufficient free space");
    Check(RingBufferRead(&buffer, out, nearEnd - 1) &&
          memcmp(out, data, nearEnd - 1) == 0, "free space");
    Check(RingBufferWrite(&buffer, data, 5) && HasState(&buffer, nearEnd - 1, 6),
          "wrapped append");
    uint8_t expected[] = { data[nearEnd - 1], 0, 1, 2, 3, 4 };
    for (int i = 0; i < 2; ++i)
    {
        memset(out, 0xFF, sizeof(expected));
        Check(RingBufferPeek(&buffer, out, sizeof(expected)) &&
              memcmp(out, expected, sizeof(expected)) == 0 &&
              HasState(&buffer, nearEnd - 1, 6), "wrapped peek");
    }
    Check(RingBufferDiscard(&buffer, 4) && HasState(&buffer, 1, 2) &&
          RingBufferPeek(&buffer, out, 2) && out[0] == 3 && out[1] == 4, "wrapped discard");
    Check(RingBufferDiscard(&buffer, 2) && HasState(&buffer, 3, 0), "discard all");

    for (size_t start = 3; start < 8; ++start)
    {
        Check(RingBufferWrite(&buffer, data, sizeof(data)) &&
              HasState(&buffer, start, sizeof(data)), "exact capacity");
        Check(!RingBufferWrite(&buffer, data + 1, 1) &&
              HasState(&buffer, start, sizeof(data)), "full rejection");
        Check(RingBufferRead(&buffer, out, sizeof(out)) &&
              memcmp(data, out, sizeof(data)) == 0 && HasState(&buffer, start, 0),
              "wrapped FIFO read");
        Check(RingBufferWrite(&buffer, data, 1) && RingBufferDiscard(&buffer, 1),
              "advance next cycle");
    }
}

// Inspect a fragmented prefix, then separate two frames with different lengths.
static void TestFrames(void)
{
    RingBuffer buffer;
    InitializeRingBuffer(&buffer);
    const uint8_t stream[] = { 0, 1, 0, 5, 3, 0, 0, 0, 2, 0, 2, 0, 2, 0x83, 2 };
    uint8_t prefix[FIXED_PREFIX_SIZE];
    uint8_t out[MAX_FRAME_SIZE];
    size_t size = 0;
    Check(RingBufferWrite(&buffer, stream, 1) && RingBufferWrite(&buffer, stream + 1, 3),
          "split prefix");
    Check(RingBufferPeek(&buffer, prefix, sizeof(prefix)) &&
          InspectFramePrefix(prefix, sizeof(prefix), &size) == FRAME_PREFIX_VALID &&
          size == 9, "expected frame size");
    Check(RingBufferGetUsed(&buffer) < size && !RingBufferRead(&buffer, out, size) &&
          HasState(&buffer, 0, 4), "retain incomplete frame");
    Check(RingBufferWrite(&buffer, stream + 4, sizeof(stream) - 4), "append remaining bytes");
    Check(size == 9 && RingBufferRead(&buffer, out, size) &&
          memcmp(out, stream, size) == 0 && HasState(&buffer, 9, 6), "first frame");
    Check(RingBufferPeek(&buffer, prefix, sizeof(prefix)) &&
          InspectFramePrefix(prefix, sizeof(prefix), &size) == FRAME_PREFIX_VALID &&
          size == 6 && RingBufferRead(&buffer, out, size) &&
          memcmp(out, stream + 9, size) == 0 && RingBufferGetUsed(&buffer) == 0, "second frame");

    uint8_t frame[MAX_FRAME_SIZE] = {};
    ProtocolHeader header = { 3, MAX_LENGTH, READ_REGISTERS };
    frame[MAX_FRAME_SIZE - 1] = 0xFF;
    Check(SerializeProtocolHeader(&header, frame, sizeof(frame)) &&
          RingBufferWrite(&buffer, frame, sizeof(frame)) &&
          RingBufferPeek(&buffer, prefix, sizeof(prefix)) &&
          InspectFramePrefix(prefix, sizeof(prefix), &size) == FRAME_PREFIX_VALID &&
          size == MAX_FRAME_SIZE && RingBufferRead(&buffer, out, size) &&
          memcmp(out, frame, size) == 0, "maximum frame");
}

int RunRingBufferTests(void)
{
    passed = failed = 0;
    TestBasic();
    TestFailures();
    TestWrap();
    TestFrames();
    printf("RingBuffer tests: %d passed, %d failed (sizeof RingBuffer: %zu bytes)\n",
           passed, failed, sizeof(RingBuffer));
    return failed;
}
