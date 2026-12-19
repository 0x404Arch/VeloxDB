#include "commands/command.hpp"
#include "protocol/resp.hpp"
#include "store/slot.hpp"
#include "store/store.hpp"
#include "utils/string_utils.hpp"

#include <array>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace
{

    // Redis node ids are 40 hex characters. Each internal shard gets a stable
    // synthetic id: 32 leading zeros + the 8-digit hex shard number (1-based
    // so id 0 is never the all-zeros string).
    std::string node_id_for_shard(int shard)
    {
        char buffer[41];
        std::snprintf(buffer, sizeof(buffer), "%032x%08x", 0,
                      static_cast<unsigned int>(shard + 1));
        return std::string(buffer);
    }

    bool parse_nonnegative_int(const std::string& text, int& out)
    {
        if (text.empty())
        {
            return false;
        }

        for (char c : text)
        {
            if (!std::isdigit(static_cast<unsigned char>(c)))
            {
                return false;
            }
        }

        errno = 0;
        char* end = nullptr;
        const long value = std::strtol(text.c_str(), &end, 10);

        if (errno != 0 || end == text.c_str() || *end != '\0' || value < 0 ||
            value > std::numeric_limits<int>::max())
        {
            return false;
        }

        out = static_cast<int>(value);
        return true;
    }

    bool parse_slot_arg(const std::string& text, int& slot)
    {
        if (!parse_nonnegative_int(text, slot))
        {
            return false;
        }

        return slot >= 0 && slot < kHashSlotCount;
    }

    // Accepts a decimal shard index, `node-<index>`, or a synthetic 40-char
    // node id emitted by CLUSTER SLOTS/NODES/SHARDS.
    int parse_target_shard(const std::string& raw)
    {
        int shard = -1;

        if (parse_nonnegative_int(raw, shard))
        {
            return shard;
        }

        if (raw.rfind("node-", 0) == 0 &&
            parse_nonnegative_int(raw.substr(5), shard))
        {
            return shard;
        }

        if (raw.size() == 40)
        {
            for (char c : raw)
            {
                if (!std::isxdigit(static_cast<unsigned char>(c)))
                {
                    return -1;
                }
            }

            // Our synthetic ids are 32 leading zero hex digits + an 8-digit
            // shard number (1-based), so parse the trailing 32 bits.
            const std::string suffix = raw.substr(32);
            errno = 0;
            char* end = nullptr;
            const unsigned long long id = std::strtoull(suffix.c_str(), &end, 16);

            if (errno == 0 && end != suffix.c_str() && *end == '\0' && id >= 1 &&
                id <= static_cast<unsigned long long>(kMaxShards))
            {
                return static_cast<int>(id - 1);
            }
        }

        return -1;
    }

    std::string cluster_help()
    {
        const std::vector<std::string> lines = {
            "CLUSTER KEYSLOT <key>",
            "    Return the hash slot (CRC16(key) % 16384) for <key>.",
            "CLUSTER INFO",
            "    Return cluster/sharding status.",
            "CLUSTER SLOTS",
            "    Return the slot range to shard mapping.",
            "CLUSTER SHARDS",
            "    Return shard details in Redis 7 map format.",
            "CLUSTER NODES",
            "    Return a Redis-style cluster nodes listing.",
            "CLUSTER MYID",
            "    Return this server's synthetic node id.",
            "CLUSTER COUNTKEYSINSLOT <slot>",
            "    Return the number of keys in <slot>.",
            "CLUSTER GETKEYSINSLOT <slot> <count>",
            "    Return up to <count> keys in <slot>.",
            "CLUSTER SETSLOT <slot> NODE <shard>",
            "    Move <slot> and its keys to <shard> without a restart.",
            "CLUSTER RESHARD [shards] | CLUSTER REBALANCE [shards]",
            "    Rebalance all 16,384 slots across the given (or current) shard count.",
        };

        std::vector<std::string> encoded;
        encoded.reserve(lines.size());

        for (const auto& line : lines)
        {
            encoded.push_back(resp::bulk_string(line));
        }
        return resp::array(encoded);
    }

    // Collect contiguous slot ranges [start, end] owned by `shard`.
    std::vector<std::pair<int, int>> ranges_for_shard(
        const std::array<std::uint16_t, kHashSlotCount>& owners,
        int shard_count,
        int shard)
    {
        std::vector<std::pair<int, int>> ranges;
        int slot = 0;

        while (slot < kHashSlotCount)
        {
            const int owner = static_cast<int>(owners[static_cast<std::size_t>(slot)]);

            if (owner != shard)
            {
                ++slot;
                continue;
            }

            const int start = slot;

            while (slot + 1 < kHashSlotCount &&
                   static_cast<int>(owners[static_cast<std::size_t>(slot + 1)]) == shard)
            {
                ++slot;
            }

            ranges.emplace_back(start, slot);
            ++slot;
        }

        (void)shard_count;
        return ranges;
    }

    std::string slots_command(store* s)
    {
        const long long port = s->stats.tcp_port.load();
        std::vector<std::string> encoded_ranges;

        std::shared_lock<std::shared_mutex> route(s->routing_mutex);

        int slot = 0;
        while (slot < kHashSlotCount)
        {
            const int owner =
                static_cast<int>(s->slot_owners[static_cast<std::size_t>(slot)]);
            const int start = slot;

            while (slot + 1 < kHashSlotCount &&
                   static_cast<int>(s->slot_owners[static_cast<std::size_t>(slot + 1)]) ==
                       owner)
            {
                ++slot;
            }

            const int end = slot;

            const std::string node = resp::array({
                resp::bulk_string("127.0.0.1"),
                resp::integer(port),
                resp::bulk_string(node_id_for_shard(owner)),
            });

            encoded_ranges.push_back(resp::array({
                resp::integer(start),
                resp::integer(end),
                node,
            }));

            ++slot;
        }

        return resp::array(encoded_ranges);
    }

    std::string shards_command(store* s)
    {
        const long long port = s->stats.tcp_port.load();
        std::vector<std::string> shard_entries;

        std::shared_lock<std::shared_mutex> route(s->routing_mutex);
        const int count = s->shard_count;

        for (int shard = 0; shard < count; ++shard)
        {
            std::vector<std::string> slot_bounds;

            for (const auto& [start, end] : ranges_for_shard(s->slot_owners, count, shard))
            {
                slot_bounds.push_back(resp::integer(start));
                slot_bounds.push_back(resp::integer(end));
            }

            const std::string node = resp::array({
                resp::bulk_string("id"),
                resp::bulk_string(node_id_for_shard(shard)),
                resp::bulk_string("port"),
                resp::integer(port),
                resp::bulk_string("ip"),
                resp::bulk_string("127.0.0.1"),
                resp::bulk_string("endpoint"),
                resp::bulk_string("127.0.0.1"),
                resp::bulk_string("role"),
                resp::bulk_string("master"),
                resp::bulk_string("replication-offset"),
                resp::integer(0),
                resp::bulk_string("health"),
                resp::bulk_string("online"),
            });

            shard_entries.push_back(resp::array({
                resp::bulk_string("slots"),
                resp::array(slot_bounds),
                resp::bulk_string("nodes"),
                resp::array({node}),
            }));
        }

        return resp::array(shard_entries);
    }

    std::string nodes_command(store* s)
    {
        const long long port = s->stats.tcp_port.load();
        const std::uint64_t epoch = s->config_epoch.load();
        std::ostringstream out;

        std::shared_lock<std::shared_mutex> route(s->routing_mutex);
        const int count = s->shard_count;

        for (int shard = 0; shard < count; ++shard)
        {
            out << node_id_for_shard(shard) << " 127.0.0.1:" << port << "@" << port
                << (shard == 0 ? " myself,master" : " master") << " - 0 0 " << epoch
                << " connected";

            for (const auto& [start, end] :
                 ranges_for_shard(s->slot_owners, count, shard))
            {
                out << ' ';
                if (start == end)
                {
                    out << start;
                }
                else
                {
                    out << start << '-' << end;
                }
            }

            out << '\n';
        }

        return resp::bulk_string(out.str());
    }

} // namespace

std::string cluster_command_handler(store* s, std::vector<std::string> args)
{
    if (args.empty())
    {
        return resp::error("ERR wrong number of arguments for 'cluster' command");
    }

    const std::string subcommand = utils::toUpper(args[0]);

    if (subcommand == "KEYSLOT")
    {
        if (args.size() != 2)
        {
            return resp::error(
                "ERR wrong number of arguments for 'cluster|keyslot' command");
        }

        return resp::integer(hash_slot(args[1]));
    }

    if (subcommand == "INFO")
    {
        if (args.size() != 1)
        {
            return resp::error("ERR wrong number of arguments for 'cluster|info' command");
        }

        int shard_count = 1;
        {
            std::shared_lock<std::shared_mutex> route(s->routing_mutex);
            shard_count = s->shard_count;
        }

        const std::uint64_t epoch = s->config_epoch.load();
        std::string out = "# Cluster\r\n";
        out += "cluster_state:ok\r\n";
        out += "cluster_slots_assigned:" + std::to_string(kHashSlotCount) + "\r\n";
        out += "cluster_slots_ok:" + std::to_string(kHashSlotCount) + "\r\n";
        out += "cluster_slots_pfail:0\r\n";
        out += "cluster_slots_fail:0\r\n";
        out += "cluster_known_nodes:" + std::to_string(shard_count) + "\r\n";
        out += "cluster_size:" + std::to_string(shard_count) + "\r\n";
        out += "cluster_current_epoch:" + std::to_string(epoch) + "\r\n";
        out += "cluster_my_epoch:" + std::to_string(epoch) + "\r\n";
        out += "cluster_stats_messages_sent:0\r\n";
        out += "cluster_stats_messages_received:0\r\n";
        out += "cluster_total_shards:" + std::to_string(shard_count) + "\r\n";
        out += "cluster_shards:" + std::to_string(shard_count) + "\r\n";

        return resp::bulk_string(out);
    }

    if (subcommand == "MYID")
    {
        if (args.size() != 1)
        {
            return resp::error("ERR wrong number of arguments for 'cluster|myid' command");
        }

        return resp::bulk_string(node_id_for_shard(0));
    }

    if (subcommand == "SLOTS")
    {
        if (args.size() != 1)
        {
            return resp::error("ERR wrong number of arguments for 'cluster|slots' command");
        }

        return slots_command(s);
    }

    if (subcommand == "SHARDS")
    {
        if (args.size() != 1)
        {
            return resp::error("ERR wrong number of arguments for 'cluster|shards' command");
        }

        return shards_command(s);
    }

    if (subcommand == "NODES")
    {
        if (args.size() != 1)
        {
            return resp::error("ERR wrong number of arguments for 'cluster|nodes' command");
        }

        return nodes_command(s);
    }

    if (subcommand == "COUNTKEYSINSLOT")
    {
        if (args.size() != 2)
        {
            return resp::error(
                "ERR wrong number of arguments for 'cluster|countkeysinslot' command");
        }

        int slot = -1;
        if (!parse_slot_arg(args[1], slot))
        {
            return resp::error("ERR Invalid slot");
        }

        return resp::integer(count_keys_in_slot(s, slot));
    }

    if (subcommand == "GETKEYSINSLOT")
    {
        if (args.size() != 3)
        {
            return resp::error(
                "ERR wrong number of arguments for 'cluster|getkeysinslot' command");
        }

        int slot = -1;
        int count = 0;

        if (!parse_slot_arg(args[1], slot))
        {
            return resp::error("ERR Invalid slot");
        }
        if (!parse_nonnegative_int(args[2], count))
        {
            return resp::error("ERR Invalid count");
        }

        const std::vector<std::string> keys =
            keys_in_slot(s, slot, static_cast<std::size_t>(count));
        std::vector<std::string> encoded;
        encoded.reserve(keys.size());

        for (const std::string& key : keys)
        {
            encoded.push_back(resp::bulk_string(key));
        }

        return resp::array(encoded);
    }

    if (subcommand == "SETSLOT")
    {
        if (args.size() != 4)
        {
            return resp::error(
                "ERR wrong number of arguments for 'cluster|setslot' command");
        }

        int slot = -1;
        if (!parse_slot_arg(args[1], slot))
        {
            return resp::error("ERR Invalid slot");
        }

        const std::string keyword = utils::toUpper(args[2]);

        if (keyword == "STABLE")
        {
            return resp::simple_string("OK");
        }

        if (keyword != "NODE")
        {
            return resp::error("ERR SETSLOT supports NODE <shard> or STABLE");
        }

        const int target = parse_target_shard(args[3]);
        int shard_count = 0;
        {
            std::shared_lock<std::shared_mutex> route(s->routing_mutex);
            shard_count = s->shard_count;
        }

        if (target < 0 || target >= shard_count)
        {
            return resp::error("ERR Invalid shard id");
        }

        if (!move_slot(s, slot, target))
        {
            return resp::error("ERR Could not move slot");
        }

        return resp::simple_string("OK");
    }

    if (subcommand == "RESHARD" || subcommand == "REBALANCE")
    {
        if (args.size() > 2)
        {
            return resp::error(
                "ERR wrong number of arguments for 'cluster|reshard' command");
        }

        int target_shards = 0;

        if (args.size() == 2)
        {
            if (!parse_nonnegative_int(args[1], target_shards) || target_shards < 1 ||
                target_shards > kMaxShards)
            {
                return resp::error("ERR Invalid shard count");
            }
        }
        else
        {
            std::shared_lock<std::shared_mutex> route(s->routing_mutex);
            target_shards = s->shard_count;
        }

        if (!reshard(s, target_shards))
        {
            return resp::error("ERR Could not reshard keyspace");
        }

        return resp::simple_string("OK");
    }

    if (subcommand == "ADDSLOTS")
    {
        if (args.size() < 2)
        {
            return resp::error(
                "ERR wrong number of arguments for 'cluster|addslots' command");
        }

        for (std::size_t i = 1; i < args.size(); ++i)
        {
            int slot = -1;
            if (!parse_slot_arg(args[i], slot))
            {
                return resp::error("ERR Invalid slot");
            }

            return resp::error("ERR Slot " + std::to_string(slot) + " is already busy");
        }

        return resp::simple_string("OK");
    }

    if (subcommand == "HELP")
    {
        return cluster_help();
    }

    return resp::error("ERR Unknown subcommand or wrong number of arguments for '" +
                       subcommand + "'. Try CLUSTER HELP.");
}
