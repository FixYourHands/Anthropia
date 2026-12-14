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
