#include "PendingTable.h"
#include <stdlib.h>

static size_t BucketIndex(uint16_t transactionId)
{
    return (size_t)transactionId % PENDING_TABLE_BUCKETS;
}

bool InitializePendingTable(PendingTable* table)
{
    if (table == NULL)
        return false;

    for (size_t i = 0; i < PENDING_TABLE_BUCKETS; ++i)
        table->buckets[i] = NULL;
    table->count = 0;
    table->nextTid = 0;
    return true;
}

const PendingRequest* FindPendingRequest(const PendingTable* table, uint16_t transactionId)
{
    if (table == NULL)
        return NULL;

    const PendingRequest* current = table->buckets[BucketIndex(transactionId)];
    while (current != NULL && current->transactionId != transactionId)
        current = current->next;
    return current;
}

bool AddPendingRequest(PendingTable* table, uint16_t transactionId, uint8_t functionCode,
    uint16_t address, uint16_t quantity, uint64_t startTimeMs)
{
    if (table == NULL || FindPendingRequest(table, transactionId) != NULL)
        return false;

    PendingRequest* node = (PendingRequest*)malloc(sizeof(PendingRequest));
    if (node == NULL)
        return false;

    node->transactionId = transactionId;
    node->functionCode = functionCode;
    node->address = address;
    node->quantity = quantity;
    node->startTimeMs = startTimeMs;

    size_t index = BucketIndex(transactionId);
    node->next = table->buckets[index];
    table->buckets[index] = node;
    ++table->count;
    return true;
}

bool RemovePendingRequest(PendingTable* table, uint16_t transactionId, PendingRequest* removed)
{
    if (table == NULL)
        return false;

    size_t index = BucketIndex(transactionId);
    PendingRequest* previous = NULL;
    PendingRequest* current = table->buckets[index];
    while (current != NULL && current->transactionId != transactionId)
    {
        previous = current;
        current = current->next;
    }
    if (current == NULL)
        return false;

    if (previous == NULL)
        table->buckets[index] = current->next;
    else
        previous->next = current->next;

    if (removed != NULL)
    {
        *removed = *current;
        removed->next = NULL;
    }
    free(current);
    --table->count;
    return true;
}

size_t RemoveExpiredRequests(PendingTable* table, uint64_t nowMs, uint64_t timeoutMs)
{
    if (table == NULL)
        return 0;

    size_t removedCount = 0;
    for (size_t i = 0; i < PENDING_TABLE_BUCKETS; ++i)
    {
        PendingRequest* previous = NULL;
        PendingRequest* current = table->buckets[i];
        while (current != NULL)
        {
            PendingRequest* next = current->next;
            // A start time in the future (clock anomaly) never counts as expired.
            if (nowMs >= current->startTimeMs && nowMs - current->startTimeMs >= timeoutMs)
            {
                if (previous == NULL)
                    table->buckets[i] = next;
                else
                    previous->next = next;
                free(current);
                --table->count;
                ++removedCount;
            }
            else
                previous = current;
            current = next;
        }
    }
    return removedCount;
}

bool GetNextTransactionId(PendingTable* table, uint16_t* transactionId)
{
    if (table == NULL || transactionId == NULL || table->count >= PENDING_TABLE_MAX_ENTRIES)
        return false;

    // Conversion to uint16_t wraps 65535 back to 0.
    for (uint32_t i = 0; i < PENDING_TABLE_MAX_ENTRIES; ++i)
    {
        uint16_t candidate = (uint16_t)(table->nextTid + i);
        if (FindPendingRequest(table, candidate) == NULL)
        {
            *transactionId = candidate;
            table->nextTid = (uint16_t)(candidate + 1);
            return true;
        }
    }
    return false;
}

size_t PendingTableGetCount(const PendingTable* table)
{
    return table == NULL ? 0 : table->count;
}

void DestroyPendingTable(PendingTable* table)
{
    if (table == NULL)
        return;

    for (size_t i = 0; i < PENDING_TABLE_BUCKETS; ++i)
    {
        PendingRequest* current = table->buckets[i];
        while (current != NULL)
        {
            PendingRequest* next = current->next;
            free(current);
            current = next;
        }
    }
    InitializePendingTable(table);
}