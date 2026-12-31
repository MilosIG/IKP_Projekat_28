#pragma once

#include <winsock2.h>
#include "RingBuffer.h"
#include "ResponseQueue.h"

typedef struct ClientConnection
{
    SOCKET socket;
    RingBuffer receiveBuffer;
    ResponseQueue responseQueue;
    struct ClientConnection* next;
} ClientConnection;

typedef struct ClientList
{
    ClientConnection* head;
    ClientConnection* tail;
    size_t count;
} ClientList;

// The list owns the nodes and their queues. The server owns the sockets.
// Close a live socket before removal and all remaining sockets before destruction.
// Pointers from Add and Find are borrowed until removal or list destruction.

// Initialize fresh or previously destroyed storage. Return false for NULL.
bool InitializeClientList(ClientList* list);

// Append an initialized node. Return NULL for an invalid list or socket,
// a duplicate handle, or allocation or initialization failure.
ClientConnection* AddClientConnection(ClientList* list, SOCKET socket);

// Return the matching node, or NULL for invalid arguments or no match.
ClientConnection* FindClientConnection(ClientList* list, SOCKET socket);

// Unlink and free a node and its responses. Return false if no node was removed.
bool RemoveClientConnection(ClientList* list, SOCKET socket);

// Return the connection count, or zero for NULL.
size_t ClientListGetCount(const ClientList* list);

// Release all nodes and reservations and reset the list. Safe to repeat or pass NULL.
void DestroyClientList(ClientList* list);
