#include "scgiparser.h"

/*
    构造函数
*/
ScgiParser::ScgiParser()
{
    m_state = State::READ_HEADER_LENGTH;
    m_headerLength = 0;
    m_contentLength = 0;
    m_buffer = "";
    m_params.clear();
    m_errorMessage = "";
}

/*
    解析请求头参数辅助函数，解析结果在m_params中
*/
bool ScgiParser::ParseParameters(const std::string& headers)
{
    // 先清空旧数据
    m_params.clear();

    // 当前位置以及第一个参数标记，第一个头参数必须为content_length
    std::size_t position = 0;
    bool first_param = true;

    // 循环解析
    while (position < headers.size()) {
        // 获取参数名
        const std::size_t name_end = headers.find('\0', position);
        if (name_end == std::string::npos || name_end == position) {
            SetErrorMessage("SCGI invalid param name");
            return false;
        }

        // 获取对应值
        const std::size_t value_begin = name_end + 1;
        const std::size_t value_end = headers.find('\0', value_begin);
        if (value_end == std::string::npos) {
            SetErrorMessage("SCGI invalid param value");
            return false;
        }

        const std::string name = headers.substr(position, name_end - position);
        const std::string value = headers.substr(value_begin, value_end - value_begin);

        // 检查第一个参数是否是content_length
        if (first_param && name != "CONTENT_LENGTH") {
            SetErrorMessage("SCGI first param is not CONTENT_LENGTH");
            return false;
        }

        first_param = false;

        // 插入结果
        const auto ret = m_params.insert(std::make_pair(name, value));
        if (!ret.second) {
            SetErrorMessage("SCGI param insert fail, param duplicate: " + value);
            return false;
        }

        // 移动解析位置
        position = value_end + 1;

    }

    return true;

}

/*
    解析数值
*/
bool ScgiParser::ParseNumber(const std::string& text, std::size_t& value) const
{
    // 参数校验
    if (text.empty()) {
        return false;
    }

    // 开始解析
    std::size_t result = 0;
    const std::size_t max_value = std::numeric_limits<std::size_t>::max();

    for (char ch: text) {
        if (ch > '9' || ch < '0') {
            return false;
        }

        const std::size_t digit = static_cast<std::size_t>(ch - '0');

        if (result > (max_value - digit) / 10) {
            return false;
        }

        result = result * 10 + digit;
    }

    value = result;

    return true;

}

/*
    建立请求
*/
bool ScgiParser::BuildRequest()
{
    // 获取方法
    const auto method_it = m_params.find("REQUEST_METHOD");
    if (method_it == m_params.end() || method_it->second.empty()) {
        SetErrorMessage("REQUEST_METHOD is missing");
        return false;
    }

    // 获取uri
    const auto uri_it = m_params.find("REQUEST_URI");
    if (uri_it == m_params.end() || uri_it->second.empty()) {
        SetErrorMessage("REQUEST_URI is missing");
        return false;
    }

    // 建立请求
    m_request.method = method_it->second;
    m_request.uri = uri_it->second;

    m_request.path = GetParameter("DOCUMENT_URI");
    if (m_request.path.empty()) {
        const std::size_t query_pos = m_request.uri.find('?');
        m_request.path = m_request.uri.substr(0, query_pos);
    }

    m_request.query = GetParameter("QUERY_STRING");
    m_request.content_type = GetParameter("CONTENT_TYPE");
    m_request.request_id = GetParameter("APP_REQUEST_ID");
    m_request.remote_address = GetParameter("REMOTE_ADDR");

    return true;

}

/*
    根据请求头参数名获得对应值
*/
std::string ScgiParser::GetParameter(const std::string& name) const
{
    const auto it = m_params.find(name);

    if (it == m_params.end()) {
        return std::string();
    }

    return it->second;

}

/*
    获取错误信息
*/
void ScgiParser::SetErrorMessage(const std::string& message)
{
    m_state = State::ERROR;
    m_errorMessage = message;

}

/*
    scgi解析，状态机
    scgi格式为：headerLength:headers,body
    其中：
        headerLength是headers的长度
        ":"后是headers，所有字段以'\0'分隔，第一个字段必须是CONTENT_LENGTH，值为body长度，且headers中必须包含SCGI=1
        ","后是body
*/
ScgiParseResult ScgiParser::Feed(const char* data, std::size_t length)
{
    // 结束状态
    if (m_state == State::COMPLETE) {
        return ScgiParseResult::COMPLETE;
    }

    // 前置校验
    if (m_state == State::ERROR) {
        return ScgiParseResult::ERROR;
    }

    if (length > 0 && data == nullptr) {
        m_state = State::ERROR;
        SetErrorMessage("data is null but length not 0!");
        return ScgiParseResult::ERROR;
    }
    
    if (m_buffer.size() > MAX_BUFFER_SIZE || length > MAX_BUFFER_SIZE - m_buffer.size()) {
        m_state = State::ERROR;
        SetErrorMessage("SCGI request too large");
        return ScgiParseResult::ERROR;
    }

    if (length > 0) {
        m_buffer.append(data, length);
    }

    // 开始解析
    while (true) {
        // 解析headerLength，分隔符为':'
        if (m_state == State::READ_HEADER_LENGTH) {
            const std::size_t colon_pos = m_buffer.find(':');

            // 找不到，可能数据不全或已超长度
            if (colon_pos == std::string::npos) {
                if (m_buffer.size() > MAX_LENGTH_DIGITS) {
                    m_state = State::ERROR;
                    SetErrorMessage("SCGI header length too long");
                    return ScgiParseResult::ERROR;
                }

                return ScgiParseResult::NEED_MORE_DATA;
            }

            // 没找到或超长
            if (colon_pos == 0 || colon_pos > MAX_LENGTH_DIGITS) {
                m_state = State::ERROR;
                SetErrorMessage("SCGI header length has leading zero");
                return ScgiParseResult::ERROR;
            }

            const std::string length_text = m_buffer.substr(0, colon_pos);

            // 尝试解析长度值
            if (!ParseNumber(length_text, m_headerLength)) {
                m_state = State::ERROR;
                SetErrorMessage("SCGI invalid header length, parse fail");
                return ScgiParseResult::ERROR;
            }

            // 判断长度值是否合法
            if (m_headerLength == 0 || m_headerLength > MAX_SCGI_HEADER_SIZE) {
                m_state = State::ERROR;
                SetErrorMessage("SCGI header length exceeds limit");
                return ScgiParseResult::ERROR;
            }

            // 状态转移
            m_buffer.erase(0, colon_pos + 1);
            m_state = State::READ_HEADERS;
            continue;
        }

        // 解析头部参数，分隔符为'\0'
        // 使用辅助函数parseparameters
        if (m_state == State::READ_HEADERS) {
            // 先判断是否读全了headers
            if (m_buffer.size() < m_headerLength + 1) {
                return ScgiParseResult::NEED_MORE_DATA;
            }

            // headers的长度是否和headerLength一致
            if (m_buffer[m_headerLength] != ',') {
                SetErrorMessage("SCGI header length error, miss comma");
                m_state = State::ERROR;
                return ScgiParseResult::ERROR;
            }

            // 截取headers，使用辅助函数parseparameters解析
            const std::string header_block = m_buffer.substr(0, m_headerLength);

            if (!ParseParameters(header_block)) {
                return ScgiParseResult::ERROR;
            }

            // 提取contentLength参数并解析body长度
            const auto content_length_it = m_params.find("CONTENT_LENGTH");
            if (content_length_it == m_params.end()) {
                SetErrorMessage("SCGI miss content length param");
                return ScgiParseResult::ERROR;
            }

            if (!ParseNumber(content_length_it->second, m_contentLength)) {
                SetErrorMessage("SCGI parse content length fail");
                return ScgiParseResult::ERROR;
            }

            if (m_contentLength > MAX_SCGI_BODY_SIZE) {
                SetErrorMessage("SCGI content length exceeds limit");
                return ScgiParseResult::ERROR;
            }

            // 提取scgi参数
            const auto scgi_it = m_params.find("SCGI");
            if (scgi_it == m_params.end() || scgi_it->second != "1") {
                SetErrorMessage("SCGI miss scgi param or invalid");
                return ScgiParseResult::ERROR;
            }

            // 状态转移
            m_buffer.erase(0, m_headerLength + 1);
            m_state = State::READ_BODY;
            continue;

        }

        // 解析body
        if (m_state == State::READ_BODY) {
            // 判断是否读全body
            if (m_buffer.size() < m_contentLength) {
                return ScgiParseResult::NEED_MORE_DATA;
            }

            // 满足长度后拷贝到m_request的body中
            m_request.body.assign(m_buffer, 0, m_contentLength);
            m_buffer.erase(0, m_contentLength);

            // 判断是否有剩余数据
            if (!m_buffer.empty()) {
                SetErrorMessage("SCGI unexcepted data after body");
                return ScgiParseResult::ERROR;
            }

            // 根据解析的参数建立request
            if (!BuildRequest()) {
                return ScgiParseResult::ERROR;
            }

            // 状态转移
            m_state = State::COMPLETE;
            return ScgiParseResult::COMPLETE;

        }

        // 非法状态
        return ScgiParseResult::ERROR;
        
    }

}

/*
    获取成员变量请求参数
*/
const Request& ScgiParser::GetRequest() const
{
    return m_request;

}

/*
    获取成员变量错误消息
*/
const std::string& ScgiParser::GetErrorMessage() const
{
    return m_errorMessage;

}

