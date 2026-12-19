#pragma once

#include "store/store.hpp"

#include <string>
#include <vector>

// Get command handler
std::string get_command_handler(store* s, std::vector<std::string> args);

// Set command handler
std::string set_command_handler(store* s, std::vector<std::string> args);

// Del command handler
std::string del_command_handler(store* s, std::vector<std::string> args);

// Expire command handler
std::string expiry_command_handler(store* s, std::vector<std::string> args);

// TTL command handler
std::string ttl_command_handler(store* s, std::vector<std::string> args);

// INFO command handler
std::string info_command_handler(store* s, std::vector<std::string> args);

// CLUSTER command handler (hash slots, slot moves, live resharding)
std::string cluster_command_handler(store* s, std::vector<std::string> args);

