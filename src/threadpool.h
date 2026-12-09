#ifndef THREADPOOL
#define THREADPOOL

#include <pthread.h>
#include <queue>
#include <vector>

enum SYS_ERROR_CODE {
    SUCCESS = 0,
    THREADPOOL_INVALID = -1,
    THREADPOOL_LOCK_FAILURE = -2,
    THREADPOOL_QUEUE_FULL = -3,
    THREADPOOL_SHUTDOWN = -4,
    THREADPOOL_THREAD_FALURE = -5,
    THREADPOOL_GRACEFUL = 1,
};

const int MAX_THREADS = 1024;
const int MAX_TASK_QUEUE = 65535;

typedef enum {
    immediate_shutdown = 1,
    graceful_shutdown = 2,
} threadpool_shutdown_t;


/*
    单例模式线程池
*/
class ThreadPool {
private:
    struct threadpool_task_t {
        void (*function)(void *);
        void *args;
    };

    pthread_mutex_t lock;                       // 锁
    pthread_cond_t notify;                      // 条件变量
    std::vector<pthread_t> threads;             // 工作线程数组
    std::queue<threadpool_task_t> tasks;        // 任务队列
    int thread_count;                           // 创建线程数
    int queue_size;                             // 任务队列长度
    int started_thread;                         // 存活线程数
    int task_count;                             // 任务数量
    int shutdown;                               // 是否关闭

    ThreadPool()
    : thread_count(0), queue_size(0), task_count(0), shutdown(0), started_thread(0)
    {
        pthread_mutex_init(&lock, nullptr);
        pthread_cond_init(&notify, nullptr);
    }

    ~ThreadPool()
    {
        DestoryThreadPool(immediate_shutdown);
        pthread_mutex_destroy(&lock);
        pthread_cond_destroy(&notify);
    }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

public:

    static ThreadPool& GetThreadPool() {
        static ThreadPool pool;
        return pool;
    }

    int SetThreadPool(int thread_count, int queue_size);
    int AddTaskToQueue(void (*function)(void *), void *args);
    int DestoryThreadPool(int flags);
    int FreeThreadPool();
    static void* DoWork(void *args);

};

#endif