#pragma once

#include <vector>

struct item
{
    std::vector<std::byte> value;
    int expiry_at; // unix timestamp in ms (0 = no expiry)
};
