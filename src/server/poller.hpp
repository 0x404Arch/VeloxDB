#pragma once

#include <cstdint>
#include <memory>

// Platform-agnostic poller interface.
// The epoll loop drives everything through this interface so the same
// tcp_server code compiles on Linux (epoll) and macOS (kqueue).

enum PollFlags : uint32_t
{
    POLL_READ = 1 << 0,  // fd is readable
    POLL_WRITE = 1 << 1, // fd is writable
};

struct PollEvent
{
    int fd = -1;
    uint32_t events = 0;
};

class Poller
{
public:
    virtual ~Poller() = default;

    // Register fd for the given events
    virtual bool add(int fd, uint32_t events) = 0;

    // Change the events fd is monitored for
    virtual bool modify(int fd, uint32_t events) = 0;

    // Stop monitoring fd
    virtual bool remove(int fd) = 0;

    // Wait for events. Returns number of filled events, or -1 on error.
    // timeout_ms < 0 means block indefinitely.
    virtual int wait(PollEvent* events, int max_events, int timeout_ms) = 0;
};

// Create the platform-specific poller (epoll on Linux, kqueue on macOS)
std::unique_ptr<Poller> create_poller();
