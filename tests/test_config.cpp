#include "config/config.hpp"
#include "test_framework.hpp"

#include <cstdlib>
#include <string>

namespace
{

    void clear_config_env()
    {
        unsetenv("PORT");
        unsetenv("SHARDS");
        unsetenv("TTL_SCAN_INTERVAL_MS");
        unsetenv("RDB_PATH");
        unsetenv("RDB_INTERVAL");
        unsetenv("AOF_PATH");
        unsetenv("AOF_SYNC");
    }

    void set_env(const char* name, const char* value)
    {
        setenv(name, value, 1);
    }

} // namespace

TEST_CASE(config_defaults)
{
    clear_config_env();

    const config::Config cfg = config::load();

    CHECK_EQ(cfg.port, 6379);
    CHECK_EQ(cfg.shards, 1);
    CHECK_EQ(cfg.ttl_scan_interval_ms, 1000);
    CHECK_EQ(cfg.rdb_path, std::string("data/dump.json"));
    CHECK_EQ(cfg.rdb_interval, 60);
    CHECK_EQ(cfg.aof_path, std::string("data/appendonly.aof"));
    CHECK_EQ(cfg.aof_sync, std::string("everysec"));
}

TEST_CASE(config_reads_overrides)
{
    clear_config_env();
    set_env("PORT", "6380");
    set_env("SHARDS", "4");
    set_env("TTL_SCAN_INTERVAL_MS", "250");
    set_env("RDB_PATH", "/tmp/dump.json");
    set_env("RDB_INTERVAL", "15");
    set_env("AOF_PATH", "/tmp/appendonly.aof");
    set_env("AOF_SYNC", "ALWAYS");

    const config::Config cfg = config::load();

    CHECK_EQ(cfg.port, 6380);
    CHECK_EQ(cfg.shards, 4);
    CHECK_EQ(cfg.ttl_scan_interval_ms, 250);
    CHECK_EQ(cfg.rdb_path, std::string("/tmp/dump.json"));
    CHECK_EQ(cfg.rdb_interval, 15);
    CHECK_EQ(cfg.aof_path, std::string("/tmp/appendonly.aof"));
    CHECK_EQ(cfg.aof_sync, std::string("always"));

    clear_config_env();
}

TEST_CASE(config_trims_numeric_values)
{
    clear_config_env();
    set_env("PORT", " 6381 ");
    set_env("SHARDS", " 2 ");
    set_env("RDB_INTERVAL", " 30 ");

    const config::Config cfg = config::load();

    CHECK_EQ(cfg.port, 6381);
    CHECK_EQ(cfg.shards, 2);
    CHECK_EQ(cfg.rdb_interval, 30);

    clear_config_env();
}

TEST_CASE(config_invalid_port_falls_back)
{
    clear_config_env();

    set_env("PORT", "abc");
    CHECK_EQ(config::load().port, 6379);

    set_env("PORT", "0");
    CHECK_EQ(config::load().port, 6379);

    set_env("PORT", "70000");
    CHECK_EQ(config::load().port, 6379);

    clear_config_env();
}

TEST_CASE(config_invalid_shards_falls_back)
{
    clear_config_env();

    set_env("SHARDS", "0");
    CHECK_EQ(config::load().shards, 1);

    set_env("SHARDS", "2000");
    CHECK_EQ(config::load().shards, 1);

    clear_config_env();
}

TEST_CASE(config_invalid_ttl_scan_interval_falls_back)
{
    clear_config_env();

    set_env("TTL_SCAN_INTERVAL_MS", "0");
    CHECK_EQ(config::load().ttl_scan_interval_ms, 1000);

    set_env("TTL_SCAN_INTERVAL_MS", "nope");
    CHECK_EQ(config::load().ttl_scan_interval_ms, 1000);

    clear_config_env();
}

TEST_CASE(config_invalid_rdb_interval_falls_back)
{
    clear_config_env();

    set_env("RDB_INTERVAL", "0");
    CHECK_EQ(config::load().rdb_interval, 60);

    set_env("RDB_INTERVAL", "nope");
    CHECK_EQ(config::load().rdb_interval, 60);

    clear_config_env();
}

TEST_CASE(config_invalid_aof_sync_falls_back)
{
    clear_config_env();

    set_env("AOF_SYNC", "sometimes");
    CHECK_EQ(config::load().aof_sync, std::string("everysec"));

    set_env("AOF_SYNC", "  No  ");
    CHECK_EQ(config::load().aof_sync, std::string("no"));

    clear_config_env();
}

TEST_CASE(config_empty_values_use_defaults)
{
    clear_config_env();
    set_env("PORT", "");
    set_env("AOF_PATH", "");

    const config::Config cfg = config::load();

    CHECK_EQ(cfg.port, 6379);
    CHECK_EQ(cfg.aof_path, std::string("data/appendonly.aof"));

    clear_config_env();
}
