#pragma once

#include "Protocol.h"

// sCap is an 8192-byte budget for reserved response data, excluding
// linked-list metadata and allocator overhead. Each slot reserves
// MAX_FRAME_SIZE (260 bytes), allowing 31 slots including any reservation.
#define RESPONSE_QUEUE_DATA_CAPACITY 8192
#define RESPONSE_QUEUE_CAPACITY (RESPONSE_QUEUE_DATA_CAPACITY / MAX_FRAME_SIZE)

typedef struct ResponseNode
{
    uint8_t data[MAX_FRAME_SIZE];
    size_t length;
    size_t sentOffset;
    struct ResponseNode* next;
} ResponseNode;

typedef struct ResponseQueue
{
    ResponseNode* head;
    ResponseNode* tail;
    ResponseNode* reserved;
    size_t count;
} ResponseQueue;

// Initialize fresh or previously destroyed storage. Destroy a live queue first.
bool InitializeResponseQueue(ResponseQueue* queue);

// Return committed responses only. Both getters return zero for NULL.
size_t ResponseQueueGetCount(const ResponseQueue* queue);

// Return slots remaining after committed responses and any reservation.
size_t ResponseQueueGetFreeSlots(const ResponseQueue* queue);

// Allocate one slot before executing a request. Only one may be outstanding.
bool ReserveResponseSlot(ResponseQueue* queue);

// Append a serialized frame without allocating. Only size bounds are checked.
// Invalid input leaves the reservation available for retry or cancellation.
bool CommitReservedResponse(ResponseQueue* queue, const uint8_t* data, size_t length);

// Release an outstanding reservation. Return false if there is none.
bool CancelResponseReservation(ResponseQueue* queue);

// Borrow the unsent head bytes. Never free them. Peek again after advancing.
// The pointer expires when the head is removed or the queue is destroyed.
// Failure leaves both outputs unchanged.
bool PeekResponse(const ResponseQueue* queue, const uint8_t** data, size_t* remaining);

// Consume sent bytes from the head only. Zero succeeds on a nonempty queue.
// A partial send retains the slot until the response is fully transmitted.
bool AdvanceSentBytes(ResponseQueue* queue, size_t sent);

// Free all nodes and the reservation. Safe to repeat or pass NULL.
void DestroyResponseQueue(ResponseQueue* queue);
