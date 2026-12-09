#ifndef SEPOLL
#define SEPOLL

#include <sys/epoll.h>

/*
    实现对epoll的封装，以及地址端口绑定等流程
*/

const int MAX_EPOLL_EVENTS = 5000;
const int MAX_TIME_OUT = 3000;
const int MAX_LISTEN_QUEUE = 1024;

int SInitListen(int port);

int SEpollInit();
int SEpollAdd(int epollfd, int fd, void* request, uint32_t events);
int SEpollMod(int epollfd, int fd, void *request, uint32_t events);
int SEpollDel(int epollfd, int fd, void* request, uint32_t events);
int SEpollWait(int epollfd, struct epoll_event *ready_events, int max_events = MAX_EPOLL_EVENTS, int timeout = MAX_TIME_OUT);

#endif