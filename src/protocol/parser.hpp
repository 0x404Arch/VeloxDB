#pragma once

#include <string>
#include <utility>
#include <vector>

struct command
{
    std::string name;
    std::vector<std::string> args;
};

// RESP Parser
std::pair<command*, std::string> parser(std::istream& reader);
