#pragma once

#include "ClientList.h"
#include "DeviceModel.h"

// One read-set entry always belongs to the listening socket.
#define SERVER_MAX_CLIENTS (FD_SETSIZE - 1)

typedef struct ServerState
{
    SOCKET listener;
    ClientList clients;
    DeviceModel device;
} ServerState;

// Initialize fresh state with a host-order IPv4 address and port (0 for tests).
// On failure, release resources acquired here. Pair success with CleanupServer.
bool InitializeServer(ServerState* server, unsigned long address, unsigned short port);

// Wait up to 100 ms for reads. Return false on a fatal server error.
bool RunServerIteration(ServerState* server);

// Close owned sockets before freeing client state and balancing WinSock startup.
// Return false if any cleanup operation failed.
bool CleanupServer(ServerState* server);
