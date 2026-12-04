#pragma once

#include "config/config.hpp"
#include "store/store.hpp"

namespace persistence
{

    // Replay the AOF file into the store (crash recovery on startup).
    // Uses cfg.aof_path.
    void aof_replay(store* s, const config::Config& cfg);

} // namespace persistence
