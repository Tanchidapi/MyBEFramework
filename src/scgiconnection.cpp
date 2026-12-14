#include "scgiconnection.h"
#include "asynclogger.h"
#include "business.h"
#include "sepoll.h"
#include "util.h"

#include <cerrno>
#include <exception>
#include <sstream>
// #include <sys/epoll.h>
#include <unistd.h>

ScgiConnection::ScgiConnection(int epollfd, int fd): m_epollfd(epollfd), m_fd(fd)
{}

ScgiConnection::~ScgiConnection()
{
    if (m_fd >= 0)
    {
        SEpollDel(m_epollfd, m_fd, this, 0);
        close(m_fd);
        m_fd = -1;
    }
}

void ScgiConnection::HandleTask(void *arg)
{
    if (arg == nullptr)
    {
        return;
    }

    ScgiConnection* connection = static_cast<ScgiConnection*>(arg);

    if (!connection->HandleRead())
    {
        delete connection;
    }

    return;
}

bool ScgiConnection::Process()
{
    return HandleRead();
}

bool ScgiConnection::HandleRead()
{
    char buffer[4096];

    for (;;)
    {
        errno = 0;

        const ssize_t readSize = readn(m_fd, buffer, sizeof(buffer));

        if (readSize < 0)
        {
            AsyncLogger::GetLogger().Log(LogLevel::ERROR, "read SCGI connection failed");
            return false;
        }

        if (readSize == 0)
        {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
            {
                // 改用servertemp来接管连接的调度，此处不再二次mod fd，防止竞态
                // return Rearm();

                return true;
            }

            return false;
        }

        const ScgiParseResult result = m_parser.Feed(buffer, static_cast<std::size_t>(readSize));

        if (result == ScgiParseResult::ERROR)
        {
            AsyncLogger::GetLogger().Log(LogLevel::ERROR, "SCGI parse failed: " + m_parser.GetErrorMessage());
            return false;
        }

        if (result == ScgiParseResult::NEED_MORE_DATA)
        {
            continue;
        }

        const Request& request = m_parser.GetRequest();

        Response response;

        try
        {
            response = HandleBusiness(request);
        }
        catch (const std::exception& exception)
        {
            response.status = 500;
            response.reason = "Internal Server Error";
            response.content_type = "application/json";
            response.body = "{\"error\":\"internal server error\"}";

            AsyncLogger::GetLogger().Log(LogLevel::ERROR, "request_id=" + request.request_id + " business exception=" + exception.what());
        }
        catch (...)
        {
            response.status = 500;
            response.reason = "Internal Server Error";
            response.content_type = "application/json";
            response.body = "{\"error\":\"internal server error\"}";

            AsyncLogger::GetLogger().Log(LogLevel::ERROR, "request_id=" + request.request_id + " unknown business exception");
        }

        const bool sent = SendResponse(response, request.request_id);

        if (sent)
        {
            AsyncLogger::GetLogger().Log(LogLevel::INFO
                , "request_id=" + request.request_id + " method=" + request.method + " path=" + request.path + " status=" + std::to_string(response.status));
        }

        return false;
    }
}

bool ScgiConnection::Rearm()
{
    const uint32_t events = EPOLLIN | EPOLLET | EPOLLONESHOT | EPOLLRDHUP;

    if (SEpollMod(m_epollfd, m_fd, this, events) != 0)
    {
        AsyncLogger::GetLogger().Log(LogLevel::ERROR, "rearm SCGI connection failed");

        return false;
    }

    return true;
}

std::string ScgiConnection::EncodeResponse(const Response& response, const std::string& requestId) const
{
    std::ostringstream oss;

    oss << "Status: " << response.status << ' '
        << response.reason << "\r\n";

    oss << "Content-Type: " << response.content_type << "\r\n";

    oss << "Content-Length: " << response.body.size() << "\r\n";

    if (!requestId.empty())
    {
        oss << "X-Request-ID: " << requestId << "\r\n";
    }

    oss << "\r\n" << response.body;

    return oss.str();
}

bool ScgiConnection::SendResponse(const Response& response, const std::string& requestId)
{
    std::string encoded = EncodeResponse(response, requestId);

    const ssize_t writeSize = writen(m_fd, &encoded[0], encoded.size());

    if (writeSize < 0 || static_cast<std::size_t>(writeSize) != encoded.size())
    {
        AsyncLogger::GetLogger().Log(LogLevel::ERROR, "request_id=" + requestId + " send response failed");
        return false;
    }

    return true;
}