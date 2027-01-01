#pragma once

#include <winsock2.h>

// Temporary placeholder to give the static library a symbol.
void NetworkLibPlaceholder(void);

// The application pairs each successful startup with one cleanup after closing sockets.
bool InitializeWindowsSockets(void);
bool CleanupWindowsSockets(void);

// Enable FIONBIO. The caller retains ownership even on failure.
bool SetSocketNonBlocking(SOCKET socketHandle);

// Supply IPv4 address and port in host order. Port zero requests an assigned port.
// Returns a caller-owned nonblocking listener or INVALID_SOCKET after local cleanup.
// The caller manages WinSock startup and cleanup separately.
SOCKET CreateListeningSocket(unsigned long address, unsigned short port);

// Close one owned socket. A successful close invalidates the handle.
bool CloseNetworkSocket(SOCKET socketHandle);
