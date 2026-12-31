#include "ClientListTests.h"
#include "ClientList.h"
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

// Verify the complete chain, including the last link and both endpoints.
static bool HasOrder(const ClientList* list, const SOCKET* sockets, size_t count)
{
    const ClientConnection* node = list->head;
    const ClientConnection* last = NULL;
    for (size_t i = 0; i < count; ++i)
    {
        if (node == NULL || node->socket != sockets[i])
            return false;
        last = node;
        node = node->next;
    }
    return node == NULL && last == list->tail && ClientListGetCount(list) == count;
}

// Synthetic handles only. On x64 the last handle shares its low bits with the first.
static void TestListOperations(void)
{
    ClientList list;
    SOCKET handles[] = { 1, 2, 3, 4 };
    if (sizeof(SOCKET) > 4)
        handles[3] = (SOCKET)0x100000001ULL;
    Check(InitializeClientList(&list) && HasOrder(&list, NULL, 0), "empty list");
    Check(FindClientConnection(&list, 1) == NULL && !RemoveClientConnection(&list, 1),
          "empty lookup and removal");
    ClientConnection* first = AddClientConnection(&list, handles[0]);
    Check(first != NULL && first == list.head && first == list.tail &&
          HasOrder(&list, handles, 1), "single node");
    Check(first != NULL && first->receiveBuffer.pushIdx == 0 && first->receiveBuffer.popIdx == 0 &&
          RingBufferGetUsed(&first->receiveBuffer) == 0 &&
          RingBufferGetFree(&first->receiveBuffer) == RING_BUFFER_CAPACITY, "new buffer");
    Check(first != NULL && first->responseQueue.head == NULL && first->responseQueue.tail == NULL &&
          first->responseQueue.reserved == NULL && ResponseQueueGetCount(&first->responseQueue) == 0 &&
          ResponseQueueGetFreeSlots(&first->responseQueue) == RESPONSE_QUEUE_CAPACITY, "new queue");

    ClientConnection* middle = AddClientConnection(&list, handles[1]);
    ClientConnection* third = AddClientConnection(&list, handles[2]);
    ClientConnection* last = AddClientConnection(&list, handles[3]);
    Check(HasOrder(&list, handles, 4), "append order");
    Check(first != NULL && FindClientConnection(&list, handles[0]) == first, "find first");
    Check(middle != NULL && FindClientConnection(&list, handles[1]) == middle, "find middle");
    Check(last != NULL && FindClientConnection(&list, handles[3]) == last, "find last");
    Check(FindClientConnection(&list, 99) == NULL && !RemoveClientConnection(&list, 99),
          "absent socket");
    Check(AddClientConnection(&list, handles[1]) == NULL, "duplicate");
    Check(AddClientConnection(&list, INVALID_SOCKET) == NULL &&
          FindClientConnection(&list, INVALID_SOCKET) == NULL &&
          !RemoveClientConnection(&list, INVALID_SOCKET), "invalid socket");
    Check(HasOrder(&list, handles, 4) && list.head == first && list.tail == last &&
          FindClientConnection(&list, 2) == middle, "unchanged after failure");

    const SOCKET remaining[] = { handles[0], handles[2], handles[3] };
    Check(RemoveClientConnection(&list, 2) && HasOrder(&list, remaining, 3), "remove middle");
    Check(RemoveClientConnection(&list, 1) && list.head == third &&
          HasOrder(&list, remaining + 1, 2), "remove first");
    Check(RemoveClientConnection(&list, handles[3]) && list.tail == third &&
          HasOrder(&list, remaining + 1, 1), "remove last");
    Check(RemoveClientConnection(&list, 3) && HasOrder(&list, NULL, 0), "remove only");
    DestroyClientList(&list);
    Check(!InitializeClientList(NULL) && ClientListGetCount(NULL) == 0 &&
          AddClientConnection(NULL, 1) == NULL && FindClientConnection(NULL, 1) == NULL &&
          !RemoveClientConnection(NULL, 1), "null list");
    DestroyClientList(NULL);
}

// Compare both streams without consuming any bytes.
static bool MatchesClient(const ClientConnection* node, const uint8_t* input, size_t inputSize,
                          const uint8_t* response, size_t responseSize)
{
    uint8_t bytes[MAX_FRAME_SIZE];
    const uint8_t* unsent;
    size_t length;
    return node != NULL && inputSize <= sizeof(bytes) &&
           RingBufferGetUsed(&node->receiveBuffer) == inputSize &&
           RingBufferPeek(&node->receiveBuffer, bytes, inputSize) &&
           memcmp(bytes, input, inputSize) == 0 &&
           ResponseQueueGetCount(&node->responseQueue) == 1 &&
           PeekResponse(&node->responseQueue, &unsent, &length) && length == responseSize &&
           memcmp(unsent, response, length) == 0;
}

// Exercise both removal and destruction with a partial head and a reservation.
static void TestIndependentClients(void)
{
    ClientList list;
    InitializeClientList(&list);
    ClientConnection* a = AddClientConnection(&list, 10);
    ClientConnection* b = AddClientConnection(&list, 20);
    const uint8_t inputA[] = { 0, 0xFF };
    const uint8_t inputB[] = { 1, 0, 2 };
    const uint8_t replyA[] = { 0, 10, 0, 2, 0x83, 2 };
    const uint8_t replyB[] = { 0, 20, 0, 3, 1, 1, 0xFF };
    Check(a != NULL && b != NULL, "two clients");
    if (a == NULL || b == NULL)
    {
        DestroyClientList(&list);
        return;
    }
    Check(RingBufferWrite(&a->receiveBuffer, inputA, sizeof(inputA)) &&
          RingBufferWrite(&b->receiveBuffer, inputB, sizeof(inputB)), "distinct input");
    Check(ReserveResponseSlot(&a->responseQueue) &&
          CommitReservedResponse(&a->responseQueue, replyA, sizeof(replyA)) &&
          ReserveResponseSlot(&b->responseQueue) &&
          CommitReservedResponse(&b->responseQueue, replyB, sizeof(replyB)), "distinct replies");
    Check(AdvanceSentBytes(&a->responseQueue, 2) && ReserveResponseSlot(&a->responseQueue) &&
          MatchesClient(a, inputA, sizeof(inputA), replyA + 2, sizeof(replyA) - 2), "partial A");
    Check(MatchesClient(b, inputB, sizeof(inputB), replyB, sizeof(replyB)) &&
          b->responseQueue.reserved == NULL, "B unchanged");
    Check(RemoveClientConnection(&list, 10) && list.head == b && list.tail == b &&
          MatchesClient(b, inputB, sizeof(inputB), replyB, sizeof(replyB)), "remove A preserves B");
    Check(AdvanceSentBytes(&b->responseQueue, 1) && ReserveResponseSlot(&b->responseQueue),
          "partial B and reservation");
    DestroyClientList(&list);
    Check(HasOrder(&list, NULL, 0), "destroy populated");
    DestroyClientList(&list);
    Check(HasOrder(&list, NULL, 0), "repeat destruction");
    Check(InitializeClientList(&list) && AddClientConnection(&list, 20) != NULL, "reuse");
    DestroyClientList(&list);
}

// Verify dynamic allocation, insertion order and lookup for 50 synthetic clients.
static void TestDynamicList(void)
{
    ClientList list;
    InitializeClientList(&list);
    SOCKET sockets[50];
    ClientConnection* nodes[50];
    const size_t count = sizeof(sockets) / sizeof(sockets[0]);
    for (size_t i = 0; i < count; ++i)
    {
        sockets[i] = (SOCKET)(100 + i);
        nodes[i] = AddClientConnection(&list, sockets[i]);
        Check(nodes[i] != NULL && list.tail == nodes[i] && ClientListGetCount(&list) == i + 1,
              "dynamic append");
    }
    Check(HasOrder(&list, sockets, count), "50 linked clients");
    for (size_t i = 0; i < count; ++i)
        Check(nodes[i] != NULL && FindClientConnection(&list, sockets[i]) == nodes[i],
              "dynamic lookup");
    DestroyClientList(&list);
    Check(HasOrder(&list, NULL, 0), "destroy 50 clients");
}

int RunClientListTests(void)
{
    passed = failed = 0;
    TestListOperations();
    TestIndependentClients();
    TestDynamicList();
    printf("ClientList tests: %d passed, %d failed (list %zu bytes, connection %zu bytes)\n",
           passed, failed, sizeof(ClientList), sizeof(ClientConnection));
    return failed;
}
