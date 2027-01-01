#include "NetworkLibTests.h"
#include "NetworkLib.h"
#include <stdio.h>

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

// Allow up to two seconds per readiness check.
static bool ConnectLoopback(SOCKET client, SOCKET listener, const sockaddr_in* endpoint)
{
    int result = connect(client, (const sockaddr*)endpoint, sizeof(*endpoint));
    if (result == SOCKET_ERROR && WSAGetLastError() != WSAEWOULDBLOCK)
        return false;

    fd_set writable, errors;
    FD_ZERO(&writable);
    FD_ZERO(&errors);
    FD_SET(client, &writable);
    FD_SET(client, &errors);
    timeval timeout = { 2, 0 };
    if (select(0, NULL, &writable, &errors, &timeout) <= 0 ||
        FD_ISSET(client, &errors) || !FD_ISSET(client, &writable))
        return false;

    fd_set readable;
    FD_ZERO(&readable);
    FD_SET(listener, &readable);
    return select(0, &readable, NULL, NULL, &timeout) == 1 && FD_ISSET(listener, &readable);
}

static void TestConnection(SOCKET listener, const sockaddr_in* endpoint)
{
    SOCKET client = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    Check(client != INVALID_SOCKET, "create test client");
    if (client == INVALID_SOCKET)
        return;

    bool configured = SetSocketNonBlocking(client);
    Check(configured, "nonblocking client");
    bool connected = configured && ConnectLoopback(client, listener, endpoint);
    Check(connected, "loopback connect and listener readiness");
    if (connected)
    {
        sockaddr_in peer = {};
        int length = sizeof(peer);
        SOCKET accepted = accept(listener, (sockaddr*)&peer, &length);
        Check(accepted != INVALID_SOCKET, "accept loopback client");
        if (accepted != INVALID_SOCKET)
        {
            sockaddr_in local = {};
            length = sizeof(local);
            Check(getsockname(client, (sockaddr*)&local, &length) == 0 &&
                  peer.sin_family == AF_INET && ntohl(peer.sin_addr.s_addr) == INADDR_LOOPBACK &&
                  peer.sin_port == local.sin_port, "accepted peer matches test client");
            Check(CloseNetworkSocket(accepted), "close accepted socket");
        }
    }
    Check(CloseNetworkSocket(client), "close client");
}

static void TestListener(void)
{
    SOCKET listener = CreateListeningSocket(INADDR_LOOPBACK, 0);
    Check(listener != INVALID_SOCKET, "create listener");
    if (listener == INVALID_SOCKET)
        return;

    sockaddr_in endpoint = {};
    int length = sizeof(endpoint);
    bool valid = getsockname(listener, (sockaddr*)&endpoint, &length) == 0 &&
                 endpoint.sin_family == AF_INET && ntohl(endpoint.sin_addr.s_addr) == INADDR_LOOPBACK &&
                 ntohs(endpoint.sin_port) != 0;
    Check(valid, "assigned IPv4 loopback endpoint");

    SOCKET unexpected = accept(listener, NULL, NULL);
    int error = WSAGetLastError();
    Check(unexpected == INVALID_SOCKET && error == WSAEWOULDBLOCK, "empty nonblocking accept");
    if (unexpected != INVALID_SOCKET)
        Check(CloseNetworkSocket(unexpected), "close unexpected connection");

    if (valid)
    {
        printf("Expected duplicate bind on 127.0.0.1 port %u\n", (unsigned)ntohs(endpoint.sin_port));
        SOCKET duplicate = CreateListeningSocket(INADDR_LOOPBACK, ntohs(endpoint.sin_port));
        Check(duplicate == INVALID_SOCKET, "reject occupied endpoint");
        if (duplicate != INVALID_SOCKET)
            Check(CloseNetworkSocket(duplicate), "close duplicate");
        TestConnection(listener, &endpoint);
    }
    Check(CloseNetworkSocket(listener), "close listener");
}

int RunNetworkLibTests(void)
{
    passed = failed = 0;
    for (int cycle = 0; cycle < 2; ++cycle)
    {
        bool started = InitializeWindowsSockets();
        Check(started, "WinSock startup");
        if (!started)
            continue;
        Check(!SetSocketNonBlocking(INVALID_SOCKET), "reject invalid mode handle");
        Check(!CloseNetworkSocket(INVALID_SOCKET), "reject invalid close handle");
        TestListener();
        Check(CleanupWindowsSockets(), "WinSock cleanup");
    }
    printf("NetworkLib tests: %d passed, %d failed\n", passed, failed);
    return failed;
}
