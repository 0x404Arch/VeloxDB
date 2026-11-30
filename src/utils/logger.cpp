#include "logger.hpp"
#include "time_utils.hpp"

#include <iostream>

namespace utils {

    LogLevel Logger::currentLevel = LogLevel::DEBUG;

    void Logger::setLogLevel(LogLevel level) {
        currentLevel = level;
    }

    void Logger::debug(const std::string& message) {
        log(LogLevel::DEBUG, message);
    }

    void Logger::info(const std::string& message) {
        log(LogLevel::INFO, message);
    }

    void Logger::warning(const std::string& message) {
        log(LogLevel::WARNING, message);
    }

    void Logger::error(const std::string& message) {
        log(LogLevel::ERROR, message);
    }

    void Logger::fatal(const std::string& message) {
        log(LogLevel::FATAL, message);
    }

    void Logger::log(LogLevel level, const std::string& message) {

        if (level < currentLevel)
            return;

        const char* levelName = "";

        switch (level) {
        case LogLevel::DEBUG:
            levelName = "DEBUG";
            break;
        case LogLevel::INFO:
            levelName = "INFO";
            break;
        case LogLevel::WARNING:
            levelName = "WARNING";
            break;
        case LogLevel::ERROR:
            levelName = "ERROR";
            break;
        case LogLevel::FATAL:
            levelName = "FATAL";
            break;
        }

        std::ostream& output = (level >= LogLevel::ERROR) ? std::cerr : std::cout;

        output << "[" << currentTimeString() << "] [" << levelName << "] " << message << '\n';
    }

} // namespace utils
