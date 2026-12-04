#pragma once

#include <cstddef>
#include <string>
#include <vector>

// Centralized RESP (REdis Serialization Protocol) response encoding.
//
// Every command handler and the server build replies through these helpers
// instead of hand-writing protocol bytes. That keeps the wire format in one
// place and makes it easy to add new reply types.
namespace resp
{
    // Simple string: "+<value>\r\n" (for example "+OK\r\n").
    std::string simple_string(const std::string& value);

    // Error: "-<message>\r\n" (for example "-ERR unknown command\r\n").
    // The caller supplies the complete message, including any "ERR " prefix.
    std::string error(const std::string& message);

    // Integer: ":<value>\r\n".
    std::string integer(long long value);

    // Bulk string: "$<length>\r\n<value>\r\n".
    std::string bulk_string(const std::string& value);

    // Null bulk string: "$-1\r\n".
    std::string null_bulk_string();

    // Array header: "*<count>\r\n".
    std::string array_header(std::size_t count);

    // Array: "*<count>\r\n" followed by already-encoded elements.
    // Elements are passed pre-encoded so arrays can contain any RESP type.
    std::string array(const std::vector<std::string>& encoded_elements);

} // namespace resp
