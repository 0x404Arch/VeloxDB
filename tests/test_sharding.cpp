#include "commands/registry.hpp"
#include "protocol/resp.hpp"
#include "store/slot.hpp"
#include "store/store.hpp"
#include "test_framework.hpp"
#include "utils/string_utils.hpp"
#include "utils/time_utils.hpp"

#include <atomic>
#include <chrono>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace
{

    item make_item(const std::string& value, long long expiry_at = 0)
    {
        return item{utils::stringToBytes(value), expiry_at};
    }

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

TEST_CASE(slot_crc16_matches_redis_hash_slots)
{
    CHECK_EQ(crc16("123456789"), static_cast<std::uint16_t>(0x31C3));
    CHECK_EQ(hash_slot("foo"), 12182);
    CHECK_EQ(hash_slot("bar"), 5061);
    CHECK_EQ(hash_slot("hello"), 866);
    CHECK_EQ(key_slot("foo"), hash_slot("foo"));
    CHECK_EQ(slot_for_key("foo"), hash_slot("foo"));
}

TEST_CASE(slot_hash_tags_share_a_slot)
{
    CHECK_EQ(hash_slot("{user1000}.following"), hash_slot("{user1000}.followers"));
    CHECK_EQ(hash_slot("{user1000}.following"), hash_slot("user1000"));
    CHECK_EQ(hash_slot("foo{bar}{zap}"), hash_slot("bar"));

    // Empty braces are not a valid hash tag and the whole key is hashed.
    CHECK_EQ(hash_slot("foo{}bar"),
             static_cast<int>(crc16("foo{}bar") % kHashSlotCount));
    CHECK_NE(hash_slot("{}"), hash_slot(""));
}

TEST_CASE(store_slot_owners_cover_every_slot_evenly)
{
    std::unique_ptr<store> s(new_store(4));

    std::vector<int> counts(4, 0);
    for (int slot = 0; slot < kHashSlotCount; ++slot)
    {
        const int owner = slot_owner(s.get(), slot);
        CHECK(owner >= 0 && owner < 4);
        CHECK_EQ(shard_for_slot(s.get(), slot), owner);
        counts[static_cast<std::size_t>(owner)]++;
    }

    for (int count : counts)
    {
        CHECK_EQ(count, 4096);
    }

    CHECK_EQ(slot_owner(s.get(), -1), -1);
    CHECK_EQ(slot_owner(s.get(), kHashSlotCount), -1);
}

TEST_CASE(store_keys_map_to_crc16_slot_owners)
{
    std::unique_ptr<store> s(new_store(8));

    for (int i = 0; i < 200; ++i)
    {
        const std::string key = "key-" + std::to_string(i);
        set(key, make_item("value-" + std::to_string(i)), s.get());

        const int slot = hash_slot(key);
        CHECK_EQ(static_cast<int>(shard_index(s.get(), key)), slot_owner(s.get(), slot));
    }

    CHECK_EQ(store_size(s.get()), 200U);
}

TEST_CASE(store_move_slot_migrates_keys_live)
{
    std::unique_ptr<store> s(new_store(4));

    const std::string key_a = "{group}:a";
    const std::string key_b = "{group}:b";
    const std::string other = "unrelated-key";

    set(key_a, make_item("one"), s.get());
    set(key_b, make_item("two"), s.get());
    set(other, make_item("three"), s.get());

    const int slot = hash_slot(key_a);
    CHECK_EQ(hash_slot(key_b), slot);

    const int old_owner = slot_owner(s.get(), slot);
    const int target = (old_owner + 1) % 4;
    const std::uint64_t epoch_before = s->config_epoch.load();

    CHECK_EQ(count_keys_in_slot(s.get(), slot), 2LL);
    CHECK_EQ(keys_in_slot(s.get(), slot).size(), 2U);

    CHECK(move_slot(s.get(), slot, target));
    CHECK_EQ(slot_owner(s.get(), slot), target);
    CHECK_EQ(static_cast<int>(shard_index(s.get(), key_a)), target);
    CHECK(move_slot(s.get(), slot, target));
    CHECK_EQ(s->config_epoch.load(), epoch_before + 1);

    auto [val_a, found_a] = get(key_a, s.get());
    CHECK(found_a);
    CHECK_EQ(utils::bytesToString(val_a.value), std::string("one"));

    auto [val_b, found_b] = get(key_b, s.get());
    CHECK(found_b);
    CHECK_EQ(utils::bytesToString(val_b.value), std::string("two"));

    auto [val_other, found_other] = get(other, s.get());
    CHECK(found_other);
    CHECK_EQ(utils::bytesToString(val_other.value), std::string("three"));

    CHECK_EQ(store_size(s.get()), 3U);

    CHECK(!move_slot(s.get(), -1, target));
    CHECK(!move_slot(s.get(), kHashSlotCount, target));
    CHECK(!move_slot(s.get(), slot, 4));
}

TEST_CASE(store_move_slot_range_migrates_many_slots)
{
    std::unique_ptr<store> s(new_store(3));

    for (int i = 0; i < 100; ++i)
    {
        set("range-key-" + std::to_string(i), make_item(std::to_string(i)), s.get());
    }

    CHECK(move_slot_range(s.get(), 0, 1000, 2));

    for (int slot = 0; slot <= 1000; ++slot)
    {
        CHECK_EQ(slot_owner(s.get(), slot), 2);
    }

    for (int i = 0; i < 100; ++i)
    {
        const std::string key = "range-key-" + std::to_string(i);
        if (hash_slot(key) <= 1000)
        {
            CHECK_EQ(static_cast<int>(shard_index(s.get(), key)), 2);
        }

        auto [val, found] = get(key, s.get());
        CHECK(found);
        CHECK_EQ(utils::bytesToString(val.value), std::to_string(i));
    }

    CHECK_EQ(store_size(s.get()), 100U);
    CHECK(!move_slot_range(s.get(), 10, 5, 0));
    CHECK(!move_slot_range(s.get(), 0, kHashSlotCount, 0));
}

TEST_CASE(store_reshard_changes_shard_count_without_losing_keys)
{
    std::unique_ptr<store> s(new_store(2));

    for (int i = 0; i < 300; ++i)
    {
        set("key-" + std::to_string(i), make_item("val-" + std::to_string(i)), s.get());
    }

    CHECK(reshard(s.get(), 7));
    CHECK_EQ(s->shard_count, 7);
    CHECK_EQ(s->shards.size(), 7U);
    CHECK_EQ(store_size(s.get()), 300U);

    for (int i = 0; i < 300; ++i)
    {
        const std::string key = "key-" + std::to_string(i);
        CHECK_EQ(static_cast<int>(shard_index(s.get(), key)),
                 slot_owner(s.get(), hash_slot(key)));
        auto [val, found] = get(key, s.get());
        CHECK(found);
        CHECK_EQ(utils::bytesToString(val.value), "val-" + std::to_string(i));
    }

    CHECK(reshard(s.get(), 1));
    CHECK_EQ(s->shard_count, 1);
    CHECK_EQ(s->shards.size(), 1U);
    CHECK_EQ(store_size(s.get()), 300U);

    const std::string extra = "after-reshard";
    set(extra, make_item("ok"), s.get());
    auto [val, found] = get(extra, s.get());
    CHECK(found);
    CHECK_EQ(utils::bytesToString(val.value), std::string("ok"));

    CHECK(!reshard(s.get(), 0));
    CHECK(!reshard(s.get(), kMaxShards + 1));
}

TEST_CASE(store_expiry_scanner_still_runs_after_reshard)
{
    std::unique_ptr<store> s(new_store(3, 10));

    const long long past = utils::currentTimestampMs() - 1;
    set("expired-after-reshard", make_item("gone", past), s.get());
    set("alive-after-reshard", make_item("here"), s.get());

    CHECK(reshard(s.get(), 5));

    for (int attempt = 0; attempt < 200 && store_size(s.get()) > 1; ++attempt)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    CHECK_EQ(store_size(s.get()), 1U);
    CHECK_EQ(s->stats.expired_keys.load(), 1LL);

    auto [val, found] = get("alive-after-reshard", s.get());
    CHECK(found);
    CHECK_EQ(utils::bytesToString(val.value), std::string("here"));
}

TEST_CASE(cluster_command_keyslot_and_info)
{
    std::unique_ptr<store> s(new_store(4));
    s->stats.tcp_port.store(6380);

    CHECK_EQ(run(s.get(), "CLUSTER", {"KEYSLOT", "foo"}), std::string(":12182\r\n"));
    CHECK_EQ(run(s.get(), "cluster", {"keyslot", "bar"}), std::string(":5061\r\n"));
    CHECK_EQ(run(s.get(), "CLUSTER", {"KEYSLOT"}),
             std::string("-ERR wrong number of arguments for 'cluster|keyslot' command\r\n"));

    const std::string info = run(s.get(), "CLUSTER", {"INFO"});
    CHECK_EQ(info.rfind("$", 0), 0U);
    CHECK(contains(info, "cluster_state:ok\r\n"));
    CHECK(contains(info, "cluster_slots_assigned:16384\r\n"));
    CHECK(contains(info, "cluster_known_nodes:4\r\n"));
    CHECK(contains(info, "cluster_shards:4\r\n"));
}

TEST_CASE(cluster_command_slot_moves_and_reshard)
{
    std::unique_ptr<store> s(new_store(2));

    set("foo", make_item("bar"), s.get());
    const int slot = hash_slot("foo");
    const int old_owner = slot_owner(s.get(), slot);
    const int target = old_owner == 0 ? 1 : 0;

    CHECK_EQ(run(s.get(), "CLUSTER", {"COUNTKEYSINSLOT", std::to_string(slot)}),
             std::string(":1\r\n"));
    CHECK_EQ(run(s.get(), "CLUSTER", {"GETKEYSINSLOT", std::to_string(slot), "10"}),
             resp::array({resp::bulk_string("foo")}));

    CHECK_EQ(run(s.get(), "CLUSTER", {"SETSLOT", std::to_string(slot), "NODE",
                                      std::to_string(target)}),
             std::string("+OK\r\n"));
    CHECK_EQ(slot_owner(s.get(), slot), target);

    auto [val, found] = get("foo", s.get());
    CHECK(found);
    CHECK_EQ(utils::bytesToString(val.value), std::string("bar"));

    CHECK_EQ(run(s.get(), "CLUSTER", {"RESHARD", "5"}), std::string("+OK\r\n"));
    CHECK_EQ(s->shard_count, 5);
    CHECK_EQ(store_size(s.get()), 1U);

    const std::string slots = run(s.get(), "CLUSTER", {"SLOTS"});
    CHECK_EQ(slots.rfind("*", 0), 0U);

    const std::string shards = run(s.get(), "CLUSTER", {"SHARDS"});
    CHECK_EQ(shards.rfind("*5\r\n", 0), 0U);

    const std::string nodes = run(s.get(), "CLUSTER", {"NODES"});
    CHECK(contains(nodes, "master"));
    CHECK(contains(nodes, "0-3276"));

    CHECK_EQ(run(s.get(), "CLUSTER", {"MYID"}).rfind("$40\r\n", 0), 0U);
}

TEST_CASE(cluster_info_section_in_info_command)
{
    std::unique_ptr<store> s(new_store(3));

    const std::string info = run(s.get(), "INFO", {"cluster"});
    CHECK(contains(info, "# Cluster\r\n"));
    CHECK(contains(info, "cluster_enabled:1\r\n"));
    CHECK(contains(info, "cluster_shards:3\r\n"));
    CHECK(contains(info, "cluster_hash_slots:16384\r\n"));
}

TEST_CASE(store_handles_concurrent_operations_during_reshard)
{
    std::unique_ptr<store> s(new_store(2, 100000));
    std::atomic<int> errors{0};

    std::thread resharder([&] {
        for (int i = 0; i < 20; ++i)
        {
            if (!reshard(s.get(), 1 + (i % 4)))
            {
                errors.fetch_add(1);
            }
        }
    });

    for (int i = 0; i < 500; ++i)
    {
        const std::string key = "concurrent-" + std::to_string(i);
        set(key, make_item("value-" + std::to_string(i)), s.get());

        auto [val, found] = get(key, s.get());
        if (!found || utils::bytesToString(val.value) != "value-" + std::to_string(i))
        {
            errors.fetch_add(1);
        }
    }

    resharder.join();

    CHECK_EQ(errors.load(), 0);
    CHECK_EQ(store_size(s.get()), 500U);

    for (int i = 0; i < 500; ++i)
    {
        const std::string key = "concurrent-" + std::to_string(i);
        auto [val, found] = get(key, s.get());
        CHECK(found);
        CHECK_EQ(utils::bytesToString(val.value), "value-" + std::to_string(i));
    }
}
