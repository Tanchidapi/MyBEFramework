#ifndef RESPONSE
#define RESPONSE

#include <string>

/*
    业务响应结构体
*/
struct Response {
    // 状态码
    int status;

    std::string reason;
    std::string content_type;
    std::string body;

    Response(): status(200), reason("OK"), content_type("application/json") {}

};

#endif