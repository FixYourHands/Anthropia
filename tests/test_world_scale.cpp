#include <doctest/doctest.h>

#include "sim_core/sim_engine.hpp"
#include "sim_core/world/chunk_grid.hpp"
#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

// Audit batch B17: world scale & seam (P2-5, P2-1, Pass 1 P3 `width % 32`, Pass 2A P3 territory
// never shrinks).

namespace {

[[nodiscard]] std::int64_t dist_sq(const sim::WorldGrid& grid, sim::TileCoord a,
                                   sim::TileCoord b) {
    const sim::TileCoord d{grid.shortest_delta(a, b)};
    return (static_cast<std::int64_t>(d.x) * d.x) + (static_cast<std::int64_t>(d.y) * d.y);
}

/// Every tile owned by `owner`, found by a full scan, in flat index order.
[[nodiscard]] std::vector<std::uint32_t> scan_owned(const sim::WorldGrid& grid,
                                                    sim::SettlementId owner) {
    std::vector<std::uint32_t> out{};
    const auto owners{grid.settlement_owners()};
    for (std::size_t i{0u}; i < owners.size(); ++i) {
        if (owners[i] == owner) {
            out.push_back(static_cast<std::uint32_t>(i));
        }
    }
    return out;
}

void check_index_matches_scan(const sim::WorldGrid& grid, sim::SettlementId owner) {
    const auto listed{grid.territory_tiles(owner)};
    std::vector<std::uint32_t> sorted(listed.begin(), listed.end());
    std::sort(sorted.begin(), sorted.end());
    CHECK(sorted == scan_owned(grid, owner));
}

void check_civic_summaries(const sim::WorldGrid& grid) {
    for (std::int32_t cy{0}; cy < grid.chunks_y(); ++cy) {
        for (std::int32_t cx{0}; cx < grid.chunks_x(); ++cx) {
            std::uint16_t settled{0u};
            std::uint16_t structures{0u};
            for (std::int32_t y{cy * sim::WorldGrid::CHUNK_SIZE};
                 y < std::min(grid.height(), (cy + 1) * sim::WorldGrid::CHUNK_SIZE); ++y) {
                for (std::int32_t x{cx * sim::WorldGrid::CHUNK_SIZE};
                     x < std::min(grid.width(), (cx + 1) * sim::WorldGrid::CHUNK_SIZE); ++x) {
                    const sim::TileCoord pos{x, y};
                    settled = static_cast<std::uint16_t>(
                        settled + (grid.settlement_owner(pos).is_valid() ? 1u : 0u));
                    structures = static_cast<std::uint16_t>(
                        structures +
                        (grid.tile_structure(pos) != sim::StructureKind::None ? 1u : 0u));
                }
            }
            const sim::ChunkSummary& s{grid.chunk_summary(sim::ChunkCoord{cx, cy})};
            CHECK(s.settled_tiles == settled);
            CHECK(s.structure_tiles == structures);
        }
    }
}

[[nodiscard]] std::int64_t disc_bound(std::int32_t r) {
    return static_cast<std::int64_t>(2 * r + 1) * static_cast<std::int64_t>(2 * r + 1);
}

} // namespace

TEST_CASE("B17 P2-1: wrapping terrain has no seam step larger than an interior step") {
    for (const std::uint64_t seed : {7u, 99u, 12345u}) {
        CAPTURE(seed);
        sim::WorldGrid grid{256, 128, true};
        grid.generate_procedural(seed);
        const auto elev{grid.elevations()};
        const auto at{[&](std::int32_t x, std::int32_t y) {
            return elev[(static_cast<std::size_t>(y) * 256u) + static_cast<std::size_t>(x)];
        }};
        float max_interior{0.0f};
        float max_seam{0.0f};
        for (std::int32_t y{0}; y < grid.height(); ++y) {
            for (std::int32_t x{0}; x + 1 < grid.width(); ++x) {
                max_interior = std::max(max_interior, std::abs(at(x + 1, y) - at(x, y)));
            }
            max_seam = std::max(max_seam, std::abs(at(0, y) - at(grid.width() - 1, y)));
        }
        CHECK(max_seam <= max_interior);
    }
}

TEST_CASE("B17 P3: a wrapping world width is rounded up to whole chunks") {
    const sim::WorldGrid wrapped{100, 64, true};
    CHECK(wrapped.width() == 128);
    CHECK(wrapped.chunks_x() == 4);
    CHECK(wrapped.tile_count() == 128u * 64u);

    const sim::WorldGrid finite{100, 64, false};
    CHECK(finite.width() == 100);

    const sim::ChunkGrid chunks{100, 64, true};
    CHECK(chunks.width_tiles() == 128);
    CHECK(chunks.chunks_x() == 4);

    sim::SimConfig cfg{};
    cfg.world_width_tiles = 100;
    cfg.world_height_tiles = 64;
    cfg.wrap_x = true;
    const sim::SimEngine engine{cfg};
    CHECK(engine.world().width() == 128);
}

TEST_CASE("B17 P2-5: territory changes visit at most the claimed disc, not the world") {
    sim::WorldGrid grid{1024, 512, false};
    const sim::SettlementId owner{3u, 1u};
    const sim::TileCoord center{500, 250};
    constexpr std::int32_t RADIUS{8};

    const std::uint64_t before_claim{grid.territory_tile_visits()};
    grid.claim_territory_disc(center, RADIUS, owner);
    CHECK(static_cast<std::int64_t>(grid.territory_tile_visits() - before_claim) <=
          disc_bound(RADIUS));

    const std::uint64_t before_release{grid.territory_tile_visits()};
    grid.release_territory_beyond(center, 6, owner);
    CHECK(static_cast<std::int64_t>(grid.territory_tile_visits() - before_release) <=
          disc_bound(RADIUS));

    const std::uint64_t before_clear{grid.territory_tile_visits()};
    grid.clear_settlement_territory(owner);
    CHECK(static_cast<std::int64_t>(grid.territory_tile_visits() - before_clear) <=
          disc_bound(RADIUS));
    CHECK(grid.territory_tiles(owner).empty());
    check_civic_summaries(grid);
}

TEST_CASE("B17 Pass 2A P3: shrinking the radius from 8 to 6 frees the outer ring") {
    for (const bool wrap : {false, true}) {
        CAPTURE(wrap);
        sim::WorldGrid grid{128, 96, wrap};
        const sim::SettlementId owner{0u, 1u};
        const sim::TileCoord center{wrap ? 2 : 40, 40};
        grid.claim_territory_disc(center, 8, owner);

        // A built tile in the outer ring stays with its settlement.
        const sim::TileCoord hut{grid.normalize_coord(sim::TileCoord{center.x - 7, 40}).value()};
        REQUIRE(grid.settlement_owner(hut) == owner);
        REQUIRE(grid.set_tile_structure(hut, sim::StructureKind::Hut));

        grid.release_territory_beyond(center, 6, owner);

        std::size_t ring_owned{0u};
        for (std::int32_t dy{-8}; dy <= 8; ++dy) {
            for (std::int32_t dx{-8}; dx <= 8; ++dx) {
                const sim::TileCoord pos{
                    grid.normalize_coord(sim::TileCoord{center.x + dx, center.y + dy}).value()};
                const std::int64_t d{dist_sq(grid, center, pos)};
                if (d <= 36) {
                    CHECK(grid.settlement_owner(pos) == owner);
                } else if (d <= 64 && pos != hut) {
                    CHECK_FALSE(grid.settlement_owner(pos).is_valid());
                } else if (grid.settlement_owner(pos).is_valid()) {
                    ++ring_owned;
                }
            }
        }
        CHECK(ring_owned == 1u);
        CHECK(grid.settlement_owner(hut) == owner);
        CHECK(grid.tile_structure(hut) == sim::StructureKind::Hut);
        check_index_matches_scan(grid, owner);
        check_civic_summaries(grid);
    }
}

TEST_CASE("B17: the per-settlement tile index matches a full scan after random edits") {
    sim::WorldGrid grid{160, 96, true};
    std::mt19937_64 rng{77u};
    const std::vector<sim::SettlementId> owners{
        sim::SettlementId{0u, 1u}, sim::SettlementId{1u, 1u}, sim::SettlementId{2u, 1u}};
    for (std::int32_t i{0}; i < 4000; ++i) {
        const sim::TileCoord pos{static_cast<std::int32_t>(rng() % 160u),
                                 static_cast<std::int32_t>(rng() % 96u)};
        const sim::SettlementId owner{owners[static_cast<std::size_t>(rng() % owners.size())]};
        switch (rng() % 5u) {
        case 0:
            grid.claim_territory_disc(pos, static_cast<std::int32_t>(rng() % 6u), owner);
            break;
        case 1:
            grid.release_territory_beyond(pos, static_cast<std::int32_t>(rng() % 6u), owner);
            break;
        case 2:
            if (rng() % 8u == 0u) {
                grid.clear_settlement_territory(owner);
            }
            break;
        case 3:
            REQUIRE(grid.set_settlement_owner(pos, rng() % 3u == 0u ? sim::SettlementId{}
                                                                    : owner));
            break;
        default:
            REQUIRE(grid.set_tile_structure(pos, rng() % 2u == 0u ? sim::StructureKind::Hut
                                                                  : sim::StructureKind::None));
            break;
        }
    }
    for (const sim::SettlementId owner : owners) {
        check_index_matches_scan(grid, owner);
    }
    check_civic_summaries(grid);
}

TEST_CASE("B17: a reused settlement slot takes no tiles from the dead generation") {
    sim::WorldGrid grid{64, 64, false};
    const sim::SettlementId old_owner{0u, 1u};
    const sim::SettlementId new_owner{0u, 2u};
    grid.claim_territory_disc(sim::TileCoord{20, 20}, 3, old_owner);
    grid.claim_territory_disc(sim::TileCoord{45, 45}, 3, new_owner);

    CHECK(scan_owned(grid, old_owner).empty());
    check_index_matches_scan(grid, new_owner);
    CHECK_FALSE(grid.territory_tiles(new_owner).empty());
    check_civic_summaries(grid);
}
