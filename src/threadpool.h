#ifndef THREADPOOL
#define THREADPOOL

#include <thread>
#include <queue>
#include <vector>
#include <functional>
#include <mutex>
#include <condition_variable>

enum SYS_ERROR_CODE {
    SUCCESS = 0,
    THREADPOOL_INVALID = -1,
    THREADPOOL_LOCK_FAILURE = -2,
    THREADPOOL_QUEUE_FULL = -3,
    THREADPOOL_SHUTDOWN = -4,
    THREADPOOL_THREAD_FALURE = -5,
    THREADPOOL_ALREADY_STARTED = -6,
    THREADPOOL_NOT_STARTED = -7,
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
        std::function<void(void*)> function;
        void *args;
    };

    std::mutex mutex;                           // 锁
    std::condition_variable notify;             // 条件变量
    std::vector<std::thread> threads;           // 工作线程数组
    std::queue<threadpool_task_t> tasks;        // 任务队列

    int thread_count;                           // 创建线程数
    int queue_size;                             // 任务队列长度
    int started_thread;                         // 存活线程数
    int task_count;                             // 任务数量
    int shutdown;                               // 是否关闭

    void DoWork();

    ThreadPool()
    : thread_count(0), queue_size(0), started_thread(0), task_count(0), shutdown(0) {}

    ~ThreadPool()
    {
        DestoryThreadPool(immediate_shutdown);
    }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

public:

    static ThreadPool& GetThreadPool() {
        static ThreadPool pool;
        return pool;
    }

    int SetThreadPool(int thread_count, int queue_size);
    int AddTaskToQueue(std::function<void(void*)>, void *args);
    int DestoryThreadPool(int flags);
    int FreeThreadPool();

};

#endif