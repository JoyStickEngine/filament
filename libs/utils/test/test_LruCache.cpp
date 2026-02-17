/*
 * Copyright (C) 2026 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <utils/LruCache.h>

#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace utils;

namespace {

struct DestructorCounter {
    static int count;
    int id;
    DestructorCounter(int id) : id(id) {}
    ~DestructorCounter() { count++; }
    DestructorCounter(const DestructorCounter&) = delete;
    DestructorCounter& operator=(const DestructorCounter&) = delete;
    DestructorCounter(DestructorCounter&&) = default;
    DestructorCounter& operator=(DestructorCounter&&) = default;
};
int DestructorCounter::count = 0;

} // namespace

TEST(LruCacheTest, BasicPutGet) {
    LruCache<int, std::string> cache(3);

    cache.put(1, "one", [](std::string&&) {});
    cache.put(2, "two", [](std::string&&) {});

    auto* v1 = cache.get(1);
    ASSERT_NE(v1, nullptr);
    EXPECT_EQ(*v1, "one");

    auto* v2 = cache.get(2);
    ASSERT_NE(v2, nullptr);
    EXPECT_EQ(*v2, "two");

    EXPECT_EQ(cache.size(), 2);
}

TEST(LruCacheTest, MissingKey) {
    LruCache<int, int> cache(3);
    EXPECT_EQ(cache.get(999), nullptr);
}

TEST(LruCacheTest, Eviction) {
    LruCache<int, int> cache(3);
    std::vector<int> evicted;
    auto releaser = [&](int&& v) { evicted.push_back(v); };

    cache.put(1, 10, releaser);
    cache.put(2, 20, releaser);
    cache.put(3, 30, releaser);

    // Cache: 3(MRU), 2, 1(LRU)
    EXPECT_EQ(cache.size(), 3);
    EXPECT_TRUE(evicted.empty());

    cache.put(4, 40, releaser);
    // Evicted 1. Cache: 4(MRU), 3, 2
    EXPECT_EQ(cache.size(), 3);
    ASSERT_EQ(evicted.size(), 1);
    EXPECT_EQ(evicted[0], 10);

    // Verify contents
    EXPECT_NE(cache.get(2), nullptr);
    EXPECT_NE(cache.get(3), nullptr);
    EXPECT_NE(cache.get(4), nullptr);
    EXPECT_EQ(cache.get(1), nullptr);

    // Accessing 2 makes it MRU. Cache: 2(MRU), 4, 3(LRU)
    cache.get(2);

    cache.put(5, 50, releaser);
    // Should evict 3.
    ASSERT_EQ(evicted.size(), 2);
    EXPECT_EQ(evicted[1], 30);
}

TEST(LruCacheTest, UpdatePromotesToMRU) {
    LruCache<int, int> cache(3);
    auto releaser = [](int&&) {};

    cache.put(1, 10, releaser);
    cache.put(2, 20, releaser);
    cache.put(3, 30, releaser);
    // Order: 3, 2, 1

    // Update 1. Cache: 1(MRU), 3, 2
    cache.put(1, 11, releaser);

    cache.put(4, 40, releaser);
    // Should evict 2 (LRU).

    // Check if 1 exists
    auto* v1 = cache.get(1);
    ASSERT_NE(v1, nullptr);
    EXPECT_EQ(*v1, 11);
}

TEST(LruCacheTest, GetPromotesToMRU) {
    LruCache<int, int> cache(3);
    std::vector<int> evicted;
    auto releaser = [&](int&& v) { evicted.push_back(v); };

    cache.put(1, 10, releaser);
    cache.put(2, 20, releaser);
    cache.put(3, 30, releaser);
    // 3, 2, 1

    cache.get(1);
    // 1, 3, 2

    cache.put(4, 40, releaser);
    // Evicts 2.
    ASSERT_EQ(evicted.size(), 1);
    EXPECT_EQ(evicted[0], 20);
}

TEST(LruCacheTest, MoveToFrontFromTail) {
    // This specific test targets the potential bug where moving from tail doesn't update tail.
    LruCache<int, int> cache(3);
    std::vector<int> evicted;
    auto releaser = [&](int&& v) { evicted.push_back(v); };

    cache.put(1, 10, releaser);
    cache.put(2, 20, releaser);
    cache.put(3, 30, releaser);
    // State: 3 (MRU) -> 2 -> 1 (LRU, Tail)

    // Move 1 to front.
    cache.get(1);
    // Expected State: 1 (MRU) -> 3 -> 2 (LRU, Tail)

    // Add 4. Should evict 2.
    cache.put(4, 40, releaser);

    ASSERT_EQ(evicted.size(), 1);
    EXPECT_EQ(evicted[0], 20);
}

TEST(LruCacheTest, MoveToFrontFromMiddle) {
    LruCache<int, int> cache(3);
    std::vector<int> evicted;
    auto releaser = [&](int&& v) { evicted.push_back(v); };

    cache.put(1, 10, releaser);
    cache.put(2, 20, releaser);
    cache.put(3, 30, releaser);
    // 3, 2, 1

    cache.get(2);
    // 2, 3, 1

    cache.put(4, 40, releaser);
    // Evicts 1.
    ASSERT_EQ(evicted.size(), 1);
    EXPECT_EQ(evicted[0], 10);
}

TEST(LruCacheTest, MoveSemantics) {
    DestructorCounter::count = 0;
    {
        LruCache<int, DestructorCounter> cache(2);
        auto releaser = [](DestructorCounter&&) {};

        cache.put(1, DestructorCounter(1), releaser);
        cache.put(2, DestructorCounter(2), releaser);
        // Destructor called for temporaries passed to put. count = 2.
        EXPECT_EQ(DestructorCounter::count, 2);

        cache.put(3, DestructorCounter(3), releaser); // Evicts 1.
        // Destructor called for temp (3) + evicted (1). count = 2 + 1 + 1 = 4.
        EXPECT_EQ(DestructorCounter::count, 4);
    }
    // Cache destroyed. Evicts 2 and 3. count = 4 + 2 = 6.
    EXPECT_EQ(DestructorCounter::count, 6);
}

TEST(LruCacheTest, CapacityOne) {
    LruCache<int, int> cache(1);
    std::vector<int> evicted;
    auto releaser = [&](int&& v) { evicted.push_back(v); };

    cache.put(1, 10, releaser);
    EXPECT_NE(cache.get(1), nullptr);
    EXPECT_EQ(*cache.get(1), 10);

    cache.put(2, 20, releaser);
    ASSERT_EQ(evicted.size(), 1);
    EXPECT_EQ(evicted[0], 10);
    EXPECT_NE(cache.get(2), nullptr);
    EXPECT_EQ(*cache.get(2), 20);
}

#ifdef GTEST_HAS_DEATH_TEST
TEST(LruCacheTest, CapacityZero) {
    LruCache<int, int> cache(0);
    EXPECT_EQ(cache.capacity(), 0);
    EXPECT_EQ(cache.size(), 0);
    EXPECT_DEATH(cache.put(1, 1, [](int&&){}), "");
}
#endif
