#include "server/server.hpp"
#include "store/store.hpp"
#include "utils/logger.hpp"

#include <arpa/inet.h>
#include <atomic>
#include <netinet/in.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

void tcp_server(store* s)
{
    // Create TCP socket
    int server_socket = socket(AF_INET, SOCK_STREAM, 0);

    if (server_socket < 0)
    {
        utils::Logger::error("Error creating socket");
        return;
    }

    // Configure server address
    // Port 6379 is the default TCP port that the Redis server listens on for incoming connections
    // from clients
    sockaddr_in server_addr{};

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(6379);
    server_addr.sin_addr.s_addr = INADDR_ANY;

    // Bind socket to port 8080
    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0)
    {

        utils::Logger::error("Error binding socket");
        close(server_socket);
        return;
    }

    // Start listening for incoming connections
    if (listen(server_socket, 10) < 0)
    {

        utils::Logger::error("Error listening");
        close(server_socket);
        return;
    }

    utils::Logger::info("Server started on :6379");

    std::atomic<bool> running{true};

    // Infinite loop: accepting connections
    while (running)
    {

        int client_socket = accept(server_socket, nullptr, nullptr);

        if (client_socket < 0)
        {
            if (!running)
                break;

            utils::Logger::error("Error accepting connection");
            continue;
        }

        std::thread(handle_connection, client_socket, s).detach();
    }

    close(server_socket);
}
