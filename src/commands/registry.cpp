#include "commands/registry.hpp"

#include "commands/command.hpp"
#include "persistence/aof.hpp"
#include "protocol/parser.hpp"
#include "protocol/resp.hpp"
#include "store/store.hpp"
#include "utils/string_utils.hpp"

#include <algorithm>
#include <chrono>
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

    // Replayed commands rebuild the store but must not be counted as live
    // traffic (they were already counted when originally executed).
    const bool replaying = persistence::aof_is_replaying();

    if (!replaying)
    {
        s->stats.total_commands_processed.fetch_add(1, std::memory_order_relaxed);
    }

    const auto start = std::chrono::steady_clock::now();

    // Convert command name to uppercase (commands are case-insensitive)
    std::string command_name = utils::toUpper(cmd.second);

    // Find command in the registry
    auto it = registry.find(command_name);

    // if command isn't registered - returns unknown command
    if (it == registry.end())
    {
        if (!replaying)
        {
            s->stats.total_errors.fetch_add(1, std::memory_order_relaxed);
        }

        return resp::error("ERR unknown command");
    }

    // Execute handler
    std::string response = it->second(s, cmd.first->args);

    const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(
                             std::chrono::steady_clock::now() - start)
                             .count();
    const bool failed = !response.empty() && response[0] == '-';

    if (!replaying)
    {
        s->stats.record_command(command_name, elapsed, failed);

        if (failed)
        {
            s->stats.total_errors.fetch_add(1, std::memory_order_relaxed);
        }
    }

    // Log successful write commands to the AOF for crash recovery
    bool is_write = command_name == "SET" || command_name == "DEL" || command_name == "EXPIRE";

    if (is_write && !response.empty() && response[0] != '-')
    {
        if (persistence::aof_append(cmd.first) && !replaying)
        {
            s->stats.aof_commands_written.fetch_add(1, std::memory_order_relaxed);
        }
    }

    return response;
}
