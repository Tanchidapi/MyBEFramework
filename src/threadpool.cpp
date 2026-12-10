#include "threadpool.h"

/*
    设置线程池参数
*/
int ThreadPool::SetThreadPool(int thread_count, int queue_size)
{
    // 参数检查
    if (thread_count <= 0 || thread_count > MAX_THREADS || queue_size <= 0 || queue_size > MAX_TASK_QUEUE) {
        return THREADPOOL_INVALID;
    }
    
    std::lock_guard<std::mutex> lock(mutex);
    // 设定数组和队列大小
    if (shutdown != 0)
    {
        return THREADPOOL_SHUTDOWN;
    }

    if (this->thread_count != 0)
    {
        return THREADPOOL_ALREADY_STARTED;
    }

    this->queue_size = queue_size;
    threads.reserve(thread_count);

    // 创建线程，工作函数为DoWork
    for (int i = 0; i < thread_count; i++) {
        threads.emplace_back(std::thread(&ThreadPool::DoWork, this));
        this->thread_count++;
        started_thread++;
    }

    return SUCCESS;
}

/*
    工作函数，不断从任务队列中取任务执行
    如果线程池关闭则退出循环并退出线程
    直接退出无条件break，优雅退出保证任务队列执行完毕
*/
void ThreadPool::DoWork()
{
    threadpool_task_t task;

    while (true) {
        {
            std::unique_lock<std::mutex> lock(mutex);

            notify.wait(lock, [this](){
                return !tasks.empty() || shutdown;
            });

            if (shutdown == immediate_shutdown || (shutdown == graceful_shutdown && task_count == 0)) {
                started_thread--;
                return;
            }

            task.function = tasks.front().function;
            task.args = tasks.front().args;

            tasks.pop();
            task_count--;
        }

        task.function(task.args);
    }
}

/*
    向任务队列中添加任务
*/
int ThreadPool::AddTaskToQueue(std::function<void(void*)> function, void *args)
{
    if (!function)
    {
        return THREADPOOL_INVALID;
    }

    // 先获取锁
    {
        std::unique_lock<std::mutex> lock(mutex);

        // 任务队列满
        if (task_count >= queue_size) {
            return THREADPOOL_QUEUE_FULL;           
        }

        // 线程池已关闭
        if (shutdown) {
            return THREADPOOL_SHUTDOWN;
        }

        // 未启动
        if (thread_count == 0)
        {
            return THREADPOOL_NOT_STARTED;
        }

        // 添加任务到队列
        threadpool_task_t task;
        task.function = function;
        task.args = args;
        tasks.push(task);
        task_count++;

        // 条件变量唤醒
        notify.notify_one();
    }

    return SUCCESS;
}

/*
    销毁线程池
    1直接关闭，2优雅关闭
*/
int ThreadPool::DestoryThreadPool(int flags)
{
    if (flags != immediate_shutdown && flags != graceful_shutdown)
    {
        return THREADPOOL_INVALID;
    }

    // 获取锁
    std::unique_lock<std::mutex> lock(mutex);

    do {
        // 设置关闭状态，重复关闭报错
        if (shutdown) {
            return THREADPOOL_SHUTDOWN;
        }

        if (thread_count == 0)
        {
            return THREADPOOL_NOT_STARTED;
        }

        shutdown = flags;

        // 唤醒所有线程
        lock.unlock();
        notify.notify_all();

        // 回收线程
        for (auto& t: threads) {
            t.join();            
        }

    } while (0);

    return SUCCESS;
}
