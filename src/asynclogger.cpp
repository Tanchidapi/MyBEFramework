#include "asynclogger.h"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

AsyncLogger::AsyncLogger()
    : m_capacityBytes(0),
    m_queuedBytes(0),
    m_droppedLogs(0),
    m_running(false),
    m_stopping(false)
{}

AsyncLogger::~AsyncLogger()
{
    Stop();
}

AsyncLogger& AsyncLogger::GetLogger()
{
    static AsyncLogger logger;
    return logger;
}

bool AsyncLogger::Start(const std::string& filePath, const std::size_t capacityBytes)
{
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_running || capacityBytes == 0)
    {
        return false;
    }

    m_file.open(filePath, std::ios::out | std::ios::app);
    if (!m_file.is_open())
    {
        return false;
    }

    m_capacityBytes = capacityBytes;
    m_queuedBytes = 0;
    m_droppedLogs = 0;
    m_running = true;
    m_stopping = false;

    try
    {
        m_writerThread = std::thread(&AsyncLogger::WriterLoop, this);
    }
    catch (...)
    {
        m_running = false;
        m_file.close();
        return false;
    }

    return true;
}

void AsyncLogger::Stop()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        
        if (!m_running)
        {
            return;
        }

        m_stopping = true;
        m_condition.notify_one();
    }

    if (m_writerThread.joinable())
    {
        m_writerThread.join();
    }

    std::lock_guard<std::mutex> lock(m_mutex);

    m_file.flush();
    m_file.close();

    m_running = false;
    m_stopping = false;

    return;
}

std::string AsyncLogger::FormatLine(LogLevel level, const std::string& message) const
{
    const std::time_t now = std::time(nullptr);

    struct tm timeValue;
    localtime_r(&now, &timeValue);

    std::ostringstream oss;

    oss << std::put_time(&timeValue, "%Y-%m-%d %H:%M:%S")
        << " level=["
        << (level == LogLevel::INFO ? "INFO" : "ERROR")
        << "] thread=[" << std::this_thread::get_id()
        << "] message=\"" << message << "\"";

    return oss.str();
}

bool AsyncLogger::Log(LogLevel level, const std::string& message)
{
    const std::string line = FormatLine(level, message);
    const std::size_t lineBytes = line.size() + 1;

    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_running || m_stopping)
    {
        return false;
    }

    if (lineBytes > m_capacityBytes || m_queuedBytes > m_capacityBytes - lineBytes)
    {
        m_droppedLogs++;
        return true;
    }

    m_queue.push_back(line);
    m_queuedBytes += lineBytes;
    m_condition.notify_one();

    return true;
}

void AsyncLogger::WriterLoop()
{
    for (;;)
    {
        std::deque<std::string> batch;
        std::uint64_t droppedLogs = 0;
        bool shouldStop = false;

        {
            std::unique_lock<std::mutex> lock(m_mutex);
            
            m_condition.wait_for(
                lock, 
                std::chrono::seconds(1),
                [this]() {
                    return m_stopping || !m_queue.empty();
                });

            batch.swap(m_queue);
            m_queuedBytes = 0;

            droppedLogs = m_droppedLogs;
            m_droppedLogs = 0;
                
            shouldStop = m_stopping && batch.empty();
        }

        for (const std::string& line: batch)
        {
            m_file << line << '\n';
        }

        if (droppedLogs != 0)
        {
            m_file << "droppedLogs=" << droppedLogs << '\n';
        }

        m_file.flush();

        if (shouldStop)
        {
            break;
        }
    }
}