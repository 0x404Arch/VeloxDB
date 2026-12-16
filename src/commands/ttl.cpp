#include "protocol/resp.hpp"
#include "store/store.hpp"
#include "utils/time_utils.hpp"

#include <string>
#include <vector>

std::string ttl_command_handler(store* s, std::vector<std::string> args)
{
    // TTL takes exactly 1 argument
    if (args.size() != 1)
    {
        return resp::error("ERR wrong number of arguments for 'ttl' command");
    }

    // Look up the key in the store
    std::string key = args[0];

    // get performs lazy expiration: expired keys are deleted and treated as missing
    auto [item, ok] = get(key, s);
    if (!ok)
    {
        return resp::integer(-2);
    }

    // No expiry set on this key
    if (item.expiry_at == 0)
    {
        return resp::integer(-1);
    }

    long long now = utils::currentTimestampMs();
    long long remainingMs = item.expiry_at - now;

    // Key expired since the lookup (defensive lazy expiration). Only count it
    // if this call actually removed it; the background scanner may have won.
    if (remainingMs <= 0)
    {
        if (del(key, s) == 1)
        {
            s->stats.expired_keys.fetch_add(1, std::memory_order_relaxed);
        }
        return resp::integer(-2);
    }

    // Return remaining TTL in seconds
    long long seconds = remainingMs / 1000;
    if (seconds < 1)
    {
        seconds = 1;
    }

    return resp::integer(seconds);
}
