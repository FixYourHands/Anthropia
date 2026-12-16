#pragma once

#include "game_client/render/chunk_baker.hpp"
#include "game_client/render/iso_camera.hpp"
#include "game_client/render/lod_policy.hpp"
#include "game_client/render/map_mode.hpp"
#include "game_client/render/render_backend.hpp"
#include "game_client/render/terrain_cache.hpp"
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
/// wildlife, and GBA/DS-inspired person silhouettes through IRenderBackend.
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
        return m_visible_chunks_last_frame;
    }

    /// People and animals the last render() looked at (chunk-grid occupants of visible chunks).
    [[nodiscard]] std::size_t entity_visits_last_frame() const noexcept {
        return m_entity_visits_last_frame;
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
    enum class RenderItemKind : std::uint8_t {
        Tree = 0,
        Rock,
        Bush,
        Structure,
        Wildlife,
        Person
    };

    struct RenderItem {
        float sort_y{0.0f};
        RenderItemKind kind{RenderItemKind::Tree};
        std::uint32_t entity_index{0u};
        std::size_t tile_index{0u};
        Vec2f world_pos{0.0f, 0.0f};
        float bob_px{0.0f};
        bool facing_right{true};
        bool is_moving{false};
        bool is_selected{false};
        bool is_hovered{false};
        bool is_group_highlighted{false};
    };

    void ensure_cache_size(IRenderBackend& backend, const WorldGrid& world);
    void collect_visible_chunks(const WorldGrid& world, const Rectf& world_bounds);
    /// Calls fn(dense_index) for each live occupant of the visible chunks, counting each visit.
    template <typename Storage, typename Grid, typename Fn>
    void for_each_visible(const Storage& storage, const Grid& grid, Fn&& fn);
    void compute_chunk_population_stats(const WorldGrid& world, const PersonStorage& people,
                                        const ChunkGrid& people_grid,
                                        const WildlifeStorage& wildlife,
                                        const WildlifeChunkGrid& wildlife_grid);
    void render_terrain(IRenderBackend& backend, const WorldGrid& world, const IsoCamera& camera,
                        MapMode map_mode, const Rectf& world_bounds);
    void render_water_shimmer(IRenderBackend& backend, const WorldGrid& world,
                              const Rectf& world_bounds) const;
    void render_tile_highlights(IRenderBackend& backend, const WorldGrid& world,
                                std::optional<TileCoord> selected_tile,
                                std::optional<TileCoord> hovered_tile, bool show_brush_preview,
                                ColorRgba brush_preview_color) const;
    void render_meso_scene(IRenderBackend& backend, const WorldGrid& world,
                           const PersonStorage& people, const ChunkGrid& people_grid,
                           const WildlifeStorage& wildlife, const WildlifeChunkGrid& wildlife_grid,
                           const BandStorage& bands, const SettlementStorage& settlements,
                           const NameTable& name_table, const VisualTracker& tracker,
                           const LodState& lod, const Rectf& world_bounds,
                           std::optional<PersonId> selected_person,
                           std::optional<SettlementId> selected_settlement,
                           std::optional<TileCoord> hovered_tile, bool highlight_group);
    void build_and_render_micro_scene(IRenderBackend& backend, const WorldGrid& world,
                                      const PersonStorage& people, const ChunkGrid& people_grid,
                                      const WildlifeStorage& wildlife,
                                      const WildlifeChunkGrid& wildlife_grid,
                                      const BandStorage& bands,
                                      const SettlementStorage& settlements,
                                      const NameTable& name_table, const VisualTracker& tracker,
                                      const Rectf& world_bounds,
                                      std::optional<PersonId> selected_person,
                                      std::optional<TileCoord> hovered_tile,
                                      bool highlight_group);
    void draw_settlement_territories(IRenderBackend& backend, const WorldGrid& world,
                                     const SettlementStorage& settlements,
                                     const Rectf& world_bounds, SemanticZoomTier zoom_tier,
                                     std::optional<SettlementId> selected_settlement) const;
    void draw_band_banners(IRenderBackend& backend, const WorldGrid& world,
                           const BandStorage& bands, const NameTable& name_table,
                           const Rectf& world_bounds, SemanticZoomTier zoom_tier) const;
    void draw_settlement_banners(IRenderBackend& backend, const WorldGrid& world,
                                 const SettlementStorage& settlements, const NameTable& name_table,
                                 const Rectf& world_bounds, SemanticZoomTier zoom_tier,
                                 std::optional<SettlementId> selected_settlement) const;
    void draw_structure_sprite(IRenderBackend& backend, const SettlementStorage& settlements,
                               const RenderItem& item, SemanticZoomTier zoom_tier) const;
    void draw_prop_tree(IRenderBackend& backend, const RenderItem& item) const;
    void draw_prop_rock(IRenderBackend& backend, const RenderItem& item) const;
    void draw_prop_bush(IRenderBackend& backend, const RenderItem& item) const;
    void draw_wildlife_sprite(IRenderBackend& backend, const WildlifeStorage& wildlife,
                              const RenderItem& item, SemanticZoomTier zoom_tier) const;
    void draw_person_sprite(IRenderBackend& backend, const PersonStorage& people,
                            const RenderItem& item, SemanticZoomTier zoom_tier) const;
    void draw_person_nameplate(IRenderBackend& backend, const PersonStorage& people,
                               const NameTable& name_table, const RenderItem& item) const;

    float m_anim_time{0.0f};
    TerrainCache m_terrain{};
    ChunkBaker m_baker{};
    std::vector<std::uint16_t> m_chunk_pop{};
    std::vector<std::uint16_t> m_chunk_grip{};
    std::vector<std::uint16_t> m_chunk_predators{};
    std::vector<float> m_chunk_stress_sum{};
    std::vector<RenderItem> m_render_queue{};
    mutable std::string m_name_scratch{};
    std::size_t m_visible_chunks_last_frame{0u};
    std::vector<ChunkCoord> m_visible_chunk_list{}; // this frame's visible chunks, reused
    std::size_t m_entity_visits_last_frame{0u};
    LodState m_last_lod{};
};

} // namespace sim::client
