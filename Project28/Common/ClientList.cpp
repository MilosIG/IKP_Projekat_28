#include "ClientList.h"
#include <stdlib.h>

bool InitializeClientList(ClientList* list)
{
    if (list == NULL)
        return false;

    list->head = NULL;
    list->tail = NULL;
    list->count = 0;
    return true;
}

ClientConnection* FindClientConnection(ClientList* list, SOCKET socket)
{
    if (list == NULL || socket == INVALID_SOCKET)
        return NULL;

    ClientConnection* current = list->head;
    while (current != NULL && current->socket != socket)
        current = current->next;
    return current;
}

ClientConnection* AddClientConnection(ClientList* list, SOCKET socket)
{
    if (list == NULL || socket == INVALID_SOCKET || FindClientConnection(list, socket) != NULL)
        return NULL;

    ClientConnection* node = (ClientConnection*)malloc(sizeof(ClientConnection));
    if (node == NULL)
        return NULL;

    node->socket = socket;
    node->next = NULL;
    if (!InitializeRingBuffer(&node->receiveBuffer) ||
        !InitializeResponseQueue(&node->responseQueue))
    {
        free(node);
        return NULL;
    }

    if (list->tail == NULL)
        list->head = node;
    else
        list->tail->next = node;
    list->tail = node;
    ++list->count;
    return node;
}

// The receive buffer is embedded. Only the queue owns additional allocations.
static void FreeClientConnection(ClientConnection* node)
{
    DestroyResponseQueue(&node->responseQueue);
    free(node);
}

bool RemoveClientConnection(ClientList* list, SOCKET socket)
{
    if (list == NULL || socket == INVALID_SOCKET)
        return false;

    ClientConnection* previous = NULL;
    ClientConnection* current = list->head;
    while (current != NULL && current->socket != socket)
    {
        previous = current;
        current = current->next;
    }
    if (current == NULL)
        return false;

    if (previous == NULL)
        list->head = current->next;
    else
        previous->next = current->next;
    if (list->tail == current)
        list->tail = previous;

    --list->count;
    FreeClientConnection(current);
    return true;
}

size_t ClientListGetCount(const ClientList* list)
{
    return list == NULL ? 0 : list->count;
}

void DestroyClientList(ClientList* list)
{
    if (list == NULL)
        return;

    while (list->head != NULL)
    {
        ClientConnection* node = list->head;
        list->head = node->next;
        FreeClientConnection(node);
    }
    InitializeClientList(list);
}
