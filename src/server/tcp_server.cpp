#include "commands/registry.hpp"
#include "config/config.hpp"
#include "protocol/parser.hpp"
#include "protocol/resp.hpp"
#include "server/poller.hpp"
#include "server/server.hpp"
#include "store/store.hpp"
#include "utils/logger.hpp"

#include <arpa/inet.h>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <unordered_map>
#include <utility>

namespace
{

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

void tcp_server(store* s, const config::Config& cfg)
{
    // Writing to a socket whose peer has gone away raises SIGPIPE, whose
    // default action is to terminate the process. We want send() to return
    // EPIPE and handle it as a normal disconnect instead.
    std::signal(SIGPIPE, SIG_IGN);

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
    // Port defaults to 6379 (the standard Redis port) and can be overridden
    // with the PORT environment variable.
    sockaddr_in server_addr{};

    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(static_cast<uint16_t>(cfg.port));
    server_addr.sin_addr.s_addr = INADDR_ANY;

    // Bind socket to the configured port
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

    utils::Logger::info("Server started on :" + std::to_string(cfg.port) + " (poll)");

    // Expose the actual listening port through INFO.
    s->stats.tcp_port.store(cfg.port, std::memory_order_relaxed);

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
                        s->stats.rejected_connections.fetch_add(1, std::memory_order_relaxed);

                        break;
                    }

                    set_nonblocking(client_fd);

                    connection c;
                    c.fd = client_fd;
                    conns.emplace(client_fd, std::move(c));
                    poller->add(client_fd, POLL_READ);

                    s->stats.total_connections_received.fetch_add(1, std::memory_order_relaxed);
                    s->stats.connected_clients.fetch_add(1, std::memory_order_relaxed);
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
                bool peer_eof = false;

                while (true)
                {
                    ssize_t bytes_read = recv(fd, buffer, sizeof(buffer), 0);
                    if (bytes_read > 0)
                    {
                        c.inbuf.append(buffer, static_cast<size_t>(bytes_read));
                        s->stats.total_net_input_bytes.fetch_add(static_cast<long long>(bytes_read),
                                                                 std::memory_order_relaxed);
                        continue;
                    }
                    if (bytes_read == 0)
                    {
                        // Peer performed a graceful shutdown (FIN). We can still
                        // execute commands already buffered and send their replies.
                        peer_eof = true;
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

                    // A reset/abort is routine client churn, not a server fault.
                    if (errno == ECONNRESET || errno == ECONNABORTED)
                    {
                        utils::Logger::debug(std::string("Client reset connection: ") +
                                             std::strerror(errno));
                    }
                    else
                    {
                        utils::Logger::error(std::string("Read error: ") + std::strerror(errno));
                    }

                    c.closed = true;

                    // The peer is gone, so pending replies cannot be delivered.
                    c.outbuf.clear();
                    c.out_written = 0;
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
                            c.outbuf += resp::error("ERR " + err);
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

                if (peer_eof)
                {
                    // No more input will arrive; flush queued replies then close.
                    c.closed = true;
                }
            }

            // Writable: drain the outbound buffer
            if ((ev & POLL_WRITE) && !c.outbuf.empty())
            {
                while (c.out_written < c.outbuf.size())
                {
                    ssize_t bytes_sent = send(
                        fd, c.outbuf.c_str() + c.out_written, c.outbuf.size() - c.out_written, 0);
                    if (bytes_sent > 0)
                    {
                        c.out_written += static_cast<size_t>(bytes_sent);
                        s->stats.total_net_output_bytes.fetch_add(
                            static_cast<long long>(bytes_sent), std::memory_order_relaxed);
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

                    if (errno == EPIPE || errno == ECONNRESET)
                    {
                        utils::Logger::debug(std::string("Client went away while writing: ") +
                                             std::strerror(errno));
                    }
                    else
                    {
                        utils::Logger::error(std::string("Write error: ") + std::strerror(errno));
                    }

                    // Stop retrying a dead socket; otherwise POLL_WRITE keeps
                    // firing and this loop spins forever.
                    c.closed = true;
                    c.outbuf.clear();
                    c.out_written = 0;
                    break;
                }

                if (c.out_written >= c.outbuf.size())
                {
                    // Outbound buffer fully drained
                    c.outbuf.clear();
                    c.out_written = 0;
                }
            }

            // Single teardown point: once the peer is gone and nothing is left
            // to send, unregister and release the socket exactly once. This
            // also covers clean disconnects, which previously leaked the fd and
            // left kqueue spinning on a permanent EOF.
            if (c.closed)
            {
                if (c.out_written >= c.outbuf.size())
                {
                    poller->remove(fd);
                    close(fd);
                    conns.erase(it);
                    s->stats.connected_clients.fetch_sub(1, std::memory_order_relaxed);
                    continue;
                }

                // Half-closed peer: stop watching for reads, just flush the reply.
                poller->modify(fd, POLL_WRITE);
                continue;
            }

            // Keep the socket writable while responses are pending; once the
            // outbound buffer is empty, stop watching for writability.
            if (!c.outbuf.empty())
            {
                poller->modify(fd, POLL_READ | POLL_WRITE);
            }
            else if (ev & POLL_WRITE)
            {
                poller->modify(fd, POLL_READ);
            }
        }
    }

    close(server_socket);
}
