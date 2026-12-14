#pragma once

#include "game_client/render/render_backend.hpp"
#include "sim_core/core/sim_types.hpp"

#include <cmath>
#include <cstdint>

namespace sim::client {

/// Standard 2:1 isometric tile geometry in world pixels.
inline constexpr float ISO_TILE_WIDTH{32.0f};
inline constexpr float ISO_TILE_HEIGHT{16.0f};
inline constexpr float ISO_HALF_WIDTH{ISO_TILE_WIDTH * 0.5f};
inline constexpr float ISO_HALF_HEIGHT{ISO_TILE_HEIGHT * 0.5f};

/// Projects a discrete tile coordinate to its 2:1 isometric diamond center in world pixels.
[[nodiscard]] constexpr Vec2f tile_to_world(TileCoord tile) noexcept {
    const float tx{static_cast<float>(tile.x)};
    const float ty{static_cast<float>(tile.y)};
    return Vec2f{
        (tx - ty) * ISO_HALF_WIDTH,
        (tx + ty) * ISO_HALF_HEIGHT
    };
}

/// Projects a world-space pixel coordinate back to fractional tile coordinates.
[[nodiscard]] constexpr Vec2f world_to_tile_float(Vec2f world_pos) noexcept {
    const float u{world_pos.x / ISO_HALF_WIDTH};
    const float v{world_pos.y / ISO_HALF_HEIGHT};
    return Vec2f{
        (u + v) * 0.5f,
        (v - u) * 0.5f
    };
}

/// Picks the discrete tile diamond containing the given world-space pixel coordinate.
[[nodiscard]] inline TileCoord world_to_tile(Vec2f world_pos) noexcept {
    const Vec2f frac{world_to_tile_float(world_pos)};
    return TileCoord{
        static_cast<std::int32_t>(std::round(frac.x)),
        static_cast<std::int32_t>(std::round(frac.y))
    };
}

} // namespace sim::client
