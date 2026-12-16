#pragma once

#include "game_client/render/chunk_baker.hpp"
#include "game_client/render/iso_camera.hpp"
#include "game_client/render/lod_policy.hpp"
#include "game_client/render/map_mode.hpp"
#include "game_client/render/render_backend.hpp"
#include "game_client/render/scene_pass.hpp"
#include "game_client/render/terrain_cache.hpp"
#include "game_client/render/terrain_pass.hpp"
#include "game_client/render/visible_chunks.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/world/chunk_grid.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sim {
class BandStorage;
class NameTable;
class PersonStorage;
class SettlementStorage;
class WildlifeStorage;
class WorldGrid;
} // namespace sim

namespace sim::client {

class VisualTracker;

/// Renders isometric terrain (via baked 32x32 chunk RenderTarget textures), depth-sorted props,
/// wildlife, and GBA/DS-inspired person silhouettes through IRenderBackend. A thin owner of the
/// terrain cache, chunk baker and the passes (terrain_pass, scene_pass, civic_overlay) that
/// draw a frame in order.
class WorldRenderer final {
public:
    // Chunk-bake budgets and scale rules live in ChunkBaker; re-exported for callers.
    static constexpr std::size_t MAX_CHUNK_BAKES_PER_FRAME{ChunkBaker::MAX_CHUNK_BAKES_PER_FRAME};
    static constexpr std::size_t MAX_LIVE_CHUNK_TARGETS{ChunkBaker::MAX_LIVE_CHUNK_TARGETS};
    static constexpr std::uint32_t IDLE_RELEASE_FRAMES{ChunkBaker::IDLE_RELEASE_FRAMES};
    static constexpr std::size_t MAX_POOLED_TARGETS{ChunkBaker::MAX_POOLED_TARGETS};
    static constexpr std::size_t MAX_LIVE_TARGET_TEXELS{ChunkBaker::MAX_LIVE_TARGET_TEXELS};
    static constexpr std::int32_t MAX_BAKE_SCALE{ChunkBaker::MAX_BAKE_SCALE};

    [[nodiscard]] static std::int32_t bake_scale_for(SemanticZoomTier tier, float zoom,
                                                     Vec2f view_world_size) noexcept {
        return ChunkBaker::bake_scale_for(tier, zoom, view_world_size);
    }

    [[nodiscard]] static std::size_t max_chunks_in_view(Vec2f view_world_size) noexcept {
        return ChunkBaker::max_chunks_in_view(view_world_size);
    }

    [[nodiscard]] static std::size_t full_chunk_texels(std::int32_t scale) noexcept {
        return ChunkBaker::full_chunk_texels(scale);
    }

    /// Re-reads chunks whose ChunkSummary revisions changed since this renderer last saw them,
    /// then bakes visible offscreen chunk textures before begin_frame(). Never writes to the
    /// world, so any number of renderers can read the same one.
    void prepare_frame(IRenderBackend& backend, const WorldGrid& world, const IsoCamera& camera,
                       MapMode map_mode);

    /// Draws the visible terrain chunks, territory footprints, structures, people, and banners.
    /// People and wildlife are found through the sim's chunk grids, so a frame visits only the
    /// occupants of visible chunks, never the whole population (audit P2-S).
    void render(IRenderBackend& backend, const WorldGrid& world, const PersonStorage& people,
                const ChunkGrid& people_grid, const WildlifeStorage& wildlife,
                const WildlifeChunkGrid& wildlife_grid, const BandStorage& bands,
                const SettlementStorage& settlements, const NameTable& name_table,
                const VisualTracker& tracker, const IsoCamera& camera, MapMode map_mode,
                std::optional<PersonId> selected_person,
                std::optional<SettlementId> selected_settlement,
                std::optional<TileCoord> selected_tile, std::optional<TileCoord> hovered_tile,
                bool show_brush_preview, ColorRgba brush_preview_color, bool highlight_group,
                float dt_seconds);

    /// Marks all cached chunk visuals dirty (e.g., after re-seeding the world).
    void invalidate_cache() noexcept;

    /// Releases all GPU chunk render targets owned by this renderer.
    void destroy_resources(IRenderBackend& backend);

    /// Returns the visual elevation offset (pixels) for a tile so picking matches rendered terrain.
    [[nodiscard]] float tile_elevation_px(const WorldGrid& world, TileCoord tile) const noexcept;

    [[nodiscard]] std::size_t visible_chunks_last_frame() const noexcept {
        return m_visible.size();
    }

    /// People and animals the last render() looked at (chunk-grid occupants of visible chunks).
    [[nodiscard]] std::size_t entity_visits_last_frame() const noexcept {
        return m_visible.visits();
    }

    /// The camera's LodState the last render() drew with.
    [[nodiscard]] const LodState& last_lod() const noexcept { return m_last_lod; }

    /// The bake scale the last prepare_frame() chose (1 at Macro, where nothing is baked).
    [[nodiscard]] std::int32_t bake_scale() const noexcept { return m_baker.bake_scale(); }

    /// Texels held by chunk targets, resident and pooled.
    [[nodiscard]] std::size_t live_target_texels() const noexcept {
        return m_baker.live_target_texels();
    }

private:
    void ensure_cache_size(IRenderBackend& backend, const WorldGrid& world);

    float m_anim_time{0.0f};
    TerrainCache m_terrain{};
    ChunkBaker m_baker{};
    VisibleChunks m_visible{};     // this frame's visible chunks, reused
    TerrainPass m_terrain_pass{};
    ScenePass m_scene_pass{};
    std::string m_label_scratch{}; // banner labels, keeps its capacity
    LodState m_last_lod{};
};

} // namespace sim::client
