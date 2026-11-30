#include "protocol/parser.hpp"

#include <iostream>
#include <string>
#include <utility>
#include <vector>

// RESP Parser
// Parser reads a RESP array of bulk strings and returns a Command
std::pair<command*, std::string> parser(std::istream& reader)
{
    // Read array header (*3)
    std::string line;

    if (!std::getline(reader, line))
    {
        return {nullptr, "failed to read array header"};
    }

    if (line.empty() || line[0] != '*')
    {
        return {nullptr, "unexpected array"};
    }

    // Parse array count
    int count;

    try
    {
        count = std::stoi(line.substr(1));
    }
    catch (...) // ... - catch-all exception handler,  it catches exceptions of any type
    {
        return {nullptr, "invalid array count"};
    }

    if (count < 0)
    {
        return {nullptr, "invalid array count"};
    }

    std::vector<std::string> parts;
    parts.reserve(count);

    for (int i = 0; i < count; i++)
    {
        // Read bulk string header ($3)
        if (!std::getline(reader, line))
            return {nullptr, "failed to read bulk string header"};

        if (line.empty() || line[0] != '$')
            return {nullptr, "unexpected bulk string"};

        // Parse bulk string length
        int length;

        try
        {
            length = std::stoi(line.substr(1));
        }
        catch (...)
        {
            return {nullptr, "invalid bulk string length"};
        }

        if (length < 0)
            return {nullptr, "invalid bulk string length"};

        // Read value + CRLF
        std::string value(length + 2, '\0');

        if (!reader.read(&value[0], length + 2))
            return {nullptr, "failed to read bulk string"};

        // Extract actual value (excluding CRLF)
        value.resize(length);

        parts.push_back(std::move(value));
    }

    if (parts.empty())
        return {nullptr, "empty command"};

    // Convert command name to uppercase
    std::transform(parts[0].begin(),
                   parts[0].end(),
                   parts[0].begin(),
                   [](unsigned char c) { return std::toupper(c); });

    command* cmd = new command{parts[0], std::vector<std::string>(parts.begin() + 1, parts.end())};

    return {cmd, ""};
}
