#include "servertemp.h"
#include "util.h"

#include <csignal>
#include <cstdio>
#include <iostream>

namespace
{
    volatile std::sig_atomic_t stopSignal = 0;

    void HandleStopSignal(int)
    {
        stopSignal = 1;
    }
}

int main()
{
    handle_for_sigpipe();

    struct sigaction action{};
    action.sa_handler = HandleStopSignal;
    sigemptyset(&action.sa_mask);

    if (sigaction(SIGINT, &action, nullptr) != 0 || sigaction(SIGTERM, &action, nullptr) != 0)
    {
        std::perror("sigaction");
        return 1;
    }

    ServerTemp server;

    if (!server.Start())
    {
        std::cerr << server.LastError() << '\n';
        return 1;
    }

    const int result = server.Run([]{
        return stopSignal != 0;
    });

    if (result != 0)
    {
        std::cerr << server.LastError() << '\n';
    }

    return result;
}