#ifndef SCGIPARSER
#define SCGIPARSER

#include <string>
#include "request.h"
#include <unordered_map>
#include <limits>

const std::size_t MAX_SCGI_HEADER_SIZE = 32 * 1024; // 32K
const std::size_t MAX_SCGI_BODY_SIZE = 1024 * 1024; // 1M
const std::size_t MAX_LENGTH_DIGITS = 10;           // 最多10位数
const std::size_t MAX_BUFFER_SIZE = MAX_SCGI_HEADER_SIZE + MAX_SCGI_BODY_SIZE + 32; // buffer size

/*
    scgi解析结果
*/
enum class ScgiParseResult {
    NEED_MORE_DATA,
    COMPLETE,
    ERROR,
};

/*
    scgi解析器，状态机
*/
class ScgiParser
{
private:
    // 状态枚举
    enum class State {
        READ_HEADER_LENGTH,
        READ_HEADERS,
        READ_BODY,
        COMPLETE,
        ERROR,
    };

    // 当前状态
    State m_state;

    std::string m_buffer;
    std::size_t m_headerLength;
    std::size_t m_contentLength;

    std::unordered_map<std::string, std::string> m_params;
    Request m_request;
    std::string m_errorMessage;

private:
    // 辅助解析函数
    bool ParseParameters(const std::string& headers);
    bool ParseNumber(const std::string& text, std::size_t& value) const;
    bool BuildRequest();

    // 获取请求头参数/设置错误信息
    std::string GetParameter(const std::string& name) const;
    void SetErrorMessage(const std::string& message);

public:
    ScgiParser();

    // 解析scgi
    ScgiParseResult Feed(const char* data, std::size_t length);

    // 获取请求/获取错误信息
    const Request& GetRequest() const;
    const std::string& GetErrorMessage() const;

};

#endif