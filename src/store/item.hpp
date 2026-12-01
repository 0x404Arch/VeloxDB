#pragma once

#include <vector>

struct item
{
    std::vector<std::byte> value;
    int64_t expiry_at = 0; // unix timestamp in ms (0 = no expiry)
};
