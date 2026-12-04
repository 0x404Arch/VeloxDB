#include "test_framework.hpp"
#include "utils/time_utils.hpp"

#include <chrono>
#include <ctime>
#include <string>
#include <thread>

TEST_CASE(time_utils_current_timestamp_is_reasonable)
{
    const long long before = static_cast<long long>(std::time(nullptr));
    const long long now = utils::currentTimestamp();
    const long long after = static_cast<long long>(std::time(nullptr));

    CHECK(now >= before);
    CHECK(now <= after);
}

TEST_CASE(time_utils_current_timestamp_ms_is_reasonable)
{
    const long long now_ms = utils::currentTimestampMs();
    const long long now_s = utils::currentTimestamp();

    CHECK(now_ms > 1000000000000LL);

    const long long diff = (now_ms / 1000) - now_s;
    CHECK(diff >= -1 && diff <= 1);
}

TEST_CASE(time_utils_current_time_string_format)
{
    const std::string value = utils::currentTimeString();

    CHECK_EQ(value.size(), static_cast<size_t>(19));
    CHECK_EQ(value[4], '-');
    CHECK_EQ(value[7], '-');
    CHECK_EQ(value[10], ' ');
    CHECK_EQ(value[13], ':');
    CHECK_EQ(value[16], ':');
}

TEST_CASE(time_utils_format_timestamp)
{
    const std::string value = utils::formatTimestamp(1700000000);

    CHECK_EQ(value.size(), static_cast<size_t>(19));
    CHECK_EQ(value[4], '-');
    CHECK_EQ(value[7], '-');
    CHECK_EQ(value[10], ' ');
}

TEST_CASE(time_utils_elapsed_ms)
{
    const auto start = std::chrono::steady_clock::now();
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    const auto end = std::chrono::steady_clock::now();

    const double elapsed = utils::elapsedMs(start, end);

    CHECK(elapsed >= 1.0);
    CHECK(elapsed < 5000.0);
}

TEST_CASE(time_utils_parse_seconds)
{
    int seconds = 0;

    CHECK(utils::parseSeconds("0", seconds));
    CHECK_EQ(seconds, 0);

    CHECK(utils::parseSeconds("42", seconds));
    CHECK_EQ(seconds, 42);

    CHECK(utils::parseSeconds("-10", seconds));
    CHECK_EQ(seconds, -10);

    CHECK(!utils::parseSeconds("12abc", seconds));
    CHECK(!utils::parseSeconds("", seconds));
    CHECK(!utils::parseSeconds(" 12", seconds));
    CHECK(!utils::parseSeconds("999999999999999999999", seconds));
}
