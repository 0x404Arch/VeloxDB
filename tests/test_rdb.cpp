#include "config/config.hpp"
#include "json.hpp"
#include "persistence/rdb.hpp"
#include "store/store.hpp"
#include "test_framework.hpp"
#include "utils/string_utils.hpp"
#include "utils/time_utils.hpp"

#include <chrono>
#include <cstddef>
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
                (std::filesystem::temp_directory_path() / "velox_rdb_tests_XXXXXX").string();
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

    std::string read_file(const std::string& path)
    {
        std::ifstream in(path, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }

    void write_file(const std::string& path, const std::string& content)
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(content.data(), static_cast<std::streamsize>(content.size()));
    }

    item make_item(const std::string& value, long long expiry_at = 0)
    {
        return item{utils::stringToBytes(value), expiry_at};
    }

} // namespace

TEST_CASE(rdb_save_and_load_roundtrip)
{
    persistence::rdb_stop();
    temp_dir dir;
    const std::string path = dir.file("dump.json");

    std::unique_ptr<store> s(new_store(4, 100000));
    const long long future = utils::currentTimestampMs() + 60000;

    set("name", make_item("velox"), s.get());
    set("quoted \"key\"\n", make_item("line\nbreak \"quote\" \\ slash"), s.get());
    set("expiring", make_item("later", future), s.get());
    set("utf8-ключ", make_item("значение"), s.get());

    // Include invalid UTF-8 bytes to exercise hex encoding.
    std::string binary_key("\x00\xffkey", 5);
    std::vector<std::byte> binary_value = {std::byte{0x00}, std::byte{0xff}, std::byte{0x0a}};
    set(binary_key, item{binary_value, 0}, s.get());

    CHECK(persistence::rdb_save(s.get(), path));

    // Snapshot must be valid JSON with readable plaintext for normal strings.
    const std::string content = read_file(path);
    nlohmann::json doc = nlohmann::json::parse(content);
    CHECK_EQ(doc["version"].get<int>(), 1);
    CHECK_EQ(doc["entries"].size(), 5U);
    CHECK(content.find("velox") != std::string::npos);

    std::unique_ptr<store> restored(new_store(4, 100000));
    CHECK(persistence::rdb_load(restored.get(), path));

    auto [name, name_found] = get("name", restored.get());
    CHECK(name_found);
    CHECK_EQ(utils::bytesToString(name.value), std::string("velox"));
    CHECK_EQ(name.expiry_at, 0LL);

    auto [quoted, quoted_found] = get("quoted \"key\"\n", restored.get());
    CHECK(quoted_found);
    CHECK_EQ(utils::bytesToString(quoted.value),
             std::string("line\nbreak \"quote\" \\ slash"));

    auto [expiring, expiring_found] = get("expiring", restored.get());
    CHECK(expiring_found);
    CHECK_EQ(expiring.expiry_at, future);

    auto [utf8, utf8_found] = get("utf8-ключ", restored.get());
    CHECK(utf8_found);
    CHECK_EQ(utils::bytesToString(utf8.value), std::string("значение"));

    auto [binary, binary_found] = get(binary_key, restored.get());
    CHECK(binary_found);
    CHECK(binary.value == binary_value);
}

TEST_CASE(rdb_save_skips_expired_entries)
{
    persistence::rdb_stop();
    temp_dir dir;
    const std::string path = dir.file("dump.json");

    std::unique_ptr<store> s(new_store(2, 100000));
    set("alive", make_item("yes"), s.get());
    set("dead", make_item("gone", utils::currentTimestampMs() - 1000), s.get());

    CHECK(persistence::rdb_save(s.get(), path));

    nlohmann::json doc = nlohmann::json::parse(read_file(path));
    CHECK_EQ(doc["entries"].size(), 1U);
    CHECK_EQ(doc["entries"][0]["key"].get<std::string>(), std::string("alive"));

    // A snapshot file containing an already-expired entry is also filtered on load.
    write_file(path,
               "{\"version\":1,\"saved_at_ms\":0,\"entries\":["
               "{\"key\":\"old\",\"value\":\"gone\",\"expiry_at\":1},"
               "{\"key\":\"new\",\"value\":\"kept\",\"expiry_at\":0}]}");
    std::unique_ptr<store> restored(new_store(2, 100000));
    CHECK(persistence::rdb_load(restored.get(), path));
    CHECK_EQ(store_size(restored.get()), 1U);

    auto [value, found] = get("new", restored.get());
    CHECK(found);
    CHECK_EQ(utils::bytesToString(value.value), std::string("kept"));
}

TEST_CASE(rdb_load_replaces_existing_keyspace)
{
    persistence::rdb_stop();
    temp_dir dir;
    const std::string path = dir.file("dump.json");

    std::unique_ptr<store> source(new_store(2, 100000));
    set("fresh", make_item("from-snapshot"), source.get());
    CHECK(persistence::rdb_save(source.get(), path));

    std::unique_ptr<store> target(new_store(2, 100000));
    set("stale", make_item("old"), target.get());

    CHECK(persistence::rdb_load(target.get(), path));

    auto [stale, stale_found] = get("stale", target.get());
    (void)stale;
    CHECK(!stale_found);

    auto [fresh, fresh_found] = get("fresh", target.get());
    CHECK(fresh_found);
    CHECK_EQ(utils::bytesToString(fresh.value), std::string("from-snapshot"));
}

TEST_CASE(rdb_load_missing_and_malformed_files_are_noops)
{
    persistence::rdb_stop();
    temp_dir dir;
    std::unique_ptr<store> s(new_store(2, 100000));
    set("existing", make_item("value"), s.get());

    CHECK(!persistence::rdb_load(s.get(), dir.file("missing.json")));
    CHECK_EQ(store_size(s.get()), 1U);

    const std::string malformed = dir.file("bad.json");
    write_file(malformed, "{not valid json");
    CHECK(!persistence::rdb_load(s.get(), malformed));
    CHECK_EQ(store_size(s.get()), 1U);

    const std::string bad_version = dir.file("version.json");
    write_file(bad_version, "{\"version\":99,\"entries\":[]}");
    CHECK(!persistence::rdb_load(s.get(), bad_version));
    CHECK_EQ(store_size(s.get()), 1U);

    // Bad entry halfway through must not clear the existing store.
    const std::string bad_entry = dir.file("entry.json");
    write_file(bad_entry,
               "{\"version\":1,\"entries\":["
               "{\"key\":\"ok\",\"value\":\"v\",\"expiry_at\":0},"
               "{\"key\":\"bad\",\"key_encoding\":\"hex\",\"value\":\"v\"}]}");
    CHECK(!persistence::rdb_load(s.get(), bad_entry));
    CHECK_EQ(store_size(s.get()), 1U);

    auto [existing, found] = get("existing", s.get());
    CHECK(found);
    CHECK_EQ(utils::bytesToString(existing.value), std::string("value"));
}

TEST_CASE(rdb_save_creates_parent_directories_and_leaves_no_temp_files)
{
    persistence::rdb_stop();
    temp_dir dir;
    const std::string path = dir.file("nested/dir/dump.json");

    std::unique_ptr<store> s(new_store(1, 100000));
    set("key", make_item("value"), s.get());

    CHECK(persistence::rdb_save(s.get(), path));
    CHECK(std::filesystem::exists(path));

    for (const auto& entry : std::filesystem::directory_iterator(dir.file("nested/dir")))
    {
        const std::string name = entry.path().filename().string();
        CHECK(name.find(".tmp") == std::string::npos);
    }

    // Saving again atomically replaces the previous snapshot.
    set("key", make_item("updated"), s.get());
    CHECK(persistence::rdb_save(s.get(), path));
    CHECK(read_file(path).find("updated") != std::string::npos);

    // A failing rename (target is a directory) cleans up its temp file and
    // reports failure.
    const std::string bad_path = dir.file("target-dir");
    std::filesystem::create_directories(bad_path);
    CHECK(!persistence::rdb_save(s.get(), bad_path));

    int leftover_temps = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir.path))
    {
        if (entry.path().filename().string().find("target-dir.tmp") != std::string::npos)
        {
            leftover_temps++;
        }
    }
    CHECK_EQ(leftover_temps, 0);
}

TEST_CASE(rdb_periodic_snapshots_on_configured_interval)
{
    persistence::rdb_stop();
    temp_dir dir;
    config::Config cfg;
    cfg.rdb_path = dir.file("scheduled.json");
    cfg.rdb_interval = 1;

    std::unique_ptr<store> s(new_store(2, 100000));
    set("scheduled", make_item("eventually"), s.get());

    persistence::rdb_start(s.get(), cfg);
    CHECK(persistence::rdb_is_running());

    bool found = false;
    for (int attempt = 0; attempt < 300 && !found; ++attempt)
    {
        found = std::filesystem::exists(cfg.rdb_path) &&
                read_file(cfg.rdb_path).find("eventually") != std::string::npos;

        if (!found)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }
    CHECK(found);

    persistence::rdb_stop();
    CHECK(!persistence::rdb_is_running());

    // Idempotent stop and close.
    persistence::rdb_close();
    persistence::rdb_stop();
}
