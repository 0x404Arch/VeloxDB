#pragma once

#include "protocol/parser.hpp"

namespace persistence
{

    // Initialize the AOF: open (or create) the append-only file for appending.
    // Reads AOF_PATH / AOF_SYNC from the environment (defaults: data/appendonly.aof, everysec).
    void aof_init();

    // Append a write command to the AOF file (RESP-encoded).
    // Skipped while replaying (avoids recursive logging) and when the file is closed.
    void aof_append(command* cmd);

    // Flush buffered writes to disk (fsync).
    void aof_flush();

    // Close the AOF file.
    void aof_close();

    // Disable/enable aof_append (used while replaying the AOF into the store).
    void aof_set_replaying(bool replaying);

} // namespace persistence
