#pragma once

#include "store/item.hpp"

#include <string>
#include <unordered_map>
#include <utility>

// Store represents a simple in-memory key-value store.
// It uses a map to store string keys and values.
struct store
{
    std::unordered_map<std::string, item> data; // holds the actual key-value pairs
};

// Creates and returns a new Store
store* new_store();

// Retrieves a value by key
std::pair<item, bool> get(std::string key, store* s);

// Inserts or updates a key-value pair
void set(std::string key, std::string val, store* s);

// Deletes a key
int del(std::string key, store* s);
