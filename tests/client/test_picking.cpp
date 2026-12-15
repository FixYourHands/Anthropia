#include "game_client/render/iso_picking.hpp"
#include "game_client/render/iso_projection.hpp"
#include "game_client/render/world_renderer.hpp"
#include "sim_core/world/world_grid.hpp"

#include <doctest/doctest.h>

#include <cstdint>
#include <optional>

namespace {

using sim::TileCoord;
using sim::client::ISO_HALF_HEIGHT;
using sim::client::ISO_HALF_WIDTH;
using sim::client::MAX_TILE_ELEV_PX;
using sim::client::MIN_TILE_ELEV_PX;
using sim::client::pick_tile;
using sim::client::tile_to_world;
using sim::client::Vec2f;
using sim::client::world_to_tile;
using sim::client::WorldRenderer;

constexpr TileCoord TARGET{20, 24};

/// A flat world with one tile lifted by `elev` px.
struct OneRaisedTile {
    TileCoord tile;
    float elev;

    [[nodiscard]] float operator()(TileCoord t) const noexcept {
        return t == tile ? elev : 0.0f;
    }
};

struct Uniform {
    float elev;

    [[nodiscard]] float operator()(TileCoord /*t*/) const noexcept { return elev; }
};

/// Samples a 21x21 lattice over the drawn top face of `tile` (shrunk 2% so no sample sits
/// exactly on a shared edge) and returns how many samples `pick(p)` maps to `tile`.
template <typename PickFn>
[[nodiscard]] int face_hits(TileCoord tile, float elev, PickFn&& pick, int& samples) {
    constexpr int STEPS{10};
    constexpr float SHRINK{0.98f};
    const Vec2f base{tile_to_world(tile)};
    const Vec2f center{base.x, base.y - elev};
    int hits{0};
    samples = 0;
    for (int iy{-STEPS}; iy <= STEPS; ++iy) {
        for (int ix{-STEPS}; ix <= STEPS; ++ix) {
            const float fx{static_cast<float>(ix) / static_cast<float>(STEPS)};
            const float fy{static_cast<float>(iy) / static_cast<float>(STEPS)};
            // Keep the lattice inside the diamond |fx| + |fy| <= 1.
            if ((fx < 0.0f ? -fx : fx) + (fy < 0.0f ? -fy : fy) > 1.0f) {
                continue;
            }
            const Vec2f p{center.x + (fx * ISO_HALF_WIDTH * SHRINK),
                          center.y + (fy * ISO_HALF_HEIGHT * SHRINK)};
            ++samples;
            if (pick(p) == std::optional<TileCoord>{tile}) {
                ++hits;
            }
        }
    }
    return hits;
}

template <typename ElevFn>
[[nodiscard]] int hits_on_face(const sim::WorldGrid& world, TileCoord tile, float elev,
                               ElevFn&& elev_fn, int& samples) {
    return face_hits(tile, elev,
                     [&](Vec2f p) { return pick_tile(world, p, elev_fn); }, samples);
}

} // namespace

TEST_CASE("pick_tile hits a raised tile on 100% of its drawn top face") {
    const sim::WorldGrid world{64, 64, false};
    for (const float elev : {2.5f, 5.0f, 8.0f, 11.0f, 17.0f}) {
        CAPTURE(elev);
        int samples{0};
        const int hits{hits_on_face(world, TARGET, elev, OneRaisedTile{TARGET, elev}, samples)};
        REQUIRE(samples > 200);
        CHECK(hits == samples);
    }
}

TEST_CASE("pick_tile hits every tile of a uniformly raised plateau") {
    const sim::WorldGrid world{64, 64, false};
    for (const float elev : {MIN_TILE_ELEV_PX, 2.5f, 8.0f, MAX_TILE_ELEV_PX}) {
        CAPTURE(elev);
        int samples{0};
        const int hits{hits_on_face(world, TARGET, elev, Uniform{elev}, samples)};
        CHECK(hits == samples);
    }
}

TEST_CASE("Flat world_to_tile misses raised faces; pick_tile does not") {
    // Audit P1-P reproducer: the old picking assumed height 0 (71.7% / 48.1% / 25.8% / 10.4% /
    // 0% of the face at 2.5 / 5 / 8 / 11 / 17 px).
    const sim::WorldGrid world{64, 64, false};
    for (const float elev : {2.5f, 5.0f, 8.0f, 11.0f, 17.0f}) {
        CAPTURE(elev);
        int samples{0};
        const int flat_hits{face_hits(
            TARGET, elev, [&](Vec2f p) { return world.normalize_coord(world_to_tile(p)); },
            samples)};
        CHECK(flat_hits < samples);
        if (elev >= MAX_TILE_ELEV_PX) {
            CHECK(flat_hits == 0);
        }
        const Vec2f base{tile_to_world(TARGET)};
        CHECK(pick_tile(world, Vec2f{base.x, base.y - elev}, OneRaisedTile{TARGET, elev}) ==
              std::optional<TileCoord>{TARGET});
    }
}

TEST_CASE("pick_tile gives the front tile where a raised face covers the one behind") {
    const sim::WorldGrid world{64, 64, false};
    const TileCoord front{TARGET.x + 1, TARGET.y + 1};
    // The front tile is lifted a full tile height, so its face sits exactly over TARGET.
    const Vec2f p{tile_to_world(TARGET)};
    CHECK(pick_tile(world, p, OneRaisedTile{front, 16.0f}) == std::optional<TileCoord>{front});
}

TEST_CASE("pick_tile gives the raised tile for a click on its cliff skirt") {
    const sim::WorldGrid world{64, 64, false};
    const float elev{MAX_TILE_ELEV_PX};
    // Just below the bottom vertex of the raised face, inside the skirt drawn under it.
    const Vec2f base{tile_to_world(TARGET)};
    const Vec2f p{base.x, base.y - elev + ISO_HALF_HEIGHT + 4.0f};
    CHECK(pick_tile(world, p, OneRaisedTile{TARGET, elev}) == std::optional<TileCoord>{TARGET});
}

TEST_CASE("On a flat world pick_tile matches world_to_tile") {
    const sim::WorldGrid world{64, 64, false};
    const WorldRenderer renderer{};
    // A lattice whose step is not a divisor of the tile size, so samples avoid exact edges.
    constexpr float STEP{3.37f};
    int checked{0};
    for (float y{40.0f}; y < 480.0f; y += STEP) {
        for (float x{-400.0f}; x < 400.0f; x += STEP) {
            const Vec2f p{x, y};
            const auto expected{world.normalize_coord(world_to_tile(p))};
            if (!expected.has_value()) {
                continue;
            }
            ++checked;
            REQUIRE(pick_tile(world, renderer, p) == expected);
        }
    }
    CHECK(checked > 10000);
}

TEST_CASE("Renderer tile lift stays inside the bounds pick_tile searches") {
    sim::WorldGrid world{128, 128, false};
    world.generate_procedural(0xB12u);
    const WorldRenderer renderer{};
    float lo{0.0f};
    float hi{0.0f};
    for (std::int32_t y{0}; y < world.height(); ++y) {
        for (std::int32_t x{0}; x < world.width(); ++x) {
            const float e{renderer.tile_elevation_px(world, TileCoord{x, y})};
            lo = e < lo ? e : lo;
            hi = e > hi ? e : hi;
        }
    }
    CHECK(lo >= MIN_TILE_ELEV_PX);
    CHECK(hi <= MAX_TILE_ELEV_PX);
}
