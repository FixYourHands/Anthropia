#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "sim_core/core/sim_types.hpp"
#include "sim_core/core/slot_map.hpp"

#include <cstdint>
#include <vector>

TEST_CASE("SlotHandle validity and default invalid sentinel") {
    const sim::PersonId invalid{};
    CHECK_FALSE(invalid.is_valid());
    CHECK_FALSE(static_cast<bool>(invalid));

    const sim::PersonId valid{0u, 1u};
    CHECK(valid.is_valid());
    CHECK(static_cast<bool>(valid));
}

TEST_CASE("SlotMap insert, lookup, swap-and-pop erase, and generational safety") {
    sim::SlotMap<int, sim::BandId> map{};
    map.reserve(8);

    const sim::BandId a{map.insert(10)};
    const sim::BandId b{map.insert(20)};
    const sim::BandId c{map.insert(30)};

    REQUIRE(map.size() == 3);
    CHECK(*map.try_get(a) == 10);
    CHECK(*map.try_get(b) == 20);
    CHECK(*map.try_get(c) == 30);

    // Erase middle element; c should swap into dense index 1.
    CHECK(map.erase(b));
    CHECK(map.size() == 2);
    CHECK_FALSE(map.is_alive(b));
    CHECK(map.try_get(b) == nullptr);
    CHECK(*map.try_get(a) == 10);
    CHECK(*map.try_get(c) == 30);

    // Re-inserting recycles slot index 1 with generation 2; stale handle b (gen 1) remains dead.
    const sim::BandId d{map.emplace(40)};
    CHECK(d.index == b.index);
    CHECK(d.generation == b.generation + 1u);
    CHECK_FALSE(map.is_alive(b));
    CHECK(map.try_get(b) == nullptr);
    CHECK(*map.try_get(d) == 40);

    // Erasing stale handle fails cleanly.
    CHECK_FALSE(map.erase(b));
}

TEST_CASE("SlotMap handles heavy churn while keeping dense handle mapping consistent") {
    sim::SlotMap<std::uint64_t, sim::SettlementId> map{};
    std::vector<sim::SettlementId> ids{};

    for (std::uint64_t i{0}; i < 50; ++i) {
        ids.push_back(map.insert(i * 100u));
    }

    for (std::size_t i{0}; i < 50; i += 2) {
        CHECK(map.erase(ids[i]));
    }
    CHECK(map.size() == 25);

    for (std::size_t i{0}; i < 50; ++i) {
        if (i % 2 == 0) {
            CHECK(map.try_get(ids[i]) == nullptr);
        } else {
            REQUIRE(map.try_get(ids[i]) != nullptr);
            CHECK(*map.try_get(ids[i]) == static_cast<std::uint64_t>(i) * 100u);
        }
    }

    for (std::size_t dense_idx{0}; dense_idx < map.size(); ++dense_idx) {
        const sim::SettlementId id{map.handle_at(dense_idx)};
        REQUIRE(map.is_alive(id));
        CHECK(*map.try_get(id) == map.values()[dense_idx]);
    }
}
