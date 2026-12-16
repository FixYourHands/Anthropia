#include "game_client/render/world_renderer.hpp"

#include "game_client/render/civic_overlay.hpp"
#include "game_client/render/iso_projection.hpp"

namespace sim::client {

namespace {

[[nodiscard]] Rectf compute_world_view_bounds(const IRenderBackend& backend,
                                              const Camera2DState& camera) noexcept {
    const float sw{static_cast<float>(backend.screen_width())};
    const float sh{static_cast<float>(backend.screen_height())};
    const Vec2f tl{screen_to_world(Vec2f{0.0f, 0.0f}, camera)};
    const Vec2f br{screen_to_world(Vec2f{sw, sh}, camera)};
    const float pad{ISO_TILE_WIDTH * 3.0f};
    return Rectf{
        tl.x - pad,
        tl.y - pad,
        (br.x - tl.x) + (2.0f * pad),
        (br.y - tl.y) + (2.0f * pad)
    };
}

} // namespace

void WorldRenderer::invalidate_cache() noexcept {
    m_terrain.invalidate();
    m_baker.mark_all_dirty();
}

void WorldRenderer::destroy_resources(IRenderBackend& backend) {
    m_baker.destroy_all(backend);
    m_terrain.clear();
}

float WorldRenderer::tile_elevation_px(const WorldGrid& world, TileCoord tile) const noexcept {
    return m_terrain.elevation_px(world, tile);
}

void WorldRenderer::ensure_cache_size(IRenderBackend& backend, const WorldGrid& world) {
    const std::size_t chunk_total{
        static_cast<std::size_t>(world.chunks_x()) * static_cast<std::size_t>(world.chunks_y())};
    if (m_terrain.matches(world) && m_baker.chunk_count() == chunk_total) {
        return;
    }
    m_baker.resize(backend, chunk_total);
    m_terrain.reset(world);
    m_terrain_pass.resize(chunk_total);
}

void WorldRenderer::prepare_frame(IRenderBackend& backend, const WorldGrid& world,
                                  const IsoCamera& camera, MapMode map_mode) {
    ensure_cache_size(backend, world);
    m_baker.advance_frame();

    // Settle the bake mode first: the sync decides from it whether a flora change needs a
    // rebake. Only Flora mode bakes flora; the other modes read flora_stage at draw time.
    m_baker.set_mode(map_mode == MapMode::PopulationStress ? MapMode::Terrain : map_mode);
    m_terrain.sync_changed_chunks(world, [this](std::size_t c_idx, ChunkChange change) {
        if (change == ChunkChange::Tiles || m_baker.mode() == MapMode::Flora) {
            m_baker.mark_dirty(c_idx);
        }
    });

    if (camera.zoom_tier() == SemanticZoomTier::Macro) {
        m_baker.idle(backend); // Macro draws flat chunks; textures age out
        return;
    }
    const Rectf world_bounds{compute_world_view_bounds(backend, camera.state())};
    const std::int32_t scale{ChunkBaker::bake_scale_for(camera.zoom_tier(), camera.state().zoom,
                                                        Vec2f{world_bounds.w, world_bounds.h})};
    m_baker.bake_visible(backend, world, m_terrain, world_bounds, scale);
}

void WorldRenderer::render(IRenderBackend& backend, const WorldGrid& world,
                           const PersonStorage& people, const ChunkGrid& people_grid,
                           const WildlifeStorage& wildlife,
                           const WildlifeChunkGrid& wildlife_grid, const BandStorage& bands,
                           const SettlementStorage& settlements,
                           const NameTable& name_table, const VisualTracker& tracker,
                           const IsoCamera& camera, MapMode map_mode,
                           std::optional<PersonId> selected_person,
                           std::optional<SettlementId> selected_settlement,
                           std::optional<TileCoord> selected_tile,
                           std::optional<TileCoord> hovered_tile, bool show_brush_preview,
                           ColorRgba brush_preview_color, bool highlight_group,
                           float dt_seconds) {
    m_anim_time += dt_seconds;
    m_last_lod = camera.lod();
    const FrameView view{world, m_terrain, compute_world_view_bounds(backend, camera.state()),
                         m_last_lod.tier, m_anim_time};
    m_visible.collect(world, view.bounds);
    if (map_mode == MapMode::PopulationStress) {
        m_terrain_pass.compute_population_stats(world, people, people_grid, wildlife,
                                                wildlife_grid, m_visible);
    }

    m_terrain_pass.draw_terrain(backend, view, m_baker, m_visible, map_mode);
    if (view.tier == SemanticZoomTier::Micro && map_mode == MapMode::Terrain) {
        TerrainPass::draw_water_shimmer(backend, view, m_visible);
    }
    draw_settlement_territories(backend, view, settlements, m_visible, selected_settlement);
    TerrainPass::draw_tile_highlights(
        backend, view,
        TileHighlights{selected_tile, hovered_tile, show_brush_preview, brush_preview_color});

    const SceneSources sources{people,      people_grid, wildlife,   wildlife_grid,
                               bands,       settlements, name_table, tracker};
    m_scene_pass.draw(backend, view, sources,
                      SceneSelection{selected_person, hovered_tile, highlight_group},
                      m_last_lod.entity_detail, m_visible);
    if (view.tier == SemanticZoomTier::Micro) {
        return; // banners show at Meso and Macro only
    }
    draw_band_banners(backend, view, bands, name_table, m_label_scratch);
    draw_settlement_banners(backend, view, settlements, name_table, selected_settlement,
                            m_label_scratch);
}

} // namespace sim::client
