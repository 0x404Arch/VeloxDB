#include "store/store.hpp"

#include "utils/logger.hpp"
#include "utils/time_utils.hpp"

#include <algorithm>
#include <chrono>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace
{

// Maximum number of entries a scanner examines per locked chunk. The scanner
// still sweeps the whole shard every cycle, but releases the shard mutex
// between chunks so command handlers are not blocked for a full keyspace scan.
constexpr std::size_t kScanBatch = 256;

// Assign the 16,384 slots across `shard_count` shards as contiguous balanced
// ranges. For example 4 shards get 4096 slots each; 3 shards get 5462, 5461,
// 5461 slots.
void assign_balanced_slots(std::array<std::uint16_t, kHashSlotCount>& owners, int shard_count)
{
    for (int slot = 0; slot < kHashSlotCount; ++slot)
    {
        owners[static_cast<std::size_t>(slot)] = static_cast<std::uint16_t>(
            (static_cast<long long>(slot) * shard_count) / kHashSlotCount);
    }
}

} // namespace

store::store(int shard_count, long long scan_interval_ms)
    : shard_count(shard_count > 0 ? shard_count : 1),
      scan_interval_ms(scan_interval_ms > 0 ? scan_interval_ms : 1000)
{
    assign_balanced_slots(slot_owners, this->shard_count);

    for (int i = 0; i < this->shard_count; ++i)
    {
        shards.emplace_back();
    }

    start_scanners();
}

store::~store()
{
    stop_scanners();
}

void store::start_scanners()
{
    running_.store(true, std::memory_order_relaxed);
    threads_.clear();
    threads_.reserve(static_cast<std::size_t>(shard_count));

    try
    {
        for (int i = 0; i < shard_count; ++i)
        {
            threads_.emplace_back([this, i] { scanner_loop(static_cast<std::size_t>(i)); });
        }
    }
    catch (const std::system_error& e)
    {
        utils::Logger::error("Store: could not start expiry scanner thread: " +
                             std::string(e.what()));
        stop_scanners();
    }
}

void store::stop_scanners()
{
    std::vector<std::thread> to_join;

    // Signal the scanners to stop while holding the mutex they wait on so a
    // notification cannot be missed between the predicate check and sleep.
    {
        std::lock_guard<std::mutex> lock(stop_mutex_);
        running_.store(false, std::memory_order_relaxed);
        stop_cv_.notify_all();
        to_join.swap(threads_);
    }

    // Join before the store's memory is released or shards are resized.
    for (auto& thread : to_join)
    {
        if (thread.joinable())
        {
            thread.join();
        }
    }
}

std::size_t shard_index(const store* s, std::string_view key)
{
    if (s == nullptr)
    {
        return 0;
    }

    const int slot = hash_slot(key);
    std::shared_lock<std::shared_mutex> route(s->routing_mutex);
    return static_cast<std::size_t>(s->slot_owners[static_cast<std::size_t>(slot)]);
}

int slot_owner(const store* s, int slot)
{
    if (s == nullptr || slot < 0 || slot >= kHashSlotCount)
    {
        return -1;
    }

    std::shared_lock<std::shared_mutex> route(s->routing_mutex);
    return static_cast<int>(s->slot_owners[static_cast<std::size_t>(slot)]);
}

int shard_for_slot(const store* s, int slot)
{
    return slot_owner(s, slot);
}

std::size_t store_size(const store* s)
{
    if (s == nullptr)
    {
        return 0;
    }

    std::shared_lock<std::shared_mutex> route(s->routing_mutex);
    std::size_t total = 0;

    for (const auto& sh : s->shards)
    {
        std::lock_guard<std::mutex> lock(sh.mutex);
        total += sh.data.size();
    }

    return total;
}

long long count_keys_in_slot(const store* s, int slot)
{
    if (s == nullptr || slot < 0 || slot >= kHashSlotCount)
    {
        return -1;
    }

    std::shared_lock<std::shared_mutex> route(s->routing_mutex);
    const std::size_t idx = s->slot_owners[static_cast<std::size_t>(slot)];
    shard& sh = const_cast<store*>(s)->shards[idx];

    const long long now = utils::currentTimestampMs();
    long long count = 0;

    std::lock_guard<std::mutex> lock(sh.mutex);

    for (const auto& [key, value] : sh.data)
    {
        if (hash_slot(key) != slot)
        {
            continue;
        }

        if (value.expiry_at != 0 && value.expiry_at <= now)
        {
            continue;
        }

        ++count;
    }

    return count;
}

std::vector<std::string> keys_in_slot(const store* s, int slot, std::size_t limit)
{
    std::vector<std::string> keys;

    if (s == nullptr || slot < 0 || slot >= kHashSlotCount)
    {
        return keys;
    }

    std::shared_lock<std::shared_mutex> route(s->routing_mutex);
    const std::size_t idx = s->slot_owners[static_cast<std::size_t>(slot)];
    shard& sh = const_cast<store*>(s)->shards[idx];

    const long long now = utils::currentTimestampMs();

    std::lock_guard<std::mutex> lock(sh.mutex);

    for (const auto& [key, value] : sh.data)
    {
        if (hash_slot(key) != slot)
        {
            continue;
        }

        if (value.expiry_at != 0 && value.expiry_at <= now)
        {
            continue;
        }

        keys.push_back(key);

        if (limit != 0 && keys.size() >= limit)
        {
            break;
        }
    }

    return keys;
}

bool move_slot(store* s, int slot, int target_shard)
{
    if (slot < 0 || slot >= kHashSlotCount)
    {
        return false;
    }

    return move_slot_range(s, slot, slot, target_shard);
}

bool move_slot_range(store* s, int first_slot, int last_slot, int target_shard)
{
    if (s == nullptr || first_slot < 0 || last_slot >= kHashSlotCount || first_slot > last_slot)
    {
        return false;
    }

    // Exclusive routing lock blocks all key operations while we migrate keys
    // and swap the ownership entries, so no caller observes a split slot.
    std::unique_lock<std::shared_mutex> route(s->routing_mutex);

    if (target_shard < 0 || target_shard >= s->shard_count)
    {
        return false;
    }

    std::vector<int> touched;
    bool ownership_changes = false;

    for (int slot = first_slot; slot <= last_slot; ++slot)
    {
        const int old_owner = static_cast<int>(s->slot_owners[static_cast<std::size_t>(slot)]);
        if (old_owner != target_shard)
        {
            ownership_changes = true;
            touched.push_back(old_owner);
        }
    }

    if (!ownership_changes)
    {
        return true;
    }

    touched.push_back(target_shard);
    std::sort(touched.begin(), touched.end());
    touched.erase(std::unique(touched.begin(), touched.end()), touched.end());

    // Lock participating shards in ascending order so concurrent snapshots
    // and expiry scanners can never deadlock with a migration.
    std::vector<std::unique_lock<std::mutex>> locks;
    locks.reserve(touched.size());

    for (int idx : touched)
    {
        locks.emplace_back(s->shards[static_cast<std::size_t>(idx)].mutex);
    }

    std::vector<std::pair<std::string, item>> moved;

    for (int idx : touched)
    {
        if (idx == target_shard)
        {
            continue;
        }

        auto& data = s->shards[static_cast<std::size_t>(idx)].data;

        for (auto it = data.begin(); it != data.end();)
        {
            const int key_slot = hash_slot(it->first);

            if (key_slot >= first_slot && key_slot <= last_slot)
            {
                moved.emplace_back(it->first, std::move(it->second));
                it = data.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }

    auto& target_data = s->shards[static_cast<std::size_t>(target_shard)].data;

    for (auto& [key, value] : moved)
    {
        target_data.emplace(std::move(key), std::move(value));
    }

    for (int slot = first_slot; slot <= last_slot; ++slot)
    {
        s->slot_owners[static_cast<std::size_t>(slot)] =
            static_cast<std::uint16_t>(target_shard);
    }

    s->config_epoch.fetch_add(1, std::memory_order_relaxed);
    return true;
}

bool reshard(store* s, int new_shard_count)
{
    if (s == nullptr || new_shard_count < 1 || new_shard_count > kMaxShards)
    {
        return false;
    }

    std::lock_guard<std::mutex> serial(s->reshard_mutex_);

    // Scanner threads hold direct references into s->shards, so stop and join
    // them before replacing the shard container.
    s->stop_scanners();

    std::deque<shard> new_shards;
    for (int i = 0; i < new_shard_count; ++i)
    {
        new_shards.emplace_back();
    }

    {
        std::unique_lock<std::shared_mutex> route(s->routing_mutex);

        std::array<std::uint16_t, kHashSlotCount> new_owners{};
        assign_balanced_slots(new_owners, new_shard_count);

        // Lock all old shards in order while redistributing their entries into
        // the pre-built new shards. The new shards are not visible yet.
        std::vector<std::unique_lock<std::mutex>> locks;
        locks.reserve(s->shards.size());

        for (auto& sh : s->shards)
        {
            locks.emplace_back(sh.mutex);
        }

        for (auto& sh : s->shards)
        {
            for (auto& [key, value] : sh.data)
            {
                const int slot = hash_slot(key);
                const int idx = static_cast<int>(new_owners[static_cast<std::size_t>(slot)]);
                new_shards[static_cast<std::size_t>(idx)].data.emplace(key, std::move(value));
            }
        }

        // Publish the new shard set and routing table atomically under the
        // exclusive routing lock. `new_shards` now holds the old shards; its
        // old mutexes remain locked until `locks` is destroyed below.
        s->shards.swap(new_shards);
        s->shard_count = new_shard_count;
        s->slot_owners = new_owners;
        s->config_epoch.fetch_add(1, std::memory_order_relaxed);
    }

    // Release the old shard memory once every lock has been dropped.
    new_shards.clear();

    // Restart one expiry scanner per shard in the new topology.
    s->start_scanners();
    return true;
}

std::pair<item, bool> get(std::string key, store* s)
{
    const int slot = hash_slot(key);
    std::shared_lock<std::shared_mutex> route(s->routing_mutex);
    const std::size_t idx = s->slot_owners[static_cast<std::size_t>(slot)];
    shard& sh = s->shards[idx];

    std::lock_guard<std::mutex> lock(sh.mutex);
    auto it = sh.data.find(key);

    if (it == sh.data.end())
    {
        return {item{}, false};
    }

    // Lazy expiration: remove expired keys on access so they are treated as missing
    if (it->second.expiry_at != 0 && it->second.expiry_at <= utils::currentTimestampMs())
    {
        sh.data.erase(it);
        s->stats.expired_keys.fetch_add(1, std::memory_order_relaxed);
        return {item{}, false};
    }

    return {it->second, true};
}

void set(std::string key, item val, store* s)
{
    const int slot = hash_slot(key);
    std::shared_lock<std::shared_mutex> route(s->routing_mutex);
    const std::size_t idx = s->slot_owners[static_cast<std::size_t>(slot)];
    shard& sh = s->shards[idx];

    std::lock_guard<std::mutex> lock(sh.mutex);
    sh.data[key] = std::move(val);
}

int del(std::string key, store* s)
{
    const int slot = hash_slot(key);
    std::shared_lock<std::shared_mutex> route(s->routing_mutex);
    const std::size_t idx = s->slot_owners[static_cast<std::size_t>(slot)];
    shard& sh = s->shards[idx];

    std::lock_guard<std::mutex> lock(sh.mutex);
    auto it = sh.data.find(key);

    if (it == sh.data.end())
    {
        return 0;
    }

    sh.data.erase(it);
    return 1;
}

void store::scanner_loop(std::size_t shard_idx)
{
    shard& sh = shards[shard_idx];
    std::vector<std::string> expired_keys;
    expired_keys.reserve(kScanBatch);

    while (running_.load(std::memory_order_relaxed))
    {
        const long long now = utils::currentTimestampMs();

        // Sweep the whole shard once per cycle in bounded chunks. Holding the
        // lock only for a chunk keeps the worst-case pause short even when a
        // shard contains many keys.
        bool sweep_done = false;

        {
            std::lock_guard<std::mutex> lock(sh.mutex);
            sh.scan_bucket = 0;
        }

        while (running_.load(std::memory_order_relaxed) && !sweep_done)
        {
            {
                std::lock_guard<std::mutex> lock(sh.mutex);

                const std::size_t bucket_count = sh.data.bucket_count();

                if (bucket_count == 0)
                {
                    sweep_done = true;
                }
                else
                {
                    if (sh.scan_bucket >= bucket_count)
                    {
                        sh.scan_bucket = 0;
                    }

                    expired_keys.clear();
                    std::size_t examined = 0;

                    while (sh.scan_bucket < bucket_count && examined < kScanBatch)
                    {
                        const std::size_t bucket = sh.scan_bucket;

                        for (auto it = sh.data.begin(bucket); it != sh.data.end(bucket); ++it)
                        {
                            ++examined;

                            if (it->second.expiry_at != 0 && it->second.expiry_at <= now)
                            {
                                expired_keys.push_back(it->first);
                            }
                        }

                        ++sh.scan_bucket;
                    }

                    sweep_done = sh.scan_bucket >= bucket_count;

                    if (!expired_keys.empty())
                    {
                        long long removed = 0;

                        for (const std::string& key : expired_keys)
                        {
                            removed += static_cast<long long>(sh.data.erase(key));
                        }

                        if (removed > 0)
                        {
                            // Update before releasing the lock so a caller that
                            // observes the key gone also sees the counter bumped.
                            stats.expired_keys.fetch_add(removed, std::memory_order_relaxed);
                        }
                    }
                }
            }

            if (!sweep_done)
            {
                std::this_thread::yield();
            }
        }

        // Wait for the next cycle, waking promptly on shutdown.
        std::unique_lock<std::mutex> lk(stop_mutex_);
        stop_cv_.wait_for(lk, std::chrono::milliseconds(scan_interval_ms),
                          [this] { return !running_.load(std::memory_order_relaxed); });
    }
}

store* new_store(int shard_count, long long scan_interval_ms)
{
    return new store(shard_count, scan_interval_ms);
}
