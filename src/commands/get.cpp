#include "protocol/resp.hpp"
#include "store/store.hpp"
#include "utils/string_utils.hpp"

#include <string>
#include <vector>

std::string get_command_handler(store* s, std::vector<std::string> args)
{
    // Check args length — GET takes exactly how many args
    if (args.size() != 1)
    {
        return resp::error("ERR wrong number of arguments for 'get' command");
    }

    // Look up the key in the store
    std::string key = args[0];
    auto [val, ok] = get(key, s);

    // Missing keys are a null bulk string
    if (!ok)
    {
        s->stats.keyspace_misses.fetch_add(1, std::memory_order_relaxed);
        return resp::null_bulk_string();
    }

    s->stats.keyspace_hits.fetch_add(1, std::memory_order_relaxed);

    return resp::bulk_string(utils::bytesToString(val.value));
}
