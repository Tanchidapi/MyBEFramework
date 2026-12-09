#include "util.h"
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <string.h>
#include <fcntl.h>

/*
    read函数封装，从fd中read n个字节到buff中，返回成功读取的字节数
    非阻塞fd下，遇到EINTR重试，遇到EAGAIN/EWOULDBLOCK非阻塞返回成功读取的字节数，返回0说明对端关闭
*/
ssize_t readn(int fd, void *buff, size_t n)
{
    ssize_t nread = 0;
    ssize_t readSum = 0;
    size_t nleft = n;
    char *ptr = static_cast<char *>(buff);

    while (nleft > 0) {
        nread = read(fd, ptr, nleft);
        if (nread < 0) {
            if (errno == EINTR) {
                continue;
            }
            else if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return readSum;
            }
            else {
                return -1;
            }
        }
        else if (nread == 0) {
            break;
        }
        else {
            readSum += nread;
            nleft -= nread;
            ptr += nread;
        }
    }

    return readSum;
}

/*
    write函数封装，向fd中写入buff的n个字节，返回成功写入的字节数
    非阻塞fd下，遇到EINTR/EAGAIN/EWOULDBLOCK重试，实际上EAGAIN/EWOULDBLOCK下应该返回，此时写缓冲区满，应等空闲后继续写入。返回成功写入的字节数
    todo：实现续写入功能
*/
ssize_t writen(int fd, void *buff, size_t n)
{
    ssize_t nwrite = 0;
    ssize_t writeSum = 0;
    size_t nleft = n;
    char *ptr = static_cast<char *>(buff);

    while (nleft > 0) {
        nwrite = write(fd, ptr, nleft);
        if (nwrite < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) {
                continue;
            }
            else {
                return -1;
            }
        }
        else if (nwrite == 0) {
            break;
        }
        else {
            writeSum += nwrite;
            nleft -= nwrite;
            ptr += nwrite;
        }
    }

    return writeSum;
}

/*
    忽略sigpipe信号，防止客户端异常时，向非法fd写入导致服务器进程直接挂掉
*/
void handle_for_sigpipe()
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_flags = 0;
    sa.sa_handler = SIG_IGN;
    sigaction(SIGPIPE, &sa, nullptr);
    return;
}

/*
    设置fd为非阻塞
*/
int setSocketNonBlocking(int fd)
{
    int flag = fcntl(fd, F_GETFL, 0);
    if (flag == -1) {
        return -1;
    }
    flag |= O_NONBLOCK;
    if (fcntl(fd, F_SETFL, flag) == -1) {
        return -1;
    }
    return 0;
}