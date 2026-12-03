#include "string_utils.hpp"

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

    std::vector<std::byte> stringToBytes(const std::string& str) {
        std::vector<std::byte> bytes;

        for (char c : str) {
            bytes.push_back(static_cast<std::byte>(c));
        }

        return bytes;
    }

    std::string bytesToString(const std::vector<std::byte>& bytes) {
        std::string str;

        for (std::byte b : bytes) {
            str.push_back(static_cast<char>(b));
        }

        return str;
    }

} // namespace utils
