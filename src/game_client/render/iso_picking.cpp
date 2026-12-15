#include "game_client/render/iso_picking.hpp"

#include "game_client/render/world_renderer.hpp"

namespace sim::client {

std::optional<TileCoord> pick_tile(const WorldGrid& world, const WorldRenderer& renderer,
                                   Vec2f world_pos) {
    return pick_tile(world, world_pos, [&world, &renderer](TileCoord tile) noexcept {
        return renderer.tile_elevation_px(world, tile);
    });
}

} // namespace sim::client
