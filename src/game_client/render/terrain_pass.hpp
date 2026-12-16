#pragma once

#include "game_client/render/map_mode.hpp"
#include "game_client/render/render_backend.hpp"
#include "game_client/render/visible_chunks.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/world/chunk_grid.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace sim {
class PersonStorage;
class WildlifeStorage;
} // namespace sim

namespace sim::client {

class ChunkBaker;

/// A chunk's on-screen diamond: the flat shape drawn at Macro and for unbaked chunks.
struct ChunkDiamond {
    Vec2f center{};
    float half_w{0.0f};
    float half_h{0.0f};
};

[[nodiscard]] ChunkDiamond chunk_diamond(const WorldGrid& world, ChunkCoord cc) noexcept;

/// The tile a frame hovers or selects, and the brush the hover previews.
struct TileHighlights {
    std::optional<TileCoord> selected{};
    std::optional<TileCoord> hovered{};
    bool show_brush_preview{false};
    ColorRgba brush_preview_color{};
};

/// Draws the terrain layer: baked chunk textures (flat diamonds at Macro), the population
/// stress overlay, water shimmer and tile highlights. Owns the per-chunk population stats the
/// stress overlay reads.
class TerrainPass final {
public:
    /// Sizes the per-chunk stats for `chunk_total` chunks.
    void resize(std::size_t chunk_total);

    /// Counts people, stress, grip and predators per visible chunk for PopulationStress.
    void compute_population_stats(const WorldGrid& world, const PersonStorage& people,
                                  const ChunkGrid& people_grid, const WildlifeStorage& wildlife,
                                  const WildlifeChunkGrid& wildlife_grid, VisibleChunks& chunks);

    /// Draws every visible chunk back to front.
    void draw_terrain(IRenderBackend& backend, const FrameView& view, const ChunkBaker& baker,
                      const VisibleChunks& chunks, MapMode map_mode) const;

    /// Animated glints on a sparse subset of visible water tiles (Micro, Terrain mode).
    static void draw_water_shimmer(IRenderBackend& backend, const FrameView& view,
                                   const VisibleChunks& chunks);

    static void draw_tile_highlights(IRenderBackend& backend, const FrameView& view,
                                     const TileHighlights& highlights);

private:
    void draw_macro_chunk(IRenderBackend& backend, const FrameView& view, ChunkCoord cc,
                          MapMode map_mode) const;
    void draw_baked_chunk(IRenderBackend& backend, const FrameView& view,
                          const ChunkBaker& baker, ChunkCoord cc) const;
    void draw_stress_tint(IRenderBackend& backend, const FrameView& view, ChunkCoord cc) const;
    [[nodiscard]] bool has_occupants(std::size_t c_idx) const noexcept;

    std::vector<std::uint16_t> m_chunk_pop{};
    std::vector<std::uint16_t> m_chunk_grip{};
    std::vector<std::uint16_t> m_chunk_predators{};
    std::vector<float> m_chunk_stress_sum{};
};

} // namespace sim::client
