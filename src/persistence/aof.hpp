#pragma once

#include "config/config.hpp"
#include "protocol/parser.hpp"

namespace persistence
{

    // Initialize the AOF: open (or create) the append-only file, migrate a
    // legacy file if needed, and start the dedicated writer thread.
    // Uses cfg.aof_path and cfg.aof_sync.
    void aof_init(const config::Config& cfg);

    // Enqueue a write command for the dedicated AOF writer thread
    // (encoded as one readable line). Skipped while replaying (avoids recursive
    // logging) and when the writer is not running.
    //
    // Sync policies:
    //   always   - blocks until the writer has written and fsynced this command
    //   everysec - enqueues and returns; writer fsyncs at most once per second
    //   no       - enqueues and returns; flushing is left to the OS
    //
    // Returns true when the command was accepted (and, in always mode, durably
    // synced).
    bool aof_append(command* cmd);

    // Wait until all previously queued writes have been written and fsynced.
    void aof_flush();

    // Drain queued writes, fsync, stop the writer thread, and close the file.
    void aof_close();

    // Disable/enable aof_append (used while replaying the AOF into the store).
    void aof_set_replaying(bool replaying);

    // True while the AOF is being replayed into the store.
    bool aof_is_replaying();

} // namespace persistence
