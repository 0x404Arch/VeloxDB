#pragma once

#include "commands/command.hpp"
#include "protocol/parser.hpp"
#include "store/store.hpp"

#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

//  handler_func defines the function signature for all command handlers
using handler_func = std::function<std::string(store* s, std::vector<std::string> args)>;

// Registry maps command names to their handlers
inline std::unordered_map<std::string, handler_func> registry = {
    {"GET", get_command_handler},
    {"SET", set_command_handler},
    {"DEL", del_command_handler},
    {"EXPIRE", expiry_command_handler},
    {"TTL", ttl_command_handler},
    {"INFO", info_command_handler},
    {"CLUSTER", cluster_command_handler},
};

// Command handler
std::string handle_command(store* s, std::pair<command*, std::string> cmd);
