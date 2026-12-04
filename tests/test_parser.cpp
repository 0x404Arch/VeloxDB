#include "protocol/parser.hpp"
#include "protocol/resp.hpp"
#include "test_framework.hpp"

#include <string>
#include <vector>

namespace
{

    std::string encode(const std::vector<std::string>& parts)
    {
        std::vector<std::string> encoded;
        encoded.reserve(parts.size());

        for (const std::string& part : parts)
        {
            encoded.push_back(resp::bulk_string(part));
        }

        return resp::array(encoded);
    }

} // namespace

TEST_CASE(parser_reads_complete_command)
{
    const std::string buffer = encode({"SET", "name", "velox"});
    size_t pos = 0;

    auto [cmd, err] = parser(buffer, pos);

    CHECK(cmd != nullptr);
    CHECK(err.empty());
    CHECK_EQ(cmd->name, std::string("SET"));
    CHECK_EQ(cmd->args.size(), static_cast<size_t>(2));
    CHECK_EQ(cmd->args[0], std::string("name"));
    CHECK_EQ(cmd->args[1], std::string("velox"));
    CHECK_EQ(pos, buffer.size());

    delete cmd;
}

TEST_CASE(parser_uppercases_command_name)
{
    const std::string buffer = encode({"get", "name"});
    size_t pos = 0;

    auto [cmd, err] = parser(buffer, pos);

    CHECK(cmd != nullptr);
    CHECK(err.empty());
    CHECK_EQ(cmd->name, std::string("GET"));
    CHECK_EQ(cmd->args.size(), static_cast<size_t>(1));

    delete cmd;
}

TEST_CASE(parser_reports_incomplete_header)
{
    const std::string buffer = "*2\r\n$3\r\nGE";
    size_t pos = 0;

    auto [cmd, err] = parser(buffer, pos);

    CHECK(cmd == nullptr);
    CHECK(err.empty());
    CHECK_EQ(pos, static_cast<size_t>(0));
}

TEST_CASE(parser_reports_incomplete_bulk_value)
{
    const std::string buffer = "*2\r\n$3\r\nGET\r\n$4\r\nnam";
    size_t pos = 0;

    auto [cmd, err] = parser(buffer, pos);

    CHECK(cmd == nullptr);
    CHECK(err.empty());
    CHECK_EQ(pos, static_cast<size_t>(0));
}

TEST_CASE(parser_rejects_non_array_header)
{
    const std::string buffer = "PING\r\n";
    size_t pos = 0;

    auto [cmd, err] = parser(buffer, pos);

    CHECK(cmd == nullptr);
    CHECK_EQ(err, std::string("unexpected array"));
    CHECK_EQ(pos, static_cast<size_t>(0));
}

TEST_CASE(parser_rejects_invalid_array_count)
{
    size_t pos = 0;

    auto [cmd, err] = parser("*abc\r\n", pos);
    CHECK(cmd == nullptr);
    CHECK_EQ(err, std::string("invalid array count"));
    CHECK_EQ(pos, static_cast<size_t>(0));
}

TEST_CASE(parser_rejects_negative_array_count)
{
    size_t pos = 0;

    auto [cmd, err] = parser("*-1\r\n", pos);
    CHECK(cmd == nullptr);
    CHECK_EQ(err, std::string("invalid array count"));
}

TEST_CASE(parser_rejects_empty_command)
{
    size_t pos = 0;

    auto [cmd, err] = parser("*0\r\n", pos);
    CHECK(cmd == nullptr);
    CHECK_EQ(err, std::string("empty command"));
}

TEST_CASE(parser_rejects_non_bulk_element)
{
    size_t pos = 0;

    auto [cmd, err] = parser("*1\r\n+OK\r\n", pos);
    CHECK(cmd == nullptr);
    CHECK_EQ(err, std::string("unexpected bulk string"));
}

TEST_CASE(parser_rejects_invalid_bulk_length)
{
    size_t pos = 0;

    auto [cmd, err] = parser("*1\r\n$abc\r\n", pos);
    CHECK(cmd == nullptr);
    CHECK_EQ(err, std::string("invalid bulk string length"));
}

TEST_CASE(parser_rejects_negative_bulk_length)
{
    size_t pos = 0;

    auto [cmd, err] = parser("*1\r\n$-1\r\n", pos);
    CHECK(cmd == nullptr);
    CHECK_EQ(err, std::string("invalid bulk string length"));
}

TEST_CASE(parser_supports_pipelined_commands)
{
    const std::string buffer = encode({"SET", "a", "1"}) + encode({"GET", "a"});
    size_t pos = 0;

    auto [first, first_err] = parser(buffer, pos);
    CHECK(first != nullptr);
    CHECK(first_err.empty());
    CHECK_EQ(first->name, std::string("SET"));

    const size_t first_end = pos;

    auto [second, second_err] = parser(buffer, pos);
    CHECK(second != nullptr);
    CHECK(second_err.empty());
    CHECK_EQ(second->name, std::string("GET"));
    CHECK_EQ(second->args[0], std::string("a"));
    CHECK(pos > first_end);
    CHECK_EQ(pos, buffer.size());

    delete first;
    delete second;
}

TEST_CASE(parser_preserves_binary_values)
{
    const std::string binary("a\0b", 3);
    const std::string buffer = encode({"SET", "key", binary});
    size_t pos = 0;

    auto [cmd, err] = parser(buffer, pos);

    CHECK(cmd != nullptr);
    CHECK(err.empty());
    CHECK_EQ(cmd->args[1].size(), static_cast<size_t>(3));
    CHECK_EQ(cmd->args[1], binary);

    delete cmd;
}

TEST_CASE(parser_leaves_partial_second_command_buffered)
{
    const std::string first = encode({"SET", "a", "1"});
    const std::string second = encode({"GET", "a"});
    const std::string buffer = first + second.substr(0, 5);
    size_t pos = 0;

    auto [cmd, err] = parser(buffer, pos);
    CHECK(cmd != nullptr);
    CHECK(err.empty());
    CHECK_EQ(pos, first.size());

    const size_t second_start = pos;
    auto [partial, partial_err] = parser(buffer, pos);
    CHECK(partial == nullptr);
    CHECK(partial_err.empty());
    CHECK_EQ(pos, second_start);

    delete cmd;
}
