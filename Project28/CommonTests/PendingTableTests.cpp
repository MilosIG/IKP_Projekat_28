#include "PendingTableTests.h"
#include "PendingTable.h"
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

static bool Matches(const PendingTable* table, uint16_t tid, uint8_t code,
    uint16_t address, uint16_t quantity, uint64_t start)
{
    const PendingRequest* r = FindPendingRequest(table, tid);
    return r != NULL && r->transactionId == tid && r->functionCode == code &&
        r->address == address && r->quantity == quantity && r->startTimeMs == start;
}

// Empty table, invalid arguments and basic add, find and remove.
static void TestBasicOperations(void)
{
    PendingTable table;
    Check(!InitializePendingTable(NULL), "initialize NULL");
    Check(InitializePendingTable(&table) && PendingTableGetCount(&table) == 0, "empty table");
    Check(PendingTableGetCount(NULL) == 0, "count NULL");
    Check(FindPendingRequest(&table, 101) == NULL && FindPendingRequest(NULL, 101) == NULL,
        "empty and NULL lookup");
    Check(!RemovePendingRequest(&table, 101, NULL) && !RemovePendingRequest(NULL, 101, NULL),
        "empty and NULL removal");
    Check(!AddPendingRequest(NULL, 1, 0x03, 0, 1, 0), "add NULL table");

    Check(AddPendingRequest(&table, 101, 0x03, 20, 10, 1000) &&
        AddPendingRequest(&table, 102, 0x05, 15, 1, 1010) &&
        AddPendingRequest(&table, 103, 0x01, 0, 8, 1020), "add three");
    Check(PendingTableGetCount(&table) == 3, "count three");
    Check(Matches(&table, 101, 0x03, 20, 10, 1000) && Matches(&table, 102, 0x05, 15, 1, 1010) &&
        Matches(&table, 103, 0x01, 0, 8, 1020), "stored attributes");
    Check(FindPendingRequest(&table, 104) == NULL, "absent TID");

    Check(!AddPendingRequest(&table, 102, 0x10, 99, 99, 9999), "duplicate TID");
    Check(PendingTableGetCount(&table) == 3 && Matches(&table, 102, 0x05, 15, 1, 1010),
        "unchanged after duplicate");

    PendingRequest copy;
    memset(&copy, 0xAA, sizeof(copy));
    Check(RemovePendingRequest(&table, 102, &copy) && copy.transactionId == 102 &&
        copy.functionCode == 0x05 && copy.address == 15 && copy.quantity == 1 &&
        copy.startTimeMs == 1010 && copy.next == NULL, "remove with copy");
    Check(FindPendingRequest(&table, 102) == NULL && PendingTableGetCount(&table) == 2 &&
        Matches(&table, 101, 0x03, 20, 10, 1000) && Matches(&table, 103, 0x01, 0, 8, 1020),
        "others kept after removal");
    Check(!RemovePendingRequest(&table, 102, NULL), "repeated removal");
    Check(RemovePendingRequest(&table, 101, NULL) && PendingTableGetCount(&table) == 1,
        "remove without copy");
    Check(AddPendingRequest(&table, 102, 0x10, 5, 5, 2000) && Matches(&table, 102, 0x10, 5, 5, 2000),
        "TID reusable after removal");
    DestroyPendingTable(&table);
}

// TIDs that differ by the bucket count share a chain. Test head, middle and tail.
static void TestCollisions(void)
{
    PendingTable table;
    InitializePendingTable(&table);
    const uint16_t a = 7;
    const uint16_t b = 7 + PENDING_TABLE_BUCKETS;
    const uint16_t c = 7 + 2 * PENDING_TABLE_BUCKETS;
    const uint16_t d = 7 + 3 * PENDING_TABLE_BUCKETS;
    Check(AddPendingRequest(&table, a, 1, 1, 1, 1) && AddPendingRequest(&table, b, 2, 2, 2, 2) &&
        AddPendingRequest(&table, c, 3, 3, 3, 3) && AddPendingRequest(&table, d, 4, 4, 4, 4),
        "add colliding TIDs");
    Check(Matches(&table, a, 1, 1, 1, 1) && Matches(&table, b, 2, 2, 2, 2) &&
        Matches(&table, c, 3, 3, 3, 3) && Matches(&table, d, 4, 4, 4, 4), "find in chain");
    Check(RemovePendingRequest(&table, c, NULL) && FindPendingRequest(&table, c) == NULL &&
        Matches(&table, a, 1, 1, 1, 1) && Matches(&table, b, 2, 2, 2, 2) &&
        Matches(&table, d, 4, 4, 4, 4), "remove middle of chain");
    Check(RemovePendingRequest(&table, d, NULL) && FindPendingRequest(&table, d) == NULL &&
        Matches(&table, a, 1, 1, 1, 1) && Matches(&table, b, 2, 2, 2, 2), "remove chain head");
    Check(RemovePendingRequest(&table, a, NULL) && FindPendingRequest(&table, a) == NULL &&
        Matches(&table, b, 2, 2, 2, 2), "remove chain tail");
    Check(RemovePendingRequest(&table, b, NULL) && PendingTableGetCount(&table) == 0,
        "remove last of chain");
    DestroyPendingTable(&table);
}

// Timeout: exact boundary, partial expiry, and start times in the future.
static void TestExpiry(void)
{
    PendingTable table;
    InitializePendingTable(&table);
    Check(RemoveExpiredRequests(NULL, 100, 5) == 0 && RemoveExpiredRequests(&table, 100, 5) == 0,
        "expire NULL and empty");

    // 0, 256 and 512 share a bucket so removal inside a chain is covered too.
    AddPendingRequest(&table, 0, 1, 0, 1, 1000);
    AddPendingRequest(&table, 256, 1, 0, 1, 2000);
    AddPendingRequest(&table, 512, 1, 0, 1, 3000);
    AddPendingRequest(&table, 1, 1, 0, 1, 1500);
    AddPendingRequest(&table, 2, 1, 0, 1, 6000);

    // With a 5000 ms timeout the entries expire at 6000, 7000, 8000, 6500 and 11000.
    Check(RemoveExpiredRequests(&table, 5999, 5000) == 0 && PendingTableGetCount(&table) == 5,
        "one millisecond before the timeout");
    Check(RemoveExpiredRequests(&table, 6000, 5000) == 1 && FindPendingRequest(&table, 0) == NULL &&
        PendingTableGetCount(&table) == 4, "exact boundary expires");
    Check(RemoveExpiredRequests(&table, 6000, 5000) == 0 && PendingTableGetCount(&table) == 4,
        "nothing more expired");
    Check(RemoveExpiredRequests(&table, 100, 5000) == 0 && PendingTableGetCount(&table) == 4,
        "start time in the future");
    Check(RemoveExpiredRequests(&table, 6500, 5000) == 1 && FindPendingRequest(&table, 1) == NULL &&
        PendingTableGetCount(&table) == 3, "next boundary");
    Check(RemoveExpiredRequests(&table, 8000, 5000) == 2 && FindPendingRequest(&table, 256) == NULL &&
        FindPendingRequest(&table, 512) == NULL && Matches(&table, 2, 1, 0, 1, 6000),
        "chain entries expire, others stay");
    Check(RemoveExpiredRequests(&table, 11000, 5000) == 1 && PendingTableGetCount(&table) == 0,
        "last entry expires");
    Check(AddPendingRequest(&table, 0, 1, 0, 1, 0), "expired TID reusable");
    DestroyPendingTable(&table);
}

// TIDs advance in order, skip pending TIDs and wrap after 65535.
static void TestTransactionIds(void)
{
    PendingTable table;
    InitializePendingTable(&table);
    uint16_t tid = 0xFFFF;
    Check(!GetNextTransactionId(NULL, &tid) && !GetNextTransactionId(&table, NULL), "NULL arguments");

    bool inOrder = true;
    for (uint16_t expected = 0; expected < 5; ++expected)
        inOrder = inOrder && GetNextTransactionId(&table, &tid) && tid == expected;
    Check(inOrder, "sequential TIDs");

    // Next candidate is 5. Make 5 and 6 pending, so 7 must be returned.
    AddPendingRequest(&table, 5, 1, 0, 1, 0);
    AddPendingRequest(&table, 6, 1, 0, 1, 0);
    Check(GetNextTransactionId(&table, &tid) && tid == 7, "skip pending TIDs");
    Check(PendingTableGetCount(&table) == 2, "getting a TID does not add an entry");

    // Wrap around: jump near the end of the range.
    table.nextTid = 65534;
    AddPendingRequest(&table, 65535, 1, 0, 1, 0);
    AddPendingRequest(&table, 0, 1, 0, 1, 0);
    AddPendingRequest(&table, 1, 1, 0, 1, 0);
    Check(GetNextTransactionId(&table, &tid) && tid == 65534, "last free before end");
    Check(GetNextTransactionId(&table, &tid) && tid == 2, "wrap skips 65535, 0 and 1");
    DestroyPendingTable(&table);
}

// Fill all 65536 TIDs. No TID is left, and freeing one makes exactly it available.
static void TestFullTable(void)
{
    PendingTable table;
    InitializePendingTable(&table);
    bool allAdded = true;
    for (uint32_t i = 0; i < PENDING_TABLE_MAX_ENTRIES; ++i)
        allAdded = allAdded && AddPendingRequest(&table, (uint16_t)i, 3, (uint16_t)i, 1, i);
    Check(allAdded && PendingTableGetCount(&table) == PENDING_TABLE_MAX_ENTRIES, "65536 entries");
    uint16_t tid = 0;
    Check(!GetNextTransactionId(&table, &tid), "no TID when full");
    Check(RemovePendingRequest(&table, 40000, NULL) && GetNextTransactionId(&table, &tid) &&
        tid == 40000, "only free TID is returned");
    Check(RemoveExpiredRequests(&table, 70000, 1) == PENDING_TABLE_MAX_ENTRIES - 1 &&
        PendingTableGetCount(&table) == 0, "expire all");
    DestroyPendingTable(&table);
}

static void TestDestroy(void)
{
    PendingTable table;
    InitializePendingTable(&table);
    for (uint16_t i = 0; i < 1000; ++i)
        AddPendingRequest(&table, i, 1, i, 1, i);
    Check(PendingTableGetCount(&table) == 1000, "populated");
    DestroyPendingTable(&table);
    bool empty = PendingTableGetCount(&table) == 0;
    for (size_t i = 0; i < PENDING_TABLE_BUCKETS; ++i)
        empty = empty && table.buckets[i] == NULL;
    Check(empty, "destroy populated");
    DestroyPendingTable(&table);
    DestroyPendingTable(NULL);
    Check(PendingTableGetCount(&table) == 0, "repeat destruction");
    Check(InitializePendingTable(&table) && AddPendingRequest(&table, 1, 1, 1, 1, 1), "reuse");
    DestroyPendingTable(&table);
}

int RunPendingTableTests(void)
{
    passed = failed = 0;
    TestBasicOperations();
    TestCollisions();
    TestExpiry();
    TestTransactionIds();
    TestFullTable();
    TestDestroy();
    printf("PendingTable tests: %d passed, %d failed (table %zu bytes, entry %zu bytes)\n",
        passed, failed, sizeof(PendingTable), sizeof(PendingRequest));
    return failed;
}