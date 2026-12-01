#include "store/store.hpp"

#include <sstream>
#include <string>
#include <vector>

std::string set_command_handler(store* s, std::vector<std::string> args)
{
    // Check args length — GET takes exactly how many args
    if (args.size() != 2)
    {
        return "-ERR wrong number of arguments for 'set' command\r\n";
    }

    // Look up the key and value
    std::string key = args[0];
    std::string val = args[1];

    // set it to the store
    set(key, val, s);

    // Return the RESP response
	return "+OK\r\n";
}
