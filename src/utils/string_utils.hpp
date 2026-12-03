#pragma once

#include <string>
#include <vector>

namespace utils
{
    // Remove whitespace from both ends
    std::string trim(const std::string& str);

    // Convert string to lowercase
    std::string toLower(const std::string& str);

    // Convert string to uppercase
    std::string toUpper(const std::string& str);

    // Converts a string into a vector of bytes
    std::vector<std::byte> stringToBytes(const std::string& str);

    // Converts a vector of bytes back into a string
    std::string bytesToString(const std::vector<std::byte>& bytes);
} // namespace utils
