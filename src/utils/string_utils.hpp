#pragma once

#include <string>

namespace utils
{
    // Remove whitespace from both ends
    std::string trim(const std::string& str);

    // Convert string to lowercase
    std::string toLower(const std::string& str);

    // Convert string to uppercase
    std::string toUpper(const std::string& str);
} // namespace utils
