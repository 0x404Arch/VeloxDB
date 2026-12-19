#include "commands/command.hpp"
#include "metrics/metrics.hpp"
#include "protocol/resp.hpp"
#include "store/store.hpp"
#include "utils/string_utils.hpp"
#include "utils/time_utils.hpp"

#include <algorithm>
#include <cstddef>
#include <iomanip>
#include <shared_mutex>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

namespace
{

    // Snapshot of keyspace state used by INFO. Expired-but-not-yet-collected
    // keys are ignored so the reported numbers match what clients can see.
    struct keyspace_snapshot
    {
        std::size_t keys = 0;
        std::size_t expires = 0;
        long long avg_ttl_ms = 0;
        std::size_t used_memory = 0;
    };

    keyspace_snapshot scan_keyspace(store* s)
    {
        constexpr std::size_t kPerKeyOverhead = 64; // rough map/node/item overhead

        keyspace_snapshot snap;
        const long long now = utils::currentTimestampMs();
        long long ttl_sum = 0;

        // Hold routing stable while walking shards, then lock each shard so
        // neither a concurrent background scanner nor a reshard can mutate the
        // map while we snapshot it.
        std::shared_lock<std::shared_mutex> route(s->routing_mutex);

        for (const auto& shard : s->shards)
        {
            std::lock_guard<std::mutex> lock(shard.mutex);

            for (const auto& [key, value] : shard.data)
            {
                const bool expired = value.expiry_at != 0 && value.expiry_at <= now;

                if (expired)
                {
                    continue;
                }

                snap.keys++;
                snap.used_memory += key.size() + value.value.size() + kPerKeyOverhead;

                if (value.expiry_at != 0)
                {
                    snap.expires++;
                    ttl_sum += value.expiry_at - now;
                }
            }
        }

        if (snap.expires > 0)
        {
            snap.avg_ttl_ms = ttl_sum / static_cast<long long>(snap.expires);
        }

        return snap;
    }

    std::string human_bytes(std::size_t bytes)
    {
        static const char* units[] = {"B", "K", "M", "G", "T"};
        double value = static_cast<double>(bytes);
        std::size_t unit = 0;

        while (value >= 1024.0 && unit + 1 < sizeof(units) / sizeof(units[0]))
        {
            value /= 1024.0;
            unit++;
        }

        std::ostringstream oss;
        oss << std::fixed << std::setprecision(2) << value << units[unit];

        return oss.str();
    }

    std::string server_section(store* s)
    {
        std::string out = "# Server\r\n";

        out += "redis_version:7.0.0\r\n";
        out += "velox_version:1.0.0\r\n";
        out += "process_id:" + std::to_string(getpid()) + "\r\n";
        out += "tcp_port:" + std::to_string(s->stats.tcp_port.load()) + "\r\n";
        out += "uptime_in_seconds:" + std::to_string(s->stats.uptime_seconds()) + "\r\n";
        out += "uptime_in_days:" + std::to_string(s->stats.uptime_days()) + "\r\n";
        out += "hz:10\r\n";
        out += "arch_bits:" + std::to_string(sizeof(void*) * 8) + "\r\n";

        return out;
    }

    std::string clients_section(store* s)
    {
        std::string out = "# Clients\r\n";

        out += "connected_clients:" + std::to_string(s->stats.connected_clients.load()) + "\r\n";
        out += "total_connections_received:" +
               std::to_string(s->stats.total_connections_received.load()) + "\r\n";
        out +=
            "rejected_connections:" + std::to_string(s->stats.rejected_connections.load()) + "\r\n";

        return out;
    }

    std::string memory_section(const keyspace_snapshot& snap)
    {
        std::string out = "# Memory\r\n";

        out += "used_memory:" + std::to_string(snap.used_memory) + "\r\n";
        out += "used_memory_human:" + human_bytes(snap.used_memory) + "\r\n";

        return out;
    }

    std::string stats_section(store* s)
    {
        std::string out = "# Stats\r\n";

        out +=
            "total_commands_processed:" + std::to_string(s->stats.total_commands_processed.load()) +
            "\r\n";
        out += "instantaneous_ops_per_sec:" + std::to_string(s->stats.instantaneous_ops_per_sec()) +
               "\r\n";
        out += "total_net_input_bytes:" + std::to_string(s->stats.total_net_input_bytes.load()) +
               "\r\n";
        out += "total_net_output_bytes:" + std::to_string(s->stats.total_net_output_bytes.load()) +
               "\r\n";
        out += "keyspace_hits:" + std::to_string(s->stats.keyspace_hits.load()) + "\r\n";
        out += "keyspace_misses:" + std::to_string(s->stats.keyspace_misses.load()) + "\r\n";
        out += "expired_keys:" + std::to_string(s->stats.expired_keys.load()) + "\r\n";
        out += "evicted_keys:" + std::to_string(s->stats.evicted_keys.load()) + "\r\n";
        out += "total_errors:" + std::to_string(s->stats.total_errors.load()) + "\r\n";
        out +=
            "aof_commands_written:" + std::to_string(s->stats.aof_commands_written.load()) + "\r\n";

        return out;
    }

    std::string commandstats_section(store* s)
    {
        std::string out = "# Commandstats\r\n";

        std::vector<std::string> names;
        names.reserve(s->stats.command_stats().size());

        for (const auto& [name, stat] : s->stats.command_stats())
        {
            if (stat.calls.load(std::memory_order_relaxed) > 0)
            {
                names.push_back(name);
            }
        }

        std::sort(names.begin(), names.end());

        for (const std::string& name : names)
        {
            const auto& stat = s->stats.command_stats().at(name);
            const long long calls = stat.calls.load(std::memory_order_relaxed);
            const long long usec = stat.usec.load(std::memory_order_relaxed);

            std::ostringstream per_call;
            per_call << std::fixed << std::setprecision(2)
                     << (calls > 0 ? static_cast<double>(usec) / static_cast<double>(calls) : 0.0);

            out += "cmdstat_" + utils::toLower(name) + ":calls=" + std::to_string(calls) +
                   ",usec=" + std::to_string(usec) + ",usec_per_call=" + per_call.str() +
                   ",errors=" + std::to_string(stat.errors.load(std::memory_order_relaxed)) +
                   "\r\n";
        }

        return out;
    }

    std::string cluster_section(const store* s)
    {
        std::string out = "# Cluster\r\n";

        out += "cluster_enabled:1\r\n";
        out += "cluster_shards:" + std::to_string(s->shard_count) + "\r\n";
        out += "cluster_hash_slots:" + std::to_string(kHashSlotCount) + "\r\n";
        out += "cluster_epoch:" + std::to_string(s->config_epoch.load()) + "\r\n";

        return out;
    }

    std::string keyspace_section(const keyspace_snapshot& snap)
    {
        std::string out = "# Keyspace\r\n";

        if (snap.keys > 0)
        {
            out += "db0:keys=" + std::to_string(snap.keys) +
                   ",expires=" + std::to_string(snap.expires) +
                   ",avg_ttl=" + std::to_string(snap.avg_ttl_ms) + "\r\n";
        }

        return out;
    }

} // namespace

std::string info_command_handler(store* s, std::vector<std::string> args)
{
    if (args.size() > 1)
    {
        return resp::error("ERR wrong number of arguments for 'info' command");
    }

    const std::string section = args.empty() ? "default" : utils::toLower(args[0]);
    const bool all = section == "default" || section == "all" || section == "everything";

    // Only walk the keyspace when a section actually needs it.
    keyspace_snapshot snap;
    if (all || section == "memory" || section == "keyspace")
    {
        snap = scan_keyspace(s);
    }

    std::string out;

    if (all || section == "server")
    {
        out += server_section(s);
    }
    if (all || section == "clients")
    {
        out += clients_section(s);
    }
    if (all || section == "memory")
    {
        out += memory_section(snap);
    }
    if (all || section == "stats")
    {
        out += stats_section(s);
    }
    if (all || section == "commandstats")
    {
        out += commandstats_section(s);
    }
    if (all || section == "cluster")
    {
        out += cluster_section(s);
    }
    if (all || section == "keyspace")
    {
        out += keyspace_section(snap);
    }

    // Unknown sections yield an empty bulk string, matching Redis.
    return resp::bulk_string(out);
}
