#include "protocol/resp.hpp"
#include "test_framework.hpp"

#include <string>
#include <vector>

TEST_CASE(resp_simple_string)
{
    CHECK_EQ(resp::simple_string("OK"), std::string("+OK\r\n"));
    CHECK_EQ(resp::simple_string(""), std::string("+\r\n"));
}

TEST_CASE(resp_error)
{
    CHECK_EQ(resp::error("ERR unknown command"), std::string("-ERR unknown command\r\n"));
}

TEST_CASE(resp_integer)
{
    CHECK_EQ(resp::integer(0), std::string(":0\r\n"));
    CHECK_EQ(resp::integer(42), std::string(":42\r\n"));
    CHECK_EQ(resp::integer(-2), std::string(":-2\r\n"));
}

TEST_CASE(resp_bulk_string)
{
    CHECK_EQ(resp::bulk_string("bar"), std::string("$3\r\nbar\r\n"));
    CHECK_EQ(resp::bulk_string(""), std::string("$0\r\n\r\n"));

    // Binary-safe: embedded NULs are preserved and counted.
    const std::string binary("a\0b", 3);
    CHECK_EQ(resp::bulk_string(binary), std::string("$3\r\na\0b\r\n", 9));
}

TEST_CASE(resp_null_bulk_string)
{
    CHECK_EQ(resp::null_bulk_string(), std::string("$-1\r\n"));
}

TEST_CASE(resp_array_header)
{
    CHECK_EQ(resp::array_header(0), std::string("*0\r\n"));
    CHECK_EQ(resp::array_header(3), std::string("*3\r\n"));
}

TEST_CASE(resp_array)
{
    const std::vector<std::string> elements = {resp::bulk_string("one"), resp::integer(2)};
    CHECK_EQ(resp::array(elements), std::string("*2\r\n$3\r\none\r\n:2\r\n"));

    CHECK_EQ(resp::array({}), std::string("*0\r\n"));
}
