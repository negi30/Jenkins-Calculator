#include "result_cache.hpp"

#include <string>
#include <thread>
#include <vector>

#include <gtest/gtest.h>

using calc::ResultCache;

TEST(ResultCache, ReturnsStoredResult) {
    ResultCache cache(10'000);
    EXPECT_FALSE(cache.get("1+1").has_value());
    cache.put("1+1", 2);
    EXPECT_EQ(cache.get("1+1"), 2.0);
    EXPECT_EQ(cache.stats().hits, 1U);
    EXPECT_EQ(cache.stats().misses, 1U);
}

TEST(ResultCache, EvictsLeastRecentlyUsed) {
    ResultCache cache(2 * ResultCache::cost("a"));
    cache.put("a", 1);
    cache.put("b", 2);
    (void)cache.get("a");  // "b" is now the oldest
    cache.put("c", 3);
    EXPECT_TRUE(cache.get("a").has_value());
    EXPECT_FALSE(cache.get("b").has_value());
    EXPECT_TRUE(cache.get("c").has_value());
    EXPECT_EQ(cache.stats().evictions, 1U);
}

TEST(ResultCache, StoringTwiceCountsOnce) {
    ResultCache cache(10'000);
    cache.put("a", 1);
    cache.put("a", 2);
    EXPECT_EQ(cache.get("a"), 2.0);
    EXPECT_EQ(cache.stats().items, 1U);
    EXPECT_EQ(cache.stats().bytes, ResultCache::cost("a"));
}

TEST(ResultCache, SkipsEntriesThatCannotFit) {
    ResultCache off(0);
    off.put("a", 1);
    EXPECT_EQ(off.stats().items, 0U);

    ResultCache cache(ResultCache::cost("a"));
    cache.put("a", 1);
    cache.put(std::string(100, 'x'), 2);
    EXPECT_TRUE(cache.get("a").has_value());  // nothing was evicted for it
}

// Mostly for ThreadSanitizer: many threads force hits and evictions at once.
TEST(ResultCache, StaysWithinLimitAcrossThreads) {
    static constexpr std::size_t kLimit = 20'000;
    ResultCache cache(kLimit);
    {
        std::vector<std::jthread> threads;
        for (int t = 0; t < 8; ++t) {
            threads.emplace_back([&cache, t] {
                for (int i = 0; i < 2'000; ++i) {
                    const std::string key = std::to_string((i * (t + 1)) % 500);
                    if (!cache.get(key)) {
                        cache.put(key, i);
                    }
                    EXPECT_LE(cache.stats().bytes, kLimit);
                }
            });
        }
    }
    EXPECT_GT(cache.stats().evictions, 0U);
}
