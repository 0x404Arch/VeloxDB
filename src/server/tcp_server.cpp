#include "server/server.hpp"
#include "commands/registry.hpp"
#include "protocol/parser.hpp"
#include "server/poller.hpp"
#include "store/store.hpp"
#include "utils/logger.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <memory>
#include <unordered_map>
#include <utility>

namespace {

void set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);

    if (flags < 0)
    {
        return;
    }

    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

} // namespace

void tcp_server(store* s)
{
    // Create TCP socket
    int server_socket = socket(AF_INET, SOCK_STREAM, 0);

    if (server_socket < 0)
    {
        utils::Logger::error("Error creating socket");
        return;
    }

    int opt = 1;

    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // Non-blocking so accept()/recv()/send() never block the single thread
    set_nonblocking(server_socket);

    // Configure server address
    // Port 6379 is the default TCP port that the Redis server listens on for incoming connections
    // from clients
    sockaddr_in server_addr{};

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(6379);
    server_addr.sin_addr.s_addr = INADDR_ANY;

    // Bind socket to port 6379
    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0)
    {
        utils::Logger::error("Error binding socket");
        close(server_socket);
        return;
    }

    // Start listening for incoming connections
    if (listen(server_socket, 128) < 0)
    {
        utils::Logger::error("Error listening");
        close(server_socket);
        
        return;
    }

    utils::Logger::info("Server started on :6379 (poll)");

    // Platform poller (epoll on Linux, kqueue on macOS)
    std::unique_ptr<Poller> poller = create_poller();
    if (!poller)
    {
        utils::Logger::error("No poller backend for this platform");
        close(server_socket);

        return;
    }

    poller->add(server_socket, POLL_READ);

    // Per-connection state keyed by client socket fd
    std::unordered_map<int, connection> conns;
    PollEvent events[64];

    // Single-threaded event loop
    while (true)
    {
        int nfds = poller->wait(events, 64, -1);
        
        if (nfds < 0)
        {
            utils::Logger::error("Error waiting on poller");
            break;
        }

        for (int i = 0; i < nfds; i++)
        {
            int fd = events[i].fd;
            uint32_t ev = events[i].events;

            // New connection on the listening socket
            if (fd == server_socket)
            {
                while (true)
                {
                    int client_fd = accept(server_socket, nullptr, nullptr);

                    if (client_fd < 0)
                    {
                        if (errno == EAGAIN || errno == EWOULDBLOCK)
                        {
                            break;
                        }
                        if (errno == EINTR)
                        {
                            continue;
                        }
                        utils::Logger::error("Error accepting connection");

                        break;
                    }

                    set_nonblocking(client_fd);

                    connection c;
                    c.fd = client_fd;
                    conns.emplace(client_fd, std::move(c));
                    poller->add(client_fd, POLL_READ);
                }

                continue;
            }

            auto it = conns.find(fd);

            if (it == conns.end())
            {
                continue;
            }

            connection& c = it->second;

            // Readable: read bytes into inbuf, then drive the pure parser
            if (ev & POLL_READ)
            {
                char buffer[4096];

                while (true)
                {
                    ssize_t bytes_read = recv(fd, buffer, sizeof(buffer), 0);
                    if (bytes_read > 0)
                    {
                        c.inbuf.append(buffer, static_cast<size_t>(bytes_read));
                        continue;
                    }
                    if (bytes_read == 0)
                    {
                        // Client disconnected
                        c.closed = true;
                        break;
                    }
                    if (errno == EAGAIN || errno == EWOULDBLOCK)
                    {
                        break;
                    }
                    if (errno == EINTR)
                    {
                        continue;
                    }
                    utils::Logger::error("Read error or client disconnected");
                    c.closed = true;
                    
                    break;
                }

                // Drive the pure, incremental RESP parser over the buffered bytes.
                // Supports pipelining: parse as many complete commands as are buffered.
                while (!c.closed)
                {
                    size_t pos = 0;
                    auto [cmd, err] = parser(c.inbuf, pos);

                    if (cmd == nullptr)
                    {
                        if (!err.empty())
                        {
                            // Protocol error: queue an error response and close after drain
                            c.outbuf += "-ERR " + err + "\r\n";
                            c.closed = true;
                        }
                        break; // incomplete (wait for more bytes) or done
                    }

                    // Execute the command and queue the RESP response
                    c.outbuf += handle_command(s, std::pair<command*, std::string>{cmd, cmd->name});
                    delete cmd;

                    // Erase consumed bytes from the inbound buffer
                    c.inbuf.erase(0, pos);
                }

                if (!c.outbuf.empty())
                {
                    poller->modify(fd, POLL_READ | POLL_WRITE);
                }
            }

            // Writable: drain the outbound buffer
            if ((ev & POLL_WRITE) && !c.outbuf.empty())
            {
                while (c.out_written < c.outbuf.size())
                {
                    ssize_t bytes_sent = send(fd,
                                              c.outbuf.c_str() + c.out_written,
                                              c.outbuf.size() - c.out_written,
                                              0);
                    if (bytes_sent > 0)
                    {
                        c.out_written += static_cast<size_t>(bytes_sent);
                        continue;
                    }
                    if (bytes_sent == 0)
                    {
                        break;
                    }
                    if (errno == EAGAIN || errno == EWOULDBLOCK)
                    {
                        break;
                    }
                    if (errno == EINTR)
                    {
                        continue;
                    }
                    utils::Logger::error("Server write error");
                    c.closed = true;
                    break;
                }

                if (c.out_written >= c.outbuf.size())
                {
                    // Outbound buffer fully drained
                    c.outbuf.clear();
                    c.out_written = 0;

                    if (c.closed)
                    {
                        poller->remove(fd);
                        close(fd);
                        conns.erase(it);
                        continue;
                    }

                    // Go back to read-only monitoring
                    poller->modify(fd, POLL_READ);
                }
            }
        }
    }

    close(server_socket);
}
