#include "config/config.hpp"
#include "persistence/aof.hpp"
#include "persistence/replay.hpp"
#include "protocol/parser.hpp"
#include "protocol/resp.hpp"
#include "store/store.hpp"
#include "test_framework.hpp"
#include "utils/string_utils.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

namespace
{

    struct temp_dir
    {
        temp_dir()
        {
            std::string pattern =
                (std::filesystem::temp_directory_path() / "velox_tests_XXXXXX").string();
            std::vector<char> buffer(pattern.begin(), pattern.end());
            buffer.push_back('\0');

            char* created = mkdtemp(buffer.data());
            path = created != nullptr ? std::string(created) : std::string(".");
        }

        ~temp_dir()
        {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }

        std::string file(const std::string& name) const
        {
            return (std::filesystem::path(path) / name).string();
        }

        std::string path;
    };

    void reset_aof()
    {
        persistence::aof_set_replaying(false);
        persistence::aof_close();
    }

    std::string read_file(const std::string& path)
    {
        std::ifstream in(path, std::ios::binary);
        std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        return content;
    }

    void write_file(const std::string& path, const std::string& content)
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
    }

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

TEST_CASE(aof_init_creates_file_with_header)
{
    reset_aof();
    temp_dir dir;
    config::Config cfg;
    cfg.aof_path = dir.file("appendonly.aof");
    cfg.aof_sync = "always";

    persistence::aof_init(cfg);
    persistence::aof_flush();
    persistence::aof_close();

    CHECK_EQ(read_file(cfg.aof_path), std::string("# VeloxDB AOF v2\n"));
}

TEST_CASE(aof_append_writes_readable_lines)
{
    reset_aof();
    temp_dir dir;
    config::Config cfg;
    cfg.aof_path = dir.file("appendonly.aof");
    cfg.aof_sync = "always";

    persistence::aof_init(cfg);

    command set_cmd{"SET", {"key", "value"}};
    command del_cmd{"DEL", {"key"}};
    command expire_cmd{"EXPIRE", {"key", "10"}};

    CHECK(persistence::aof_append(&set_cmd));
    CHECK(persistence::aof_append(&del_cmd));
    CHECK(persistence::aof_append(&expire_cmd));

    persistence::aof_close();

    const std::string content = read_file(cfg.aof_path);
    CHECK(content.find("SET key value\n") != std::string::npos);
    CHECK(content.find("DEL key\n") != std::string::npos);
    CHECK(content.find("EXPIRE key 10\n") != std::string::npos);
}

TEST_CASE(aof_append_quotes_special_arguments)
{
    reset_aof();
    temp_dir dir;
    config::Config cfg;
    cfg.aof_path = dir.file("appendonly.aof");
    cfg.aof_sync = "always";

    persistence::aof_init(cfg);

    command cmd{"SET", {"hello world", "line\nbreak\"quote\\slash"}};
    CHECK(persistence::aof_append(&cmd));

    persistence::aof_close();

    const std::string content = read_file(cfg.aof_path);
    CHECK(content.find("SET \"hello world\" ") != std::string::npos);
    CHECK(content.find("\\n") != std::string::npos);
    CHECK(content.find("\\\"") != std::string::npos);
    CHECK(content.find("\\\\") != std::string::npos);
}

TEST_CASE(aof_append_is_noop_when_closed)
{
    reset_aof();

    command cmd{"SET", {"key", "value"}};
    CHECK(!persistence::aof_append(&cmd));
    CHECK(!persistence::aof_append(nullptr));
}

TEST_CASE(aof_replaying_suppresses_appends)
{
    reset_aof();
    temp_dir dir;
    config::Config cfg;
    cfg.aof_path = dir.file("appendonly.aof");
    cfg.aof_sync = "always";

    persistence::aof_init(cfg);
    persistence::aof_set_replaying(true);

    command cmd{"SET", {"key", "value"}};
    CHECK(!persistence::aof_append(&cmd));

    persistence::aof_set_replaying(false);
    CHECK(persistence::aof_append(&cmd));

    persistence::aof_close();

    const std::string content = read_file(cfg.aof_path);
    CHECK_EQ(content.find("SET key value\n"), std::string("# VeloxDB AOF v2\n").size());
}

TEST_CASE(aof_replay_readable_format)
{
    reset_aof();
    temp_dir dir;
    config::Config cfg;
    cfg.aof_path = dir.file("appendonly.aof");

    write_file(cfg.aof_path,
               "# VeloxDB AOF v2\n"
               "SET name velox\n"
               "EXPIRE name 100\n"
               "DEL missing\n"
               "SET \"hello world\" \"line\\nvalue\"\n");

    std::unique_ptr<store> s(new_store());
    persistence::aof_replay(s.get(), cfg);

    auto [name_value, name_found] = get("name", s.get());
    CHECK(name_found);
    CHECK_EQ(utils::bytesToString(name_value.value), std::string("velox"));
    CHECK(name_value.expiry_at > 0);

    auto [quoted_value, quoted_found] = get("hello world", s.get());
    CHECK(quoted_found);
    CHECK_EQ(utils::bytesToString(quoted_value.value), std::string("line\nvalue"));

    // Replay must not pollute live traffic metrics.
    CHECK_EQ(s->stats.total_commands_processed.load(), 0LL);
}

TEST_CASE(aof_replay_legacy_resp_format)
{
    reset_aof();
    temp_dir dir;
    config::Config cfg;
    cfg.aof_path = dir.file("appendonly.aof");

    write_file(cfg.aof_path, encode({"SET", "a", "1"}) + encode({"SET", "b", "2"}));

    std::unique_ptr<store> s(new_store());
    persistence::aof_replay(s.get(), cfg);

    auto [a_value, a_found] = get("a", s.get());
    CHECK(a_found);
    CHECK_EQ(utils::bytesToString(a_value.value), std::string("1"));

    auto [b_value, b_found] = get("b", s.get());
    CHECK(b_found);
    CHECK_EQ(utils::bytesToString(b_value.value), std::string("2"));
}

TEST_CASE(aof_init_migrates_legacy_resp_file)
{
    reset_aof();
    temp_dir dir;
    config::Config cfg;
    cfg.aof_path = dir.file("appendonly.aof");
    cfg.aof_sync = "no";

    write_file(cfg.aof_path, encode({"SET", "a", "1"}));

    persistence::aof_init(cfg);
    persistence::aof_close();

    const std::string content = read_file(cfg.aof_path);
    CHECK(content.find("# VeloxDB AOF v2\n") == 0);
    CHECK(content.find("SET a 1\n") != std::string::npos);
    CHECK(content.empty() || content[0] != '*');
}

TEST_CASE(aof_replay_missing_file_is_noop)
{
    reset_aof();
    temp_dir dir;
    config::Config cfg;
    cfg.aof_path = dir.file("does-not-exist.aof");

    std::unique_ptr<store> s(new_store());
    persistence::aof_replay(s.get(), cfg);

    CHECK_EQ(store_size(s.get()), 0U);
}

TEST_CASE(aof_replay_empty_file_is_noop)
{
    reset_aof();
    temp_dir dir;
    config::Config cfg;
    cfg.aof_path = dir.file("empty.aof");
    write_file(cfg.aof_path, "");

    std::unique_ptr<store> s(new_store());
    persistence::aof_replay(s.get(), cfg);

    CHECK_EQ(store_size(s.get()), 0U);
}

TEST_CASE(aof_always_syncs_before_append_returns)
{
    reset_aof();
    temp_dir dir;
    config::Config cfg;
    cfg.aof_path = dir.file("appendonly.aof");
    cfg.aof_sync = "always";

    persistence::aof_init(cfg);

    command cmd{"SET", {"durable", "value"}};
    CHECK(persistence::aof_append(&cmd));

    // always mode must have written the command before aof_append returns.
    CHECK(read_file(cfg.aof_path).find("SET durable value\n") != std::string::npos);

    persistence::aof_close();
}

TEST_CASE(aof_flush_drains_queued_writes)
{
    reset_aof();
    temp_dir dir;
    config::Config cfg;
    cfg.aof_path = dir.file("appendonly.aof");
    cfg.aof_sync = "no";

    persistence::aof_init(cfg);

    command set_cmd{"SET", {"key", "value"}};
    command del_cmd{"DEL", {"key"}};
    CHECK(persistence::aof_append(&set_cmd));
    CHECK(persistence::aof_append(&del_cmd));

    persistence::aof_flush();

    const std::string content = read_file(cfg.aof_path);
    CHECK(content.find("SET key value\n") != std::string::npos);
    CHECK(content.find("DEL key\n") != std::string::npos);

    persistence::aof_close();
}

TEST_CASE(aof_close_drains_queued_writes)
{
    reset_aof();
    temp_dir dir;
    config::Config cfg;
    cfg.aof_path = dir.file("appendonly.aof");
    cfg.aof_sync = "everysec";

    persistence::aof_init(cfg);

    const int count = 200;
    for (int i = 0; i < count; ++i)
    {
        command cmd{"SET", {"key" + std::to_string(i), std::to_string(i)}};
        CHECK(persistence::aof_append(&cmd));
    }

    persistence::aof_close();

    const std::string content = read_file(cfg.aof_path);
    CHECK(content.find("SET key0 0\n") != std::string::npos);
    CHECK(content.find("SET key" + std::to_string(count - 1) + " " +
                       std::to_string(count - 1) + "\n") != std::string::npos);
}

TEST_CASE(aof_writer_thread_writes_async_commands)
{
    reset_aof();
    temp_dir dir;
    config::Config cfg;
    cfg.aof_path = dir.file("appendonly.aof");
    cfg.aof_sync = "everysec";

    persistence::aof_init(cfg);

    command cmd{"SET", {"async", "value"}};
    CHECK(persistence::aof_append(&cmd));

    // The dedicated writer should persist the line without close/flush.
    bool found = false;
    for (int i = 0; i < 200 && !found; ++i)
    {
        found = read_file(cfg.aof_path).find("SET async value\n") != std::string::npos;

        if (!found)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }

    CHECK(found);

    persistence::aof_close();
}

TEST_CASE(aof_close_and_flush_are_idempotent)
{
    reset_aof();

    persistence::aof_flush();
    persistence::aof_close();
    persistence::aof_close();
    persistence::aof_flush();

    CHECK(true);
}
