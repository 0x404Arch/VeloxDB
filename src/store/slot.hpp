#pragma once

#include <cstdint>
#include <string_view>

// Redis Cluster-style hash slot partitioning.
//
// Every key maps to one of 16,384 fixed slots using CRC16(key) % 16384.
// Keys may use the Redis hash-tag syntax (`{tag}`) so only the characters
// inside the first non-empty braces are hashed; this keeps related keys in
// the same slot while still allowing them to be stored together.
constexpr int kHashSlotCount = 16384;
constexpr int kClusterSlotCount = kHashSlotCount;
constexpr int kSlotCount = kHashSlotCount;

// CRC16-CCITT (XMODEM): polynomial 0x1021, initial value 0x0000.
std::uint16_t crc16(std::string_view data);

// Returns the hash slot in [0, kHashSlotCount) that owns `key`.
int hash_slot(std::string_view key);

// Convenience aliases used by callers/tests.
inline int key_slot(std::string_view key)
{
    return hash_slot(key);
}

inline int slot_for_key(std::string_view key)
{
    return hash_slot(key);
}
