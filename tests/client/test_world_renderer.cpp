#include "game_client/render/iso_camera.hpp"
#include "game_client/render/world_renderer.hpp"
#include "mock_render_backend.hpp"
#include "sim_core/world/world_grid.hpp"

#include <doctest/doctest.h>

#include <cstddef>

namespace {

using sim::client::IsoCamera;
using sim::client::MapMode;
using sim::client::WorldRenderer;
using sim::client::test::MockRenderBackend;

constexpr std::size_t CHUNKS_64{4u};

/// Runs one prepare_frame and returns how many chunk textures it baked.
std::size_t bakes_in_frame(WorldRenderer& renderer, MockRenderBackend& backend,
                           const sim::WorldGrid& world, MapMode mode) {
    const IsoCamera camera{};
    backend.reset_counters();
    renderer.prepare_frame(backend, world, camera, mode);
    return backend.bakes();
}

} // namespace

TEST_CASE("WorldRenderer bakes every visible chunk once, then nothing while the world is still") {
    const sim::WorldGrid world{64, 64, false};
    MockRenderBackend backend{};
    WorldRenderer renderer{};

    CHECK(bakes_in_frame(renderer, backend, world, MapMode::Terrain) == CHUNKS_64);
    CHECK(bakes_in_frame(renderer, backend, world, MapMode::Terrain) == 0u);
    renderer.destroy_resources(backend);
    CHECK(backend.live_targets() == 0u);
}

TEST_CASE("Harvesting flora in Terrain mode bakes no chunk") {
    sim::WorldGrid world{64, 64, false};
    MockRenderBackend backend{};
    WorldRenderer renderer{};
    REQUIRE(bakes_in_frame(renderer, backend, world, MapMode::Terrain) == CHUNKS_64);

    // A small harvest that keeps the flora stage.
    CHECK(world.harvest_flora(sim::TileCoord{10, 10}, 0.01f) > 0.0f);
    CHECK(bakes_in_frame(renderer, backend, world, MapMode::Terrain) == 0u);

    // A harvest that strips the tile changes the flora stage, but the Terrain bake ignores flora.
    CHECK(world.harvest_flora(sim::TileCoord{12, 12}, 1.0f) > 0.0f);
    CHECK(bakes_in_frame(renderer, backend, world, MapMode::Terrain) == 0u);
    renderer.destroy_resources(backend);
}

TEST_CASE("Regrowth that changes the flora stage rebakes the chunk in Flora mode") {
    sim::WorldGrid world{64, 64, false};
    MockRenderBackend backend{};
    WorldRenderer renderer{};
    const sim::TileCoord tile{5, 5};

    CHECK(world.harvest_flora(tile, 1.0f) > 0.0f);
    REQUIRE(world.flora(tile) == 0.0f);
    REQUIRE(bakes_in_frame(renderer, backend, world, MapMode::Flora) == CHUNKS_64);

    // 0.0 -> about 0.375: stage 0 -> stage 2, in chunk (0, 0) only.
    world.advance_ecology(1000.0f);
    REQUIRE(world.flora(tile) >= 0.30f);
    CHECK(bakes_in_frame(renderer, backend, world, MapMode::Flora) == 1u);
    renderer.destroy_resources(backend);
}

TEST_CASE("A second renderer still sees a set_biome the first one already baked") {
    sim::WorldGrid world{64, 64, false};
    MockRenderBackend backend_a{};
    MockRenderBackend backend_b{};
    WorldRenderer renderer_a{};
    WorldRenderer renderer_b{};
    REQUIRE(bakes_in_frame(renderer_a, backend_a, world, MapMode::Terrain) == CHUNKS_64);
    REQUIRE(bakes_in_frame(renderer_b, backend_b, world, MapMode::Terrain) == CHUNKS_64);

    REQUIRE(world.set_biome(sim::TileCoord{10, 10}, sim::BiomeType::Desert));
    CHECK(bakes_in_frame(renderer_a, backend_a, world, MapMode::Terrain) == 1u);
    CHECK(bakes_in_frame(renderer_b, backend_b, world, MapMode::Terrain) == 1u);
    renderer_a.destroy_resources(backend_a);
    renderer_b.destroy_resources(backend_b);
}

TEST_CASE("Painting a chunk-edge tile rebakes the neighbouring chunk too") {
    sim::WorldGrid world{64, 64, false};
    MockRenderBackend backend{};
    WorldRenderer renderer{};
    REQUIRE(bakes_in_frame(renderer, backend, world, MapMode::Terrain) == CHUNKS_64);

    // (32, 10) in chunk (1, 0) reads (31, 10) for its shoreline.
    REQUIRE(world.set_biome(sim::TileCoord{31, 10}, sim::BiomeType::River));
    CHECK(bakes_in_frame(renderer, backend, world, MapMode::Terrain) == 2u);

    // An interior tile touches only its own chunk.
    REQUIRE(world.set_biome(sim::TileCoord{40, 40}, sim::BiomeType::River));
    CHECK(bakes_in_frame(renderer, backend, world, MapMode::Terrain) == 1u);

    // On a cylinder, x=0 is next to x=63, so chunk (1, y) is touched as well.
    sim::WorldGrid cyl{64, 64, true};
    WorldRenderer cyl_renderer{};
    REQUIRE(bakes_in_frame(cyl_renderer, backend, cyl, MapMode::Terrain) == CHUNKS_64);
    REQUIRE(cyl.set_biome(sim::TileCoord{0, 10}, sim::BiomeType::River));
    CHECK(bakes_in_frame(cyl_renderer, backend, cyl, MapMode::Terrain) == 2u);
    renderer.destroy_resources(backend);
    cyl_renderer.destroy_resources(backend);
}
