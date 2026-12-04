#include "test_framework.hpp"
#include "utils/logger.hpp"

#include <iostream>
#include <sstream>
#include <string>

namespace
{

    struct stream_capture
    {
        stream_capture()
            : old_out(std::cout.rdbuf(out.rdbuf())), old_err(std::cerr.rdbuf(err.rdbuf()))
        {
        }

        ~stream_capture()
        {
            std::cout.rdbuf(old_out);
            std::cerr.rdbuf(old_err);
        }

        std::ostringstream out;
        std::ostringstream err;
        std::streambuf* old_out;
        std::streambuf* old_err;
    };

} // namespace

TEST_CASE(logger_emits_messages_at_or_above_level)
{
    utils::Logger::setLogLevel(utils::LogLevel::DEBUG);

    std::string out;
    std::string err;

    {
        stream_capture capture;

        utils::Logger::debug("debug message");
        utils::Logger::info("info message");
        utils::Logger::warning("warning message");
        utils::Logger::error("error message");

        out = capture.out.str();
        err = capture.err.str();
    }

    CHECK(out.find("[DEBUG] debug message") != std::string::npos);
    CHECK(out.find("[INFO] info message") != std::string::npos);
    CHECK(out.find("[WARNING] warning message") != std::string::npos);
    CHECK(err.find("[ERROR] error message") != std::string::npos);

    utils::Logger::setLogLevel(utils::LogLevel::INFO);
}

TEST_CASE(logger_filters_below_current_level)
{
    utils::Logger::setLogLevel(utils::LogLevel::ERROR);

    std::string out;
    std::string err;

    {
        stream_capture capture;

        utils::Logger::debug("hidden debug");
        utils::Logger::info("hidden info");
        utils::Logger::warning("hidden warning");
        utils::Logger::error("visible error");

        out = capture.out.str();
        err = capture.err.str();
    }

    CHECK(out.empty());
    CHECK(err.find("visible error") != std::string::npos);
    CHECK(err.find("hidden") == std::string::npos);

    utils::Logger::setLogLevel(utils::LogLevel::INFO);
}

TEST_CASE(logger_fatal_goes_to_stderr)
{
    utils::Logger::setLogLevel(utils::LogLevel::FATAL);

    std::string out;
    std::string err;

    {
        stream_capture capture;

        utils::Logger::fatal("fatal message");

        out = capture.out.str();
        err = capture.err.str();
    }

    CHECK(out.empty());
    CHECK(err.find("[FATAL] fatal message") != std::string::npos);

    utils::Logger::setLogLevel(utils::LogLevel::INFO);
}
