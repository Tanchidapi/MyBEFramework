#ifndef REQUEST
#define REQUEST

#include <string>

/*
    业务请求结构体
*/
struct Request {
    // 请求方法
    std::string method;

    // 原始uri
    std::string uri;

    // 请求路径
    std::string path;

    // 其他参数
    std::string query;
    std::string content_type;
    std::string request_id;
    std::string remote_address;

    // 请求体
    std::string body;

};

#endif