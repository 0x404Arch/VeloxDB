#include "protocol/resp.hpp"
#include "store/store.hpp"
#include "utils/string_utils.hpp"

#include <string>
#include <vector>

std::string set_command_handler(store* s, std::vector<std::string> args)
{
    // SET takes exactly 2 arguments
    if (args.size() != 2)
    {
        return resp::error("ERR wrong number of arguments for 'set' command");
    }

    std::string key = args[0];
    std::string val = args[1];

    // Build the item (0 = no expiry) and set it in the store
    item new_item{utils::stringToBytes(val), 0};
    set(key, new_item, s);

    return resp::simple_string("OK");
}
