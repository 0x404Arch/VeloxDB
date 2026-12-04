#include "metrics/metrics.hpp"

#include <chrono>
#include <string>
#include <unordered_map>

namespace metrics
{

    metrics::metrics() : start_time_(std::chrono::steady_clock::now()) {}

    void metrics::record_command(const std::string& name, long long usec, bool error)
    {
        // try_emplace constructs command_stat in place. This matters because
        // atomics are not movable, so the map must never relocate values.
        auto [it, inserted] = command_stats_.try_emplace(name);
        (void)inserted;

        it->second.calls.fetch_add(1, std::memory_order_relaxed);
        it->second.usec.fetch_add(usec, std::memory_order_relaxed);

        if (error)
        {
            it->second.errors.fetch_add(1, std::memory_order_relaxed);
        }
    }

    const std::unordered_map<std::string, command_stat>& metrics::command_stats() const
    {
        return command_stats_;
    }

    void metrics::reset_command_stats()
    {
        command_stats_.clear();
    }

    long long metrics::uptime_seconds() const
    {
        const auto now = std::chrono::steady_clock::now();
        return std::chrono::duration_cast<std::chrono::seconds>(now - start_time_).count();
    }

    long long metrics::uptime_days() const
    {
        return uptime_seconds() / 86400;
    }

    long long metrics::instantaneous_ops_per_sec() const
    {
        const long long seconds = uptime_seconds();

        if (seconds <= 0)
        {
            return 0;
        }

        return total_commands_processed.load(std::memory_order_relaxed) / seconds;
    }

} // namespace metrics
