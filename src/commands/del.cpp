#include "protocol/resp.hpp"
#include "store/store.hpp"

#include <string>
#include <vector>

std::string del_command_handler(store* s, std::vector<std::string> args)
{
    // Check args length — DEL takes exactly how many args
    if (args.size() != 1)
    {
        return resp::error("ERR wrong number of arguments for 'del' command");
    }

    // Look up the key in the store
    std::string key = args[0];
    int deleted = del(key, s);

    return resp::integer(deleted);
}
