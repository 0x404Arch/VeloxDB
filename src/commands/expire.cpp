#include "protocol/resp.hpp"
#include "store/store.hpp"
#include "utils/time_utils.hpp"

#include <string>
#include <vector>

std::string expiry_command_handler(store* s, std::vector<std::string> args)
{
    // Check args length — EXPIRE takes exactly 2 arguments (key, seconds)
    if (args.size() != 2)
    {
        return resp::error("ERR wrong number of arguments for 'expire' command");
    }

    // Look up the key in the store
    std::string key = args[0];

    // Parse seconds
    int seconds;
    if (!utils::parseSeconds(args[1], seconds))
    {
        return resp::error("ERR value is not an integer or out of range");
    }

    // get existing item (lazy expiration deletes expired keys)
    auto [item, ok] = get(key, s);
    if (!ok)
    {
        return resp::integer(0);
    }

    // Update expiry while preserving value
    item.expiry_at = utils::currentTimestampMs() + static_cast<long long>(seconds) * 1000;

    set(key, item, s);

    return resp::integer(1);
}
