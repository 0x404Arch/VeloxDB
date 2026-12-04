#include "store/store.hpp"
#include "test_framework.hpp"
#include "utils/string_utils.hpp"
#include "utils/time_utils.hpp"

#include <memory>
#include <string>

namespace
{

    item make_item(const std::string& value, long long expiry_at = 0)
    {
        return item{utils::stringToBytes(value), expiry_at};
    }

} // namespace

TEST_CASE(store_starts_empty)
{
    std::unique_ptr<store> s(new_store());

    CHECK(s->data.empty());
    CHECK_EQ(s->stats.expired_keys.load(), 0LL);
}

TEST_CASE(store_set_and_get)
{
    std::unique_ptr<store> s(new_store());

    set("name", make_item("velox"), s.get());

    auto [value, found] = get("name", s.get());
    CHECK(found);
    CHECK_EQ(utils::bytesToString(value.value), std::string("velox"));
    CHECK_EQ(value.expiry_at, 0LL);
}

TEST_CASE(store_set_overwrites_existing_value)
{
    std::unique_ptr<store> s(new_store());

    set("key", make_item("first"), s.get());
    set("key", make_item("second"), s.get());

    auto [value, found] = get("key", s.get());
    CHECK(found);
    CHECK_EQ(utils::bytesToString(value.value), std::string("second"));
}

TEST_CASE(store_get_missing_key)
{
    std::unique_ptr<store> s(new_store());

    auto [value, found] = get("missing", s.get());
    CHECK(!found);
    CHECK(value.value.empty());
}

TEST_CASE(store_delete_existing_key)
{
    std::unique_ptr<store> s(new_store());

    set("key", make_item("value"), s.get());

    CHECK_EQ(del("key", s.get()), 1);
    CHECK_EQ(del("key", s.get()), 0);

    auto [value, found] = get("key", s.get());
    CHECK(!found);
}

TEST_CASE(store_lazy_expiration_removes_key)
{
    std::unique_ptr<store> s(new_store());

    set("expired", make_item("gone", utils::currentTimestampMs() - 1), s.get());

    auto [value, found] = get("expired", s.get());
    CHECK(!found);
    CHECK(s->data.find("expired") == s->data.end());
    CHECK_EQ(s->stats.expired_keys.load(), 1LL);
}

TEST_CASE(store_future_expiry_is_still_visible)
{
    std::unique_ptr<store> s(new_store());

    const long long future = utils::currentTimestampMs() + 60000;
    set("alive", make_item("here", future), s.get());

    auto [value, found] = get("alive", s.get());
    CHECK(found);
    CHECK_EQ(value.expiry_at, future);
    CHECK_EQ(s->stats.expired_keys.load(), 0LL);
}

TEST_CASE(store_missing_key_does_not_count_as_expired)
{
    std::unique_ptr<store> s(new_store());

    auto [value, found] = get("nope", s.get());
    (void)value;

    CHECK(!found);
    CHECK_EQ(s->stats.expired_keys.load(), 0LL);
}
