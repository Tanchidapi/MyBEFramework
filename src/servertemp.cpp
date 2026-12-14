#include "servertemp.h"
#include "asynclogger.h"
#include "scgiconnection.h"
#include "sepoll.h"
#include "threadpool.h"
#include "util.h"

#include <exception>
#include <sys/socket.h>
#include <unistd.h>

namespace
{
    const int WAIT_TIMEOUT_MS = 100;
    const int EVENT_BATCH_SIZE = 128;
    const int ACCEPT_BATCH_SIZE = 64;

    class ScgiSession final: public ServerTemp::Connection
    {
    public:
        ScgiSession(int epollfd, int fd): m_connection(epollfd, fd) {}

        bool Process() override
        {
            return m_connection.Process();
        }

    private:
        ScgiConnection m_connection;
    };
}

ServerTemp::~ServerTemp()
{
    Cleanup();
}

bool ServerTemp::Start()
{
    if (m_state != State::Fresh)
    {
        m_lastError = "Server can only be started once";
        return false;
    }

    m_state = State::Stopped;

    try
    {
        if (m_options.port < 1024 || m_options.port > 65535 || m_options.worker_count <= 0
            || m_options.worker_count > MAX_THREADS || m_options.task_queue_size <= 0 || m_options.task_queue_size > MAX_TASK_QUEUE)
        {
            throw std::runtime_error("invalid server options");
        }

        if (!AsyncLogger::GetLogger().Start(m_options.log_file))
        {
            throw std::runtime_error("invalid log path");
        }
        m_loggerOwned = true;

        m_epollfd = SEpollInit();
        if (m_epollfd < 0)
        {
            throw std::runtime_error("create epoll failed");
        }

        m_listenfd = SInitListen(m_options.port);
        if (m_listenfd < 0)
        {
            throw std::runtime_error("create listenfd failed");
        }

        epoll_event event{};
        event.events = EPOLLIN;
        event.data.u64 = 0;

        if (epoll_ctl(m_epollfd, EPOLL_CTL_ADD, m_listenfd, &event) != 0)
        {
            throw std::runtime_error("register listen socket failed");
        }

        m_poolOwned = true;

        const int result = ThreadPool::GetThreadPool().SetThreadPool(m_options.worker_count, m_options.task_queue_size);
        if (result != SUCCESS)
        {
            m_poolOwned = false;
            throw std::runtime_error("start threadpool failed");
        }

        m_state = State::Ready;
        return true;
    }
    catch (const std::exception& error)
    {
        Cleanup();
        m_lastError = error.what();
    }
    catch (...)
    {
        Cleanup();
        m_lastError = "unknown startup error";
    }

    return false;
}

int ServerTemp::Run(const std::function<bool()>& ShouldStop)
{
    if (m_state != State::Ready)
    {
        m_lastError = "Run() before Start()";
        return 1;
    }

    m_state = State::Running;
    int exitCode = 0;

    try
    {
        epoll_event events[EVENT_BATCH_SIZE];

        while (!m_stop.load())
        {
            if (ShouldStop && ShouldStop())
            {
                RequestStop();
                break;
            }

            const int count = epoll_wait(m_epollfd, events, EVENT_BATCH_SIZE, WAIT_TIMEOUT_MS);

            if (count < 0)
            {
                if (errno == EINTR)
                {
                    continue;
                }

                throw std::runtime_error("epoll_wait failed");
            }

            for (int i = 0; i < count && !m_stop.load(); ++i)
            {
                if (events[i].data.u64 == 0)
                {
                    AcceptConnections();
                }
                else
                {
                    Dispatch(events[i].data.u64, events[i].events);
                }
            }
        }
    }
    catch (const std::exception& error)
    {
        m_lastError = error.what();
        exitCode = 1;
    }
    catch (...)
    {
        m_lastError = "unknown event loop error";
        exitCode = 1;
    }

    Cleanup();
    return exitCode;
}

void ServerTemp::RequestStop() noexcept
{
    m_stop.store(true);
}

std::unique_ptr<ServerTemp::Connection> ServerTemp::CreateConnection(int epollfd, int fd)
{
    return std::unique_ptr<ServerTemp::Connection>(new ScgiSession(epollfd, fd));
}

bool ServerTemp::RegisterClient(int operation, int fd, std::uint64_t id)
{
    epoll_event event{};
    event.events = EPOLLIN | EPOLLET | EPOLLONESHOT | EPOLLRDHUP;
    event.data.u64 = id;

    return epoll_ctl(m_epollfd, operation, fd, &event) == 0;
}

void ServerTemp::AcceptConnections()
{
    for (int i = 0; i < ACCEPT_BATCH_SIZE && !m_stop.load(); i++)
    {
        const int fd = accept(m_listenfd, nullptr, nullptr);

        if (fd < 0)
        {
            if (errno == EINTR || errno == ECONNABORTED)
            {
                continue;
            }

            if (errno == EAGAIN || errno == EWOULDBLOCK)
            {
                return;
            }

            throw std::runtime_error("accept failed");
        }

        if (setSocketNonBlocking(fd) != 0)
        {
            close(fd);
            continue;
        }

        std::unique_ptr<Connection> connection;

        try
        {
            connection = CreateConnection(m_epollfd, fd);
        }
        catch (...)
        {
            close(fd);
            throw;
        }

        if (!connection)
        {
            close(fd);
            continue;
        }

        auto client = std::make_shared<Client>(fd, std::move(connection));

        if (m_nextId == std::numeric_limits<std::uint64_t>::max())
        {
            throw std::runtime_error("connection ID exhausted");
        }

        const std::uint64_t id = m_nextId++;

        {
            std::lock_guard<std::mutex> lock(m_clientMutex);
            m_clients.emplace(id, client);
        }

        if (!RegisterClient(EPOLL_CTL_ADD, fd, id))
        {
            RemoveClient(id);
        }
    }
}

void ServerTemp::Dispatch(std::uint64_t id, std::uint32_t events)
{
    std::shared_ptr<Client> client;
    
    {
        std::lock_guard<std::mutex> lock(m_clientMutex);

        const auto it = m_clients.find(id);
        if (it == m_clients.end())
        {
            return;
        }

        client = it->second;
    }

    if ((events & EPOLLERR) != 0 || (events & EPOLLIN) == 0)
    {
        RemoveClient(id);
        return;
    }

    const int result = ThreadPool::GetThreadPool().AddTaskToQueue(
        [this, id, client](void*) mutable{
            ProcessClient(id, client);
            client.reset();
        }
        , nullptr);

    if (result != SUCCESS)
    {
        RemoveClient(id);
    }
}

void ServerTemp::ProcessClient(std::uint64_t id, const std::shared_ptr<Client>& client)
{
    try
    {
        if (!m_stop.load() && client->connection->Process() && !m_stop.load() && RegisterClient(EPOLL_CTL_MOD, client->fd, id))
        {
            return;
        }
    }
    catch (...)
    {
        // 应该只关闭当前连接
    }

    RemoveClient(id);
}

void ServerTemp::RemoveClient(std::uint64_t id)
{
    std::shared_ptr<Client> removed;

    {
        std::lock_guard<std::mutex> lock(m_clientMutex);

        const auto it = m_clients.find(id);
        if (it == m_clients.end())
        {
            return;
        }

        // 只是删除登记的clientfd，如果有线程仍持有可以继续执行
        removed = std::move(it->second);
        m_clients.erase(it);
    }
}

void ServerTemp::Cleanup()
{
    RequestStop();

    if (m_listenfd >= 0)
    {
        close(m_listenfd);
        m_listenfd = -1;
    }

    {
        std::lock_guard<std::mutex> lock(m_clientMutex);

        for (const auto& item : m_clients)
        {
            shutdown(item.second->fd, SHUT_RDWR);
        }
    }

    if (m_poolOwned)
    {
        ThreadPool::GetThreadPool().DestoryThreadPool(graceful_shutdown);
        m_poolOwned = false;
    }

    m_clients.clear();

    if (m_epollfd >= 0)
    {
        close(m_epollfd);
        m_epollfd = -1;
    }

    if (m_loggerOwned)
    {
        AsyncLogger::GetLogger().Stop();
        m_loggerOwned = false;
    }

    m_state = State::Stopped;
}