#include "KVStorage.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <tuple>
#include <span>

struct TestClock
{
    using time_point = std::chrono::steady_clock::time_point;
    time_point tp = std::chrono::steady_clock::time_point{};
    time_point now() const { return tp; }
    void advance_sec(int64_t s) { tp += std::chrono::seconds(s); }
};

TEST(KVStorage, BasicSetGet)
{
    std::tuple<std::string, std::string, uint32_t> init[] = {
        {"a", "1", 0}, {"b", "2", 0}};
    KVStorage<TestClock> kv(std::span(init), TestClock{});
    EXPECT_EQ(kv.get("a"), std::optional<std::string>("1"));
    EXPECT_EQ(kv.get("b"), std::optional<std::string>("2"));
    EXPECT_EQ(kv.get("c"), std::nullopt);

    kv.set("a", "one", 0);
    EXPECT_EQ(kv.get("a"), std::optional<std::string>("one"));
}

TEST(KVStorage, TTLExpiryGet)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {
        {"live", "x", 2},
        {"forever", "y", 0}};
    KVStorage<TestClock> kv(std::span(init), clk);
    EXPECT_EQ(kv.get("live"), std::optional<std::string>("x"));
    EXPECT_EQ(kv.get("forever"), std::optional<std::string>("y"));
    clk.advance_sec(3);
    // After advancing clock, get should see expired
    EXPECT_EQ(kv.get("live"), std::nullopt);
    EXPECT_EQ(kv.get("forever"), std::optional<std::string>("y"));
}

TEST(KVStorage, RemoveOneExpiredEntry)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {
        {"k1", "v1", 1},
        {"k2", "v2", 5}};
    KVStorage<TestClock> kv(std::span(init), clk);
    clk.advance_sec(2);
    auto removed = kv.removeOneExpiredEntry();
    ASSERT_TRUE(removed.has_value());
    EXPECT_EQ(removed->first, "k1");
    EXPECT_EQ(removed->second, "v1");
    // k1 should be gone
    EXPECT_EQ(kv.get("k1"), std::nullopt);
    // k2 not expired yet
    EXPECT_EQ(kv.get("k2"), std::optional<std::string>("v2"));
}

TEST(KVStorage, GetManySortedSkipsExpired)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {
        {"a", "va", 0},
        {"b", "vb", 1},
        {"c", "vc", 0},
        {"d", "vd", 1},
        {"e", "ve", 0}};
    KVStorage<TestClock> kv(std::span(init), clk);
    clk.advance_sec(2);
    auto res = kv.getManySorted("b", 3);
    // should start strictly after "b", and skip expired "d"
    ASSERT_EQ(res.size(), 2u);
    EXPECT_EQ(res[0].first, "c");
    EXPECT_EQ(res[0].second, "vc");
    EXPECT_EQ(res[1].first, "e");
    EXPECT_EQ(res[1].second, "ve");
}

TEST(KVStorage, Remove)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {
        {"x", "vx", 0}, {"y", "vy", 0}};
    KVStorage<TestClock> kv(std::span(init), clk);
    EXPECT_TRUE(kv.remove("x"));
    EXPECT_FALSE(kv.remove("x"));
    EXPECT_EQ(kv.get("x"), std::nullopt);
    EXPECT_EQ(kv.get("y"), std::optional<std::string>("vy"));
}

TEST(KVStorage, UpdateTTL)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {
        {"t", "v", 1}};
    KVStorage<TestClock> kv(std::span(init), clk);
    // extend ttl before it expires
    kv.set("t", "v2", 5);
    clk.advance_sec(2);
    EXPECT_EQ(kv.get("t"), std::optional<std::string>("v2"));
    clk.advance_sec(4);
    EXPECT_EQ(kv.get("t"), std::nullopt);
}

TEST(KVStorage, InitDuplicatesLastWins)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {
        {"k", "v1", 0},
        {"k", "v2", 5},
        {"k", "v3", 0}};
    KVStorage<TestClock> kv(std::span(init), clk);
    EXPECT_EQ(kv.get("k"), std::optional<std::string>("v3"));
    clk.advance_sec(100);
    EXPECT_EQ(kv.get("k"), std::optional<std::string>("v3"));
}

TEST(KVStorage, ZeroTtlIsImmortal)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {{"a", "x", 0}};
    KVStorage<TestClock> kv(std::span(init), clk);
    clk.advance_sec(1000000);
    EXPECT_EQ(kv.get("a"), std::optional<std::string>("x"));
}

TEST(KVStorage, TtlToImmortalAndBack)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {{"a", "x", 0}};
    KVStorage<TestClock> kv(std::span(init), clk);
    kv.set("a", "y", 2);
    clk.advance_sec(1);
    EXPECT_EQ(kv.get("a"), std::optional<std::string>("y"));
    clk.advance_sec(2);
    EXPECT_EQ(kv.get("a"), std::nullopt);
    kv.set("a", "z", 0);
    clk.advance_sec(100);
    EXPECT_EQ(kv.get("a"), std::optional<std::string>("z"));
}

TEST(KVStorage, GetManySortedBoundaries)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {
        {"a", "1", 0}, {"b", "2", 0}, {"c", "3", 0}};
    KVStorage<TestClock> kv(std::span(init), clk);
    auto r1 = kv.getManySorted("", 10);
    ASSERT_EQ(r1.size(), 3u);
    EXPECT_EQ(r1[0].first, "a");
    EXPECT_EQ(r1[1].first, "b");
    EXPECT_EQ(r1[2].first, "c");
    auto r2 = kv.getManySorted("c", 5);
    ASSERT_TRUE(r2.empty());
}

TEST(KVStorage, RemoveOneExpiredNone)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {
        {"a", "1", 0}, {"b", "2", 0}};
    KVStorage<TestClock> kv(std::span(init), clk);
    auto rem = kv.removeOneExpiredEntry();
    EXPECT_FALSE(rem.has_value());
}

TEST(KVStorage, LazyInvalidationInHeap)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {{"x", "1", 3}};
    KVStorage<TestClock> kv(std::span(init), clk);
    kv.set("x", "2", 10);
    clk.advance_sec(4);
    EXPECT_EQ(kv.get("x"), std::optional<std::string>("2"));
    auto rem1 = kv.removeOneExpiredEntry();
    EXPECT_FALSE(rem1.has_value());
    clk.advance_sec(7);
    auto rem2 = kv.removeOneExpiredEntry();
    ASSERT_TRUE(rem2.has_value());
    EXPECT_EQ(rem2->first, "x");
    EXPECT_EQ(rem2->second, "2");
}

TEST(KVStorage, UnicodeOrderingUtf8Bytes)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {
        {"a", "va", 0},
        {"\xC3\xA4", "vUmlaut", 0},
        {"b", "vb", 0}};
    KVStorage<TestClock> kv(std::span(init), clk);
    auto r = kv.getManySorted("", 10);
    ASSERT_EQ(r.size(), 3u);
    EXPECT_EQ(r[0].first, "a");
    EXPECT_EQ(r[1].first, "b");
    EXPECT_EQ(r[2].first, "\xC3\xA4");
}

TEST(KVStorage, GetManyCountExceedsAvailable)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {{"a", "1", 0}, {"b", "2", 0}};
    KVStorage<TestClock> kv(std::span(init), clk);
    auto r = kv.getManySorted("a", 100);
    ASSERT_EQ(r.size(), 1u);
    EXPECT_EQ(r[0].first, "b");
    EXPECT_EQ(r[0].second, "2");
}

TEST(KVStorage, RemoveExpiredThenScan)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {{"a", "1", 1}, {"b", "2", 0}, {"c", "3", 0}};
    KVStorage<TestClock> kv(std::span(init), clk);
    clk.advance_sec(2);
    auto rem = kv.removeOneExpiredEntry();
    ASSERT_TRUE(rem.has_value());
    auto r = kv.getManySorted("", 10);
    ASSERT_EQ(r.size(), 2u);
    EXPECT_EQ(r[0].first, "b");
    EXPECT_EQ(r[1].first, "c");
}

TEST(KVStorage, UpdateValueKeepsOrder)
{
    TestClock clk;
    std::tuple<std::string, std::string, uint32_t> init[] = {{"a", "1", 0}, {"b", "2", 0}};
    KVStorage<TestClock> kv(std::span(init), clk);
    kv.set("a", "x", 0);
    auto r = kv.getManySorted("", 10);
    ASSERT_EQ(r.size(), 2u);
    EXPECT_EQ(r[0].first, "a");
    EXPECT_EQ(r[0].second, "x");
    EXPECT_EQ(r[1].first, "b");
    EXPECT_EQ(r[1].second, "2");
}
