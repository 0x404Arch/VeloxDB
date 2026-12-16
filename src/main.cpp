#include "config/config.hpp"
#include "persistence/aof.hpp"
#include "persistence/rdb.hpp"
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

    // 3. Restore the latest RDB snapshot (if any), then replay the AOF on top
    //    so writes recorded after the snapshot are not lost.
    persistence::rdb_load(s, cfg);
    persistence::aof_replay(s, cfg);
    persistence::aof_init(cfg);

    // 4. Start periodic atomic RDB snapshots on the configured interval
    persistence::rdb_start(s, cfg);

    // 5. Start TCP server on the configured port
    tcp_server(s, cfg);

    persistence::rdb_stop();
    persistence::aof_close();

    return 0;
}
