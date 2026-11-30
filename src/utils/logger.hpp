#pragma once

#include <string>

namespace utils {
    enum class LogLevel { DEBUG, INFO, WARNING, ERROR, FATAL };

    class Logger {
    public:
        static void setLogLevel(LogLevel level);

        static void debug(const std::string& message);
        static void info(const std::string& message);
        static void warning(const std::string& message);
        static void error(const std::string& message);
        static void fatal(const std::string& message);

    private:
        static LogLevel currentLevel;

        static void log(LogLevel level, const std::string& message);
    };
}
