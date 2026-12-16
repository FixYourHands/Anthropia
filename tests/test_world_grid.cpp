#include <doctest/doctest.h>

#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <random>

TEST_CASE("WorldGrid procedural generation is deterministic and populates biomes") {
    sim::WorldGrid world_a{128, 128, false};
    sim::WorldGrid world_b{128, 128, false};

    world_a.generate_procedural(98765u);
    world_b.generate_procedural(98765u);

    REQUIRE(world_a.tile_count() == 128u * 128u);
    CHECK(world_a.chunks_x() == 4);
    CHECK(world_a.chunks_y() == 4);

    for (std::size_t i{0}; i < world_a.tile_count(); ++i) {
        CHECK(world_a.biomes()[i] == world_b.biomes()[i]);
        CHECK(world_a.minerals()[i] == world_b.minerals()[i]);
        CHECK(world_a.floras()[i] == doctest::Approx(world_b.floras()[i]));
    }
}

TEST_CASE("WorldGrid coordinate normalization and cylindrical wrap_x") {
    const sim::WorldGrid finite{64, 64, false};
    CHECK(finite.in_bounds(sim::TileCoord{0, 0}));
    CHECK(finite.in_bounds(sim::TileCoord{63, 63}));
    CHECK_FALSE(finite.in_bounds(sim::TileCoord{-1, 0}));
    CHECK_FALSE(finite.in_bounds(sim::TileCoord{64, 0}));
    CHECK_FALSE(finite.in_bounds(sim::TileCoord{0, 64}));

    const sim::WorldGrid cyl{64, 64, true};
    const auto wrapped_neg{cyl.normalize_coord(sim::TileCoord{-1, 10})};
    REQUIRE(wrapped_neg.has_value());
    CHECK(*wrapped_neg == sim::TileCoord{63, 10});

    const auto wrapped_pos{cyl.normalize_coord(sim::TileCoord{65, 10})};
    REQUIRE(wrapped_pos.has_value());
    CHECK(*wrapped_pos == sim::TileCoord{1, 10});
    CHECK_FALSE(cyl.in_bounds(sim::TileCoord{10, -1}));
}

TEST_CASE("WorldGrid flora harvesting, regrowth, ChunkSummary, and render revisions") {
    sim::WorldGrid grid{64, 64, false};
    const sim::TileCoord tile{10, 10};
    const sim::ChunkCoord chunk{grid.tile_to_chunk(tile)};

    const std::uint32_t terrain_before{grid.chunk_summary(chunk).terrain_revision};
    REQUIRE(grid.set_biome(tile, sim::BiomeType::Forest));
    CHECK(grid.chunk_summary(chunk).terrain_revision != terrain_before);

    const float initial_flora{grid.flora(tile)};
    REQUIRE(initial_flora > 0.2f);

    // 0.40 -> 0.39 keeps flora stage 2: no flora revision.
    const std::uint32_t flora_before{grid.chunk_summary(chunk).flora_revision};
    const float yielded{grid.harvest_flora(tile, 0.01f)};
    CHECK(yielded == doctest::Approx(0.01f));
    CHECK(grid.flora(tile) == doctest::Approx(initial_flora - 0.01f));
    CHECK(grid.chunk_summary(chunk).flora_revision == flora_before);

    // 0.39 -> 0.19 drops to stage 1.
    CHECK(grid.harvest_flora(tile, 0.20f) == doctest::Approx(0.20f));
    CHECK(grid.chunk_summary(chunk).flora_revision != flora_before);
    CHECK(grid.chunk_summary(chunk).terrain_revision == terrain_before + 1u);

    // Advance ecology and verify flora regrows toward flora_max without exceeding it.
    grid.advance_ecology(10.0f);
    CHECK(grid.flora(tile) > (initial_flora - 0.21f));
    CHECK(grid.flora(tile) <= grid.flora_max(tile));
}

TEST_CASE("WorldGrid regrowth bumps flora_revision only when a flora stage changes") {
    sim::WorldGrid grid{64, 64, false};
    const sim::TileCoord tile{5, 5};
    const sim::ChunkCoord chunk{grid.tile_to_chunk(tile)};
    const sim::ChunkCoord other{1, 1};
    REQUIRE(grid.harvest_flora(tile, 1.0f) > 0.0f);
    REQUIRE(sim::WorldGrid::flora_stage(grid.flora(tile)) == 0u);

    // A short step leaves the tile below MIN_HARVESTABLE_FLORA: same stage, same revision.
    const std::uint32_t before{grid.chunk_summary(chunk).flora_revision};
    grid.advance_ecology(0.01f);
    REQUIRE(grid.flora(tile) > 0.0f);
    REQUIRE(sim::WorldGrid::flora_stage(grid.flora(tile)) == 0u);
    CHECK(grid.chunk_summary(chunk).flora_revision == before);

    // A long step crosses into stage 2.
    const std::uint32_t other_before{grid.chunk_summary(other).flora_revision};
    grid.advance_ecology(1000.0f);
    REQUIRE(sim::WorldGrid::flora_stage(grid.flora(tile)) == 2u);
    CHECK(grid.chunk_summary(chunk).flora_revision != before);
    CHECK(grid.chunk_summary(other).flora_revision == other_before);
}

TEST_CASE("WorldGrid edge writes bump the neighbouring chunk's terrain_revision") {
    sim::WorldGrid grid{64, 64, false};
    const auto terrain{[&grid](std::int32_t cx, std::int32_t cy) {
        return grid.chunk_summary(sim::ChunkCoord{cx, cy}).terrain_revision;
    }};

    const std::uint32_t c00{terrain(0, 0)};
    const std::uint32_t c10{terrain(1, 0)};
    const std::uint32_t c01{terrain(0, 1)};
    REQUIRE(grid.set_biome(sim::TileCoord{31, 10}, sim::BiomeType::River));
    CHECK(terrain(0, 0) != c00);
    CHECK(terrain(1, 0) != c10);
    CHECK(terrain(0, 1) == c01);

    // The corner tile (31, 31) touches chunks (1, 0) and (0, 1) but not (1, 1).
    const std::uint32_t c11{terrain(1, 1)};
    const std::uint32_t c01_corner{terrain(0, 1)};
    REQUIRE(grid.set_biome(sim::TileCoord{31, 31}, sim::BiomeType::River));
    CHECK(terrain(0, 1) != c01_corner);
    CHECK(terrain(1, 1) == c11);

    // Minerals are drawn on their own tile only.
    const std::uint32_t c10_mineral{terrain(1, 0)};
    REQUIRE(grid.set_mineral(sim::TileCoord{31, 5}, sim::ResourceKind::Flint));
    CHECK(terrain(1, 0) == c10_mineral);

    // On a cylinder, x=0 borders x=63.
    sim::WorldGrid cyl{64, 64, true};
    const std::uint32_t wrap_before{cyl.chunk_summary(sim::ChunkCoord{1, 0}).terrain_revision};
    REQUIRE(cyl.set_biome(sim::TileCoord{0, 10}, sim::BiomeType::River));
    CHECK(cyl.chunk_summary(sim::ChunkCoord{1, 0}).terrain_revision != wrap_before);
}

TEST_CASE("WorldGrid water and flora spatial queries locate nearest matching tiles") {
    sim::WorldGrid grid{64, 64, false};
    const sim::TileCoord origin{16, 16};
    const sim::TileCoord river_tile{19, 16};

    REQUIRE(grid.set_biome(river_tile, sim::BiomeType::River));
    CHECK(grid.is_water(river_tile));
    CHECK(grid.is_walkable(river_tile));
    CHECK(grid.has_water_in_chunk_radius(origin, 0));

    const auto nearest_water{grid.find_nearest_water(origin, 5)};
    REQUIRE(nearest_water.has_value());
    CHECK(*nearest_water == river_tile);

    const auto nearest_flora{grid.find_nearest_flora(origin, 2)};
    REQUIRE(nearest_flora.has_value());
    CHECK(*nearest_flora == origin);
}

TEST_CASE("WorldGrid step_toward and step_away respect obstacles and cylindrical wrap_x") {
    sim::WorldGrid grid{64, 64, true};
    // Shortest path from x=2 to x=62 on width 64 wraps west across x=0 -> x=63.
    const sim::TileCoord near_west{2, 10};
    const sim::TileCoord near_east{62, 10};
    const auto wrapped_step{grid.step_toward(near_west, near_east)};
    REQUIRE(wrapped_step.has_value());
    CHECK(*wrapped_step == sim::TileCoord{1, 10});
    CHECK(grid.chebyshev_distance(near_west, near_east) == 4);

    // Block direct diagonal step with Ocean; step_toward must route around via cardinal tile.
    REQUIRE(grid.set_biome(sim::TileCoord{11, 11}, sim::BiomeType::Ocean));
    const auto detour{grid.step_toward(sim::TileCoord{10, 10}, sim::TileCoord{15, 15})};
    REQUIRE(detour.has_value());
    CHECK(grid.is_walkable(*detour));
    CHECK(*detour != sim::TileCoord{11, 11});

    const auto flee_step{grid.step_away(sim::TileCoord{10, 10}, sim::TileCoord{12, 12})};
    REQUIRE(flee_step.has_value());
    CHECK(grid.chebyshev_distance(*flee_step, sim::TileCoord{12, 12}) >
          grid.chebyshev_distance(sim::TileCoord{10, 10}, sim::TileCoord{12, 12}));
}

TEST_CASE("WorldGrid tracks settlement territory, structures, fertility decay, and resource queries") {
    sim::WorldGrid grid{64, 64, false};
    const sim::TileCoord center{20, 20};
    const sim::SettlementId owner{1u, 1u};

    CHECK(grid.is_territory_clear(center, 6));
    grid.claim_territory_disc(center, 4, owner);
    CHECK_FALSE(grid.is_territory_clear(center, 2));
    CHECK(grid.settlement_owner(center) == owner);
    CHECK(grid.settlement_owner(sim::TileCoord{24, 20}) == owner);
    CHECK_FALSE(grid.settlement_owner(sim::TileCoord{26, 20}).is_valid());

    REQUIRE(grid.set_tile_structure(center, sim::StructureKind::Hearth));
    CHECK(grid.tile_structure(center) == sim::StructureKind::Hearth);
    CHECK(grid.chunk_summary(grid.tile_to_chunk(center)).settled_tiles > 0u);
    CHECK(grid.chunk_summary(grid.tile_to_chunk(center)).structure_tiles == 1u);

    REQUIRE(grid.set_biome(sim::TileCoord{21, 20}, sim::BiomeType::Grassland));
    const float initial_fert{grid.fertility(sim::TileCoord{21, 20})};
    CHECK(grid.degrade_fertility(sim::TileCoord{21, 20}, 0.15f));
    CHECK(grid.fertility(sim::TileCoord{21, 20}) == doctest::Approx(initial_fert - 0.15f));

    REQUIRE(grid.set_mineral(sim::TileCoord{18, 20}, sim::ResourceKind::Flint));
    REQUIRE(grid.set_mineral(sim::TileCoord{19, 20}, sim::ResourceKind::Clay));
    CHECK(grid.find_nearest_mineral(center, 5, sim::ResourceKind::Flint) ==
          sim::TileCoord{18, 20});
    CHECK(grid.find_nearest_clay_source(center, 5) == sim::TileCoord{19, 20});

    grid.clear_settlement_territory(owner);
    CHECK(grid.is_territory_clear(center, 6));
    CHECK(grid.tile_structure(center) == sim::StructureKind::None);
}

namespace {

void paint_ocean(sim::WorldGrid& grid, sim::TileCoord lo, sim::TileCoord hi) {
    for (std::int32_t y{lo.y}; y <= hi.y; ++y) {
        for (std::int32_t x{lo.x}; x <= hi.x; ++x) {
            REQUIRE(grid.set_biome(sim::TileCoord{x, y}, sim::BiomeType::Ocean));
        }
    }
}

/// Follows step_toward_with_detour from `from` and returns the tile it ends on.
[[nodiscard]] sim::TileCoord follow_detour(const sim::WorldGrid& grid, sim::TileCoord from,
                                           sim::TileCoord to, std::int32_t max_steps) {
    sim::TileCoord pos{from};
    for (std::int32_t i{0}; i < max_steps && pos != to; ++i) {
        const auto step{grid.step_toward_with_detour(pos, to)};
        if (!step.has_value()) {
            break;
        }
        REQUIRE(grid.is_walkable(step->next));
        REQUIRE(grid.chebyshev_distance(pos, step->next) == 1);
        pos = step->next;
    }
    return pos;
}

} // namespace

TEST_CASE("B5 / P1-K: step_toward_with_detour leaves a U-shaped pocket greedy steps stick in") {
    sim::WorldGrid grid{64, 64, false};
    paint_ocean(grid, {34, 26}, {34, 38}); // base
    paint_ocean(grid, {24, 26}, {34, 26}); // north arm
    paint_ocean(grid, {24, 38}, {34, 38}); // south arm
    const sim::TileCoord pocket{33, 32};
    const sim::TileCoord target{40, 32};

    CHECK_FALSE(grid.step_toward(pocket, target).has_value());

    const auto first{grid.step_toward_with_detour(pocket, target)};
    REQUIRE(first.has_value());
    CHECK(first->reaches_target);
    // Out of the opening at x = 23, around an arm, and back east: much longer than 7.
    CHECK(first->path_length > 20);
    CHECK(follow_detour(grid, pocket, target, first->path_length) == target);
}

TEST_CASE("B5 / step_toward_with_detour takes the direct step in open terrain") {
    const sim::WorldGrid grid{64, 64, false};
    const auto step{grid.step_toward_with_detour({10, 10}, {20, 10})};
    REQUIRE(step.has_value());
    CHECK(step->path_length == 10);
    CHECK(step->reaches_target);
    CHECK(grid.chebyshev_distance(step->next, {20, 10}) == 9);
    CHECK_FALSE(grid.step_toward_with_detour({10, 10}, {10, 10}).has_value());
}

TEST_CASE("B5 / step_toward_with_detour reports no progress toward an unreachable target") {
    sim::WorldGrid grid{64, 64, false};
    // A walled island: the target at (40,32) is ringed by Ocean two tiles thick.
    paint_ocean(grid, {37, 29}, {43, 35});
    for (std::int32_t y{30}; y <= 34; ++y) {
        for (std::int32_t x{38}; x <= 42; ++x) {
            if (x == 38 || x == 42 || y == 30 || y == 34) {
                continue;
            }
            REQUIRE(grid.set_biome({x, y}, sim::BiomeType::Forest));
        }
    }

    // From afar it still closes in on the nearest reachable shore tile...
    const auto approach{grid.step_toward_with_detour({20, 32}, {40, 32})};
    REQUIRE(approach.has_value());
    CHECK_FALSE(approach->reaches_target);
    // ...and on that shore there is nowhere nearer to go.
    CHECK_FALSE(grid.step_toward_with_detour({36, 32}, {40, 32}).has_value());
}

TEST_CASE("B5 / step_toward_with_detour crosses the wrap_x seam") {
    sim::WorldGrid grid{64, 64, true};
    paint_ocean(grid, {0, 0}, {0, 20}); // a wall on x = 0 with a gap below y = 20
    const auto step{grid.step_toward_with_detour({2, 10}, {62, 10})};
    REQUIRE(step.has_value());
    CHECK(step->reaches_target);
    CHECK(follow_detour(grid, {2, 10}, {62, 10}, step->path_length) == sim::TileCoord{62, 10});
}

namespace {

/// The pre-B7a full-square scan: the brute-force reference for find_nearest_tile.
template <typename Pred>
[[nodiscard]] std::optional<sim::TileCoord> brute_force_nearest(const sim::WorldGrid& grid,
                                                                sim::TileCoord origin,
                                                                std::int32_t radius, Pred pred) {
    std::optional<sim::TileCoord> best{};
    std::int64_t best_dist_sq{0};
    for (std::int32_t dy{-radius}; dy <= radius; ++dy) {
        for (std::int32_t dx{-radius}; dx <= radius; ++dx) {
            const auto norm{grid.normalize_coord(sim::TileCoord{origin.x + dx, origin.y + dy})};
            if (!norm.has_value() || !pred(*norm)) {
                continue;
            }
            const std::int64_t dist_sq{(static_cast<std::int64_t>(dx) * dx) +
                                       (static_cast<std::int64_t>(dy) * dy)};
            if (!best.has_value() || dist_sq < best_dist_sq) {
                best = *norm;
                best_dist_sq = dist_sq;
            }
        }
    }
    return best;
}

struct ChunkCounts {
    float total_flora{0.0f};
    std::uint32_t water_tiles{0u};
    std::uint32_t edible_tiles{0u};
    std::uint32_t settled_tiles{0u};
    std::uint32_t structure_tiles{0u};
};

[[nodiscard]] ChunkCounts count_chunk(const sim::WorldGrid& grid, sim::ChunkCoord chunk) {
    ChunkCounts counts{};
    const std::int32_t size{sim::WorldGrid::CHUNK_SIZE};
    for (std::int32_t y{chunk.y * size}; y < std::min(grid.height(), (chunk.y + 1) * size); ++y) {
        for (std::int32_t x{chunk.x * size}; x < std::min(grid.width(), (chunk.x + 1) * size);
             ++x) {
            const sim::TileCoord pos{x, y};
            counts.total_flora += grid.flora(pos);
            counts.water_tiles += grid.is_water(pos) ? 1u : 0u;
            counts.edible_tiles += grid.flora(pos) >= sim::WorldGrid::MIN_HARVESTABLE_FLORA ? 1u
                                                                                             : 0u;
            counts.settled_tiles += grid.settlement_owner(pos).is_valid() ? 1u : 0u;
            counts.structure_tiles += grid.tile_structure(pos) != sim::StructureKind::None ? 1u
                                                                                            : 0u;
        }
    }
    return counts;
}

void check_summaries_match_recount(const sim::WorldGrid& grid) {
    for (std::int32_t cy{0}; cy < grid.chunks_y(); ++cy) {
        for (std::int32_t cx{0}; cx < grid.chunks_x(); ++cx) {
            const sim::ChunkCoord chunk{cx, cy};
            const ChunkCounts counts{count_chunk(grid, chunk)};
            const sim::ChunkSummary& summary{grid.chunk_summary(chunk)};
            CHECK(summary.water_tiles == counts.water_tiles);
            CHECK(summary.edible_tiles == counts.edible_tiles);
            CHECK(summary.settled_tiles == counts.settled_tiles);
            CHECK(summary.structure_tiles == counts.structure_tiles);
            // Incremental float updates sum in a different order than a recount.
            CHECK(summary.total_flora == doctest::Approx(counts.total_flora).epsilon(1e-4));
        }
    }
}

} // namespace

TEST_CASE("B7a / P1-E: find_nearest_tile stops after the ring holding an adjacent hit") {
    sim::WorldGrid grid{256, 256, false};
    const sim::TileCoord origin{100, 100};
    REQUIRE(grid.set_biome({101, 100}, sim::BiomeType::River));

    std::int32_t calls{0};
    const auto hit{grid.find_nearest_tile(origin, 64, [&](sim::TileCoord norm) noexcept {
        ++calls;
        return grid.is_water(norm);
    })};
    REQUIRE(hit.has_value());
    CHECK(*hit == sim::TileCoord{101, 100});
    CHECK(calls <= 9); // was 129 * 129 = 16,641
    CHECK(grid.find_nearest_water(origin, 64) == sim::TileCoord{101, 100});

    // A diagonal hit (distance^2 = 2) also ends the search after ring 1.
    sim::WorldGrid diag{256, 256, false};
    REQUIRE(diag.set_biome({99, 99}, sim::BiomeType::River));
    calls = 0;
    CHECK(diag.find_nearest_tile(origin, 64, [&](sim::TileCoord norm) noexcept {
        ++calls;
        return diag.is_water(norm);
    }) == sim::TileCoord{99, 99});
    CHECK(calls <= 9);
}

TEST_CASE("B7a / P1-E: find_nearest_tile keeps the full-scan tie-break across rings") {
    sim::WorldGrid grid{64, 64, false};
    const sim::TileCoord origin{20, 20};
    // (3,3) sits in ring 3 at distance^2 18; (0,4) in ring 4 at 16 must still win.
    REQUIRE(grid.set_mineral({23, 23}, sim::ResourceKind::Flint));
    REQUIRE(grid.set_mineral({20, 24}, sim::ResourceKind::Flint));
    CHECK(grid.find_nearest_mineral(origin, 10, sim::ResourceKind::Flint) ==
          sim::TileCoord{20, 24});
    // Equal distance^2: the smaller dy wins, then the smaller dx.
    REQUIRE(grid.set_mineral({20, 16}, sim::ResourceKind::Flint));
    CHECK(grid.find_nearest_mineral(origin, 10, sim::ResourceKind::Flint) ==
          sim::TileCoord{20, 16});
    REQUIRE(grid.set_mineral({16, 20}, sim::ResourceKind::Stone));
    REQUIRE(grid.set_mineral({24, 20}, sim::ResourceKind::Stone));
    CHECK(grid.find_nearest_mineral(origin, 10, sim::ResourceKind::Stone) ==
          sim::TileCoord{16, 20});
}

TEST_CASE("B7a / P1-E: find_nearest_* match the full-square reference on seeded queries") {
    for (const bool wrap : {false, true}) {
        CAPTURE(wrap);
        sim::WorldGrid grid{160, 128, wrap};
        grid.generate_procedural(4242u);
        std::mt19937_64 rng{7u};
        // Strip some flora so harvested holes and chunks with no edible tiles exist.
        for (std::int32_t i{0}; i < 6000; ++i) {
            const sim::TileCoord pos{static_cast<std::int32_t>(rng() % 160u),
                                     static_cast<std::int32_t>(rng() % 128u)};
            (void)grid.harvest_flora(pos, 1.0f);
        }
        for (std::int32_t y{0}; y < 64; ++y) {
            for (std::int32_t x{0}; x < 64; ++x) {
                (void)grid.harvest_flora({x, y}, 1.0f);
            }
        }

        for (std::int32_t q{0}; q < 1000; ++q) {
            const sim::TileCoord origin{static_cast<std::int32_t>(rng() % 160u),
                                        static_cast<std::int32_t>(rng() % 128u)};
            const auto radius{static_cast<std::int32_t>(rng() % 70u)};
            CAPTURE(q);
            CAPTURE(origin.x);
            CAPTURE(origin.y);
            CAPTURE(radius);
            switch (q % 7) {
            case 0:
                CHECK(grid.find_nearest_water(origin, radius) ==
                      brute_force_nearest(grid, origin, radius,
                                          [&](sim::TileCoord p) { return grid.is_water(p); }));
                break;
            case 1:
                CHECK(grid.find_nearest_flora(origin, radius) ==
                      brute_force_nearest(grid, origin, radius, [&](sim::TileCoord p) {
                          return grid.flora(p) >= sim::WorldGrid::MIN_HARVESTABLE_FLORA;
                      }));
                break;
            case 2:
                CHECK(grid.find_nearest_flora(origin, radius, 0.01f) ==
                      brute_force_nearest(grid, origin, radius, [&](sim::TileCoord p) {
                          return grid.flora(p) >= 0.01f;
                      }));
                break;
            case 3:
                CHECK(grid.find_nearest_forest_flora(origin, radius) ==
                      brute_force_nearest(grid, origin, radius, [&](sim::TileCoord p) {
                          return grid.biome(p) == sim::BiomeType::Forest &&
                                 grid.flora(p) >= sim::WorldGrid::MIN_HARVESTABLE_FLORA;
                      }));
                break;
            case 4:
                CHECK(grid.find_nearest_mineral(origin, radius, sim::ResourceKind::Flint) ==
                      brute_force_nearest(grid, origin, radius, [&](sim::TileCoord p) {
                          return grid.mineral(p) == sim::ResourceKind::Flint;
                      }));
                break;
            case 5:
                CHECK(grid.find_nearest_mineral(origin, radius, sim::ResourceKind::Stone) ==
                      brute_force_nearest(grid, origin, radius, [&](sim::TileCoord p) {
                          return grid.mineral(p) == sim::ResourceKind::Stone;
                      }));
                break;
            default:
                CHECK(grid.find_nearest_clay_source(origin, radius) ==
                      brute_force_nearest(grid, origin, radius, [&](sim::TileCoord p) {
                          return grid.mineral(p) == sim::ResourceKind::Clay ||
                                 (grid.is_walkable(p) && !grid.is_water(p) &&
                                  grid.has_adjacent_water(p));
                      }));
                break;
            }
        }
    }
}

TEST_CASE("B7a / P1-E: find_nearest_water skips a search window with no water chunks") {
    sim::WorldGrid grid{256, 256, false};
    REQUIRE(grid.set_biome({250, 250}, sim::BiomeType::River));
    CHECK_FALSE(grid.find_nearest_water({20, 20}, 64).has_value());
    CHECK(grid.find_nearest_water({200, 200}, 64) == sim::TileCoord{250, 250});
    // The window reaches the far chunk across the wrap_x seam.
    sim::WorldGrid cyl{256, 64, true};
    REQUIRE(cyl.set_biome({250, 10}, sim::BiomeType::River));
    CHECK(cyl.find_nearest_water({5, 10}, 16) == sim::TileCoord{250, 10});
}

TEST_CASE("B7a / P1-F: harvest_flora updates the chunk summary by exactly the yield") {
    sim::WorldGrid grid{64, 64, false};
    const sim::TileCoord pos{10, 10};
    const sim::ChunkCoord chunk{grid.tile_to_chunk(pos)};
    const float before{grid.chunk_summary(chunk).total_flora};
    const std::uint16_t edible_before{grid.chunk_summary(chunk).edible_tiles};

    const float yield{grid.harvest_flora(pos, 0.01f)};
    REQUIRE(yield == 0.01f);
    CHECK(grid.chunk_summary(chunk).total_flora == before - yield);
    CHECK(grid.chunk_summary(chunk).edible_tiles == edible_before);

    // Crossing MIN_HARVESTABLE_FLORA drops the tile from edible_tiles.
    (void)grid.harvest_flora(pos, 1.0f);
    CHECK(grid.chunk_summary(chunk).edible_tiles == edible_before - 1u);
}

TEST_CASE("B7a / P1-F: incremental chunk summaries equal a recount after 10,000 edits") {
    for (const bool wrap : {false, true}) {
        CAPTURE(wrap);
        sim::WorldGrid grid{160, 96, wrap};
        grid.generate_procedural(99u);
        std::mt19937_64 rng{1234u};
        for (std::int32_t i{0}; i < 10000; ++i) {
            const sim::TileCoord pos{static_cast<std::int32_t>(rng() % 160u),
                                     static_cast<std::int32_t>(rng() % 96u)};
            switch (rng() % 3u) {
            case 0:
                (void)grid.harvest_flora(pos, static_cast<float>(rng() % 100u) / 200.0f);
                break;
            case 1: {
                const bool clear{rng() % 3u == 0u};
                const sim::SettlementId owner{
                    clear ? sim::SettlementId{}
                          : sim::SettlementId{static_cast<std::uint32_t>(rng() % 4u), 1u}};
                REQUIRE(grid.set_settlement_owner(pos, owner));
                break;
            }
            default: {
                const auto kind{static_cast<sim::StructureKind>(
                    rng() % static_cast<std::uint64_t>(sim::StructureKind::Count))};
                REQUIRE(grid.set_tile_structure(pos, kind));
                break;
            }
            }
        }
        check_summaries_match_recount(grid);
    }
}

namespace {

/// Rotates a tile offset by 90 degrees on the grid.
[[nodiscard]] sim::TileCoord rotate90(sim::TileCoord d) noexcept {
    return sim::TileCoord{-d.y, d.x};
}

/// step_away's result as an offset from `from`, or {0,0} when the person is cornered.
[[nodiscard]] sim::TileCoord flee_offset(const sim::WorldGrid& grid, sim::TileCoord from,
                                         sim::TileCoord threat_offset) {
    const auto next{grid.step_away(
        from, sim::TileCoord{from.x + threat_offset.x, from.y + threat_offset.y})};
    if (!next.has_value()) {
        return sim::TileCoord{0, 0};
    }
    return sim::TileCoord{next->x - from.x, next->y - from.y};
}

} // namespace

TEST_CASE("WorldGrid step_away treats every threat direction alike (audit B24)") {
    constexpr std::array<sim::TileCoord, 8> RING{
        sim::TileCoord{1, 0},  sim::TileCoord{1, 1},   sim::TileCoord{0, 1},
        sim::TileCoord{-1, 1}, sim::TileCoord{-1, 0},  sim::TileCoord{-1, -1},
        sim::TileCoord{0, -1}, sim::TileCoord{1, -1},
    };
    const sim::TileCoord from{32, 32};
    sim::WorldGrid grid{64, 64, false};
    sim::WorldGrid turned{64, 64, false};
    const sim::BiomeType open{grid.biome(from)};
    REQUIRE(grid.is_walkable(from));

    // Rotating the threat and the blocked neighbours by 90 degrees must rotate the escape
    // step the same way, for every blocking pattern and every nearby threat.
    for (std::uint32_t mask{0u}; mask < 256u; ++mask) {
        for (std::size_t k{0u}; k < RING.size(); ++k) {
            const bool blocked{((mask >> k) & 1u) != 0u};
            const sim::BiomeType biome{blocked ? sim::BiomeType::Ocean : open};
            const sim::TileCoord d{RING[k]};
            const sim::TileCoord r{rotate90(d)};
            REQUIRE(grid.set_biome(sim::TileCoord{from.x + d.x, from.y + d.y}, biome));
            REQUIRE(turned.set_biome(sim::TileCoord{from.x + r.x, from.y + r.y}, biome));
        }
        for (std::int32_t ty{-3}; ty <= 3; ++ty) {
            for (std::int32_t tx{-3}; tx <= 3; ++tx) {
                if (tx == 0 && ty == 0) {
                    continue; // On the threat's tile there is no flight direction to rotate.
                }
                const sim::TileCoord threat{tx, ty};
                const sim::TileCoord step{flee_offset(grid, from, threat)};
                const sim::TileCoord turned_step{flee_offset(turned, from, rotate90(threat))};
                CHECK_MESSAGE(turned_step == rotate90(step),
                              "mask=" << mask << " threat=(" << tx << "," << ty << ")");
            }
        }
    }
}

TEST_CASE("WorldGrid step_away never steps closer to the threat, even when cornered") {
    sim::WorldGrid grid{64, 64, false};
    const sim::TileCoord from{32, 32};
    const sim::BiomeType open{grid.biome(from)};
    for (std::uint32_t mask{0u}; mask < 256u; ++mask) {
        std::uint32_t bit{0u};
        for (std::int32_t dy{-1}; dy <= 1; ++dy) {
            for (std::int32_t dx{-1}; dx <= 1; ++dx) {
                if (dx == 0 && dy == 0) {
                    continue;
                }
                const bool blocked{((mask >> bit++) & 1u) != 0u};
                REQUIRE(grid.set_biome(sim::TileCoord{from.x + dx, from.y + dy},
                                       blocked ? sim::BiomeType::Ocean : open));
            }
        }
        for (std::int32_t ty{-3}; ty <= 3; ++ty) {
            for (std::int32_t tx{-3}; tx <= 3; ++tx) {
                if (tx == 0 && ty == 0) {
                    continue;
                }
                const sim::TileCoord threat{from.x + tx, from.y + ty};
                if (const auto next{grid.step_away(from, threat)}; next.has_value()) {
                    CHECK_MESSAGE(grid.chebyshev_distance(*next, threat) >=
                                      grid.chebyshev_distance(from, threat),
                                  "mask=" << mask << " threat=(" << tx << "," << ty << ")");
                }
            }
        }
    }
}
