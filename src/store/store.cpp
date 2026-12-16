#include "store/store.hpp"

#include "utils/time_utils.hpp"

#include <chrono>
#include <string>
#include <thread>
#include <utility>

namespace
{

// Maximum number of entries a scanner examines per locked chunk. The scanner
// still sweeps the whole shard every cycle, but releases the shard mutex
// between chunks so command handlers are not blocked for a full keyspace scan.
constexpr std::size_t kScanBatch = 256;

} // namespace

store::store(int shard_count, long long scan_interval_ms)
    : shard_count(shard_count > 0 ? shard_count : 1),
      scan_interval_ms(scan_interval_ms > 0 ? scan_interval_ms : 1000)
{
    for (int i = 0; i < this->shard_count; ++i)
    {
        shards.emplace_back();
    }

    // Start one background expiry scanner per shard.
    threads_.reserve(static_cast<std::size_t>(this->shard_count));
    for (int i = 0; i < this->shard_count; ++i)
    {
        threads_.emplace_back([this, i] { scanner_loop(static_cast<std::size_t>(i)); });
    }
}

store::~store()
{
    // Signal the scanners to stop while holding the mutex they wait on so a
    // notification cannot be missed between the predicate check and sleep.
    {
        std::lock_guard<std::mutex> lock(stop_mutex_);
        running_.store(false, std::memory_order_relaxed);
    }
    stop_cv_.notify_all();

    // Join before the store's memory is released.
    for (auto& thread : threads_)
    {
        if (thread.joinable())
        {
            thread.join();
        }
    }
}

std::size_t shard_index(const store* s, std::string_view key)
{
    return std::hash<std::string_view>{}(key) %
           static_cast<std::size_t>(s->shard_count);
}

std::size_t store_size(const store* s)
{
    std::size_t total = 0;

    for (const auto& sh : s->shards)
    {
        std::lock_guard<std::mutex> lock(sh.mutex);
        total += sh.data.size();
    }

    return total;
}

std::pair<item, bool> get(std::string key, store* s)
{
    const std::size_t idx = shard_index(s, key);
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
    const std::size_t idx = shard_index(s, key);
    shard& sh = s->shards[idx];

    std::lock_guard<std::mutex> lock(sh.mutex);
    sh.data[key] = std::move(val);
}

int del(std::string key, store* s)
{
    const std::size_t idx = shard_index(s, key);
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
