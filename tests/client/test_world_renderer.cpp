#include "game_client/render/iso_camera.hpp"
#include "game_client/render/visual_tracker.hpp"
#include "game_client/render/world_renderer.hpp"
#include "mock_render_backend.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/world/world_grid.hpp"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <optional>

namespace {

using sim::client::InputState;
using sim::client::IsoCamera;
using sim::client::MapMode;
using sim::client::WorldRenderer;
using sim::client::test::MockRenderBackend;

constexpr std::size_t CHUNKS_64{4u};

/// Runs one prepare_frame and returns how many chunk textures it baked.
std::size_t bakes_in_frame(WorldRenderer& renderer, MockRenderBackend& backend,
                           const sim::WorldGrid& world, MapMode mode) {
    IsoCamera camera{};
    camera.center_on_tile(sim::TileCoord{0, 0}, backend.screen_width(), backend.screen_height());
    backend.reset_counters();
    renderer.prepare_frame(backend, world, camera, mode);
    return backend.bakes();
}

/// Runs one prepare_frame through a camera-following mock view.
std::size_t bakes_at(WorldRenderer& renderer, MockRenderBackend& backend,
                     const sim::WorldGrid& world, const IsoCamera& camera) {
    backend.reset_counters();
    renderer.prepare_frame(backend, world, camera, MapMode::Terrain);
    return backend.bakes();
}

/// Zooms out by whole wheel notches around the screen centre (2.35 / 1.15^n).
void zoom_out(IsoCamera& camera, const MockRenderBackend& backend, int notches) {
    InputState input{};
    input.mouse_screen = sim::client::Vec2f{MockRenderBackend::SCREEN_W * 0.5f,
                                            MockRenderBackend::SCREEN_H * 0.5f};
    input.wheel_move = -1.0f;
    for (int i{0}; i < notches; ++i) {
        camera.update(backend, input, 0.0f);
    }
}

void look_at(IsoCamera& camera, sim::TileCoord tile) {
    camera.center_on_tile(tile, MockRenderBackend::SCREEN_W, MockRenderBackend::SCREEN_H);
}

/// Runs frames until the view is fully baked (a frame bakes nothing), at most 64 frames.
void settle(WorldRenderer& renderer, MockRenderBackend& backend, const sim::WorldGrid& world,
            const IsoCamera& camera) {
    for (int frame{0}; frame < 64; ++frame) {
        if (bakes_at(renderer, backend, world, camera) == 0u) {
            return;
        }
    }
}

/// A 256x256 engine with no people, drawn through one renderer and a mock backend.
struct SceneFixture {
    sim::SimEngine engine{sim::SimConfig{42u, 256, 256, false, 0.25f}};
    sim::client::VisualTracker tracker{};
    WorldRenderer renderer{};
    MockRenderBackend backend{};

    ~SceneFixture() { renderer.destroy_resources(backend); }
    SceneFixture() = default;
    SceneFixture(const SceneFixture&) = delete;
    SceneFixture& operator=(const SceneFixture&) = delete;

    void draw(const IsoCamera& camera) {
        renderer.prepare_frame(backend, engine.world(), camera, MapMode::Terrain);
        renderer.render(backend, engine.world(), engine.people(), engine.chunk_grid(),
                        engine.wildlife(), engine.wildlife_grid(), engine.bands(),
                        engine.settlements(), engine.name_table(), tracker, camera,
                        MapMode::Terrain, std::nullopt, std::nullopt, std::nullopt, std::nullopt,
                        false, sim::client::ColorRgba{}, false, 1.0f / 60.0f);
    }

    /// Spawns `count` people on a square block of tiles starting at origin.
    void spawn_people(sim::TileCoord origin, std::int32_t count) {
        for (std::int32_t i{0}; i < count; ++i) {
            const sim::TileCoord tile{origin.x + (i % 16), origin.y + (i / 16)};
            REQUIRE(engine.spawn_person(sim::PersonSpawnDesc{tile}).is_valid());
        }
    }

    void spawn_prey(sim::TileCoord origin, std::int32_t count) {
        for (std::int32_t i{0}; i < count; ++i) {
            const sim::TileCoord tile{origin.x + (i % 16), origin.y + (i / 16)};
            REQUIRE(engine.spawn_wildlife(sim::WildlifeSpawnDesc{tile}).is_valid());
        }
    }
};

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

TEST_CASE("A full camera sweep of a 1024x512 world keeps live chunk textures within budget") {
    const sim::WorldGrid world{1024, 512, false};
    MockRenderBackend backend{};
    backend.follow_camera(true);
    WorldRenderer renderer{};
    IsoCamera camera{};
    zoom_out(camera, backend, 6); // about 1.02, the zoom Pass 3 measured at

    // Serpentine over every tile row and column in 32-tile steps.
    for (std::int32_t y{0}; y < world.height(); y += 32) {
        for (std::int32_t x{0}; x < world.width(); x += 32) {
            look_at(camera, sim::TileCoord{x, y});
            settle(renderer, backend, world, camera);
            REQUIRE(backend.live_targets() <= WorldRenderer::MAX_LIVE_CHUNK_TARGETS);
        }
    }
    CHECK(backend.peak_live_targets() <= WorldRenderer::MAX_LIVE_CHUNK_TARGETS);
    CHECK(backend.live_targets() <= WorldRenderer::MAX_LIVE_CHUNK_TARGETS);
    renderer.destroy_resources(backend);
    CHECK(backend.live_targets() == 0u);
}

TEST_CASE("Re-entering an evicted chunk rebakes it; a short absence does not") {
    const sim::WorldGrid world{1024, 512, false};
    MockRenderBackend backend{};
    backend.follow_camera(true);
    WorldRenderer renderer{};
    IsoCamera camera{};
    const sim::TileCoord home{16, 16};
    const sim::TileCoord away{1000, 490};

    look_at(camera, home);
    settle(renderer, backend, world, camera);
    REQUIRE(bakes_at(renderer, backend, world, camera) == 0u);

    // A brief look away keeps the home chunks' textures.
    look_at(camera, away);
    settle(renderer, backend, world, camera);
    look_at(camera, home);
    CHECK(bakes_at(renderer, backend, world, camera) == 0u);

    // Staying away past the idle window evicts them; coming back rebakes.
    look_at(camera, away);
    for (std::uint32_t frame{0}; frame <= WorldRenderer::IDLE_RELEASE_FRAMES; ++frame) {
        (void)bakes_at(renderer, backend, world, camera);
    }
    look_at(camera, home);
    CHECK(bakes_at(renderer, backend, world, camera) > 0u);
    renderer.destroy_resources(backend);
}

TEST_CASE("Evicted chunk targets are recycled instead of re-created") {
    const sim::WorldGrid world{1024, 512, false};
    MockRenderBackend backend{};
    backend.follow_camera(true);
    WorldRenderer renderer{};
    IsoCamera camera{};

    look_at(camera, sim::TileCoord{16, 16});
    settle(renderer, backend, world, camera);
    const std::size_t created_home{backend.targets_created()};
    REQUIRE(created_home > 0u);

    // Idle long enough for the home targets to go back to the pool, then view new chunks.
    look_at(camera, sim::TileCoord{600, 300});
    for (std::uint32_t frame{0}; frame <= WorldRenderer::IDLE_RELEASE_FRAMES; ++frame) {
        (void)bakes_at(renderer, backend, world, camera);
    }
    const std::size_t created_after_away{backend.targets_created()};

    // The first frame of a third view bakes every chunk it shows; pooled targets serve some.
    look_at(camera, sim::TileCoord{16, 400});
    const std::size_t third_bakes{bakes_at(renderer, backend, world, camera)};
    REQUIRE(third_bakes > 0u);
    CHECK(backend.targets_created() - created_after_away < third_bakes);
    CHECK(backend.live_targets() <= WorldRenderer::MAX_LIVE_CHUNK_TARGETS);
    renderer.destroy_resources(backend);
    CHECK(backend.live_targets() == 0u);
}

TEST_CASE("Macro zoom releases chunk textures down to the pool size") {
    const sim::WorldGrid world{256, 256, false};
    MockRenderBackend backend{};
    backend.follow_camera(true);
    WorldRenderer renderer{};
    IsoCamera camera{};
    zoom_out(camera, backend, 8); // about 0.77, Meso
    look_at(camera, sim::TileCoord{128, 128});
    settle(renderer, backend, world, camera);
    REQUIRE(backend.live_targets() > WorldRenderer::MAX_POOLED_TARGETS);

    zoom_out(camera, backend, 4); // about 0.44, below 0.50: Macro draws no chunk textures
    for (std::uint32_t frame{0}; frame <= WorldRenderer::IDLE_RELEASE_FRAMES; ++frame) {
        (void)bakes_at(renderer, backend, world, camera);
    }
    CHECK(backend.live_targets() <= WorldRenderer::MAX_POOLED_TARGETS);
    renderer.destroy_resources(backend);
    CHECK(backend.live_targets() == 0u);
}

TEST_CASE("A frame visits only the people and animals in visible chunks") {
    SceneFixture scene{};
    scene.spawn_people(sim::TileCoord{8, 8}, 40);      // chunk (0, 0)
    scene.spawn_prey(sim::TileCoord{8, 14}, 30);       // chunk (0, 0)
    scene.spawn_people(sim::TileCoord{196, 196}, 500); // chunk (6, 6), far off screen
    scene.spawn_prey(sim::TileCoord{196, 210}, 200);   // chunk (6, 6)

    scene.backend.set_screen_size(MockRenderBackend::SCREEN_W, MockRenderBackend::SCREEN_H);
    IsoCamera camera{}; // Micro, 2.35
    look_at(camera, sim::TileCoord{16, 16});

    scene.draw(camera);
    REQUIRE(scene.renderer.last_lod().tier == sim::client::SemanticZoomTier::Micro);
    CHECK(scene.renderer.entity_visits_last_frame() == 70u);

    // Meso walks the same buckets: the off-screen crowd still costs nothing.
    zoom_out(camera, scene.backend, 2); // about 1.78
    look_at(camera, sim::TileCoord{16, 16});
    scene.draw(camera);
    REQUIRE(scene.renderer.last_lod().tier == sim::client::SemanticZoomTier::Meso);
    CHECK(scene.renderer.entity_visits_last_frame() == 70u);

    // Looking at the crowd visits the crowd instead.
    look_at(camera, sim::TileCoord{204, 204});
    scene.draw(camera);
    CHECK(scene.renderer.entity_visits_last_frame() == 700u);
}

TEST_CASE("The LOD at a fixed zoom does not depend on screen size") {
    SceneFixture scene{};
    scene.spawn_people(sim::TileCoord{120, 120}, 64);
    IsoCamera camera{};
    zoom_out(camera, scene.backend, 7); // about 0.88: Pass 3's mid-pan switch case
    const sim::TileCoord center{128, 128};

    scene.backend.set_screen_size(1440, 900);
    camera.center_on_tile(center, 1440, 900);
    scene.draw(camera);
    const sim::client::LodState small_lod{scene.renderer.last_lod()};
    const std::size_t small_chunks{scene.renderer.visible_chunks_last_frame()};

    scene.backend.set_screen_size(2560, 1600);
    camera.center_on_tile(center, 2560, 1600);
    scene.draw(camera);
    const sim::client::LodState large_lod{scene.renderer.last_lod()};
    const std::size_t large_chunks{scene.renderer.visible_chunks_last_frame()};

    CHECK(large_chunks > small_chunks); // the bigger screen does see more of the world
    CHECK(small_lod == large_lod);
    CHECK(large_lod.tier == sim::client::SemanticZoomTier::Meso);
    CHECK(large_lod.entity_detail == sim::client::EntityDetail::Sprite);
}
