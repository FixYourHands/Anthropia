#include <doctest/doctest.h>

#include "sim_core/world/chunk_grid.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <random>
#include <utility>
#include <vector>

namespace {

struct GridCase {
    std::int32_t width{256};
    std::int32_t height{256};
    bool wrap_x{false};
};

/// Fills grid with count people at seeded positions, recording each person's position.
std::vector<std::pair<sim::PersonId, sim::TileCoord>> scatter(sim::ChunkGrid& grid,
                                                               const GridCase& c,
                                                               std::size_t count,
                                                               std::uint64_t seed) {
    std::mt19937_64 rng{seed};
    std::vector<std::pair<sim::PersonId, sim::TileCoord>> placed{};
    for (std::size_t i{0u}; i < count; ++i) {
        const sim::TileCoord pos{
            static_cast<std::int32_t>(rng() % static_cast<std::uint64_t>(c.width)),
            static_cast<std::int32_t>(rng() % static_cast<std::uint64_t>(c.height))};
        const sim::PersonId id{static_cast<std::uint32_t>(i), 1u};
        grid.insert(id, pos);
        placed.emplace_back(id, pos);
    }
    return placed;
}

/// Brute force, independent of the grid's chunk walk: is pos's chunk within one chunk of
/// center's chunk (east-west distance measured around the cylinder on wrap_x worlds)?
[[nodiscard]] bool in_chunk_block(const sim::ChunkGrid& grid, sim::TileCoord center,
                                  sim::TileCoord pos) {
    const sim::ChunkCoord a{grid.world_to_chunk(center)};
    const sim::ChunkCoord b{grid.world_to_chunk(pos)};
    std::int32_t dx{a.x > b.x ? a.x - b.x : b.x - a.x};
    if (grid.wrap_x()) {
        dx = std::min(dx, grid.chunks_x() - dx);
    }
    const std::int32_t dy{a.y > b.y ? a.y - b.y : b.y - a.y};
    return dx <= 1 && dy <= 1;
}

} // namespace

TEST_CASE("ChunkGrid 32x32 coordinate mapping and boundary clamping") {
    const sim::ChunkGrid grid{256, 256, false};
    CHECK(grid.chunks_x() == 8);
    CHECK(grid.chunks_y() == 8);

    CHECK(grid.world_to_chunk(sim::TileCoord{0, 0}) == sim::ChunkCoord{0, 0});
    CHECK(grid.world_to_chunk(sim::TileCoord{31, 31}) == sim::ChunkCoord{0, 0});
    CHECK(grid.world_to_chunk(sim::TileCoord{32, 32}) == sim::ChunkCoord{1, 1});
    CHECK(grid.world_to_chunk(sim::TileCoord{-10, -5}) == sim::ChunkCoord{0, 0});
    CHECK(grid.world_to_chunk(sim::TileCoord{500, 500}) == sim::ChunkCoord{7, 7});
}

TEST_CASE("ChunkGrid insert, move, remove, and radius queries") {
    sim::ChunkGrid grid{256, 256, false};
    const sim::PersonId p1{0u, 1u};
    const sim::PersonId p2{1u, 1u};
    const sim::PersonId p3{2u, 1u};

    grid.insert(p1, sim::TileCoord{5, 5});
    grid.insert(p2, sim::TileCoord{35, 5});
    grid.insert(p3, sim::TileCoord{200, 200});
    CHECK(grid.total_occupants() == 3);

    std::vector<sim::PersonId> scratch{};
    grid.query_chunk_radius(sim::TileCoord{5, 5}, 1, scratch);
    CHECK(scratch.size() == 2);

    // Moving within the same chunk keeps total unchanged and keeps p1 in chunk (0,0).
    CHECK(grid.move(p1, sim::TileCoord{5, 5}, sim::TileCoord{12, 18}));
    CHECK(grid.chunk_occupants(sim::ChunkCoord{0, 0}).size() == 1);

    // Moving across chunk boundary transfers bucket cleanly.
    CHECK(grid.move(p1, sim::TileCoord{12, 18}, sim::TileCoord{100, 100}));
    CHECK(grid.chunk_occupants(sim::ChunkCoord{0, 0}).empty());
    CHECK(grid.chunk_occupants(sim::ChunkCoord{3, 3}).size() == 1);

    // A stale "from" must not add a second entry for p1 (audit P1-D: chunk_grid.cpp ignored the
    // result of remove and duplicated the handle).
    CHECK_FALSE(grid.move(p1, sim::TileCoord{5, 5}, sim::TileCoord{200, 5}));
    CHECK(grid.total_occupants() == 3);
    CHECK(grid.chunk_occupants(sim::ChunkCoord{6, 0}).empty());

    CHECK(grid.remove(p1, sim::TileCoord{100, 100}));
    CHECK_FALSE(grid.remove(p1, sim::TileCoord{100, 100}));
    CHECK(grid.total_occupants() == 2);
}

TEST_CASE("ChunkGrid cylindrical wrap_x wraps east-west queries without duplicates") {
    sim::ChunkGrid wrapped{128, 128, true};
    const sim::PersonId west{0u, 1u};
    const sim::PersonId east{1u, 1u};

    wrapped.insert(west, sim::TileCoord{2, 10});
    wrapped.insert(east, sim::TileCoord{126, 10});

    std::vector<sim::PersonId> scratch{};
    wrapped.query_chunk_radius(sim::TileCoord{2, 10}, 1, scratch);
    CHECK(scratch.size() == 2);

    // Large radius should not duplicate wrapped buckets.
    wrapped.query_chunk_radius(sim::TileCoord{2, 10}, 10, scratch);
    CHECK(scratch.size() == 2);
}

TEST_CASE("B7b / P1-G: count_chunk_radius matches a brute-force count (has_company)") {
    // 64-wide wrapping is two chunks: the radius covers the whole width (no double count).
    const GridCase cases[]{{256, 256, false}, {256, 128, true}, {64, 96, true}};
    std::uint64_t seed{7001u};
    for (const GridCase& c : cases) {
        sim::ChunkGrid grid{c.width, c.height, c.wrap_x};
        const auto placed{scatter(grid, c, 300u, seed++)};
        std::mt19937_64 rng{seed++};
        std::vector<sim::PersonId> scratch{};
        for (std::size_t q{0u}; q < 1000u; ++q) {
            const sim::TileCoord center{
                static_cast<std::int32_t>(rng() % static_cast<std::uint64_t>(c.width)),
                static_cast<std::int32_t>(rng() % static_cast<std::uint64_t>(c.height))};
            const auto brute{static_cast<std::size_t>(std::count_if(
                placed.begin(), placed.end(),
                [&](const auto& entry) { return in_chunk_block(grid, center, entry.second); }))};
            const std::size_t counted{grid.count_chunk_radius(center, 1)};
            grid.query_chunk_radius(center, 1, scratch);
            CHECK(counted == brute);
            CHECK(counted == scratch.size());
            // has_company: someone other than the asker (who is one of the occupants).
            CHECK((counted > 1u) == (brute > 1u));
        }
    }
}

TEST_CASE("B7b / P1-G: visit_chunk_radius covers the query set, own chunk first, capped") {
    const GridCase c{256, 256, true};
    sim::ChunkGrid grid{c.width, c.height, c.wrap_x};
    (void)scatter(grid, c, 2000u, 7101u);
    const sim::TileCoord center{3, 40}; // chunk (0, 1): its block wraps to column 7.
    const sim::ChunkCoord own{grid.world_to_chunk(center)};

    std::vector<sim::PersonId> scratch{};
    grid.query_chunk_radius(center, 1, scratch);

    // Uncapped: every occupant exactly once, the own chunk's occupants before any other.
    std::vector<sim::PersonId> seen{};
    const std::size_t own_count{grid.chunk_occupants(own).size()};
    const std::size_t visited{grid.visit_chunk_radius(center, 1, 12345u, scratch.size() + 10u,
                                                      [&](sim::PersonId id) {
                                                          seen.push_back(id);
                                                          return false;
                                                      })};
    CHECK(visited == scratch.size());
    REQUIRE(seen.size() == scratch.size());
    const auto key{[](sim::PersonId id) { return id.index; }};
    std::vector<std::uint32_t> a{};
    std::vector<std::uint32_t> b{};
    std::transform(seen.begin(), seen.end(), std::back_inserter(a), key);
    std::transform(scratch.begin(), scratch.end(), std::back_inserter(b), key);
    std::sort(a.begin(), a.end());
    std::sort(b.begin(), b.end());
    CHECK(a == b);
    const auto own_bucket{grid.chunk_occupants(own)};
    for (std::size_t k{0u}; k < own_count; ++k) {
        CHECK(std::find(own_bucket.begin(), own_bucket.end(), seen[k]) != own_bucket.end());
    }

    // Capped: never more than max_visits, and an early stop ends the scan at once.
    constexpr std::size_t CAP{32u};
    REQUIRE(scratch.size() > CAP);
    std::size_t calls{0u};
    CHECK(grid.visit_chunk_radius(center, 1, 99u, CAP, [&](sim::PersonId) {
        ++calls;
        return false;
    }) == CAP);
    CHECK(calls == CAP);
    calls = 0u;
    CHECK(grid.visit_chunk_radius(center, 1, 99u, CAP, [&](sim::PersonId) {
        return ++calls == 5u;
    }) == 5u);
    CHECK(grid.visit_chunk_radius(center, 1, 99u, 0u, [](sim::PersonId) { return false; }) ==
          0u);

    // The start offset picks a different sample of a crowded chunk; the same start repeats it.
    const auto first_of{[&](std::uint64_t start) {
        sim::PersonId first{};
        (void)grid.visit_chunk_radius(center, 1, start, 1u, [&](sim::PersonId id) {
            first = id;
            return true;
        });
        return first;
    }};
    CHECK(first_of(0u) == own_bucket[0]);
    CHECK(first_of(1u) == own_bucket[1]);
    CHECK(first_of(own_bucket.size() + 1u) == own_bucket[1]);
}
