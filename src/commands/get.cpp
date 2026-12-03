#include "store/store.hpp"

#include <sstream>
#include <string>
#include <vector>

std::string get_command_handler(store* s, std::vector<std::string> args)
{
    // Check args length — GET takes exactly how many args
    if (args.size() != 1)
    {
        return "-ERR wrong number of arguments for 'get' command\r\n";
    }

    // Look up the key in the store
    std::string key = args[0];
    auto [val, ok] = get(key, s);

    // Return the right RESP response
    if (!ok)
    {
        return "$-1\r\n";
    }

    // Return bulk string
    std::string value;

    for (std::byte b : val.value)
    {
        value.push_back(static_cast<char>(b));
    }

    std::ostringstream response;
    response << "$" << value.size() << "\r\n" << value << "\r\n";

    return response.str();
}
