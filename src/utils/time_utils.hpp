#pragma once

#include <chrono>
#include <string>

namespace utils {
    // Get current Unix timestamp in seconds
    long long currentTimestamp();

    // Get current Unix timestamp in milliseconds
    long long currentTimestampMs();

    // Get current time as formatted string, Example: 2026-11-26 17:00:00
    std::string currentTimeString();

    // Format a Unix timestamp
    std::string formatTimestamp(long long timestamp);

    // Get elapsed time in milliseconds
    double elapsedMs(std::chrono::steady_clock::time_point start,
                     std::chrono::steady_clock::time_point end);
    
    // Parse seconds
    bool parseSeconds(const std::string& str, int& seconds);

} // namespace utils
