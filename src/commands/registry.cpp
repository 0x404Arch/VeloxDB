#include "commands/registry.hpp"

#include "commands/command.hpp"
#include "persistence/aof.hpp"
#include "protocol/parser.hpp"
#include "protocol/resp.hpp"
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
        return resp::error("ERR empty command");
    }

    // Convert command name to uppercase (commands are case-insensitive)
    std::string command_name = cmd.second;
    utils::toUpper(command_name);

    // Find command in the registry
    auto it = registry.find(command_name);

    // if command isn't registered - returns unknown command
    if (it == registry.end())
    {
        return resp::error("ERR unknown command");
    }

    // Execute handler
    std::string response = it->second(s, cmd.first->args);

    // Log successful write commands to the AOF for crash recovery
    bool is_write = command_name == "SET" || command_name == "DEL" || command_name == "EXPIRE";

    if (is_write && !response.empty() && response[0] != '-')
    {
        persistence::aof_append(cmd.first);
    }

    return response;
}
