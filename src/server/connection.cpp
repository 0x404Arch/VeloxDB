#include "protocol/parser.hpp"
#include "server/server.hpp"
#include "store/store.hpp"
#include "utils/logger.hpp"

#include <sstream>
#include <string>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>

// Forward declaration: handle_command dispatches a parsed RESP command to the
// registered handler (GET/SET/DEL) and returns a RESP-formatted reply.
// Defined in src/commands/registry.cpp (not included here to avoid ODR issues
// with the global `registry` map).
std::string handle_command(store* s, std::pair<command*, std::string> cmd);

// TCP connection is not a string.
// It is a live two-way channel of raw bytes managed by your operating system (OS) & network stack
// between two points
void handle_connection(int client_socket, store* s)
{
    // pending_data holds bytes received but not yet consumed by the RESP parser.
    // TCP is a stream, not message-based - data may arrive in chunks, so a single
    // recv may contain half a command, one command, or several commands back-to-back.
    // We buffer across recv calls and preserve incomplete data.
    std::string pending_data;
    char buffer[1024];

    while (true)
    {
        // Try to parse a complete RESP command from the buffered data.
        std::istringstream reader(pending_data);
        std::pair<command*, std::string> cmd = parser(reader);

        // A full command was parsed: execute it and write the response back.
        if (cmd.first != nullptr)
        {
            // Execute command
            std::string response = handle_command(s, cmd);

            // write back to the client
            ssize_t bytes_sent = send(client_socket, response.c_str(), response.size(), 0);

            if (bytes_sent < 0)
            {
                utils::Logger::error("Server write error");
                delete cmd.first;
                close(client_socket);
                return;
            }

            // Erase only the bytes the parser consumed, keeping any trailing
            // (partial or pipelined) data buffered for the next command.
            std::streampos pos = reader.tellg();
            size_t consumed = 0;
            if (pos != std::streampos(-1))
            {
                consumed = static_cast<size_t>(pos);
                if (consumed > pending_data.size())
                    consumed = pending_data.size();
            }
            else
            {
                consumed = pending_data.size();
            }
            pending_data.erase(0, consumed);

            delete cmd.first;
            continue; // parse the next command (supports pipelining)
        }

        // No complete command yet. The parser either ran out of data mid-command
        // (incomplete, tellg is invalid) or hit a protocol error.
        bool incomplete = (reader.tellg() == std::streampos(-1));

        if (!incomplete)
        {
            // Protocol error: optionally send an error message, then close.
            if (!cmd.second.empty())
            {
                std::string error_response = "-ERR " + cmd.second + "\r\n";
                send(client_socket, error_response.c_str(), error_response.size(), 0);
            }
            close(client_socket);
            return;
        }

        // Need more data: read from the socket.
        ssize_t bytes_read = recv(client_socket, buffer, sizeof(buffer), 0);

        if (bytes_read <= 0)
        {
            utils::Logger::error("Read error or client disconnected");
            close(client_socket);
            return;
        }

        for (ssize_t i = 0; i < bytes_read; i++)
        {
            pending_data += buffer[i];
        }
    }
}
