#include "store/slot.hpp"

#include <cstddef>

std::uint16_t crc16(std::string_view data)
{
    std::uint16_t crc = 0;

    for (unsigned char byte : data)
    {
        crc ^= static_cast<std::uint16_t>(byte) << 8;

        for (int bit = 0; bit < 8; ++bit)
        {
            if ((crc & 0x8000U) != 0)
            {
                crc = static_cast<std::uint16_t>((crc << 1) ^ 0x1021U);
            }
            else
            {
                crc = static_cast<std::uint16_t>(crc << 1);
            }
        }
    }

    return crc;
}

int hash_slot(std::string_view key)
{
    // Redis hash tags: if the key contains "{...}" with a non-empty body
    // before any closing brace, only that substring is hashed.
    const std::size_t open = key.find('{');

    if (open != std::string_view::npos)
    {
        const std::size_t close = key.find('}', open + 1);

        if (close != std::string_view::npos && close > open + 1)
        {
            key = key.substr(open + 1, close - open - 1);
        }
    }

    return static_cast<int>(crc16(key) % static_cast<std::uint16_t>(kHashSlotCount));
}
