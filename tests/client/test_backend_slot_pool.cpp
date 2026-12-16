// Backend handles carry a generation (audit B25): a handle kept after its resource was
// destroyed must not reach the resource that reuses the slot.

#include "game_client/render/backend_slot_pool.hpp"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using Pool = sim::client::BackendSlotPool<int>;

} // namespace

TEST_CASE("A stale backend handle does not resolve to the resource that reused its slot") {
    Pool pool{};
    const std::uint32_t old_id{pool.insert(11)};
    REQUIRE(old_id != 0u);
    REQUIRE(pool.release(old_id) == 11);

    const std::uint32_t new_id{pool.insert(22)};
    REQUIRE(new_id != 0u);
    CHECK(new_id != old_id); // same slot, newer generation
    CHECK(pool.find(old_id) == nullptr);
    REQUIRE(pool.find(new_id) != nullptr);
    CHECK(*pool.find(new_id) == 22);

    // Releasing through the stale id leaves the new owner alone.
    CHECK_FALSE(pool.release(old_id).has_value());
    CHECK(pool.live_count() == 1u);
    REQUIRE(pool.find(new_id) != nullptr);
    CHECK(*pool.find(new_id) == 22);
}

TEST_CASE("Backend handle ids are never 0 and unknown ids resolve to nothing") {
    Pool pool{};
    CHECK(pool.find(0u) == nullptr);
    CHECK(pool.find(12345u) == nullptr);
    CHECK_FALSE(pool.release(0u).has_value());

    std::vector<std::uint32_t> ids{};
    for (int i{0}; i < 8; ++i) {
        ids.push_back(pool.insert(i));
        CHECK(ids.back() != 0u);
    }
    for (int i{0}; i < 8; ++i) {
        REQUIRE(pool.find(ids[static_cast<std::size_t>(i)]) != nullptr);
        CHECK(*pool.find(ids[static_cast<std::size_t>(i)]) == i);
    }
}

TEST_CASE("release_all unloads every live resource and leaves earlier ids stale") {
    Pool pool{};
    const std::uint32_t a{pool.insert(1)};
    const std::uint32_t b{pool.insert(2)};
    const std::uint32_t c{pool.insert(3)};
    REQUIRE(pool.release(b).has_value());

    int unloaded_sum{0};
    pool.release_all([&unloaded_sum](int value) { unloaded_sum += value; });
    CHECK(unloaded_sum == 4); // 1 + 3: b was already released
    CHECK(pool.live_count() == 0u);

    const std::uint32_t reused{pool.insert(9)};
    CHECK(pool.find(a) == nullptr);
    CHECK(pool.find(c) == nullptr);
    REQUIRE(pool.find(reused) != nullptr);
    CHECK(*pool.find(reused) == 9);
}
