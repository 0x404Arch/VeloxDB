#include "time_utils.hpp"

#include <charconv>
#include <iomanip>
#include <sstream>
#include <system_error>

namespace utils {
    long long currentTimestamp() {
        return std::chrono::duration_cast<std::chrono::seconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
    }

    long long currentTimestampMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::system_clock::now().time_since_epoch())
            .count();
    }

    std::string currentTimeString() {
        std::time_t now = std::time(nullptr);

        std::tm tm{};

        #ifdef _WIN32
                localtime_s(&tm, &now);
        #else
                localtime_r(&now, &tm);
        #endif

        std::ostringstream oss;

        oss << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");

        return oss.str();
    }

    std::string formatTimestamp(long long timestamp) {
        std::time_t time = static_cast<std::time_t>(timestamp);

        std::tm tm{};

        #ifdef _WIN32
                localtime_s(&tm, &time);
        #else
                localtime_r(&time, &tm);
        #endif

        std::ostringstream oss;

        oss << std::put_time(&tm, "%Y-%m-%d %H:%M:%S");

        return oss.str();
    }

    double elapsedMs(std::chrono::steady_clock::time_point start,
                     std::chrono::steady_clock::time_point end) {
        return std::chrono::duration<double, std::milli>(end - start).count();
    }

    // parse seconds
    bool parseSeconds(const std::string& str, int& seconds) {
        if (str.empty()) {
            return false;
        }

        int value = 0;
        const char* begin = str.data();
        const char* end = begin + str.size();

        const auto result = std::from_chars(begin, end, value);

        if (result.ec != std::errc() || result.ptr != end) {
            return false;
        }

        seconds = value;
        return true;
    }
} // namespace utils
