#include "ResponseQueue.h"
#include <stdlib.h>
#include <string.h>

bool InitializeResponseQueue(ResponseQueue* queue)
{
    if (queue == NULL)
        return false;

    queue->head = NULL;
    queue->tail = NULL;
    queue->reserved = NULL;
    queue->count = 0;
    return true;
}

size_t ResponseQueueGetCount(const ResponseQueue* queue)
{
    return queue == NULL ? 0 : queue->count;
}

size_t ResponseQueueGetFreeSlots(const ResponseQueue* queue)
{
    if (queue == NULL)
        return 0;

    return RESPONSE_QUEUE_CAPACITY - queue->count - (queue->reserved != NULL ? 1 : 0);
}

bool ReserveResponseSlot(ResponseQueue* queue)
{
    if (queue == NULL || queue->reserved != NULL || ResponseQueueGetFreeSlots(queue) == 0)
        return false;

    ResponseNode* node = (ResponseNode*)malloc(sizeof(ResponseNode));
    if (node == NULL)
        return false;

    node->length = 0;
    node->sentOffset = 0;
    node->next = NULL;
    queue->reserved = node;
    return true;
}

bool CommitReservedResponse(ResponseQueue* queue, const uint8_t* data, size_t length)
{
    if (queue == NULL || queue->reserved == NULL || data == NULL ||
        length < PROTOCOL_HEADER_SIZE || length > MAX_FRAME_SIZE)
        return false;

    ResponseNode* node = queue->reserved;
    memcpy(node->data, data, length);
    node->length = length;
    node->sentOffset = 0;

    if (queue->tail == NULL)
        queue->head = node;
    else
        queue->tail->next = node;

    queue->tail = node;
    queue->reserved = NULL;
    ++queue->count;
    return true;
}

bool CancelResponseReservation(ResponseQueue* queue)
{
    if (queue == NULL || queue->reserved == NULL)
        return false;

    free(queue->reserved);
    queue->reserved = NULL;
    return true;
}

bool PeekResponse(const ResponseQueue* queue, const uint8_t** data, size_t* remaining)
{
    if (queue == NULL || queue->head == NULL || data == NULL || remaining == NULL)
        return false;

    const ResponseNode* node = queue->head;
    *data = node->data + node->sentOffset;
    *remaining = node->length - node->sentOffset;
    return true;
}

bool AdvanceSentBytes(ResponseQueue* queue, size_t sent)
{
    if (queue == NULL || queue->head == NULL)
        return false;

    ResponseNode* node = queue->head;
    if (sent > node->length - node->sentOffset)
        return false;

    node->sentOffset += sent;
    if (node->sentOffset == node->length)
    {
        queue->head = node->next;
        if (queue->head == NULL)
            queue->tail = NULL;
        --queue->count;
        free(node);
    }
    return true;
}

void DestroyResponseQueue(ResponseQueue* queue)
{
    if (queue == NULL)
        return;

    while (queue->head != NULL)
    {
        ResponseNode* node = queue->head;
        queue->head = node->next;
        free(node);
    }
    CancelResponseReservation(queue);
    InitializeResponseQueue(queue);
}
