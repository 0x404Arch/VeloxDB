#include "store/store.hpp"

#include <string>
#include <unordered_map>
#include <utility>

// NewStore initializes and returns a pointer to a new Store - Constructor
// It allocates memory for the internal map so it's ready for use
store* new_store()
{
    return new store{
        {} // Initialize an empty unordered_map
    };
}

// Get retrieves a value by key from the store
// It returns the value and a boolean indicating if the key exists
std::pair<std::string, bool> get(std::string key, store* s)
{
    auto it = s->data.find(key);

    if (it == s->data.end())
    {
        return {"", false};
    }

    return {it->second, true};
}

// Set inserts or updates the value for a given key.
// If the key already exists, its value is overwritten.
void set(std::string key, std::string val, store* s)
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
