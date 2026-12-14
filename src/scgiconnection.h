#ifndef SCGICONNECTION
#define SCGICONNECTION

#include "request.h"
#include "response.h"
#include "scgiparser.h"
#include <string>

class ScgiConnection
{
public:
    ScgiConnection(int epollfd, int fd);
    ~ScgiConnection();

    ScgiConnection(const ScgiConnection& other) = delete;
    ScgiConnection& operator=(const ScgiConnection& other) = delete;

    static void HandleTask(void* arg);
    bool Process();

private:
    bool HandleRead();

    bool Rearm();
    bool SendResponse(const Response& response, const std::string& requestId);

    std::string EncodeResponse(const Response& response, const std::string& requestId) const;

private:
    int m_epollfd;
    int m_fd;
    ScgiParser m_parser;
};

#endif