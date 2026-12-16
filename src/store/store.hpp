#pragma once

#include "metrics/metrics.hpp"
#include "store/item.hpp"

#include <atomic>
#include <cstddef>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

// One partition of the keyspace. Keys are assigned to a shard by hashing the
// key, so each key lives in exactly one shard and all operations on a key
// touch exactly one shard's mutex.
struct shard
{
    mutable std::mutex mutex;                   // guards `data`
    std::unordered_map<std::string, item> data; // keys mapped to this shard
    std::size_t scan_bucket = 0;                // scanner sweep cursor
};

// Store is a fixed number of shards (configured via SHARDS at startup; no
// resharding yet). It is thread-safe: command handlers lock only the shard
// that owns the key they touch, and a background scanner thread per shard
// proactively evicts expired keys so they do not linger until the next access.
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

  private:
    std::vector<std::thread> threads_; // one scanner thread per shard
    std::mutex stop_mutex_;            // guards the stop condition
    std::condition_variable stop_cv_;  // wakes scanners promptly on shutdown

    void scanner_loop(std::size_t shard_idx);
};

// Returns the shard that owns `key` (hash partitioning).
std::size_t shard_index(const store* s, std::string_view key);

// Total number of entries across all shards (used by INFO and tests).
std::size_t store_size(const store* s);

// Retrieves a value by key (performs lazy expiration on access).
std::pair<item, bool> get(std::string key, store* s);

// Inserts or updates a key-value pair.
void set(std::string key, item val, store* s);

// Deletes a key. Returns 1 if removed, 0 if absent.
int del(std::string key, store* s);

// Creates a store with `shard_count` shards and starts one background expiry
// scanner thread per shard.
store* new_store(int shard_count = 1, long long scan_interval_ms = 1000);
