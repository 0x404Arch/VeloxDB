#include "config/config.hpp"
#include "protocol/resp.hpp"
#include "server/server.hpp"
#include "store/store.hpp"
#include "test_framework.hpp"

#include <arpa/inet.h>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

#if defined(__APPLE__) || defined(__linux__)

namespace
{

    int pick_free_port()
    {
        const int fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0)
        {
            return 0;
        }

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0;

        if (bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0)
        {
            close(fd);
            return 0;
        }

        socklen_t len = sizeof(addr);
        if (getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len) != 0)
        {
            close(fd);
            return 0;
        }

        close(fd);
        return ntohs(addr.sin_port);
    }

    bool set_socket_timeout(int fd, int seconds)
    {
        timeval timeout{};
        timeout.tv_sec = seconds;
        timeout.tv_usec = 0;

        return setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0 &&
               setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) == 0;
    }

    bool connect_to(int port, int& out_fd)
    {
        for (int attempt = 0; attempt < 100; attempt++)
        {
            const int fd = socket(AF_INET, SOCK_STREAM, 0);
            if (fd < 0)
            {
                return false;
            }

            sockaddr_in addr{};
            addr.sin_family = AF_INET;
            addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            addr.sin_port = htons(static_cast<uint16_t>(port));

            if (connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0)
            {
                set_socket_timeout(fd, 2);
                out_fd = fd;
                return true;
            }

            close(fd);
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }

        return false;
    }

    struct server_child
    {
        pid_t pid = -1;

        ~server_child() { stop(); }

        void stop()
        {
            if (pid > 0)
            {
                kill(pid, SIGKILL);
                waitpid(pid, nullptr, 0);
                pid = -1;
            }
        }
    };

    bool start_server(int& port, int& client_fd, server_child& child)
    {
        for (int attempt = 0; attempt < 5; attempt++)
        {
            port = pick_free_port();
            if (port == 0)
            {
                continue;
            }

            const pid_t pid = fork();
            if (pid < 0)
            {
                return false;
            }

            if (pid == 0)
            {
                // Keep the test output clean; the child only serves sockets.
                const int devnull = open("/dev/null", O_WRONLY);
                if (devnull >= 0)
                {
                    dup2(devnull, STDOUT_FILENO);
                    dup2(devnull, STDERR_FILENO);
                    close(devnull);
                }

                store* s = new_store();
                config::Config cfg;
                cfg.port = port;
                cfg.aof_path = "/dev/null";
                cfg.aof_sync = "no";

                tcp_server(s, cfg);
                _exit(0);
            }

            child.pid = pid;

            if (connect_to(port, client_fd))
            {
                return true;
            }

            child.stop();
        }

        return false;
    }

    bool send_all(int fd, const std::string& data)
    {
        size_t sent = 0;

        while (sent < data.size())
        {
            const ssize_t n = send(fd, data.data() + sent, data.size() - sent, 0);
            if (n <= 0)
            {
                return false;
            }
            sent += static_cast<size_t>(n);
        }

        return true;
    }

    bool read_exact(int fd, void* buffer, size_t size)
    {
        size_t received = 0;
        char* out = static_cast<char*>(buffer);

        while (received < size)
        {
            const ssize_t n = recv(fd, out + received, size - received, 0);
            if (n <= 0)
            {
                return false;
            }
            received += static_cast<size_t>(n);
        }

        return true;
    }

    std::string read_crlf_line(int fd)
    {
        std::string line;

        while (true)
        {
            char c = 0;
            if (!read_exact(fd, &c, 1))
            {
                return {};
            }

            if (c == '\r')
            {
                char lf = 0;
                read_exact(fd, &lf, 1);
                break;
            }

            line.push_back(c);
        }

        return line;
    }

    std::string read_reply(int fd)
    {
        char type = 0;
        if (!read_exact(fd, &type, 1))
        {
            return {};
        }

        std::string out(1, type);

        if (type == '+' || type == '-' || type == ':')
        {
            out += read_crlf_line(fd);
            out += "\r\n";
        }
        else if (type == '$')
        {
            const std::string length = read_crlf_line(fd);
            out += length + "\r\n";

            const int n = std::stoi(length);
            if (n >= 0)
            {
                std::string data(static_cast<size_t>(n), '\0');
                read_exact(fd, data.data(), data.size());
                out += data;

                char trailer[2] = {0, 0};
                read_exact(fd, trailer, 2);
                out += "\r\n";
            }
        }
        else if (type == '*')
        {
            const std::string count = read_crlf_line(fd);
            out += count + "\r\n";

            const int n = std::stoi(count);
            for (int i = 0; i < n; i++)
            {
                out += read_reply(fd);
            }
        }

        return out;
    }

    std::string encode_command(const std::vector<std::string>& parts)
    {
        std::vector<std::string> encoded;
        encoded.reserve(parts.size());

        for (const std::string& part : parts)
        {
            encoded.push_back(resp::bulk_string(part));
        }

        return resp::array(encoded);
    }

} // namespace

TEST_CASE(integration_server_serves_commands)
{
    int port = 0;
    int fd = -1;
    server_child child;

    CHECK(start_server(port, fd, child));

    CHECK(send_all(fd, encode_command({"SET", "name", "velox"})));
    CHECK_EQ(read_reply(fd), std::string("+OK\r\n"));

    CHECK(send_all(fd, encode_command({"GET", "name"})));
    CHECK_EQ(read_reply(fd), std::string("$5\r\nvelox\r\n"));

    CHECK(send_all(fd, encode_command({"DEL", "name"})));
    CHECK_EQ(read_reply(fd), std::string(":1\r\n"));

    CHECK(send_all(fd, encode_command({"GET", "name"})));
    CHECK_EQ(read_reply(fd), std::string("$-1\r\n"));

    close(fd);
}

TEST_CASE(integration_server_supports_pipelining)
{
    int port = 0;
    int fd = -1;
    server_child child;

    CHECK(start_server(port, fd, child));

    const std::string pipeline = encode_command({"SET", "a", "1"}) + encode_command({"GET", "a"}) +
                                 encode_command({"TTL", "a"});

    CHECK(send_all(fd, pipeline));

    CHECK_EQ(read_reply(fd), std::string("+OK\r\n"));
    CHECK_EQ(read_reply(fd), std::string("$1\r\n1\r\n"));
    CHECK_EQ(read_reply(fd), std::string(":-1\r\n"));

    close(fd);
}

TEST_CASE(integration_server_handles_partial_commands)
{
    int port = 0;
    int fd = -1;
    server_child child;

    CHECK(start_server(port, fd, child));

    const std::string command = encode_command({"SET", "split", "value"});
    const size_t half = command.size() / 2;

    CHECK(send_all(fd, command.substr(0, half)));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK(send_all(fd, command.substr(half)));

    CHECK_EQ(read_reply(fd), std::string("+OK\r\n"));

    CHECK(send_all(fd, encode_command({"GET", "split"})));
    CHECK_EQ(read_reply(fd), std::string("$5\r\nvalue\r\n"));

    close(fd);
}

TEST_CASE(integration_server_info_command)
{
    int port = 0;
    int fd = -1;
    server_child child;

    CHECK(start_server(port, fd, child));

    CHECK(send_all(fd, encode_command({"INFO"})));
    const std::string reply = read_reply(fd);

    CHECK(reply.rfind("$", 0) == 0);
    CHECK(reply.find("# Server\r\n") != std::string::npos);
    CHECK(reply.find("# Stats\r\n") != std::string::npos);
    CHECK(reply.find("tcp_port:" + std::to_string(port)) != std::string::npos);
    CHECK(reply.find("total_connections_received:1") != std::string::npos);

    close(fd);
}

TEST_CASE(integration_server_unknown_command)
{
    int port = 0;
    int fd = -1;
    server_child child;

    CHECK(start_server(port, fd, child));

    CHECK(send_all(fd, encode_command({"NOPE"})));
    CHECK_EQ(read_reply(fd), std::string("-ERR unknown command\r\n"));

    close(fd);
}

TEST_CASE(integration_server_rejects_malformed_request)
{
    int port = 0;
    int fd = -1;
    server_child child;

    CHECK(start_server(port, fd, child));

    CHECK(send_all(fd, "PING\r\n"));
    CHECK_EQ(read_reply(fd), std::string("-ERR unexpected array\r\n"));

    // The server closes the connection after a protocol error.
    char byte = 0;
    const ssize_t n = recv(fd, &byte, 1, 0);
    CHECK(n <= 0);

    close(fd);
}

#endif // __APPLE__ / __linux__
