#include <doctest/doctest.h>

#include "sim_core/world/world_grid.hpp"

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

TEST_CASE("WorldGrid flora harvesting, regrowth, ChunkSummary, and dirty flags") {
    sim::WorldGrid grid{64, 64, false};
    const sim::TileCoord tile{10, 10};
    const sim::ChunkCoord chunk{grid.tile_to_chunk(tile)};

    REQUIRE(grid.set_biome(tile, sim::BiomeType::Forest));
    grid.clear_dirty_flag(chunk);
    CHECK_FALSE(grid.chunk_summary(chunk).dirty_render);

    const float initial_flora{grid.flora(tile)};
    REQUIRE(initial_flora > 0.2f);

    const float yielded{grid.harvest_flora(tile, 0.20f)};
    CHECK(yielded == doctest::Approx(0.20f));
    CHECK(grid.flora(tile) == doctest::Approx(initial_flora - 0.20f));
    CHECK(grid.chunk_summary(chunk).dirty_render);

    // Advance ecology and verify flora regrows toward flora_max without exceeding it.
    grid.advance_ecology(10.0f);
    CHECK(grid.flora(tile) > (initial_flora - 0.20f));
    CHECK(grid.flora(tile) <= grid.flora_max(tile));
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
