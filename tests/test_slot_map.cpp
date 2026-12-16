#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>

#include "sim_core/core/sim_types.hpp"
#include "sim_core/core/slot_map.hpp"

#include <cstdint>
#include <stdexcept>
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

TEST_CASE("SlotMap clear invalidates every outstanding handle (audit P1-8)") {
    sim::SlotMap<int, sim::BandId> map{};
    const sim::BandId a{map.emplace(1)};
    const sim::BandId b{map.emplace(2)};
    CHECK(map.erase(b));
    const sim::BandId c{map.emplace(3)};

    map.clear();
    CHECK(map.empty());
    CHECK_FALSE(map.is_alive(a));
    CHECK_FALSE(map.is_alive(c));

    // Recycled slots must carry a newer generation than any handle issued before clear().
    const sim::BandId d{map.emplace(4)};
    const sim::BandId e{map.emplace(5)};
    const sim::BandId f{map.emplace(6)};
    CHECK_FALSE(map.is_alive(a));
    CHECK_FALSE(map.is_alive(b));
    CHECK_FALSE(map.is_alive(c));
    CHECK(map.try_get(a) == nullptr);
    CHECK(map.try_get(c) == nullptr);
    REQUIRE(map.is_alive(d));
    REQUIRE(map.is_alive(e));
    REQUIRE(map.is_alive(f));
    CHECK(*map.try_get(d) == 4);
    CHECK(*map.try_get(e) == 5);
    CHECK(*map.try_get(f) == 6);
    CHECK(d.index == 0u);
    CHECK(e.index == 1u);
    CHECK(f.index == 2u);
    CHECK(map.size() == 3u);
}

namespace {

/// Element whose constructor throws on demand, to fail an emplace partway (audit B24).
struct ThrowOnBuild {
    explicit ThrowOnBuild(int v) : value{v} {
        if (v < 0) {
            throw std::runtime_error{"refused"};
        }
    }
    int value{0};
};

} // namespace

TEST_CASE("SlotMap emplace that throws leaves the handle table unchanged") {
    sim::SlotMap<ThrowOnBuild, sim::BandId> map{};
    const sim::BandId a{map.emplace(1)};

    CHECK_THROWS_AS((void)map.emplace(-1), std::runtime_error);
    CHECK(map.size() == 1u);

    // A leaked handle would sit at dense index 1, so the next element's handle would not
    // match the slot holding its value.
    const sim::BandId b{map.emplace(2)};
    REQUIRE(map.size() == 2u);
    CHECK(map.handle_at(0u) == a);
    REQUIRE(map.handle_at(1u) == b);
    REQUIRE(map.is_alive(b));
    CHECK(map.try_get(b)->value == 2);
}

TEST_CASE("DenseSlotTable allocation never leaves a live slot without a dense entry") {
    sim::DenseSlotTable<sim::PersonId> table{};
    for (std::uint32_t i{0u}; i < 100u; ++i) {
        const sim::PersonId id{table.allocate_dense()};
        CHECK(table.size() == static_cast<std::size_t>(i) + 1u);
        CHECK(table.handle_at_dense(i) == id);
    }
}
