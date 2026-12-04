#include "commands/registry.hpp"
#include "protocol/resp.hpp"
#include "store/store.hpp"
#include "test_framework.hpp"
#include "utils/string_utils.hpp"

#include <memory>
#include <string>
#include <vector>

namespace
{

    std::string run(store* s, const std::string& name, std::vector<std::string> args = {})
    {
        command cmd{name, std::move(args)};
        return handle_command(s, std::pair<command*, std::string>{&cmd, cmd.name});
    }

    bool contains(const std::string& haystack, const std::string& needle)
    {
        return haystack.find(needle) != std::string::npos;
    }

} // namespace

TEST_CASE(command_set_get_del)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "SET", {"name", "velox"}), std::string("+OK\r\n"));
    CHECK_EQ(run(s.get(), "GET", {"name"}), std::string("$5\r\nvelox\r\n"));
    CHECK_EQ(run(s.get(), "DEL", {"name"}), std::string(":1\r\n"));
    CHECK_EQ(run(s.get(), "DEL", {"name"}), std::string(":0\r\n"));
    CHECK_EQ(run(s.get(), "GET", {"name"}), std::string("$-1\r\n"));
}

TEST_CASE(command_names_are_case_insensitive)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "set", {"key", "value"}), std::string("+OK\r\n"));
    CHECK_EQ(run(s.get(), "GeT", {"key"}), std::string("$5\r\nvalue\r\n"));
    CHECK_EQ(run(s.get(), "dEl", {"key"}), std::string(":1\r\n"));
}

TEST_CASE(command_get_wrong_number_of_arguments)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "GET"),
             std::string("-ERR wrong number of arguments for 'get' command\r\n"));
    CHECK_EQ(run(s.get(), "GET", {"a", "b"}),
             std::string("-ERR wrong number of arguments for 'get' command\r\n"));
}

TEST_CASE(command_set_wrong_number_of_arguments)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "SET", {"key"}),
             std::string("-ERR wrong number of arguments for 'set' command\r\n"));
}

TEST_CASE(command_del_wrong_number_of_arguments)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "DEL"),
             std::string("-ERR wrong number of arguments for 'del' command\r\n"));
}

TEST_CASE(command_expire_wrong_number_of_arguments)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "EXPIRE", {"key"}),
             std::string("-ERR wrong number of arguments for 'expire' command\r\n"));
}

TEST_CASE(command_ttl_wrong_number_of_arguments)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "TTL"),
             std::string("-ERR wrong number of arguments for 'ttl' command\r\n"));
}

TEST_CASE(command_info_wrong_number_of_arguments)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "INFO", {"server", "stats"}),
             std::string("-ERR wrong number of arguments for 'info' command\r\n"));
}

TEST_CASE(command_unknown_command)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "NOPE"), std::string("-ERR unknown command\r\n"));
    CHECK_EQ(s->stats.total_errors.load(), 1LL);
}

TEST_CASE(command_empty_command)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(handle_command(s.get(), std::pair<command*, std::string>{nullptr, ""}),
             std::string("-ERR empty command\r\n"));
    CHECK_EQ(s->stats.total_commands_processed.load(), 0LL);
}

TEST_CASE(command_expire_and_ttl)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "SET", {"key", "value"}), std::string("+OK\r\n"));
    CHECK_EQ(run(s.get(), "TTL", {"key"}), std::string(":-1\r\n"));
    CHECK_EQ(run(s.get(), "EXPIRE", {"key", "100"}), std::string(":1\r\n"));

    const std::string ttl_reply = run(s.get(), "TTL", {"key"});
    CHECK(ttl_reply.rfind(":", 0) == 0);

    const long long ttl = std::stoll(ttl_reply.substr(1));
    CHECK(ttl >= 99);
    CHECK(ttl <= 100);
}

TEST_CASE(command_expire_missing_key)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "EXPIRE", {"missing", "10"}), std::string(":0\r\n"));
}

TEST_CASE(command_expire_invalid_seconds)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "EXPIRE", {"key", "soon"}),
             std::string("-ERR value is not an integer or out of range\r\n"));
}

TEST_CASE(command_expired_key_is_invisible)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "SET", {"key", "value"}), std::string("+OK\r\n"));
    CHECK_EQ(run(s.get(), "EXPIRE", {"key", "-1"}), std::string(":1\r\n"));
    CHECK_EQ(run(s.get(), "GET", {"key"}), std::string("$-1\r\n"));
    CHECK_EQ(run(s.get(), "TTL", {"key"}), std::string(":-2\r\n"));
    CHECK_EQ(s->stats.expired_keys.load(), 1LL);
}

TEST_CASE(command_ttl_missing_key)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "TTL", {"missing"}), std::string(":-2\r\n"));
}

TEST_CASE(command_keyspace_hit_miss_metrics)
{
    std::unique_ptr<store> s(new_store());

    run(s.get(), "SET", {"key", "value"});
    run(s.get(), "GET", {"key"});
    run(s.get(), "GET", {"missing"});

    CHECK_EQ(s->stats.keyspace_hits.load(), 1LL);
    CHECK_EQ(s->stats.keyspace_misses.load(), 1LL);
}

TEST_CASE(command_total_and_per_command_metrics)
{
    std::unique_ptr<store> s(new_store());

    run(s.get(), "SET", {"key", "value"});
    run(s.get(), "GET", {"key"});
    run(s.get(), "GET", {"key", "extra"});

    CHECK_EQ(s->stats.total_commands_processed.load(), 3LL);
    CHECK_EQ(s->stats.total_errors.load(), 1LL);

    CHECK_EQ(s->stats.command_stats().at("SET").calls.load(), 1LL);
    CHECK_EQ(s->stats.command_stats().at("GET").calls.load(), 2LL);
    CHECK_EQ(s->stats.command_stats().at("GET").errors.load(), 1LL);
}

TEST_CASE(command_info_default_contains_all_sections)
{
    std::unique_ptr<store> s(new_store());
    s->stats.tcp_port.store(6380);

    run(s.get(), "SET", {"key", "value"});
    run(s.get(), "EXPIRE", {"key", "100"});

    const std::string reply = run(s.get(), "INFO");

    CHECK(contains(reply, "# Server\r\n"));
    CHECK(contains(reply, "# Clients\r\n"));
    CHECK(contains(reply, "# Memory\r\n"));
    CHECK(contains(reply, "# Stats\r\n"));
    CHECK(contains(reply, "# Commandstats\r\n"));
    CHECK(contains(reply, "# Keyspace\r\n"));
    CHECK(contains(reply, "tcp_port:6380\r\n"));
    CHECK(contains(reply, "db0:keys=1,expires=1"));
    CHECK(contains(reply, "cmdstat_set:calls=1"));
    CHECK(contains(reply, "cmdstat_expire:calls=1"));
}

TEST_CASE(command_info_section_filtering)
{
    std::unique_ptr<store> s(new_store());

    const std::string server = run(s.get(), "INFO", {"server"});
    CHECK(contains(server, "# Server\r\n"));
    CHECK(!contains(server, "# Stats\r\n"));

    const std::string stats = run(s.get(), "INFO", {"STATS"});
    CHECK(contains(stats, "# Stats\r\n"));
    CHECK(!contains(stats, "# Server\r\n"));

    const std::string all = run(s.get(), "INFO", {"all"});
    CHECK(contains(all, "# Server\r\n"));
    CHECK(contains(all, "# Keyspace\r\n"));
}

TEST_CASE(command_info_unknown_section_is_empty_bulk)
{
    std::unique_ptr<store> s(new_store());

    CHECK_EQ(run(s.get(), "INFO", {"nonsense"}), std::string("$0\r\n\r\n"));
}

TEST_CASE(command_info_keyspace_omits_empty_db)
{
    std::unique_ptr<store> s(new_store());

    const std::string reply = run(s.get(), "INFO", {"keyspace"});
    CHECK(contains(reply, "# Keyspace\r\n"));
    CHECK(!contains(reply, "db0:"));
}

TEST_CASE(command_info_reports_error_counters)
{
    std::unique_ptr<store> s(new_store());

    run(s.get(), "GET");
    const std::string reply = run(s.get(), "INFO", {"commandstats"});

    CHECK(contains(reply, "cmdstat_get:calls=1"));
    CHECK(contains(reply, "errors=1"));
}
