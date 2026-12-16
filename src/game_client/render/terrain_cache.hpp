#pragma once

#include "game_client/render/map_mode.hpp"
#include "game_client/render/render_backend.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/world/world_grid.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace sim::client {

/// Bits of CachedTileVisual::water_edge_mask: which neighbours are water.
inline constexpr std::uint8_t EDGE_SW{1u << 0u};
inline constexpr std::uint8_t EDGE_SE{1u << 1u};
inline constexpr std::uint8_t EDGE_NW{1u << 2u};
inline constexpr std::uint8_t EDGE_NE{1u << 3u};

/// Everything the renderer draws for one tile, derived from the world and cached per chunk.
struct CachedTileVisual {
    ColorRgba fill{};
    ColorRgba skirt_sw_color{};
    ColorRgba skirt_se_color{};
    float elev_px{0.0f};
    float skirt_sw_px{0.0f};
    float skirt_se_px{0.0f};
    std::uint8_t water_edge_mask{0u};
    std::uint8_t flora_stage{0u};
    std::uint8_t mineral_kind{0u};
    std::uint8_t variant{0u};
    bool is_water{false};
    bool is_forest{false};
    bool is_mountain{false};
};

[[nodiscard]] bool is_water_biome(BiomeType biome) noexcept;

/// Pixels a tile's top face is lifted (negative for water), stepped by biome and elevation.
[[nodiscard]] float compute_visual_elev_px(BiomeType biome, float elev) noexcept;

/// Stable per-tile byte for color jitter and prop variety.
[[nodiscard]] std::uint8_t tile_hash_byte(std::int32_t x, std::int32_t y) noexcept;

/// EDGE_* bits for the water neighbours of an in-map tile (off-map counts as land).
[[nodiscard]] std::uint8_t water_edge_mask(const WorldGrid& world, std::int32_t x,
                                           std::int32_t y) noexcept;

/// The full visual for an in-map tile, read straight from the world.
[[nodiscard]] CachedTileVisual compute_tile_visual(const WorldGrid& world, std::int32_t x,
                                                   std::int32_t y) noexcept;

/// What changed in a chunk since the cache last copied it (audit P1-N).
enum class ChunkChange : std::uint8_t {
    Tiles = 0, // terrain revision: every tile visual was recomputed
    Flora      // flora revision only: flora stages were refreshed
};

/// Per-tile visuals and per-chunk average colors, kept in step with the world through the
/// ChunkSummary revisions. Never writes to the world.
class TerrainCache final {
public:
    /// True when the cache is sized for `world`.
    [[nodiscard]] bool matches(const WorldGrid& world) const noexcept;

    /// Sizes the cache for `world` and forgets every chunk, so the next sync reads them all.
    void reset(const WorldGrid& world);

    /// Forces a reset on the next matches() check (e.g., after re-seeding the world).
    void invalidate() noexcept;

    void clear() noexcept;

    /// Re-reads chunks whose revisions changed and calls on_change(chunk_index, ChunkChange).
    template <typename Fn>
    void sync_changed_chunks(const WorldGrid& world, Fn&& on_change);

    [[nodiscard]] const CachedTileVisual& tile(std::size_t tile_idx) const noexcept {
        return m_tiles[tile_idx];
    }

    /// Average fill of a chunk, drawn at Macro and as the fallback for unbaked chunks.
    [[nodiscard]] ColorRgba macro_color(std::size_t chunk_idx) const noexcept {
        return m_macro_colors[chunk_idx];
    }

    /// The top-face color of a tile under `mode`.
    [[nodiscard]] ColorRgba fill_for_mode(const WorldGrid& world, std::size_t tile_idx,
                                          MapMode mode) const noexcept;

    /// The visual elevation of a tile, from the cache when it covers the tile.
    [[nodiscard]] float elevation_px(const WorldGrid& world, TileCoord tile) const noexcept;

private:
    /// The ChunkSummary revisions this cache last copied for one chunk.
    struct ChunkSyncState {
        std::uint32_t terrain_revision{0u};
        std::uint32_t flora_revision{0u};
        bool synced{false};
    };

    void sync_chunk(const WorldGrid& world, std::int32_t cx, std::int32_t cy);
    void sync_chunk_flora(const WorldGrid& world, std::int32_t cx, std::int32_t cy);

    std::int32_t m_width{0};
    std::int32_t m_height{0};
    std::vector<CachedTileVisual> m_tiles{};
    std::vector<ColorRgba> m_macro_colors{};
    std::vector<ChunkSyncState> m_sync{};
};

template <typename Fn>
void TerrainCache::sync_changed_chunks(const WorldGrid& world, Fn&& on_change) {
    const std::int32_t chunks_x{world.chunks_x()};
    const auto summaries{world.chunk_summaries()};
    for (std::int32_t cy{0}; cy < world.chunks_y(); ++cy) {
        for (std::int32_t cx{0}; cx < chunks_x; ++cx) {
            const std::size_t c_idx{
                static_cast<std::size_t>(cy) * static_cast<std::size_t>(chunks_x) +
                static_cast<std::size_t>(cx)};
            const ChunkSummary& summary{summaries[c_idx]};
            ChunkSyncState& seen{m_sync[c_idx]};
            if (!seen.synced || summary.terrain_revision != seen.terrain_revision) {
                sync_chunk(world, cx, cy);
                on_change(c_idx, ChunkChange::Tiles);
            } else if (summary.flora_revision != seen.flora_revision) {
                sync_chunk_flora(world, cx, cy);
                on_change(c_idx, ChunkChange::Flora);
            }
            seen = ChunkSyncState{summary.terrain_revision, summary.flora_revision, true};
        }
    }
}

} // namespace sim::client
