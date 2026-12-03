#include "poller.hpp"

#include <errno.h>
#include <unistd.h>

// ---------------------------------------------------------------------------
// Linux: epoll backend
// ---------------------------------------------------------------------------
#ifdef __linux__

#include <sys/epoll.h>

class EpollPoller : public Poller
{
public:
    EpollPoller()
    {
        epfd_ = epoll_create1(0);
    }

    ~EpollPoller()
    {
        if (epfd_ >= 0)
        {
            close(epfd_);
        }
    }

    bool add(int fd, uint32_t events) override
    {
        struct epoll_event ev{};
        ev.events = to_epoll(events);
        ev.data.fd = fd;
        return epoll_ctl(epfd_, EPOLL_CTL_ADD, fd, &ev) == 0;
    }

    bool modify(int fd, uint32_t events) override
    {
        struct epoll_event ev{};
        ev.events = to_epoll(events);
        ev.data.fd = fd;
        return epoll_ctl(epfd_, EPOLL_CTL_MOD, fd, &ev) == 0;
    }

    bool remove(int fd) override
    {
        return epoll_ctl(epfd_, EPOLL_CTL_DEL, fd, nullptr) == 0;
    }

    int wait(PollEvent* events, int max_events, int timeout_ms) override
    {
        struct epoll_event evs[64];
        int n = epoll_wait(epfd_, evs, max_events, timeout_ms);
        if (n < 0)
        {
            if (errno == EINTR)
            {
                return 0;
            }
            return -1;
        }

        int count = 0;
        for (int i = 0; i < n && count < max_events; i++)
        {
            events[count].fd = evs[i].data.fd;
            events[count].events = from_epoll(evs[i].events);
            count++;
        }
        return count;
    }

private:
    int epfd_ = -1;

    static uint32_t to_epoll(uint32_t events)
    {
        uint32_t e = 0;
        if (events & POLL_READ)
        {
            e |= EPOLLIN;
        }
        if (events & POLL_WRITE)
        {
            e |= EPOLLOUT;
        }
        return e;
    }

    static uint32_t from_epoll(uint32_t events)
    {
        uint32_t e = 0;
        if (events & EPOLLIN)
        {
            e |= POLL_READ;
        }
        if (events & EPOLLOUT)
        {
            e |= POLL_WRITE;
        }
        return e;
    }
};

// ---------------------------------------------------------------------------
// macOS: kqueue backend
// ---------------------------------------------------------------------------
#elif defined(__APPLE__)

#include <sys/event.h>
#include <sys/time.h>
#include <unordered_map>

class KqueuePoller : public Poller
{
public:
    KqueuePoller()
    {
        kq_ = kqueue();
    }

    ~KqueuePoller()
    {
        if (kq_ >= 0)
        {
            close(kq_);
        }
    }

    bool add(int fd, uint32_t events) override
    {
        registered_[fd] = events;
        return register_filters(fd, events);
    }

    bool modify(int fd, uint32_t events) override
    {
        auto it = registered_.find(fd);
        if (it != registered_.end())
        {
            remove_filters(fd, it->second);
        }
        registered_[fd] = events;
        return register_filters(fd, events);
    }

    bool remove(int fd) override
    {
        auto it = registered_.find(fd);
        if (it != registered_.end())
        {
            remove_filters(fd, it->second);
            registered_.erase(it);
        }
        return true;
    }

    int wait(PollEvent* events, int max_events, int timeout_ms) override
    {
        struct timespec ts{};
        const struct timespec* timeout = nullptr;
        if (timeout_ms >= 0)
        {
            ts.tv_sec = timeout_ms / 1000;
            ts.tv_nsec = (timeout_ms % 1000) * 1000000;
            timeout = &ts;
        }

        struct kevent out[64];
        int n = kevent(kq_, nullptr, 0, out, max_events, timeout);
        if (n < 0)
        {
            if (errno == EINTR)
            {
                return 0;
            }
            return -1;
        }

        int count = 0;
        for (int i = 0; i < n && count < max_events; i++)
        {
            events[count].fd = static_cast<int>(out[i].ident);
            events[count].events = 0;
            if (out[i].filter == EVFILT_READ)
            {
                events[count].events |= POLL_READ;
            }
            if (out[i].filter == EVFILT_WRITE)
            {
                events[count].events |= POLL_WRITE;
            }
            count++;
        }
        return count;
    }

private:
    int kq_ = -1;
    std::unordered_map<int, uint32_t> registered_; // fd -> currently registered events

    bool register_filters(int fd, uint32_t events)
    {
        struct kevent kev[2];
        int n = 0;
        if (events & POLL_READ)
        {
            EV_SET(&kev[n++], fd, EVFILT_READ, EV_ADD | EV_ENABLE, 0, 0, nullptr);
        }
        if (events & POLL_WRITE)
        {
            EV_SET(&kev[n++], fd, EVFILT_WRITE, EV_ADD | EV_ENABLE, 0, 0, nullptr);
        }
        if (n == 0)
        {
            return true;
        }
        return kevent(kq_, kev, n, nullptr, 0, nullptr) == 0;
    }

    bool remove_filters(int fd, uint32_t events)
    {
        struct kevent kev[2];
        int n = 0;
        if (events & POLL_READ)
        {
            EV_SET(&kev[n++], fd, EVFILT_READ, EV_DELETE, 0, 0, nullptr);
        }
        if (events & POLL_WRITE)
        {
            EV_SET(&kev[n++], fd, EVFILT_WRITE, EV_DELETE, 0, 0, nullptr);
        }
        if (n == 0)
        {
            return true;
        }
        return kevent(kq_, kev, n, nullptr, 0, nullptr) == 0;
    }
};

#endif // __linux__ / __APPLE__

// ---------------------------------------------------------------------------
// Factory: pick the right backend at compile time
// ---------------------------------------------------------------------------
std::unique_ptr<Poller> create_poller()
{
#ifdef __linux__
    return std::make_unique<EpollPoller>();
#elif defined(__APPLE__)
    return std::make_unique<KqueuePoller>();
#else
    return nullptr;
#endif
}
