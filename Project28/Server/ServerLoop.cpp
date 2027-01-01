#include "ServerLoop.h"
#include "NetworkLib.h"
#include "RequestParser.h"
#include <stdio.h>

bool InitializeServer(ServerState* server, unsigned long address, unsigned short port)
{
    if (server == NULL)
        return false;

    server->listener = INVALID_SOCKET;
    if (!InitializeClientList(&server->clients) || !InitializeDeviceModel(&server->device))
        return false;
    if (!InitializeWindowsSockets())
        return false;

    server->listener = CreateListeningSocket(address, port);
    if (server->listener == INVALID_SOCKET)
    {
        CleanupWindowsSockets();
        return false;
    }
    return true;
}

// Accept at most one client per snapshot. A rejected client owns no list node.
static bool AcceptOne(ServerState* server)
{
    SOCKET client = accept(server->listener, NULL, NULL);
    if (client == INVALID_SOCKET)
    {
        int error = WSAGetLastError();
        if (error == WSAEWOULDBLOCK || error == WSAECONNRESET)
            return true;
        printf("accept failed with error %d\n", error);
        return false;
    }

    if (!SetSocketNonBlocking(client) ||
        ClientListGetCount(&server->clients) >= SERVER_MAX_CLIENTS ||
        AddClientConnection(&server->clients, client) == NULL)
        return CloseNetworkSocket(client);

    return true;
}

// One binary read per ready client. False means the connection should be removed.
static bool ReceiveOnce(ClientConnection* client)
{
    uint8_t bytes[1024];
    size_t space = RingBufferGetFree(&client->receiveBuffer);
    if (space == 0)
        return true;

    int limit = (int)(space < sizeof(bytes) ? space : sizeof(bytes));
    int received = recv(client->socket, (char*)bytes, limit, 0);
    if (received == SOCKET_ERROR)
    {
        int error = WSAGetLastError();
        if (error == WSAEWOULDBLOCK)
            return true;
        printf("recv failed with error %d\n", error);
        return false;
    }
    if (received == 0)
        return false;

    if (!RingBufferWrite(&client->receiveBuffer, bytes, (size_t)received))
        return false;

    // STEP 9 examines only the head after new data arrives. Later frames wait
    // until execution and response handling can safely consume the first one.
    ParsedRequest request;
    return InspectRequest(&client->receiveBuffer, &request) != REQUEST_INVALID_FRAMING;
}

bool RunServerIteration(ServerState* server)
{
    if (server == NULL || server->listener == INVALID_SOCKET ||
        ClientListGetCount(&server->clients) > SERVER_MAX_CLIENTS)
        return false;

    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(server->listener, &readable);
    for (ClientConnection* client = server->clients.head; client != NULL; client = client->next)
    {
        // Inspection does not consume bytes. A full buffer also defers EOF detection.
        if (RingBufferGetFree(&client->receiveBuffer) != 0)
            FD_SET(client->socket, &readable);
    }

    timeval timeout = { 0, 100000 };
    int ready = select(0, &readable, NULL, NULL, &timeout);
    if (ready == SOCKET_ERROR)
    {
        printf("select failed with error %d\n", WSAGetLastError());
        return false;
    }
    if (ready == 0)
        return true;

    ClientConnection* client = server->clients.head;
    while (client != NULL)
    {
        ClientConnection* next = client->next;
        SOCKET handle = client->socket;
        if (FD_ISSET(handle, &readable) && !ReceiveOnce(client))
        {
            if (!CloseNetworkSocket(handle) || !RemoveClientConnection(&server->clients, handle))
                return false;
        }
        client = next;
    }

    if (FD_ISSET(server->listener, &readable))
        return AcceptOne(server);
    return true;
}

bool CleanupServer(ServerState* server)
{
    if (server == NULL || server->listener == INVALID_SOCKET)
        return false;

    bool ok = CloseNetworkSocket(server->listener);
    server->listener = INVALID_SOCKET;
    for (ClientConnection* client = server->clients.head; client != NULL; client = client->next)
    {
        if (!CloseNetworkSocket(client->socket))
            ok = false;
    }
    DestroyClientList(&server->clients);
    if (!CleanupWindowsSockets())
        ok = false;
    return ok;
}
