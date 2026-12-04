#pragma once

#include "config/config.hpp"
#include "protocol/parser.hpp"

namespace persistence
{

    // Initialize the AOF: open (or create) the append-only file for appending.
    // Uses cfg.aof_path and cfg.aof_sync.
    void aof_init(const config::Config& cfg);

    // Append a write command to the AOF file (RESP-encoded).
    // Skipped while replaying (avoids recursive logging) and when the file is closed.
    // Returns true when the command was actually written.
    bool aof_append(command* cmd);

    // Flush buffered writes to disk (fsync).
    void aof_flush();

    // Close the AOF file.
    void aof_close();

    // Disable/enable aof_append (used while replaying the AOF into the store).
    void aof_set_replaying(bool replaying);

    // True while the AOF is being replayed into the store.
    bool aof_is_replaying();

} // namespace persistence
