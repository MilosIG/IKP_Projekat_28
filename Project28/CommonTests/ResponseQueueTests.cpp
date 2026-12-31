#include "ResponseQueueTests.h"
#include "ResponseQueue.h"
#include <stdio.h>
#include <string.h>

static int passed;
static int failed;
static const uint8_t first[] = { 0, 1, 0, 3, 1, 1, 0xFF };
static const uint8_t second[] = { 0, 2, 0, 2, 0x83, 2 };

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

// Walk exactly the expected number of nodes and verify both endpoints.
static bool HasState(const ResponseQueue* queue, size_t count, bool reserved)
{
    const ResponseNode* node = queue->head;
    const ResponseNode* last = NULL;
    for (size_t i = 0; i < count; ++i)
    {
        if (node == NULL || node == queue->reserved)
            return false;
        last = node;
        node = node->next;
    }
    return node == NULL && last == queue->tail && ResponseQueueGetCount(queue) == count &&
           (queue->reserved != NULL) == reserved &&
           ResponseQueueGetFreeSlots(queue) == RESPONSE_QUEUE_CAPACITY - count - (reserved ? 1 : 0);
}

// Compare the unsent portion without consuming it.
static bool Matches(const ResponseQueue* queue, const uint8_t* expected, size_t size)
{
    const uint8_t* data = NULL;
    size_t length = 0;
    return PeekResponse(queue, &data, &length) && length == size &&
           data != NULL && memcmp(data, expected, size) == 0;
}

static void TestEmptyAndNull(void)
{
    ResponseQueue q;
    const uint8_t* data = first;
    size_t size = 99;
    Check(InitializeResponseQueue(&q) && HasState(&q, 0, false), "initial state");
    Check(!PeekResponse(&q, &data, &size) && data == first && size == 99, "empty peek");
    Check(!AdvanceSentBytes(&q, 0) && !AdvanceSentBytes(&q, 1), "empty advance");
    Check(!CancelResponseReservation(&q), "nothing to cancel");
    Check(!CommitReservedResponse(&q, first, sizeof(first)) && HasState(&q, 0, false),
          "commit without reservation");
    DestroyResponseQueue(&q);
    Check(HasState(&q, 0, false), "destroy empty");
    Check(!InitializeResponseQueue(NULL) && ResponseQueueGetCount(NULL) == 0 &&
          ResponseQueueGetFreeSlots(NULL) == 0, "null getters and initialization");
    Check(!ReserveResponseSlot(NULL) && !CancelResponseReservation(NULL) &&
          !CommitReservedResponse(NULL, first, sizeof(first)), "null reservation operations");
    Check(!PeekResponse(NULL, &data, &size) && !AdvanceSentBytes(NULL, 1) &&
          data == first && size == 99, "null send operations");
    DestroyResponseQueue(NULL);
}

static void TestReservationAndSizes(void)
{
    ResponseQueue q;
    InitializeResponseQueue(&q);
    uint8_t frame[MAX_FRAME_SIZE + 1] = { 0, 0xFF, 0, 1, 3 };
    Check(ReserveResponseSlot(&q) && HasState(&q, 0, true), "reserve first");
    ResponseNode* slot = q.reserved;
    Check(!ReserveResponseSlot(&q) && slot != NULL && q.reserved == slot, "double reserve");
    Check(CommitReservedResponse(&q, frame, PROTOCOL_HEADER_SIZE) && q.head == slot &&
          HasState(&q, 1, false), "minimum size");
    const uint8_t minimum[] = { 0, 0xFF, 0, 1, 3 };
    frame[1] = 1;
    Check(Matches(&q, minimum, sizeof(minimum)), "queue owns a copy");
    Check(ReserveResponseSlot(&q) && HasState(&q, 1, true), "reserve behind head");
    slot = q.reserved;
    Check(!CommitReservedResponse(&q, NULL, MAX_FRAME_SIZE), "null input");
    Check(!CommitReservedResponse(&q, frame, 0), "zero size");
    Check(!CommitReservedResponse(&q, frame, PROTOCOL_HEADER_SIZE - 1), "undersize");
    Check(!CommitReservedResponse(&q, frame, MAX_FRAME_SIZE + 1), "oversize");
    Check(q.reserved == slot && HasState(&q, 1, true) &&
          Matches(&q, minimum, sizeof(minimum)), "preserve reservation and queue");
    ProtocolHeader header = { 2, MAX_LENGTH, READ_REGISTERS };
    frame[MAX_FRAME_SIZE - 1] = 0xFF;
    Check(SerializeProtocolHeader(&header, frame, MAX_FRAME_SIZE) &&
          CommitReservedResponse(&q, frame, MAX_FRAME_SIZE) && q.tail == slot &&
          HasState(&q, 2, false), "retry maximum size");
    Check(AdvanceSentBytes(&q, sizeof(minimum)) && Matches(&q, frame, MAX_FRAME_SIZE),
          "maximum binary data");
    DestroyResponseQueue(&q);
    Check(HasState(&q, 0, false), "destroy populated");
}

static void TestPartialSend(void)
{
    ResponseQueue q;
    InitializeResponseQueue(&q);
    Check(ReserveResponseSlot(&q) && CommitReservedResponse(&q, first, sizeof(first)),
          "commit first");
    const uint8_t* data = NULL;
    size_t size = 99;
    Check(!PeekResponse(&q, NULL, &size) && size == 99 &&
          !PeekResponse(&q, &data, NULL) && data == NULL, "invalid outputs");
    Check(AdvanceSentBytes(&q, 0) && Matches(&q, first, sizeof(first)), "zero advance");
    ResponseNode* head = q.head;
    Check(AdvanceSentBytes(&q, 2) && q.head == head && HasState(&q, 1, false) &&
          Matches(&q, first + 2, sizeof(first) - 2), "partial send");
    Check(ReserveResponseSlot(&q) && CommitReservedResponse(&q, second, sizeof(second)) &&
          HasState(&q, 2, false), "append behind partial head");
    Check(!AdvanceSentBytes(&q, sizeof(first) - 1) && q.head == head &&
          Matches(&q, first + 2, sizeof(first) - 2), "reject excessive advance");
    Check(AdvanceSentBytes(&q, 1) && Matches(&q, first + 3, sizeof(first) - 3) &&
          HasState(&q, 2, false), "second partial send");
    Check(AdvanceSentBytes(&q, sizeof(first) - 3) && HasState(&q, 1, false) &&
          Matches(&q, second, sizeof(second)), "next head");
    Check(AdvanceSentBytes(&q, sizeof(second)) && HasState(&q, 0, false), "drain");
    DestroyResponseQueue(&q);
}

static void TestCapacityAndCleanup(void)
{
    ResponseQueue q;
    InitializeResponseQueue(&q);
    uint8_t frame[] = { 0, 0, 0, 2, 0x83, 2 };
    for (size_t i = 0; i < RESPONSE_QUEUE_CAPACITY; ++i)
    {
        frame[1] = (uint8_t)i;
        Check(ReserveResponseSlot(&q) && HasState(&q, i, true) &&
              CommitReservedResponse(&q, frame, sizeof(frame)) && HasState(&q, i + 1, false),
              "fill one slot");
    }
    Check(!ReserveResponseSlot(&q) && HasState(&q, RESPONSE_QUEUE_CAPACITY, false),
          "full queue");
    Check(AdvanceSentBytes(&q, 1) && !ReserveResponseSlot(&q), "partial keeps slot");
    Check(AdvanceSentBytes(&q, sizeof(frame) - 1) && ResponseQueueGetFreeSlots(&q) == 1,
          "completion frees slot");
    Check(ReserveResponseSlot(&q) && ResponseQueueGetFreeSlots(&q) == 0, "reserve last slot");
    Check(CancelResponseReservation(&q) && HasState(&q, RESPONSE_QUEUE_CAPACITY - 1, false),
          "cancel restores slot");
    for (size_t i = 1; i < RESPONSE_QUEUE_CAPACITY; ++i)
    {
        frame[1] = (uint8_t)i;
        Check(Matches(&q, frame, sizeof(frame)) && AdvanceSentBytes(&q, sizeof(frame)) &&
              HasState(&q, RESPONSE_QUEUE_CAPACITY - i - 1, false), "FIFO drain");
    }
    Check(ReserveResponseSlot(&q) && CommitReservedResponse(&q, first, sizeof(first)) &&
          ReserveResponseSlot(&q) && CommitReservedResponse(&q, second, sizeof(second)) &&
          AdvanceSentBytes(&q, 1) && ReserveResponseSlot(&q) && HasState(&q, 2, true),
          "partial head with pending reservation");
    DestroyResponseQueue(&q);
    Check(HasState(&q, 0, false), "destroy partial queue and reservation");
    DestroyResponseQueue(&q);
    Check(HasState(&q, 0, false), "repeat destroy");
    Check(InitializeResponseQueue(&q) && ReserveResponseSlot(&q), "reuse after destruction");
    DestroyResponseQueue(&q);
    Check(HasState(&q, 0, false), "destroy reservation alone");
}

int RunResponseQueueTests(void)
{
    passed = failed = 0;
    TestEmptyAndNull();
    TestReservationAndSizes();
    TestPartialSend();
    TestCapacityAndCleanup();
    printf("ResponseQueue tests: %d passed, %d failed (queue %zu bytes, node %zu bytes)\n",
           passed, failed, sizeof(ResponseQueue), sizeof(ResponseNode));
    return failed;
}
