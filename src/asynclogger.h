#ifndef ASYNCLOGGER
#define ASYNCLOGGER

#include <string>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <fstream>

enum class LogLevel
{
    INFO,
    ERROR,
};

class AsyncLogger
{
public:
    static AsyncLogger& GetLogger();

    bool Start(const std::string& filePath, std::size_t capacityBytes = 4 * 1024 * 1024);
    void Stop();

    bool Log(LogLevel level, const std::string& message);

private:
    AsyncLogger();
    ~AsyncLogger();

    AsyncLogger(const AsyncLogger&) = delete;
    AsyncLogger& operator=(const AsyncLogger&) = delete;

    void WriterLoop();
    std::string FormatLine(LogLevel level, const std::string& message) const;

private:
    std::mutex m_mutex;
    std::condition_variable m_condition;
    std::deque<std::string> m_queue;
    
    std::thread m_writerThread;
    std::ofstream m_file;

    std::size_t m_capacityBytes;
    std::size_t m_queuedBytes;
    std::uint64_t m_droppedLogs;

    bool m_running;
    bool m_stopping;
};

#endif