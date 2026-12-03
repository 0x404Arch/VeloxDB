#include "store/store.hpp"
#include "utils/time_utils.hpp"

#include <string>
#include <vector>

std::string ttl_command_handler(store* s, std::vector<std::string> args)
{
    // TTL takes exactly 1 argument
    if (args.size() != 1)
    {
        return "-ERR wrong number of arguments for 'ttl' command\r\n";
    }

    // Look up the key in the store
    std::string key = args[0];

    // get performs lazy expiration: expired keys are deleted and treated as missing
    auto [item, ok] = get(key, s);
    if (!ok)
    {
        return ":-2\r\n";
    }

    // No expiry set on this key
    if (item.expiry_at == 0)
    {
        return ":-1\r\n";
    }

    long long now = utils::currentTimestampMs();
    long long remainingMs = item.expiry_at - now;

    // Key expired since the lookup (defensive lazy expiration)
    if (remainingMs <= 0)
    {
        del(key, s);
        return ":-2\r\n";
    }

    // Return remaining TTL in seconds
    long long seconds = remainingMs / 1000;
    if (seconds < 1)
    {
        seconds = 1;
    }

    return ":" + std::to_string(seconds) + "\r\n";
}
