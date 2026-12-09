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
    
    // 设定数组和队列大小
    ThreadPool& pool = ThreadPool::GetThreadPool();
    pool.queue_size = queue_size;
    pool.threads.reserve(thread_count);

    // 创建线程，工作函数为DoWork
    for (int i = 0; i < thread_count; i++) {
        pthread_t tid;
        int ret = pthread_create(&tid, nullptr, DoWork, nullptr);
        if (ret != 0) {
            return THREADPOOL_THREAD_FALURE;
        }

        pool.threads.push_back(tid);
        pool.thread_count++;
        pool.started_thread++;
    }

    return SUCCESS;
}

/*
    工作函数，不断从任务队列中取任务执行
    如果线程池关闭则退出循环并退出线程
    直接退出无条件break，优雅退出保证任务队列执行完毕
*/
void* ThreadPool::DoWork(void *args)
{
    ThreadPool& pool = ThreadPool::GetThreadPool();
    threadpool_task_t task;

    while (true) {
        pthread_mutex_lock(&pool.lock);

        while (pool.task_count == 0 && !pool.shutdown) {
            pthread_cond_wait(&pool.notify, &pool.lock);
        }

        if (pool.shutdown == immediate_shutdown || (pool.shutdown == graceful_shutdown && pool.task_count == 0)) {
            break;
        }

        task.function = pool.tasks.front().function;
        task.args = pool.tasks.front().args;

        pool.tasks.pop();
        pool.task_count--;

        pthread_mutex_unlock(&pool.lock);

        task.function(task.args);
    }

    pool.started_thread--;

    pthread_mutex_unlock(&pool.lock);
    pthread_exit(nullptr);

    return nullptr;

}

/*
    向任务队列中添加任务
*/
int ThreadPool::AddTaskToQueue(void (*function)(void *), void *args)
{
    int ret = SUCCESS;

    ThreadPool& pool = ThreadPool::GetThreadPool();

    // 先获取锁
    if (pthread_mutex_lock(&pool.lock) != 0) {
        return THREADPOOL_LOCK_FAILURE;
    }

    do {
        // 任务队列满
        if (pool.task_count >= pool.queue_size) {
            ret = THREADPOOL_QUEUE_FULL;
            break;
        }

        // 线程池已关闭
        if (pool.shutdown) {
            ret = THREADPOOL_SHUTDOWN;
            break;
        }

        // 添加任务到队列
        threadpool_task_t task;
        task.function = function;
        task.args = args;
        pool.tasks.push(task);
        pool.task_count++;

        // 条件变量唤醒
        if (pthread_cond_signal(&pool.notify) != 0) {
            // 唤醒失败
            ret = THREADPOOL_INVALID;
            break;
        }

    } while (0);

    // 释放锁
    if (pthread_mutex_unlock(&pool.lock) != 0) {
        ret = THREADPOOL_LOCK_FAILURE;
    }

    return ret;

}

/*
    销毁线程池
    1直接关闭，2优雅关闭
*/
int ThreadPool::DestoryThreadPool(int flags)
{
    int ret = SUCCESS;

    ThreadPool& pool = ThreadPool::GetThreadPool();

    // 获取锁
    if (pthread_mutex_lock(&pool.lock) != 0) {
        ret = THREADPOOL_LOCK_FAILURE;
        return ret;
    }

    do {
        // 设置关闭状态，重复关闭报错
        if (pool.shutdown) {
            ret = THREADPOOL_SHUTDOWN;
            pthread_mutex_unlock(&pool.lock);
            break;
        }
        pool.shutdown = flags;

        // 唤醒所有线程
        ret = pthread_cond_broadcast(&pool.notify);
        ret = pthread_mutex_unlock(&pool.lock);
        if (ret != 0) {
            ret = THREADPOOL_LOCK_FAILURE;
            break;
        }

        // 回收线程
        for (int i = 0; i < pool.thread_count; i++) {
            if (pthread_join(pool.threads[i], nullptr) != 0) {
                ret = THREADPOOL_THREAD_FALURE;
            }
        }

    } while (0);

    return ret;
}
