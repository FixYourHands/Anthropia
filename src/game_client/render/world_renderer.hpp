#pragma once

#include "game_client/render/iso_camera.hpp"
#include "game_client/render/lod_policy.hpp"
#include "game_client/render/render_backend.hpp"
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

/// Available isometric world visualization overlays backed by live sim_core state.
enum class MapMode : std::uint8_t {
    Terrain = 0,
    Flora,
    Moisture,
    PopulationStress
};

/// Returns human-readable label for MapMode.
[[nodiscard]] constexpr const char* map_mode_name(MapMode mode) noexcept {
    switch (mode) {
    case MapMode::Terrain:
        return "Terrain";
    case MapMode::Flora:
        return "Flora & Food";
    case MapMode::Moisture:
        return "Moisture";
    case MapMode::PopulationStress:
        return "Pop & Stress";
    }
    return "Terrain";
}

/// Renders isometric terrain (via baked 32x32 chunk RenderTarget textures), depth-sorted props,
/// wildlife, and GBA/DS-inspired person silhouettes through IRenderBackend.
class WorldRenderer final {
public:
    static constexpr std::size_t MAX_CHUNK_BAKES_PER_FRAME{16u};
    /// Hard cap on chunk render targets alive at once, pooled ones included (~2.35 MB each at
    /// 1x, up to 16x that at Micro's bake scale; see MAX_LIVE_TARGET_TEXELS).
    static constexpr std::size_t MAX_LIVE_CHUNK_TARGETS{48u};
    /// A chunk out of view for more than this many frames returns its target to the pool.
    static constexpr std::uint32_t IDLE_RELEASE_FRAMES{180u};
    /// Spare targets kept for reuse; any beyond this are destroyed.
    static constexpr std::size_t MAX_POOLED_TARGETS{8u};
    /// Cap on texels across all chunk targets, pooled ones included (384 MB as RGBA8). At 1x
    /// the target count binds first (48 x 0.59M); at Micro's 3-4x bake scale this one does.
    /// Sized so 1440x900 and 2560x1600 views reach 4x at zoom 3.11+ (10 chunks x 9.4M).
    static constexpr std::size_t MAX_LIVE_TARGET_TEXELS{96u * 1024u * 1024u};
    /// Highest bake scale; matches IsoCamera::MAX_ZOOM.
    static constexpr std::int32_t MAX_BAKE_SCALE{4};

    /// Texels per world unit for chunk bakes (audit P2-T). Micro bakes at ceil(zoom), so the
    /// texture is never stretched on screen; other tiers bake at 1. The scale steps down while
    /// the most chunks a view of `view_world_size` can touch would not fit the texel budget,
    /// so a huge view never trades texture for flat fallbacks. Pan position plays no part.
    [[nodiscard]] static std::int32_t bake_scale_for(SemanticZoomTier tier, float zoom,
                                                     Vec2f view_world_size) noexcept;

    /// Upper bound on how many chunk boxes a padded view of `view_world_size` can intersect.
    [[nodiscard]] static std::size_t max_chunks_in_view(Vec2f view_world_size) noexcept;

    /// Texture size of a full 32x32 chunk baked at `scale` texels per world unit.
    [[nodiscard]] static std::size_t full_chunk_texels(std::int32_t scale) noexcept;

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
    [[nodiscard]] std::int32_t bake_scale() const noexcept { return m_bake_scale; }

    /// Texels held by chunk targets, resident and pooled.
    [[nodiscard]] std::size_t live_target_texels() const noexcept { return m_live_texels; }

private:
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

    struct ChunkTextureCache {
        RenderTargetHandle rt{};
        Vec2f world_origin{0.0f, 0.0f};
        std::int32_t tex_width{0};
        std::int32_t tex_height{0};
        std::int32_t bake_scale{1}; // texels per world unit the texture was baked at
        std::uint64_t last_visible_frame{0u};
        bool dirty{true};
    };

    /// A spare render target waiting to be reused by a chunk of the same texture size.
    struct PooledTarget {
        RenderTargetHandle rt{};
        std::int32_t tex_width{0};
        std::int32_t tex_height{0};
    };

    /// The ChunkSummary revisions this renderer last copied into m_tile_cache for one chunk.
    struct ChunkSyncState {
        std::uint32_t terrain_revision{0u};
        std::uint32_t flora_revision{0u};
        bool synced{false};
    };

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
    void mark_visible_chunks(const WorldGrid& world, const Rectf& world_bounds);
    [[nodiscard]] bool acquire_chunk_target(IRenderBackend& backend, std::size_t c_idx,
                                            std::int32_t tex_w, std::int32_t tex_h);
    /// Moves the least recently visible out-of-view chunk's target to the pool.
    [[nodiscard]] bool release_lru_target();
    void take_pooled_target(std::size_t pool_pos, std::size_t c_idx);
    void destroy_pooled_back(IRenderBackend& backend);
    void release_chunk_target(std::size_t resident_pos);
    void release_idle_targets(IRenderBackend& backend);
    void destroy_all_targets(IRenderBackend& backend);
    void sync_changed_chunks(const WorldGrid& world);
    void sync_chunk_tiles(const WorldGrid& world, std::int32_t cx, std::int32_t cy);
    void sync_chunk_flora(const WorldGrid& world, std::int32_t cx, std::int32_t cy);
    void bake_chunk_texture(IRenderBackend& backend, const WorldGrid& world, std::int32_t cx,
                            std::int32_t cy, MapMode bake_mode);
    void compute_chunk_population_stats(const WorldGrid& world, const PersonStorage& people,
                                        const ChunkGrid& people_grid,
                                        const WildlifeStorage& wildlife,
                                        const WildlifeChunkGrid& wildlife_grid);
    [[nodiscard]] ColorRgba tile_fill_for_mode(const WorldGrid& world, std::size_t tile_idx,
                                               MapMode mode) const noexcept;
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

    std::int32_t m_cached_width{0};
    std::int32_t m_cached_height{0};
    MapMode m_baked_mode{MapMode::Terrain};
    float m_anim_time{0.0f};
    std::vector<CachedTileVisual> m_tile_cache{};
    std::vector<ColorRgba> m_chunk_macro_colors{};
    std::vector<ChunkTextureCache> m_chunk_textures{};
    std::vector<std::size_t> m_resident_chunks{}; // chunks holding a target, at most the budget
    std::vector<PooledTarget> m_target_pool{};
    std::size_t m_live_targets{0u}; // resident + pooled
    std::size_t m_live_texels{0u};  // resident + pooled
    std::int32_t m_bake_scale{1};
    std::uint64_t m_frame{0u};
    std::vector<ChunkSyncState> m_chunk_sync{};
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
