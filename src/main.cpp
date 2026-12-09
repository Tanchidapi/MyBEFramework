#include "util.h"
#include "sepoll.h"
#include "threadpool.h"
#include "asynclogger.h"
#include "scgiconnection.h"

#include <cerrno>
#include <csignal>
#include <cstring>
#include <new>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <vector>

namespace
{
    const int SERVER_PORT = 9000;
    const int WORKER_COUNT = 4;
    const int TASK_QUEUE_SIZE = 1024;
    
    volatile sig_atomic_t stopServer = 0;

    void HandleStopSignal(int)
    {
        stopServer = 1;
    }

    void InstallStopSignal()
    {
        struct sigaction action;
        std::memset(&action, 0, sizeof(action));

        action.sa_handler = HandleStopSignal;

        sigemptyset(&action.sa_mask);

        sigaction(SIGINT, &action, nullptr);
        sigaction(SIGTERM, &action, nullptr);
    }

    void AcceptConnections(int epollfd, int listenfd)
    {
        for (;;)
        {
            const int clientfd = accept(listenfd, nullptr, nullptr);

            if (clientfd < 0)
            {
                if (errno == EINTR)
                {
                    continue;
                }

                if (errno == EAGAIN || errno == EWOULDBLOCK)
                {
                    break;
                }

                AsyncLogger::GetLogger().Log(LogLevel::ERROR, std::string("accept failed: ") + std::strerror(errno));
                break;
            }

            if (setSocketNonBlocking(clientfd) != 0)
            {
                close(clientfd);

                AsyncLogger::GetLogger().Log(LogLevel::ERROR, "set accepted socket nonblocking failed");
                continue;
            }

            ScgiConnection* connection = new (std::nothrow) ScgiConnection(epollfd, clientfd);

            if (connection == nullptr)
            {
                close(clientfd);

                AsyncLogger::GetLogger().Log(LogLevel::ERROR, "allocate Scgiconnection failed");
                continue;
            }

            const uint32_t connectionEvents = EPOLLIN | EPOLLET | EPOLLONESHOT | EPOLLRDHUP;

            if  (SEpollAdd(epollfd, clientfd, connection, connectionEvents) != 0)
            {
                delete connection;

                AsyncLogger::GetLogger().Log(LogLevel::ERROR, "add ScgiConnection to epoll failed");
                continue;
            }
        }
    }
}

int main()
{
    handle_for_sigpipe();
    InstallStopSignal();

    AsyncLogger& logger = AsyncLogger::GetLogger();

    if (!logger.Start("application.log"))
    {
        return 1;
    }

    ThreadPool& threadPool = ThreadPool::GetThreadPool();

    if (threadPool.SetThreadPool(WORKER_COUNT, TASK_QUEUE_SIZE) != SUCCESS)
    {
        logger.Log(LogLevel::ERROR, "start thread pool failed");
        logger.Stop();

        return 1;
    }

    const int listenfd = SInitListen(SERVER_PORT);

    if (listenfd < 0)
    {
        logger.Log(LogLevel::ERROR, "create listen socket failed");
        
        logger.Stop();
        threadPool.DestoryThreadPool(immediate_shutdown);

        return 1;
    }

    std::vector<struct epoll_event> events(MAX_EPOLL_EVENTS);
    const int epollfd = SEpollInit();

    if (epollfd < 0)
    {
        logger.Log(LogLevel::ERROR, "create epoll failed");

        close(listenfd);
        threadPool.DestoryThreadPool(immediate_shutdown);
        logger.Stop();

        return 1;
    }

    if (SEpollAdd(epollfd, listenfd, nullptr, EPOLLIN | EPOLLET) != 0)
    {
        logger.Log(LogLevel::ERROR, "add listen socket to epoll failed");

        close(listenfd);
        close(epollfd);

        threadPool.DestoryThreadPool(immediate_shutdown);
        logger.Stop();

        return 1;
    }

    while (!stopServer)
    {
        const int readyCount = SEpollWait(epollfd, events.data());

        if (readyCount < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }

            logger.Log(LogLevel::ERROR, std::string("epoll_wait failed: ") + std::strerror(errno));
            break;
        }

        for (int i = 0; i < readyCount; i++)
        {
            void* eventData = events[i].data.ptr;
            const uint32_t eventFlags = events[i].events;

            if (eventData == nullptr)
            {
                if ((eventFlags & EPOLLIN) != 0)
                {
                    AcceptConnections(epollfd, listenfd);
                }

                continue;
            }

            ScgiConnection* connection = static_cast<ScgiConnection*>(eventData);

            if ((eventFlags & EPOLLIN) != 0)
            {
                const int result = threadPool.AddTaskToQueue(&ScgiConnection::HandleTask, connection);

                if (result != SUCCESS)
                {
                    logger.Log(LogLevel::ERROR, "submit SCGI task failed");

                    delete connection;
                }

                continue;
            }

            delete connection;
        }
    }

    logger.Log(LogLevel::ERROR, "sunway server stopping");

    close(listenfd);
    threadPool.DestoryThreadPool(graceful_shutdown);
    close(epollfd);

    logger.Stop();

    return 0;
}
