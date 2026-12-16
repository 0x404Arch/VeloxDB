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
                        " shards=" + std::to_string(cfg.shards) +
                        " ttl_scan_interval_ms=" + std::to_string(cfg.ttl_scan_interval_ms) +
                        " aof=" + cfg.aof_path + " rdb=" + cfg.rdb_path + " every " +
                        std::to_string(cfg.rdb_interval) + "s");

    // 2. Create the in-memory store (one expiry scanner thread per shard)
    store* s = new_store(cfg.shards, cfg.ttl_scan_interval_ms);

    // 3. Initialize AOF — replay existing log for crash recovery,
    //    then open the AOF file for appending new writes
    persistence::aof_replay(s, cfg);
    persistence::aof_init(cfg);

    // 4. Start TCP server on the configured port
    tcp_server(s, cfg);

    return 0;
}
