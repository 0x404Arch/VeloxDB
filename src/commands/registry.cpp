#include "commands/registry.hpp"

#include "commands/command.hpp"
#include "protocol/parser.hpp"
#include "store/store.hpp"
#include "utils/string_utils.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

std::string handle_command(store* s, std::pair<command*, std::string> cmd)
{
    // checks whether the incoming command is valid
    if (cmd.first == nullptr || cmd.second.empty())
    {
        return "-ERR empty command\r\n";
    }

    // Convert command name to uppercase (commands are case-insensitive)
    std::string command_name = cmd.second;
    utils::toUpper(command_name);

    // Find command in the registry
    auto it = registry.find(command_name);

    // if command isn't registered - returns unknown command
    if (it == registry.end())
    {
        return "-ERR unknown command\r\n";
    }

    // Execute handler
    return it->second(s, cmd.first->args);
}
