#include "business.h"

Response HandleBusiness(const Request &request)
{
    Response response;

    if (request.path == "/api/health")
    {
        if (request.method != "GET")
        {
            response.status = 405;
            response.reason = "Method Not Allowed";
            response.body = "{\"error\":\"method not allowed\"}";

            return response;
        }

        response.status = 200;
        response.reason = "OK";
        response.body = "{\"status\":\"ok\"}";

        return response;
    }

    if (request.path == "/api/echo")
    {
        if (request.method != "POST")
        {
            response.status = 405;
            response.reason = "Method Not Allowed";
            response.body = "{\"error\":\"method not allowed\"}";

            return response;
        }

        response.status = 200;
        response.reason = "OK";
        response.body = request.body;

        return response;
    }

    response.status = 404;
    response.reason = "Not Found";
    response.body = "{\"error\":\"not found\"}";

    return response;
}