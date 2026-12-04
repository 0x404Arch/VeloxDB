#include "store/store.hpp"

#include "utils/time_utils.hpp"

#include <string>
#include <unordered_map>
#include <utility>

// NewStore initializes and returns a pointer to a new Store - Constructor
// It allocates memory for the internal map so it's ready for use
store* new_store()
{
    return new store{};
}

// Get retrieves a value by key from the store
// It returns the value and a boolean indicating if the key exists
std::pair<item, bool> get(std::string key, store* s)
{
    auto it = s->data.find(key);

    if (it == s->data.end())
    {
        return {item{}, false};
    }

    // Lazy expiration: remove expired keys on access so they are treated as missing
    if (it->second.expiry_at != 0 && it->second.expiry_at <= utils::currentTimestampMs())
    {
        s->data.erase(it);
        s->stats.expired_keys.fetch_add(1, std::memory_order_relaxed);
        return {item{}, false};
    }

    return {it->second, true};
}

// Set inserts or updates the value for a given key.
// If the key already exists, its value is overwritten.
void set(std::string key, item val, store* s)
{
    s->data[key] = val;
}

// Del removes a key (and its value) from the store.
// If the key does not exist, this operation does nothing.
int del(std::string key, store* s)
{
    auto it = s->data.find(key);

    if (it != s->data.end())
    {
        s->data.erase(it);
        return 1;
    }

    return 0;
}
