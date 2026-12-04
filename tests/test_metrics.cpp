#include "metrics/metrics.hpp"
#include "test_framework.hpp"

#include <string>

TEST_CASE(metrics_start_at_zero)
{
    metrics::metrics m;

    CHECK_EQ(m.total_connections_received.load(), 0LL);
    CHECK_EQ(m.connected_clients.load(), 0LL);
    CHECK_EQ(m.rejected_connections.load(), 0LL);
    CHECK_EQ(m.total_net_input_bytes.load(), 0LL);
    CHECK_EQ(m.total_net_output_bytes.load(), 0LL);
    CHECK_EQ(m.total_commands_processed.load(), 0LL);
    CHECK_EQ(m.total_errors.load(), 0LL);
    CHECK_EQ(m.keyspace_hits.load(), 0LL);
    CHECK_EQ(m.keyspace_misses.load(), 0LL);
    CHECK_EQ(m.expired_keys.load(), 0LL);
    CHECK_EQ(m.evicted_keys.load(), 0LL);
    CHECK_EQ(m.aof_commands_written.load(), 0LL);
    CHECK_EQ(m.tcp_port.load(), 0);
    CHECK(m.command_stats().empty());
}

TEST_CASE(metrics_record_command_accumulates)
{
    metrics::metrics m;

    m.record_command("SET", 10, false);
    m.record_command("SET", 5, true);
    m.record_command("GET", 3, false);

    CHECK_EQ(m.command_stats().size(), static_cast<size_t>(2));

    const auto& set = m.command_stats().at("SET");
    CHECK_EQ(set.calls.load(), 2LL);
    CHECK_EQ(set.usec.load(), 15LL);
    CHECK_EQ(set.errors.load(), 1LL);

    const auto& get = m.command_stats().at("GET");
    CHECK_EQ(get.calls.load(), 1LL);
    CHECK_EQ(get.usec.load(), 3LL);
    CHECK_EQ(get.errors.load(), 0LL);
}

TEST_CASE(metrics_reset_command_stats)
{
    metrics::metrics m;

    m.record_command("SET", 10, false);
    CHECK_EQ(m.command_stats().size(), static_cast<size_t>(1));

    m.reset_command_stats();
    CHECK(m.command_stats().empty());

    m.record_command("SET", 1, false);
    CHECK_EQ(m.command_stats().size(), static_cast<size_t>(1));
    CHECK_EQ(m.command_stats().at("SET").calls.load(), 1LL);
}

TEST_CASE(metrics_uptime)
{
    metrics::metrics m;

    CHECK(m.uptime_seconds() >= 0);
    CHECK(m.uptime_days() >= 0);
    CHECK_EQ(m.instantaneous_ops_per_sec(), 0LL);
}
