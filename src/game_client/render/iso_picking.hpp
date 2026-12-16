#pragma once

#include "game_client/render/iso_projection.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/world/world_grid.hpp"

#include <cmath>
#include <cstdint>
#include <optional>

namespace sim::client {

class WorldRenderer;

/// Bounds of the top-face lift the renderer applies (`compute_visual_elev_px` in
/// world_renderer.cpp): ocean sinks 3 px, the highest mountain step rises 17 px.
inline constexpr float MIN_TILE_ELEV_PX{-3.0f};
inline constexpr float MAX_TILE_ELEV_PX{17.0f};

/// Cliff skirts, shared by the chunk bake and picking. A tile hangs a skirt under its SW edge
/// (neighbour y+1) and SE edge (neighbour x+1) as deep as its lift above that neighbour, plus
/// a pad, when the drop exceeds `SKIRT_MIN_PX`. Off-map neighbours count as `OFF_MAP_ELEV_PX`.
inline constexpr float OFF_MAP_ELEV_PX{-4.0f};
inline constexpr float SKIRT_MIN_PX{0.4f};
inline constexpr float SKIRT_PAD_PX{0.5f};

namespace picking_detail {

/// Whole tile steps (along +x and +y together) covered by `px` of vertical offset, rounded up.
[[nodiscard]] constexpr std::int32_t lift_steps(float px) noexcept {
    return static_cast<std::int32_t>(px / ISO_TILE_HEIGHT) + 1;
}

/// A raised face is drawn above its base diamond, so the tile that owns a pixel can sit in
/// front (+x/+y) of the flat pick; a skirt hangs below it, so the owner can also sit behind.
inline constexpr std::int32_t FRONT_STEPS{lift_steps(MAX_TILE_ELEV_PX) + 1};
inline constexpr std::int32_t BACK_STEPS{
    lift_steps(MAX_TILE_ELEV_PX - OFF_MAP_ELEV_PX + SKIRT_PAD_PX)};

} // namespace picking_detail

/// Picks the tile whose drawn terrain (elevation-raised top face or cliff skirt) is under
/// `world_pos`.
///
/// `elev_px_of(TileCoord)` returns the lift of a normalized, in-bounds tile in world pixels.
/// Tiles are drawn back to front by `x + y`, each skirt just before its own face, so among
/// the tiles whose face or skirt contains the point the one with the largest `x + y` is the
/// visible one. A click on a cliff side therefore picks the tile on top of the cliff.
/// Points over no drawn terrain fall back to the flat `world_to_tile` result, which is
/// `nullopt` off the map.
template <typename ElevFn>
// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
[[nodiscard]] std::optional<TileCoord> pick_tile(const WorldGrid& world, Vec2f world_pos,
                                                 ElevFn&& elev_px_of) {
    using picking_detail::BACK_STEPS;
    using picking_detail::FRONT_STEPS;

    const TileCoord flat{world_to_tile(world_pos)};

    std::optional<TileCoord> hit{};
    std::int32_t hit_depth{0};

    for (std::int32_t dy{-BACK_STEPS}; dy <= FRONT_STEPS; ++dy) {
        for (std::int32_t dx{-BACK_STEPS}; dx <= FRONT_STEPS; ++dx) {
            const TileCoord raw{flat.x + dx, flat.y + dy};
            const std::int32_t depth{raw.x + raw.y};
            if (hit.has_value() && depth <= hit_depth) {
                continue;
            }
            const std::optional<TileCoord> norm{world.normalize_coord(raw)};
            if (!norm.has_value()) {
                continue;
            }
            const Vec2f base{tile_to_world(raw)};
            const float off_x{std::abs(world_pos.x - base.x)};
            if (off_x > ISO_HALF_WIDTH) {
                continue;
            }
            const float elev{elev_px_of(*norm)};
            // The face contains the point when |off_y| <= half_h at this column.
            const float half_h{ISO_HALF_HEIGHT * (1.0f - (off_x / ISO_HALF_WIDTH))};
            const float off_y{world_pos.y - (base.y - elev)};
            if (off_y < -half_h) {
                continue;
            }
            if (off_y > half_h) {
                // Below the face: inside only if this tile hangs a skirt that deep here.
                const TileCoord below{world_pos.x < base.x ? TileCoord{raw.x, raw.y + 1}
                                                           : TileCoord{raw.x + 1, raw.y}};
                const std::optional<TileCoord> below_norm{world.normalize_coord(below)};
                const float below_elev{below_norm.has_value() ? elev_px_of(*below_norm)
                                                              : OFF_MAP_ELEV_PX};
                const float skirt_px{elev - below_elev};
                if (skirt_px <= SKIRT_MIN_PX || off_y - half_h > skirt_px + SKIRT_PAD_PX) {
                    continue;
                }
            }
            hit = norm;
            hit_depth = depth;
        }
    }

    if (hit.has_value()) {
        return hit;
    }
    return world.normalize_coord(flat);
}

/// Picks against the lift the renderer draws (`WorldRenderer::tile_elevation_px`).
[[nodiscard]] std::optional<TileCoord> pick_tile(const WorldGrid& world,
                                                 const WorldRenderer& renderer, Vec2f world_pos);

} // namespace sim::client
