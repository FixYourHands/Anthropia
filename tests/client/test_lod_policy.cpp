#include "game_client/render/iso_camera.hpp"
#include "game_client/render/lod_policy.hpp"
#include "mock_render_backend.hpp"

#include <doctest/doctest.h>

namespace {

using sim::client::EntityDetail;
using sim::client::InputState;
using sim::client::IsoCamera;
using sim::client::LodPolicy;
using sim::client::LodState;
using sim::client::SemanticZoomTier;
using sim::client::test::MockRenderBackend;

constexpr LodState MICRO{SemanticZoomTier::Micro, EntityDetail::Sprite};
constexpr LodState MESO_SPRITE{SemanticZoomTier::Meso, EntityDetail::Sprite};
constexpr LodState MESO_SILHOUETTE{SemanticZoomTier::Meso, EntityDetail::Silhouette};
constexpr LodState MACRO{SemanticZoomTier::Macro, EntityDetail::Marker};

static_assert(LodPolicy{2.35f}.state() == MICRO);
static_assert(LodPolicy{1.0f}.state() == MESO_SPRITE);
static_assert(LodPolicy{0.6f}.state() == MESO_SILHOUETTE);
static_assert(LodPolicy{0.3f}.state() == MACRO);

/// Turns the wheel `notches` times around the screen centre (out if negative).
void wheel(IsoCamera& camera, const MockRenderBackend& backend, int notches) {
    InputState input{};
    input.mouse_screen = sim::client::Vec2f{MockRenderBackend::SCREEN_W * 0.5f,
                                            MockRenderBackend::SCREEN_H * 0.5f};
    input.wheel_move = notches > 0 ? 1.0f : -1.0f;
    const int count{notches > 0 ? notches : -notches};
    for (int i{0}; i < count; ++i) {
        camera.update(backend, input, 0.0f);
    }
}

} // namespace

TEST_CASE("Micro is entered at 2.30 and left below 2.10") {
    LodPolicy lod{2.35f};
    CHECK(lod.update(2.20f) == MICRO); // inside the band: stays
    CHECK(lod.update(2.10f) == MICRO);
    CHECK(lod.update(2.09f) == MESO_SPRITE);
    CHECK(lod.update(2.20f) == MESO_SPRITE); // inside the band from below: stays
    CHECK(lod.update(2.29f) == MESO_SPRITE);
    CHECK(lod.update(2.30f) == MICRO);
}

TEST_CASE("Meso sprite detail is entered at 0.85 and left below 0.78") {
    LodPolicy lod{1.0f};
    CHECK(lod.update(0.80f) == MESO_SPRITE);
    CHECK(lod.update(0.77f) == MESO_SILHOUETTE);
    CHECK(lod.update(0.80f) == MESO_SILHOUETTE);
    CHECK(lod.update(0.85f) == MESO_SPRITE);
}

TEST_CASE("Macro is entered below 0.50 and left at 0.55") {
    LodPolicy lod{0.6f};
    CHECK(lod.update(0.52f) == MESO_SILHOUETTE);
    CHECK(lod.update(0.49f) == MACRO);
    CHECK(lod.update(0.52f) == MACRO);
    CHECK(lod.update(0.55f) == MESO_SILHOUETTE);
    // Large jumps cross several boundaries at once.
    CHECK(lod.update(0.30f) == MACRO);
    CHECK(lod.update(3.00f) == MICRO);
    CHECK(lod.update(0.30f) == MACRO);
}

TEST_CASE("IsoCamera reports the policy's tier for its zoom, with hysteresis on the way back") {
    const MockRenderBackend backend{};
    IsoCamera camera{};
    CHECK(camera.lod() == MICRO); // default zoom 2.35
    wheel(camera, backend, -1);   // 2.04
    CHECK(camera.lod() == MESO_SPRITE);
    wheel(camera, backend, -6); // 0.88
    CHECK(camera.lod() == MESO_SPRITE);
    wheel(camera, backend, -1); // 0.77
    CHECK(camera.lod() == MESO_SILHOUETTE);
    wheel(camera, backend, -4); // 0.44
    CHECK(camera.lod() == MACRO);
    CHECK(camera.zoom_tier() == SemanticZoomTier::Macro);
    wheel(camera, backend, 1); // 0.505: above 0.50 but below 0.55, so still Macro
    CHECK(camera.state().zoom > LodPolicy::MESO_EXIT_ZOOM);
    CHECK(camera.lod() == MACRO);
    wheel(camera, backend, 1); // 0.58
    CHECK(camera.lod() == MESO_SILHOUETTE);
}
