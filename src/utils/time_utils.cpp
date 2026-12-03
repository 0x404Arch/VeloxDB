#include "time_utils.hpp"

#include <iomanip>
#include <sstream>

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

    double elapsedMs(std::chrono::steady_clock::time_point start,
                     std::chrono::steady_clock::time_point end) {
        return std::chrono::duration<double, std::milli>(end - start).count();
    }

    // parse seconds
    bool parseSeconds(const std::string& str, int& seconds) {
        size_t pos;

        try {
            seconds = std::stoi(str, &pos);
        } catch (const std::exception&) {
            return false;
        }

        // Reject input like "12abc"
        return pos == str.size();
    }
} // namespace utils
