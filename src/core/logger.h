#pragma once

#include <string>
#include <filesystem>

namespace ua
{

// Simple thread-safe file logger. Writes to logs/ua.log relative to the exe.
class Logger
{
public:
    enum class Level { Debug, Info, Warn, Error };

    static Logger& instance();

    void init(const std::filesystem::path& logDir);
    void log(Level level, const std::string& message);

    static void debug(const std::string& m);
    static void info(const std::string& m);
    static void warn(const std::string& m);
    static void error(const std::string& m);

private:
    Logger() = default;
    void write(Level level, const std::string& message);

    std::filesystem::path m_path;
    bool m_ready = false;
};

} // namespace ua
