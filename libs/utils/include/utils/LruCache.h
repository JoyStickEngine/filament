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

#ifndef TNT_UTILS_LRUCACHE_H
#define TNT_UTILS_LRUCACHE_H

#include <utils/GenerationalArena.h>

#include <tsl/robin_map.h>

#include <cassert>
#include <cstddef>
#include <functional>
#include <utility>

namespace utils {

/**
 * A fixed-capacity Least Recently Used (LRU) cache.
 *
 * This container allows O(1) access, insertion, and eviction. It uses a GenerationalArena to store
 * the nodes of a doubly-linked list representing the LRU order, and a robin_map for fast key
 * lookups.
 *
 * @tparam Key The type of the keys.
 * @tparam T The type of the values.
 * @tparam Hash The hasher for the keys.
 */
template<typename Key,
         typename T,
         typename Hash = std::hash<Key>,
         typename KeyEqual = std::equal_to<Key>,
         typename Allocator = std::allocator<T>>
class LruCache {
public:
    using allocator_type = Allocator;
    using size_type = uint32_t;

private:
    struct Node;
    using allocator_traits = std::allocator_traits<allocator_type>;
    using GenerationalArenaAllocator = allocator_traits::template rebind_alloc<Node>;
    using RobinMapAllocator =
            allocator_traits::template rebind_alloc<std::pair<Key, GenerationalArenaHandle>>;

public:
    /**
     * Creates an LRU cache with the specified capacity.
     * @param capacity The maximum number of elements the cache can hold.
     */
    explicit LruCache(size_type capacity, const allocator_type& allocator = allocator_type())
            : mArena(capacity, allocator),
              mMap(allocator) {
        mMap.reserve(capacity);
    }

    // Move-only because GenerationalArena is move-only.
    LruCache(const LruCache&) = delete;
    LruCache& operator=(const LruCache&) = delete;
    LruCache(LruCache&&) = default;
    LruCache& operator=(LruCache&&) = default;
    ~LruCache() = default;

    /**
     * Returns a reference to the value associated with the key.
     *
     * Additionally moves the key/value pair to the front of the most recently used (MRU) list.
     *
     * @param key The key to look up.
     * @return Pointer to the value, if exists; otherwise, nullptr.
     */
    T* get(const Key& key) {
        auto it = mMap.find(key);
        if (it == mMap.end()) {
            return nullptr;
        }

        GenerationalArenaHandle handle = it->second;
        Node* node = mArena.get(handle);
        assert(node != nullptr);

        moveToFront(handle, node);

        return &node->value;
    }

    /**
     * Inserts a new entry or updates an existing one.
     *
     * Prepends it to the front of the most recently used (MRU) list. Potentially evicts the
     * least-recently used (LRU) key/value pair by calling the releaser function.
     *
     * @tparam F Callable type accepting T&&.
     * @param key The key to insert or update.
     * @param t The value to insert or update.
     * @param releaser Function called with the evicted value (T&&) if eviction occurs.
     * @return Reference to the inserted or updated value.
     */
    template<typename F>
    T& put(Key key, T value, F releaser) {
        assert(mArena.capacity() > 0);

        auto it = mMap.find(key);
        if (it != mMap.end()) {
            GenerationalArenaHandle handle = it->second;
            Node* node = mArena.get(handle);
            assert(node != nullptr);

            moveToFront(handle, node);

            node->value = std::move(value);
            return node->value;
        }

        if (mMap.size() >= mArena.capacity()) {
            evict(releaser);
        }

        GenerationalArenaHandle handle = mArena.allocate(key, std::move(value));
        Node* node = mArena.get(handle);
        assert(node != nullptr);

        mMap.emplace(std::move(key), handle);
        attach(handle, node);

        return node->value;
    }

    /** Returns the number of elements in the cache. */
    size_type size() const { return mMap.size(); }

    /** Returns the capacity of the cache. */
    size_type capacity() const { return mArena.capacity(); }

private:
    struct Node {
        Key key;
        T value;
        GenerationalArenaHandle prev;
        GenerationalArenaHandle next;

        Node(const Key& k, T&& v)
                : key(k),
                  value(std::move(v)) {}

        // Overload for move-constructed key if needed, or pass by value/move. Ideally we want to
        // support both, but GenerationalArena forwards args. We'll simplify constructor to take by
        // value/move.
        template<typename K, typename V>
        Node(K&& k, V&& v)
                : key(std::forward<K>(k)),
                  value(std::forward<V>(v)) {}
    };

    void moveToFront(GenerationalArenaHandle handle, Node* node) {
        if (handle == mHead) {
            return;
        }
        if (UTILS_UNLIKELY(handle == mTail)) {
            mTail = node->prev;
        }

        // First, detach from list.
        Node* prev = mArena.get(node->prev);
        assert(prev != nullptr);
        prev->next = node->next;

        if (node->next) {
            Node* next = mArena.get(node->next);
            assert(next != nullptr);
            next->prev = node->prev;
        }

        // Then attach to head.
        node->prev.clear();
        attach(handle, node);
    }

    // Attach to head.
    void attach(GenerationalArenaHandle handle, Node* node) {
        node->next = mHead;

        if (mHead) {
            Node* headNode = mArena.get(mHead);
            assert(headNode != nullptr);
            headNode->prev = handle;
        }
        mHead = handle;

        if (!mTail) {
            mTail = handle;
        }
    }

    template<typename F>
    void evict(F releaser) {
        assert(mTail);
        GenerationalArenaHandle handle = mTail;
        Node* node = mArena.get(handle);
        assert(node);

        releaser(std::move(node->value));

        if (UTILS_UNLIKELY(mTail == mHead)) {
            mTail.clear();
            mHead.clear();
        } else {
            // Move new tail node to mTail.
            Node* prev = mArena.get(node->prev);
            assert(prev);
            prev->next.clear();
            mTail = node->prev;
        }

        // Finally free the node from both data structures.
        mMap.erase(node->key);
        mArena.free(handle);
    }

    GenerationalArena<Node, GenerationalArenaAllocator> mArena;
    tsl::robin_map<Key, GenerationalArenaHandle, Hash, KeyEqual, RobinMapAllocator> mMap;
    GenerationalArenaHandle mHead;
    GenerationalArenaHandle mTail;
};

} // namespace utils

#endif // TNT_UTILS_LRUCACHE_H
