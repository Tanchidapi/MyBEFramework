#ifndef SERVERTEMP
#define SERVERTEMP

#include <string>
#include <functional>
#include <memory>
#include <atomic>
#include <unordered_map>
#include <mutex>

struct ServerOptions
{
    int port = 9000;
    int worker_count = 4;
    int task_queue_size = 1024;
    std::string log_file = "application.log";
};

class ServerTemp
{
public:
    class Connection
    {
    public:
        virtual ~Connection() = default;
        
        // true：等待数据；false：关闭连接
        // 不自行进行epoll操作
        virtual bool Process() = 0;
    };

    explicit ServerTemp(const ServerOptions& options = ServerOptions()): m_options(options) {}
    virtual ~ServerTemp();

    // 禁止移动和拷贝
    ServerTemp(const ServerTemp&) = delete;
    ServerTemp(ServerTemp&&) = delete;
    ServerTemp& operator=(const ServerTemp&) = delete;
    ServerTemp& operator=(ServerTemp&&) = delete;

    bool Start();

    // 在调用线程执行事件循环
    // ShouldStop用于检查入口维护的退出条件
    int Run(const std::function<bool()>& ShouldStop = {});

    // 可以让其他线程停止该server
    void RequestStop() noexcept;

    const std::string& LastError() const noexcept
    {
        return m_lastError;
    }

protected:
    // 默认创建scgi连接，后续期望做成通用框架，可被业务覆写
    // 成功后 connection 独占 fd ，析构时关闭
    // 失败由 server 回收
    virtual std::unique_ptr<Connection> CreateConnection(int epollfd, int fd);

private:
    enum class State
    {
        Fresh,
        Ready,
        Running,
        Stopped,
    };

    struct Client
    {
        Client(int socketfd, std::unique_ptr<Connection> connection): fd(socketfd), connection(std::move(connection)) {}

        int fd;
        std::unique_ptr<Connection> connection;
    };

    bool RegisterClient(int operation, int fd, std::uint64_t id);
    void AcceptConnections();
    void Dispatch(std::uint64_t id, std::uint32_t events);

    void ProcessClient(std::uint64_t id, const std::shared_ptr<Client>& client);

    void RemoveClient(std::uint64_t id);
    void Cleanup();

private:
    ServerOptions m_options;
    State m_state = State::Fresh;
    std::atomic<bool> m_stop{false};

    int m_epollfd = -1;
    int m_listenfd = -1;

    bool m_loggerOwned = false;
    bool m_poolOwned = false;

    std::uint64_t m_nextId = 1;
    std::string m_lastError;

    std::mutex m_clientMutex;
    std::unordered_map<std::uint64_t, std::shared_ptr<Client>> m_clients;
};

#endif