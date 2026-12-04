#pragma once

#include <atomic>
#include <chrono>
#include <string>
#include <unordered_map>

// Atomic runtime metrics
//
// The event loop is currently single-threaded, but every counter is atomic so
// metrics can be read from another thread (INFO, a future metrics endpoint, or tests) without tearing or races
// INFO reads a consistent-enough snapshot; counters only ever move forward.
namespace metrics
{

    // Per-command counters, mirroring the fields Redis exposes under "# Commandstats"
    struct command_stat
    {
        std::atomic<long long> calls{0};
        std::atomic<long long> errors{0};
        std::atomic<long long> usec{0}; // cumulative execution time in microseconds
    };

    class metrics
    {
    public:
        metrics();

        // Connections
        std::atomic<long long> total_connections_received{0};
        std::atomic<long long> connected_clients{0};
        std::atomic<long long> rejected_connections{0};

        // Network
        std::atomic<long long> total_net_input_bytes{0};
        std::atomic<long long> total_net_output_bytes{0};

        // Commands
        std::atomic<long long> total_commands_processed{0};
        std::atomic<long long> total_errors{0};

        // Keyspace
        std::atomic<long long> keyspace_hits{0};
        std::atomic<long long> keyspace_misses{0};
        std::atomic<long long> expired_keys{0};
        std::atomic<long long> evicted_keys{0};

        // Persistence
        std::atomic<long long> aof_commands_written{0};

        // Port the server is listening on; filled in by tcp_server().
        std::atomic<int> tcp_port{0};

        // Record one executed command. `usec` is the handler duration.
        void record_command(const std::string& name, long long usec, bool error);

        // Immutable view of per-command counters for INFO.
        const std::unordered_map<std::string, command_stat>& command_stats() const;

        // Reset per-command counters (used by tests and future CONFIG RESETSTAT).
        void reset_command_stats();

        long long uptime_seconds() const;
        long long uptime_days() const;

        // Commands per second averaged over the process lifetime.
        long long instantaneous_ops_per_sec() const;

    private:
        std::chrono::steady_clock::time_point start_time_;
        std::unordered_map<std::string, command_stat> command_stats_;
    };

} // namespace metrics
