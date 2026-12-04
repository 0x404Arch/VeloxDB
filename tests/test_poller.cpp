#include "server/poller.hpp"
#include "test_framework.hpp"

#include <memory>
#include <sys/socket.h>
#include <unistd.h>

#if defined(__APPLE__) || defined(__linux__)

TEST_CASE(poller_creates_backend)
{
    std::unique_ptr<Poller> poller = create_poller();
    CHECK(poller != nullptr);
}

TEST_CASE(poller_reports_readable_socket)
{
    std::unique_ptr<Poller> poller = create_poller();
    CHECK(poller != nullptr);

    int fds[2] = {-1, -1};
    CHECK_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, fds), 0);

    CHECK(poller->add(fds[0], POLL_READ));

    const char byte = 'x';
    CHECK_EQ(write(fds[1], &byte, 1), static_cast<ssize_t>(1));

    PollEvent event;
    const int n = poller->wait(&event, 1, 1000);

    CHECK_EQ(n, 1);
    CHECK_EQ(event.fd, fds[0]);
    CHECK((event.events & POLL_READ) != 0);

    char drain = 0;
    CHECK_EQ(read(fds[0], &drain, 1), static_cast<ssize_t>(1));

    CHECK(poller->remove(fds[0]));
    close(fds[0]);
    close(fds[1]);
}

TEST_CASE(poller_reports_writable_socket)
{
    std::unique_ptr<Poller> poller = create_poller();
    CHECK(poller != nullptr);

    int fds[2] = {-1, -1};
    CHECK_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, fds), 0);

    CHECK(poller->add(fds[0], POLL_WRITE));

    PollEvent event;
    const int n = poller->wait(&event, 1, 1000);

    CHECK_EQ(n, 1);
    CHECK_EQ(event.fd, fds[0]);
    CHECK((event.events & POLL_WRITE) != 0);

    CHECK(poller->remove(fds[0]));
    close(fds[0]);
    close(fds[1]);
}

TEST_CASE(poller_wait_timeout_returns_zero)
{
    std::unique_ptr<Poller> poller = create_poller();
    CHECK(poller != nullptr);

    int fds[2] = {-1, -1};
    CHECK_EQ(socketpair(AF_UNIX, SOCK_STREAM, 0, fds), 0);

    CHECK(poller->add(fds[0], POLL_READ));

    PollEvent event;
    const int n = poller->wait(&event, 1, 10);

    CHECK_EQ(n, 0);

    CHECK(poller->remove(fds[0]));
    close(fds[0]);
    close(fds[1]);
}

#endif // __APPLE__ / __linux__
