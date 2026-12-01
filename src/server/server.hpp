#pragma once

#include "store/store.hpp"

// Handle connection
void handle_connection(int client_socket, store* s);

// TCP Connection
void tcp_server(store* s);