#include "persistence/aof.hpp"
#include "persistence/replay.hpp"
#include "server/server.hpp"
#include "store/store.hpp"

int main()
{
    // 1. Load config
    store* s = new_store();

    // 2. Initialize shard manager

    // 3. Initialize AOF — replay existing log for crash recovery,
    //    then open the AOF file for appending new writes
    persistence::aof_replay(s);
    persistence::aof_init();

    // 4. Start TCP server
    tcp_server(s);

    return 0;
}
