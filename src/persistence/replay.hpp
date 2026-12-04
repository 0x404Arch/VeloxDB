#pragma once

#include "store/store.hpp"

namespace persistence
{

    // Replay the AOF file into the store (crash recovery on startup).
    void aof_replay(store* s);

} // namespace persistence
