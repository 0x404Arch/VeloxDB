#include "protocol/parser.hpp"

#include <algorithm>
#include <cctype>

std::pair<command*, std::string> parser(const std::string& buffer, size_t& pos)
{
    const size_t start = pos;

    // Read a single CRLF-terminated line from buffer starting at pos.
    // Returns false when the line is incomplete (need more bytes).
    auto read_line = [&](std::string& out) -> bool
    {
        const size_t crlf = buffer.find("\r\n", pos);

        if (crlf == std::string::npos)
        {
            return false;
        }

        out.assign(buffer, pos, crlf - pos);
        pos = crlf + 2;

        return true;
    };

    // Array header: *<count>\r\n
    std::string line;

    if (!read_line(line))
    {
        pos = start;
        return {nullptr, ""};
    }

    if (line.empty() || line[0] != '*')
    {
        pos = start;
        return {nullptr, "unexpected array"};
    }

    int count = 0;
    
    try
    {
        count = std::stoi(line.substr(1));
    }
    catch (...)
    {
        pos = start;
        return {nullptr, "invalid array count"};
    }

    if (count < 0)
    {
        pos = start;
        return {nullptr, "invalid array count"};
    }

    std::vector<std::string> parts;
    parts.reserve(static_cast<size_t>(count));

    for (int i = 0; i < count; i++)
    {
        // Bulk header: $<length>\r\n
        std::string header;
        if (!read_line(header))
        {
            pos = start;
            return {nullptr, ""};
        }

        if (header.empty() || header[0] != '$')
        {
            pos = start;
            return {nullptr, "unexpected bulk string"};
        }

        int length = 0;
        try
        {
            length = std::stoi(header.substr(1));
        }
        catch (...)
        {
            pos = start;
            return {nullptr, "invalid bulk string length"};
        }

        if (length < 0)
        {
            pos = start;
            return {nullptr, "invalid bulk string length"};
        }

        const size_t needed = static_cast<size_t>(length) + 2; // value + \r\n
        if (buffer.size() - pos < needed)
        {
            pos = start;
            return {nullptr, ""}; // incomplete
        }

        std::string value(buffer, pos, static_cast<size_t>(length));
        pos += needed;
        parts.push_back(std::move(value));
    }

    if (parts.empty())
    {
        pos = start;
        return {nullptr, "empty command"};
    }

    // Uppercase the command name (commands are case-insensitive)
    std::transform(parts[0].begin(),
                   parts[0].end(),
                   parts[0].begin(),
                   [](unsigned char c) { return std::toupper(c); });

    command* cmd = new command{parts[0], std::vector<std::string>(parts.begin() + 1, parts.end())};
    return {cmd, ""};
}
