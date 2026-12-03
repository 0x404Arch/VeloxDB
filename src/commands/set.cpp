#include "store/store.hpp"
#include "utils/string_utils.hpp"

#include <sstream>
#include <string>
#include <vector>

std::string set_command_handler(store* s, std::vector<std::string> args)
{
    // SET takes exactly 2 arguments
    if (args.size() != 2)
    {
        return "-ERR wrong number of arguments for 'set' command\r\n";
    }

    std::string key = args[0];
    std::string val = args[1];

    // Build the item (0 = no expiry) and set it in the store
    item new_item{utils::stringToBytes(val), 0};
    set(key, new_item, s);

    return "+OK\r\n";
}
