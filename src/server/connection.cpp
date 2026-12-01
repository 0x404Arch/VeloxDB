#include "protocol/parser.hpp"
#include "server/server.hpp"
#include "store/store.hpp"

#include <algorithm>
#include <iostream>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

// TCP connection is not a string.
// It is a live two-way channel of raw bytes managed by your operating system (OS) & network stack
// between two points
void handle_connection(int client_socket, store* s)
{
    // Ensures connection is closed when function ends - Prevents sockets leak
    close(client_socket);

    // Instead of reading raw bytes manually, wrap the connection in a buffered reader
    // TCP is a stream, not message-based - data may arrive in chunks
    std::string message;
    char buffer[1024];

    // Read data until newline (TCP is a stream, not message-based)
    while (true)
    {
        // TODO: Parse a full RESP command.
        // The parser should read from pending_data and preserve incomplete data

        ssize_t bytes_read = recv(client_socket, buffer, sizeof(buffer), 0);

        if (bytes_read <= 0)
        {
            std::cerr << "Read error or client disconnected\n";
            close(client_socket);
            return;
        }

        for (ssize_t i = 0; i < bytes_read; i++)
        {
            if (buffer[i] == '\n')
            {
                goto message_received; // jump to message_recieved label
            }

            message += buffer[i];
        }
    }

// message_received: is a label in C++.
// It is used with the goto statement to jump to a specific location in the code
message_received:

    // Trim whitespace
    message.erase(message.find_last_not_of(" \t\r\n") + 1);

    // Convert message to uppercase
    std::transform(message.begin(),
                   message.end(),
                   message.begin(),
                   [](unsigned char c) { return std::toupper(c); });

    // Prepare ACK response
    std::string response = "ACK: " + message + "\n";

    // Write response back to client
    ssize_t bytes_sent = send(client_socket, response.c_str(), response.size(), 0);

    if (bytes_sent < 0)
    {
        std::cerr << "Server write error\n";
    }

    // Close connection
    close(client_socket);
}
