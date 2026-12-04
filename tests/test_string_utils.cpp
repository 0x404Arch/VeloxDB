#include "test_framework.hpp"
#include "utils/string_utils.hpp"

#include <cstddef>
#include <string>
#include <vector>

TEST_CASE(string_utils_trim)
{
    CHECK_EQ(utils::trim("  hello  "), std::string("hello"));
    CHECK_EQ(utils::trim("\t\nhello\r\n"), std::string("hello"));
    CHECK_EQ(utils::trim(""), std::string(""));
    CHECK_EQ(utils::trim("   "), std::string(""));
    CHECK_EQ(utils::trim("a b"), std::string("a b"));
}

TEST_CASE(string_utils_case_conversion)
{
    CHECK_EQ(utils::toLower("HeLLo"), std::string("hello"));
    CHECK_EQ(utils::toUpper("HeLLo"), std::string("HELLO"));
    CHECK_EQ(utils::toLower(""), std::string(""));
    CHECK_EQ(utils::toUpper("123!@#"), std::string("123!@#"));
}

TEST_CASE(string_utils_byte_conversion_roundtrip)
{
    const std::string input("hello\0world", 11);
    const std::vector<std::byte> bytes = utils::stringToBytes(input);

    CHECK_EQ(bytes.size(), static_cast<size_t>(11));
    CHECK_EQ(utils::bytesToString(bytes), input);
}

TEST_CASE(string_utils_empty_byte_conversion)
{
    CHECK(utils::stringToBytes("").empty());
    CHECK_EQ(utils::bytesToString({}), std::string(""));
}
