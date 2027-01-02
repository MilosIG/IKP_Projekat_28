#pragma once
#pragma once

#include <stddef.h>
#include <stdint.h>

// Hash table of requests that were sent and still wait for a response.
// Separate chaining: each bucket is a singly linked list. The key is the
// 2-byte Transaction ID (TID), so at most 65536 entries can exist.
#define PENDING_TABLE_BUCKETS      256
#define PENDING_TABLE_MAX_ENTRIES  65536

typedef struct PendingRequest
{
    uint16_t transactionId;
    uint8_t functionCode;       // Function code of the sent request
    uint16_t address;           // Start address of the request
    uint16_t quantity;          // Quantity of the request (0 if not used)
    uint64_t startTimeMs;       // Time of sending in milliseconds (tStart)
    struct PendingRequest* next;
} PendingRequest;

typedef struct PendingTable
{
    PendingRequest* buckets[PENDING_TABLE_BUCKETS];
    size_t count;
    uint16_t nextTid;           // First TID tried by GetNextTransactionId
} PendingTable;

// Presence in the table means "waiting" (Status = Ceka in the design).
// The table owns every node. Pointers from Find are borrowed until the entry
// is removed or the table is destroyed.

// Initialize fresh or previously destroyed storage. Return false for NULL.
bool InitializePendingTable(PendingTable* table);

// Insert a new request. Return false for NULL, a TID that is already pending,
// or allocation failure. The table is unchanged on failure.
bool AddPendingRequest(PendingTable* table, uint16_t transactionId, uint8_t functionCode,
    uint16_t address, uint16_t quantity, uint64_t startTimeMs);

// Return the matching entry, or NULL for invalid arguments or no match.
const PendingRequest* FindPendingRequest(const PendingTable* table, uint16_t transactionId);

// Remove the entry. If removed is not NULL, a copy of the data is stored there
// before the node is freed (its next pointer is set to NULL).
// Return false if nothing was removed.
bool RemovePendingRequest(PendingTable* table, uint16_t transactionId, PendingRequest* removed);

// Remove every entry with nowMs - startTimeMs >= timeoutMs. Return how many were removed.
size_t RemoveExpiredRequests(PendingTable* table, uint64_t nowMs, uint64_t timeoutMs);

// Find the next free TID, starting after the previous one and wrapping after
// 65535. TIDs that are still pending are skipped. Return false if every TID
// is pending. The TID is not reserved: call AddPendingRequest with it.
bool GetNextTransactionId(PendingTable* table, uint16_t* transactionId);

// Return the number of pending requests, or zero for NULL.
size_t PendingTableGetCount(const PendingTable* table);

// Release all entries and reset the table. Safe to repeat or pass NULL.
void DestroyPendingTable(PendingTable* table);