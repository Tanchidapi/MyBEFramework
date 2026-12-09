#include "sepoll.h"
#include "util.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <string.h>
#include <unistd.h>

/*
    创建监听fd，入参为监听的端口
    成功返回监听文件描述符，失败返回负值
*/
int SInitListen(int port)
{
    // 检查port是否合法
    if (port < 1024 || port > 65535) {
        return -1;
    }

    // 创建监听文件描述符，afinet族（ipv4），sockstream类型（tcp）
    int listenfd = socket(AF_INET, SOCK_STREAM, 0);
    if (listenfd < 0) {
        return -1;
    }

    // 设置reuseaddress选项
    int optval = 1;
    if (setsockopt(listenfd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval)) != 0) {
        close(listenfd);
        return -2;
    }

    // 设置ip与port，并进行绑定
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_port = htons(static_cast<uint16_t>(port));
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_family = AF_INET;

    if (bind(listenfd, reinterpret_cast<struct sockaddr*>(&address), sizeof(address)) != 0) {
        close(listenfd);
        return -3;
    }

    // 监听
    if (listen(listenfd, MAX_LISTEN_QUEUE) != 0) {
        close(listenfd);
        return -4;
    }

    if (listenfd < 0) {
        close(listenfd);
        return -5;
    }

    if (setSocketNonBlocking(listenfd) != 0)
    {
        close(listenfd);
        return -6;
    }

    return listenfd;

}

/*
    初始化epoll描述符
    成功返回epollfd，失败返回负值
*/
int SEpollInit()
{
    int epollfd = epoll_create1(EPOLL_CLOEXEC);

    if (epollfd < 0) {
        return -1;
    }

    return epollfd;

}

/*
    向epollfd中注册一个fd
    成功返回0，失败返回负值
*/
int SEpollAdd(int epollfd, int fd, void* request, uint32_t events)
{
    struct epoll_event event;
    event.events = events;
    event.data.ptr = request;

    if (epoll_ctl(epollfd, EPOLL_CTL_ADD, fd, &event) != 0) {
        return -1;
    }

    return 0;

}

/*
    修改epoll中的fd状态
    成功返回0，失败返回负值
*/
int SEpollMod(int epollfd, int fd, void *request, uint32_t events)
{
    struct epoll_event event;
    event.events = events;
    event.data.ptr = request;

    if (epoll_ctl(epollfd, EPOLL_CTL_MOD, fd, &event) != 0) {
        return -1;
    }

    return 0;

}

/*
    删除epoll中的一个fd，较老版本内核下的epoll_ctl调用要求event参数非空，这里采用兼容写法，实际传参request和events无意义
    成功返回0，失败返回负值
*/
int SEpollDel(int epollfd, int fd, void* request, uint32_t events)
{
    struct epoll_event event;
    event.events = events;
    event.data.ptr = request;

    if (epoll_ctl(epollfd, EPOLL_CTL_DEL, fd, &event) != 0) {
        return -1;
    }

    return 0;

}

/*
    启动epoll监听
    返回触发的事件的个数，events参数用于存放对应的事件内容
*/
int SEpollWait(int epollfd, struct epoll_event *ready_events, int max_events /* = MAX_EPOLL_EVENTS */, int timeout /* = MAX_TIME_OUT */)
{
    int ret = epoll_wait(epollfd, ready_events, max_events, timeout);
    if (ret < 0) {
        // todo：日志系统
    }

    return ret;

}

