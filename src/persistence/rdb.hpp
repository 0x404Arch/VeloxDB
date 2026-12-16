#pragma once

#include "config/config.hpp"
#include "store/store.hpp"

#include <string>

namespace persistence
{

    // Write an atomic JSON snapshot of the live keyspace to `path`.
    //
    // All shards are locked together to capture a consistent point-in-time
    // keyspace (expired entries are skipped). The JSON is written to a unique
    // temporary file in the same directory, fsynced, and renamed over `path`
    // so readers and crashes only ever observe the old or the complete new
    // snapshot.
    //
    // Returns true on success.
    bool rdb_save(store* s, const std::string& path);

    // Convenience overload using cfg.rdb_path.
    bool rdb_save(store* s, const config::Config& cfg);

    // Load a snapshot from `path`, replacing the current keyspace on success.
    // Missing files are a no-op; malformed files leave the store untouched.
    // Returns true when a snapshot was loaded.
    bool rdb_load(store* s, const std::string& path);

    // Convenience overload using cfg.rdb_path.
    bool rdb_load(store* s, const config::Config& cfg);

    // Start the background snapshot thread, saving to cfg.rdb_path every
    // cfg.rdb_interval seconds. Replaces any previously running snapshot thread.
    void rdb_start(store* s, const config::Config& cfg);

    // Alias for rdb_start(), matching the AOF initialization naming.
    void rdb_init(store* s, const config::Config& cfg);

    // Stop and join the background snapshot thread. Idempotent.
    void rdb_stop();

    // Alias for rdb_stop(), matching the AOF shutdown naming.
    void rdb_close();

    // True while the background snapshot thread is running.
    bool rdb_is_running();

} // namespace persistence
