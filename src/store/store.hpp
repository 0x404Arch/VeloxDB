#pragma once

#include "metrics/metrics.hpp"
#include "store/item.hpp"

#include <string>
#include <unordered_map>
#include <utility>

// Store represents a simple in-memory key-value store.
// It uses a map to store string keys and values.
struct store
{
    std::unordered_map<std::string, item> data; // holds the actual key-value pairs
    metrics::metrics stats;                     // atomic runtime counters exposed by INFO
};

// Creates and returns a new Store
store* new_store();

// Retrieves a value by key
std::pair<item, bool> get(std::string key, store* s);

// Inserts or updates a key-value pair
void set(std::string key, item val, store* s);

// Deletes a key
int del(std::string key, store* s);
