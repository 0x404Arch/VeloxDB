#pragma once

#include "metrics/metrics.hpp"
#include "store/item.hpp"
#include "store/slot.hpp"

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

// Maximum number of internal keyspace shards a store can be resharded to.
// Matches the SHARDS environment configuration limit.
constexpr int kMaxShards = 1024;

// One partition of the keyspace. Every key maps to one of 16,384 hash slots
// (CRC16(key) % 16384); `store::slot_owners` maps each slot to exactly one
// shard. All operations on a key therefore touch exactly one shard's mutex.
struct shard
{
    mutable std::mutex mutex;                   // guards `data`
    std::unordered_map<std::string, item> data; // keys mapped to this shard
    std::size_t scan_bucket = 0;                // scanner sweep cursor
};

// Store is a Redis Cluster-style hash-slot sharded keyspace.
//
// Routing is represented by `slot_owners`: 16,384 entries, each naming the
// shard that owns that slot. This is mutable at runtime: a slot can be moved
// between shards with move_slot()/move_slot_range(), or the entire keyspace
// can be rebalanced onto a new number of shards with reshard(), without
// restarting the server. Slot movement locks only the participating shards
// and takes the routing lock exclusively so in-flight operations never see a
// half-migrated slot.
//
// It is thread-safe: command handlers lock only the shard that owns the key
// they touch, and a background scanner thread per shard proactively evicts
// expired keys so they do not linger until the next access.
struct store
{
    store(int shard_count, long long scan_interval_ms);
    ~store();

    store(const store&) = delete;
    store& operator=(const store&) = delete;

    std::deque<shard> shards;          // one shard per configured partition
    int shard_count = 1;               // number of shards
    long long scan_interval_ms = 1000; // scanner cycle interval (milliseconds)
    std::atomic<bool> running_{true};  // set to false to stop scanner threads
    metrics::metrics stats;            // aggregate counters (atomics, any thread)

    // Hash-slot routing table. `slot_owners[slot]` is the shard index that
    // currently owns that slot. Guarded by `routing_mutex`.
    mutable std::shared_mutex routing_mutex;
    std::array<std::uint16_t, kHashSlotCount> slot_owners{};

    // Incremented whenever a slot is migrated or the store is resharded.
    std::atomic<std::uint64_t> config_epoch{0};

  private:
    std::vector<std::thread> threads_; // one scanner thread per shard
    std::mutex stop_mutex_;            // guards the stop condition
    std::condition_variable stop_cv_;  // wakes scanners promptly on shutdown
    std::mutex reshard_mutex_;         // serializes reshard() calls

    void scanner_loop(std::size_t shard_idx);
    void stop_scanners();
    void start_scanners();

    friend bool reshard(store* s, int new_shard_count);
};

// Returns the shard that currently owns `key` via its hash slot.
std::size_t shard_index(const store* s, std::string_view key);

// Returns the shard index owning `slot`, or -1 for an invalid slot.
int slot_owner(const store* s, int slot);

// Alias for slot_owner().
int shard_for_slot(const store* s, int slot);

// Total number of entries across all shards (used by INFO and tests).
std::size_t store_size(const store* s);

// Number of keys currently stored in `slot` (-1 if the slot is invalid).
long long count_keys_in_slot(const store* s, int slot);

// Keys currently stored in `slot` (up to `limit`, 0 means unlimited).
std::vector<std::string> keys_in_slot(const store* s, int slot, std::size_t limit = 0);

// Moves a single hash slot (and every key in it) to `target_shard` without a
// restart. Returns false for invalid slot/shard indices.
bool move_slot(store* s, int slot, int target_shard);

// Moves an inclusive range of hash slots to `target_shard` in one routing
// update, migrating all keys that belong to those slots.
bool move_slot_range(store* s, int first_slot, int last_slot, int target_shard);

// Rebalances the whole keyspace onto `new_shard_count` shards without
// restarting the server. Slots are reassigned evenly (contiguous balanced
// ranges) and all keys are moved to the shard that owns their slot. Passing
// the current shard count rebalances any manually migrated slots back to the
// default contiguous layout. Returns false for invalid shard counts.
bool reshard(store* s, int new_shard_count);

// Alias for move_slot().
inline bool migrate_slot(store* s, int slot, int target_shard)
{
    return move_slot(s, slot, target_shard);
}

// Alias for reshard().
inline bool rebalance(store* s, int new_shard_count)
{
    return reshard(s, new_shard_count);
}

// Retrieves a value by key (performs lazy expiration on access).
std::pair<item, bool> get(std::string key, store* s);

// Inserts or updates a key-value pair.
void set(std::string key, item val, store* s);

// Deletes a key. Returns 1 if removed, 0 if absent.
int del(std::string key, store* s);

// Creates a store with `shard_count` shards and starts one background expiry
// scanner thread per shard.
store* new_store(int shard_count = 1, long long scan_interval_ms = 1000);
