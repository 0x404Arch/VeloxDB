#include "logger.hpp"

#include "time_utils.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <string>

namespace utils
{

    namespace
    {

        // Default to INFO so per-connection debug chatter stays quiet, while
        // still allowing verbose output with LOG_LEVEL=debug.
        LogLevel level_from_env()
        {
            const char* env = std::getenv("LOG_LEVEL");

            if (env == nullptr)
            {
                return LogLevel::INFO;
            }

            std::string value(env);

            std::transform(value.begin(),
                           value.end(),
                           value.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

            if (value == "debug")
            {
                return LogLevel::DEBUG;
            }
            if (value == "warning" || value == "warn")
            {
                return LogLevel::WARNING;
            }
            if (value == "error")
            {
                return LogLevel::ERROR;
            }
            if (value == "fatal")
            {
                return LogLevel::FATAL;
            }

            return LogLevel::INFO;
        }

    } // namespace

    LogLevel Logger::currentLevel = level_from_env();

    void Logger::setLogLevel(LogLevel level)
    {
        currentLevel = level;
    }

    void Logger::debug(const std::string& message)
    {
        log(LogLevel::DEBUG, message);
    }

    void Logger::info(const std::string& message)
    {
        log(LogLevel::INFO, message);
    }

    void Logger::warning(const std::string& message)
    {
        log(LogLevel::WARNING, message);
    }

    void Logger::error(const std::string& message)
    {
        log(LogLevel::ERROR, message);
    }

    void Logger::fatal(const std::string& message)
    {
        log(LogLevel::FATAL, message);
    }

    void Logger::log(LogLevel level, const std::string& message)
    {

        if (level < currentLevel)
            return;

        const char* levelName = "";

        switch (level)
        {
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

        output << "[" << currentTimeString() << "] [" << levelName << "] " << message << '\n'
               << std::flush;
    }

} // namespace utils
