#include "string_utils.hpp"

#include <string>

namespace utils {
    std::string trim(const std::string& str) {
        size_t start = str.find_first_not_of(" \t\n\r");

        if (start == std::string::npos)
            return "";

        size_t end = str.find_last_not_of(" \t\n\r");

        return str.substr(start, end - start + 1);
    }

    std::string toLower(const std::string& str) {
        std::string result = str;

        std::transform(result.begin(), result.end(), result.begin(),
                       [](unsigned char c) { return std::tolower(c); });

        return result;
    }

    std::string toUpper(const std::string& str) {
        std::string result = str;

        std::transform(result.begin(), result.end(), result.begin(),
                       [](unsigned char c) { return std::toupper(c); });

        return result;
    }

} // namespace utils
