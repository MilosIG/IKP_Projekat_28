#include "NetworkLib.h"
#include <stdio.h>

void NetworkLibPlaceholder(void)
{
}

bool InitializeWindowsSockets(void)
{
    WSADATA wsaData;
    int result = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (result != 0)
    {
        printf("WSAStartup failed with error %d\n", result);
        return false;
    }
    return true;
}

bool CleanupWindowsSockets(void)
{
    if (WSACleanup() == SOCKET_ERROR)
    {
        printf("WSACleanup failed with error %d\n", WSAGetLastError());
        return false;
    }
    return true;
}

bool CloseNetworkSocket(SOCKET socketHandle)
{
    if (socketHandle == INVALID_SOCKET)
        return false;
    if (closesocket(socketHandle) == SOCKET_ERROR)
    {
        printf("closesocket failed with error %d\n", WSAGetLastError());
        return false;
    }
    return true;
}

bool SetSocketNonBlocking(SOCKET socketHandle)
{
    if (socketHandle == INVALID_SOCKET)
        return false;

    unsigned long nonBlockingMode = 1;
    if (ioctlsocket(socketHandle, FIONBIO, &nonBlockingMode) == SOCKET_ERROR)
    {
        printf("ioctlsocket failed with error %d\n", WSAGetLastError());
        return false;
    }
    return true;
}

SOCKET CreateListeningSocket(unsigned long address, unsigned short port)
{
    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET)
    {
        printf("socket failed with error %d\n", WSAGetLastError());
        return INVALID_SOCKET;
    }

    sockaddr_in local = {};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(address);
    local.sin_port = htons(port);

    if (bind(listener, (sockaddr*)&local, sizeof(local)) == SOCKET_ERROR)
        printf("bind failed with error %d\n", WSAGetLastError());
    else if (listen(listener, SOMAXCONN) == SOCKET_ERROR)
        printf("listen failed with error %d\n", WSAGetLastError());
    else if (SetSocketNonBlocking(listener))
        return listener;

    CloseNetworkSocket(listener);
    return INVALID_SOCKET;
}
