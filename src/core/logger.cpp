#include "core/logger.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <sstream>
#include <windows.h>

namespace ua
{

Logger& Logger::instance()
{
    static Logger logger;
    return logger;
}

void Logger::init(const std::filesystem::path& logDir)
{
    std::error_code ec;
    std::filesystem::create_directories(logDir, ec);
    m_path = logDir / "ua.log";
    m_ready = true;
}

const char* levelName(Logger::Level level)
{
    switch (level)
    {
        case Logger::Level::Debug: return "DBG";
        case Logger::Level::Info:  return "INF";
        case Logger::Level::Warn:  return "WRN";
        case Logger::Level::Error: return "ERR";
    }
    return "???";
}

void Logger::write(Level level, const std::string& message)
{
    if (!m_ready)
        return;

    static std::mutex s_mutex;
    std::lock_guard<std::mutex> lock(s_mutex);

    const auto now = std::chrono::system_clock::now();
    const auto tt = std::chrono::system_clock::to_time_t(now);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()) % 1000;

    std::tm local{};
    localtime_s(&local, &tt);

    char stamp[64];
    std::snprintf(stamp, sizeof(stamp), "%04d-%02d-%02d %02d:%02d:%02d.%03d",
                  local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
                  local.tm_hour, local.tm_min, local.tm_sec, static_cast<int>(ms.count()));

    std::string line = std::string(stamp) + " [" + levelName(level) + "] " + message + "\n";

    FILE* f = nullptr;
    if (fopen_s(&f, m_path.string().c_str(), "a") == 0 && f)
    {
        fputs(line.c_str(), f);
        fclose(f);
    }

    if (level >= Level::Warn)
    {
        OutputDebugStringA(line.c_str());
    }
}

void Logger::log(Level level, const std::string& message) { instance().write(level, message); }
void Logger::debug(const std::string& m) { instance().write(Level::Debug, m); }
void Logger::info(const std::string& m)  { instance().write(Level::Info, m); }
void Logger::warn(const std::string& m)  { instance().write(Level::Warn, m); }
void Logger::error(const std::string& m) { instance().write(Level::Error, m); }

} // namespace ua
