#include "game_client/render/iso_camera.hpp"
#include "mock_render_backend.hpp"

#include <doctest/doctest.h>

#include <cmath>

namespace {

using sim::client::Camera2DState;
using sim::client::InputState;
using sim::client::IsoCamera;
using sim::client::screen_to_world;
using sim::client::Vec2f;
using sim::client::world_to_screen;
using sim::client::test::MockRenderBackend;

constexpr float EPS{1.0e-3f};

[[nodiscard]] bool near(Vec2f a, Vec2f b) noexcept {
    return std::fabs(a.x - b.x) <= EPS && std::fabs(a.y - b.y) <= EPS;
}

} // namespace

TEST_CASE("screen_to_world follows the no-rotation Camera2D mapping") {
    constexpr Camera2DState CAM{Vec2f{100.0f, 50.0f}, Vec2f{720.0f, 450.0f}, 2.0f};
    // The view centre shows the target; one screen pixel is 1/zoom world pixels.
    static_assert(screen_to_world(Vec2f{720.0f, 450.0f}, CAM).x == 100.0f);
    static_assert(screen_to_world(Vec2f{720.0f, 450.0f}, CAM).y == 50.0f);
    CHECK(near(screen_to_world(Vec2f{0.0f, 0.0f}, CAM), Vec2f{-260.0f, -175.0f}));
    CHECK(near(world_to_screen(Vec2f{-260.0f, -175.0f}, CAM), Vec2f{0.0f, 0.0f}));
}

TEST_CASE("screen_to_world and world_to_screen round-trip across zooms and targets") {
    const float zooms[]{IsoCamera::MIN_ZOOM, 0.5f, 1.0f, 2.35f, IsoCamera::MAX_ZOOM};
    for (const float zoom : zooms) {
        const Camera2DState cam{Vec2f{-1234.5f, 678.25f}, Vec2f{1280.0f, 800.0f}, zoom};
        for (float sy{0.0f}; sy <= 1600.0f; sy += 160.0f) {
            for (float sx{0.0f}; sx <= 2560.0f; sx += 256.0f) {
                const Vec2f screen{sx, sy};
                REQUIRE(near(world_to_screen(screen_to_world(screen, cam), cam), screen));
            }
        }
    }
}

TEST_CASE("Wheel zoom keeps the world point under the cursor fixed") {
    MockRenderBackend backend{};
    backend.follow_camera(true);
    IsoCamera camera{};
    InputState input{};
    input.mouse_screen = Vec2f{300.0f, 200.0f};
    input.wheel_move = -1.0f;
    const Vec2f before{screen_to_world(input.mouse_screen, camera.state())};
    camera.update(backend, input, 0.0f);
    CHECK(camera.state().zoom < 2.35f);
    CHECK(near(screen_to_world(input.mouse_screen, camera.state()), before));
}
