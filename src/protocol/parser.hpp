#pragma once

#include <string>
#include <utility>
#include <vector>

struct command
{
    std::string name;
    std::vector<std::string> args;
};

// Pure, incremental RESP parser over a byte buffer. 
// It knows nothing about I/O or sockets.
std::pair<command*, std::string> parser(const std::string& buffer, size_t& pos);
