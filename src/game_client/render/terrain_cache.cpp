#include "game_client/render/terrain_cache.hpp"

#include "game_client/render/iso_picking.hpp"
#include "game_client/render/render_palette.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace sim::client {

namespace {

[[nodiscard]] std::size_t flat_index(std::int32_t x, std::int32_t y, std::int32_t w) noexcept {
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
           static_cast<std::size_t>(x);
}

/// Index of a wrapped tile, or nothing off the map.
[[nodiscard]] std::optional<std::size_t> wrapped_index(const WorldGrid& world, std::int32_t x,
                                                       std::int32_t y) noexcept {
    const auto norm{world.normalize_coord(TileCoord{x, y})};
    if (!norm.has_value()) {
        return std::nullopt;
    }
    return flat_index(norm->x, norm->y, world.width());
}

[[nodiscard]] float visual_elev_at(const WorldGrid& world, std::int32_t x,
                                   std::int32_t y) noexcept {
    const auto idx{wrapped_index(world, x, y)};
    if (!idx.has_value()) {
        return OFF_MAP_ELEV_PX;
    }
    return compute_visual_elev_px(world.biomes()[*idx], world.elevations()[*idx]);
}

[[nodiscard]] bool water_at(const WorldGrid& world, std::int32_t x, std::int32_t y) noexcept {
    const auto idx{wrapped_index(world, x, y)};
    return idx.has_value() && is_water_biome(world.biomes()[*idx]);
}

} // namespace

bool is_water_biome(BiomeType biome) noexcept {
    return biome == BiomeType::Ocean || biome == BiomeType::River;
}

float compute_visual_elev_px(BiomeType biome, float elev) noexcept {
    if (biome == BiomeType::Ocean) {
        return -3.0f;
    }
    if (biome == BiomeType::River) {
        return -2.0f;
    }
    if (biome == BiomeType::Mountain) {
        const float steps{std::floor(std::max(0.0f, elev - 0.75f) * 14.0f)};
        return 8.0f + (steps * 3.0f);
    }
    if (elev > 0.65f) {
        return 5.0f;
    }
    if (elev > 0.50f) {
        return 2.5f;
    }
    return 0.0f;
}

std::uint8_t tile_hash_byte(std::int32_t x, std::int32_t y) noexcept {
    std::uint32_t h{static_cast<std::uint32_t>(x) * 374761393u +
                    static_cast<std::uint32_t>(y) * 668265263u};
    h = (h ^ (h >> 13u)) * 1274126177u;
    return static_cast<std::uint8_t>((h >> 24u) & 0xFFu);
}

std::uint8_t water_edge_mask(const WorldGrid& world, std::int32_t x, std::int32_t y) noexcept {
    std::uint8_t mask{0u};
    if (water_at(world, x, y + 1)) {
        mask |= EDGE_SW;
    }
    if (water_at(world, x + 1, y)) {
        mask |= EDGE_SE;
    }
    if (water_at(world, x, y - 1)) {
        mask |= EDGE_NW;
    }
    if (water_at(world, x - 1, y)) {
        mask |= EDGE_NE;
    }
    return mask;
}

CachedTileVisual compute_tile_visual(const WorldGrid& world, std::int32_t x,
                                     std::int32_t y) noexcept {
    const std::size_t t_idx{flat_index(x, y, world.width())};
    const BiomeType biome{world.biomes()[t_idx]};
    const float elev{world.elevations()[t_idx]};
    const float vis_elev{compute_visual_elev_px(biome, elev)};
    const std::uint8_t variant{tile_hash_byte(x, y)};

    const int checker{((x + y) & 1) == 0 ? 4 : -4};
    const int jitter{static_cast<int>(variant & 7u) - 3};
    const int elev_delta{static_cast<int>((elev - 0.5f) * 24.0f)};
    const ColorRgba skirt_base{skirt_base_color(biome)};

    return CachedTileVisual{
        shade_color(base_biome_color(biome), checker + jitter + elev_delta),
        shade_color(skirt_base, -22),
        shade_color(skirt_base, -8),
        vis_elev,
        std::max(0.0f, vis_elev - visual_elev_at(world, x, y + 1)),
        std::max(0.0f, vis_elev - visual_elev_at(world, x + 1, y)),
        water_edge_mask(world, x, y),
        WorldGrid::flora_stage(world.floras()[t_idx]),
        static_cast<std::uint8_t>(world.minerals()[t_idx]),
        variant,
        is_water_biome(biome),
        biome == BiomeType::Forest,
        biome == BiomeType::Mountain
    };
}

bool TerrainCache::matches(const WorldGrid& world) const noexcept {
    return m_width == world.width() && m_height == world.height() &&
           m_tiles.size() == world.tile_count();
}

void TerrainCache::reset(const WorldGrid& world) {
    const std::size_t chunk_total{
        static_cast<std::size_t>(world.chunks_x()) * static_cast<std::size_t>(world.chunks_y())};
    m_width = world.width();
    m_height = world.height();
    m_tiles.assign(world.tile_count(), CachedTileVisual{});
    m_sync.assign(chunk_total, ChunkSyncState{});
    m_macro_colors.assign(chunk_total, ColorRgba{});
}

void TerrainCache::invalidate() noexcept {
    m_width = 0;
    m_height = 0;
}

void TerrainCache::clear() noexcept {
    invalidate();
    m_tiles.clear();
    m_macro_colors.clear();
    m_sync.clear();
}

void TerrainCache::sync_chunk_flora(const WorldGrid& world, std::int32_t cx, std::int32_t cy) {
    const std::int32_t w{world.width()};
    const std::int32_t start_x{cx * WorldGrid::CHUNK_SIZE};
    const std::int32_t start_y{cy * WorldGrid::CHUNK_SIZE};
    const std::int32_t end_x{std::min(start_x + WorldGrid::CHUNK_SIZE, w)};
    const std::int32_t end_y{std::min(start_y + WorldGrid::CHUNK_SIZE, world.height())};
    const auto floras{world.floras()};
    for (std::int32_t y{start_y}; y < end_y; ++y) {
        for (std::int32_t x{start_x}; x < end_x; ++x) {
            const std::size_t t_idx{flat_index(x, y, w)};
            m_tiles[t_idx].flora_stage = WorldGrid::flora_stage(floras[t_idx]);
        }
    }
}

void TerrainCache::sync_chunk(const WorldGrid& world, std::int32_t cx, std::int32_t cy) {
    const std::int32_t w{world.width()};
    const std::int32_t start_x{cx * WorldGrid::CHUNK_SIZE};
    const std::int32_t start_y{cy * WorldGrid::CHUNK_SIZE};
    const std::int32_t end_x{std::min(start_x + WorldGrid::CHUNK_SIZE, w)};
    const std::int32_t end_y{std::min(start_y + WorldGrid::CHUNK_SIZE, world.height())};

    std::uint64_t r_sum{0u};
    std::uint64_t g_sum{0u};
    std::uint64_t b_sum{0u};
    std::uint64_t tile_total{0u};
    for (std::int32_t y{start_y}; y < end_y; ++y) {
        for (std::int32_t x{start_x}; x < end_x; ++x) {
            const CachedTileVisual vis{compute_tile_visual(world, x, y)};
            m_tiles[flat_index(x, y, w)] = vis;
            r_sum += vis.fill.r;
            g_sum += vis.fill.g;
            b_sum += vis.fill.b;
            ++tile_total;
        }
    }
    if (tile_total == 0u) {
        return;
    }
    m_macro_colors[flat_index(cx, cy, world.chunks_x())] = ColorRgba{
        static_cast<std::uint8_t>(r_sum / tile_total),
        static_cast<std::uint8_t>(g_sum / tile_total),
        static_cast<std::uint8_t>(b_sum / tile_total),
        255u
    };
}

ColorRgba TerrainCache::fill_for_mode(const WorldGrid& world, std::size_t tile_idx,
                                      MapMode mode) const noexcept {
    const CachedTileVisual& vis{m_tiles[tile_idx]};
    switch (mode) {
    case MapMode::Terrain:
    case MapMode::PopulationStress:
        return vis.fill;
    case MapMode::Flora: {
        if (vis.is_water) {
            return ColorRgba{34u, 76u, 126u, 255u};
        }
        const float ratio{clamp_unit(world.floras()[tile_idx] / 0.85f)};
        return lerp_color(ColorRgba{54u, 52u, 48u, 255u}, ColorRgba{72u, 214u, 108u, 255u}, ratio);
    }
    case MapMode::Moisture: {
        const float m{world.moistures()[tile_idx]};
        if (vis.is_water) {
            return ColorRgba{42u, 134u, 206u, 255u};
        }
        if (m < 0.5f) {
            return lerp_color(ColorRgba{192u, 126u, 64u, 255u}, ColorRgba{112u, 166u, 110u, 255u},
                              m * 2.0f);
        }
        return lerp_color(ColorRgba{112u, 166u, 110u, 255u}, ColorRgba{54u, 190u, 222u, 255u},
                          (m - 0.5f) * 2.0f);
    }
    }
    return vis.fill;
}

float TerrainCache::elevation_px(const WorldGrid& world, TileCoord tile) const noexcept {
    const auto norm{world.normalize_coord(tile)};
    if (!norm.has_value()) {
        return 0.0f;
    }
    const std::size_t idx{flat_index(norm->x, norm->y, world.width())};
    if (idx < m_tiles.size()) {
        return m_tiles[idx].elev_px;
    }
    return compute_visual_elev_px(world.biome(*norm), world.elevation(*norm));
}

} // namespace sim::client
