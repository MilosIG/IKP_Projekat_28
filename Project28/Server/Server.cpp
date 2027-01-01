#include "ServerLoop.h"
#include <conio.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char* argv[])
{
    char* end = NULL;
    long port = argc == 2 ? strtol(argv[1], &end, 10) : 0;
    if (end == NULL || port < 1 || port > 65535 || *end != '\0')
    {
        printf("Usage: Server.exe <port 1-65535> (IPv4 loopback)\n");
        return 1;
    }

    ServerState server;
    if (!InitializeServer(&server, INADDR_LOOPBACK, (unsigned short)port))
        return 1;

    printf("Listening on 127.0.0.1:%ld (maximum %d clients). Press q to stop.\n",
           port, SERVER_MAX_CLIENTS);
    fflush(stdout);
    bool ok = true;
    while (ok)
    {
        if (_kbhit() && _getch() == 'q')
            break;
        ok = RunServerIteration(&server);
    }

    bool cleaned = CleanupServer(&server);
    return ok && cleaned ? 0 : 1;
}
