#pragma once

#include <string>

// Environment-based server configuration.
//
// Values are read once at startup from the process environment (normally
// populated from .env by the run script or justfile). Missing or invalid
// values fall back to the defaults below and a warning is logged.
namespace config
{
    struct Config
    {
        int port = 6379;                              // PORT
        int shards = 1;                               // SHARDS (number of store partitions)
        int ttl_scan_interval_ms = 1000;              // TTL_SCAN_INTERVAL_MS, milliseconds
        std::string rdb_path = "data/dump.json";      // RDB_PATH (reserved until snapshots land)
        int rdb_interval = 60;                        // RDB_INTERVAL, seconds
        std::string aof_path = "data/appendonly.aof"; // AOF_PATH
        std::string aof_sync = "everysec";            // AOF_SYNC: always | everysec | no
    };

    // Read configuration from the environment, applying defaults for any
    // variable that is unset or invalid.
    Config load();

} // namespace config
