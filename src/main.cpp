#include "config/config.hpp"
#include "persistence/aof.hpp"
#include "persistence/replay.hpp"
#include "server/server.hpp"
#include "store/store.hpp"
#include "utils/logger.hpp"

#include <string>

int main()
{
    // 1. Load configuration from the environment (PORT, SHARDS, AOF/RDB settings)
    const config::Config cfg = config::load();

    utils::Logger::info("Config: port=" + std::to_string(cfg.port) +
                        " shards=" + std::to_string(cfg.shards) + " aof=" + cfg.aof_path + " rdb=" +
                        cfg.rdb_path + " every " + std::to_string(cfg.rdb_interval) + "s");

    if (cfg.shards > 1)
    {
        utils::Logger::warning("SHARDS=" + std::to_string(cfg.shards) +
                               " configured but sharding is not implemented yet; using a single "
                               "store");
    }

    // 2. Create the in-memory store
    store* s = new_store();

    // 3. Initialize AOF — replay existing log for crash recovery,
    //    then open the AOF file for appending new writes
    persistence::aof_replay(s, cfg);
    persistence::aof_init(cfg);

    // 4. Start TCP server on the configured port
    tcp_server(s, cfg);

    return 0;
}
