#include "protocol/resp.hpp"

#include <string>
#include <vector>

namespace resp
{

    namespace
    {
        constexpr const char* kCrlf = "\r\n";
    } // namespace

    std::string simple_string(const std::string& value)
    {
        std::string out;
        out.reserve(value.size() + 3);

        out += '+';
        out += value;
        out += kCrlf;

        return out;
    }

    std::string error(const std::string& message)
    {
        std::string out;
        out.reserve(message.size() + 3);

        out += '-';
        out += message;
        out += kCrlf;

        return out;
    }

    std::string integer(long long value)
    {
        const std::string digits = std::to_string(value);

        std::string out;
        out.reserve(digits.size() + 3);

        out += ':';
        out += digits;
        out += kCrlf;

        return out;
    }

    std::string bulk_string(const std::string& value)
    {
        const std::string length = std::to_string(value.size());

        std::string out;
        out.reserve(length.size() + value.size() + 5);

        out += '$';
        out += length;
        out += kCrlf;
        out += value;
        out += kCrlf;

        return out;
    }

    std::string null_bulk_string()
    {
        return "$-1\r\n";
    }

    std::string array_header(std::size_t count)
    {
        const std::string digits = std::to_string(count);

        std::string out;
        out.reserve(digits.size() + 3);

        out += '*';
        out += digits;
        out += kCrlf;

        return out;
    }

    std::string array(const std::vector<std::string>& encoded_elements)
    {
        std::string out = array_header(encoded_elements.size());

        for (const std::string& element : encoded_elements)
        {
            out += element;
        }

        return out;
    }

} // namespace resp
