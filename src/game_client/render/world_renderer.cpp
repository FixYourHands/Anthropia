#include "game_client/render/world_renderer.hpp"

#include "game_client/render/iso_picking.hpp"
#include "game_client/render/iso_projection.hpp"
#include "game_client/render/render_palette.hpp"
#include "game_client/render/visual_tracker.hpp"
#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/social/band_storage.hpp"
#include "sim_core/social/name_table.hpp"
#include "sim_core/social/settlement_storage.hpp"
#include "sim_core/world/wildlife_storage.hpp"
#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace sim::client {

namespace {

struct LeaderGroupHighlight {
    BandId band_id{};
    SettlementId settlement_id{};
};

[[nodiscard]] LeaderGroupHighlight resolve_leader_group_highlight(
    const PersonStorage& people, const BandStorage& bands, const SettlementStorage& settlements,
    std::optional<PersonId> selected_person, bool highlight_group_toggle) noexcept {
    LeaderGroupHighlight result{};
    if (!selected_person.has_value()) {
        return result;
    }
    const auto idx{people.dense_index(*selected_person)};
    if (!idx.has_value()) {
        return result;
    }
    const SettlementId sid{people.settlement_ids()[*idx]};
    if (const SettlementData* s{settlements.try_get(sid)};
        s != nullptr && (highlight_group_toggle || s->leader_id == *selected_person)) {
        result.settlement_id = sid;
        return result;
    }
    const BandId bid{people.band_ids()[*idx]};
    if (const BandData* b{bands.try_get(bid)};
        b != nullptr && (highlight_group_toggle || b->leader_id == *selected_person)) {
        result.band_id = bid;
    }
    return result;
}

[[nodiscard]] bool is_member_of_highlighted_group(
    PersonId pid, std::size_t dense_idx, std::optional<PersonId> selected_person,
    const PersonStorage& people, const LeaderGroupHighlight& highlight,
    bool include_selected) noexcept {
    if (!selected_person.has_value()) {
        return false;
    }
    if (!include_selected && pid == *selected_person) {
        return false;
    }
    if (highlight.settlement_id.is_valid() &&
        people.settlement_ids()[dense_idx] == highlight.settlement_id) {
        return true;
    }
    if (highlight.band_id.is_valid() && people.band_ids()[dense_idx] == highlight.band_id) {
        return true;
    }
    return false;
}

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

[[nodiscard]] bool point_in_rect(Vec2f p, const Rectf& r) noexcept {
    return (p.x >= r.x) && (p.x <= r.x + r.w) && (p.y >= r.y) && (p.y <= r.y + r.h);
}

} // namespace

void WorldRenderer::collect_visible_chunks(const WorldGrid& world, const Rectf& world_bounds) {
    m_visible_chunk_list.clear();
    for (std::int32_t cy{0}; cy < world.chunks_y(); ++cy) {
        for (std::int32_t cx{0}; cx < world.chunks_x(); ++cx) {
            if (rect_intersects(compute_chunk_world_aabb(world, cx, cy), world_bounds)) {
                m_visible_chunk_list.push_back(ChunkCoord{cx, cy});
            }
        }
    }
}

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
    m_chunk_pop.assign(chunk_total, 0u);
    m_chunk_grip.assign(chunk_total, 0u);
    m_chunk_predators.assign(chunk_total, 0u);
    m_chunk_stress_sum.assign(chunk_total, 0.0f);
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

template <typename Storage, typename Grid, typename Fn>
void WorldRenderer::for_each_visible(const Storage& storage, const Grid& grid, Fn&& fn) {
    for (const ChunkCoord cc : m_visible_chunk_list) {
        for (const auto id : grid.chunk_occupants(cc)) {
            ++m_entity_visits_last_frame;
            if (const auto idx{storage.dense_index(id)}; idx.has_value()) {
                fn(*idx);
            }
        }
    }
}

void WorldRenderer::compute_chunk_population_stats(const WorldGrid& world,
                                                   const PersonStorage& people,
                                                   const ChunkGrid& people_grid,
                                                   const WildlifeStorage& wildlife,
                                                   const WildlifeChunkGrid& wildlife_grid) {
    std::fill(m_chunk_pop.begin(), m_chunk_pop.end(), 0u);
    std::fill(m_chunk_grip.begin(), m_chunk_grip.end(), 0u);
    std::fill(m_chunk_predators.begin(), m_chunk_predators.end(), 0u);
    std::fill(m_chunk_stress_sum.begin(), m_chunk_stress_sum.end(), 0.0f);

    const std::int32_t chunks_x{world.chunks_x()};
    const std::size_t chunk_total{m_chunk_pop.size()};

    // Only visible chunks are drawn, so only their occupants are read.
    const auto p_pos{people.positions()};
    const auto p_stress{people.stress()};
    const auto p_flags{people.flags()};
    for_each_visible(people, people_grid, [&](std::size_t i) {
        const ChunkCoord cc{world.tile_to_chunk(p_pos[i])};
        const std::size_t c_idx{
            static_cast<std::size_t>(cc.y) * static_cast<std::size_t>(chunks_x) +
            static_cast<std::size_t>(cc.x)};
        if (c_idx >= chunk_total) {
            return;
        }
        ++m_chunk_pop[c_idx];
        m_chunk_stress_sum[c_idx] += p_stress[i];
        if (has_flag(p_flags[i], PersonFlag::InInferiorGrip)) {
            ++m_chunk_grip[c_idx];
        }
    });

    const auto w_pos{wildlife.positions()};
    const auto w_kinds{wildlife.kinds()};
    for_each_visible(wildlife, wildlife_grid, [&](std::size_t i) {
        if (w_kinds[i] != WildlifeKind::Predator) {
            return;
        }
        const ChunkCoord cc{world.tile_to_chunk(w_pos[i])};
        const std::size_t c_idx{
            static_cast<std::size_t>(cc.y) * static_cast<std::size_t>(chunks_x) +
            static_cast<std::size_t>(cc.x)};
        if (c_idx < chunk_total) {
            ++m_chunk_predators[c_idx];
        }
    });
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
    m_entity_visits_last_frame = 0u;
    m_last_lod = camera.lod();
    const Rectf world_bounds{compute_world_view_bounds(backend, camera.state())};
    collect_visible_chunks(world, world_bounds);
    if (map_mode == MapMode::PopulationStress) {
        compute_chunk_population_stats(world, people, people_grid, wildlife, wildlife_grid);
    }

    const SemanticZoomTier zoom_tier{m_last_lod.tier};

    render_terrain(backend, world, camera, map_mode, world_bounds);
    if (zoom_tier == SemanticZoomTier::Micro && map_mode == MapMode::Terrain) {
        render_water_shimmer(backend, world, world_bounds);
    }
    draw_settlement_territories(backend, world, settlements, world_bounds, zoom_tier,
                                selected_settlement);
    render_tile_highlights(backend, world, selected_tile, hovered_tile, show_brush_preview,
                           brush_preview_color);

    if (zoom_tier == SemanticZoomTier::Micro) {
        build_and_render_micro_scene(backend, world, people, people_grid, wildlife,
                                     wildlife_grid, bands, settlements, name_table, tracker,
                                     world_bounds, selected_person, hovered_tile, highlight_group);
    } else {
        render_meso_scene(backend, world, people, people_grid, wildlife, wildlife_grid, bands,
                          settlements, name_table, tracker, m_last_lod, world_bounds,
                          selected_person, selected_settlement, hovered_tile, highlight_group);
    }
}

void WorldRenderer::render_terrain(IRenderBackend& backend, const WorldGrid& world,
                                   const IsoCamera& camera, MapMode map_mode,
                                   const Rectf& world_bounds) {
    const std::int32_t chunks_x{world.chunks_x()};
    const std::int32_t chunks_y{world.chunks_y()};
    const std::int32_t chunk_sz{WorldGrid::CHUNK_SIZE};
    const SemanticZoomTier zoom_tier{camera.zoom_tier()};

    m_visible_chunks_last_frame = 0u;

    const std::int32_t max_diag{(chunks_x - 1) + (chunks_y - 1)};
    for (std::int32_t diag{0}; diag <= max_diag; ++diag) {
        const std::int32_t cx_min{std::max(0, diag - (chunks_y - 1))};
        const std::int32_t cx_max{std::min(chunks_x - 1, diag)};
        for (std::int32_t cx{cx_min}; cx <= cx_max; ++cx) {
            const std::int32_t cy{diag - cx};
            const Rectf chunk_aabb{compute_chunk_world_aabb(world, cx, cy)};
            if (!rect_intersects(chunk_aabb, world_bounds)) {
                continue;
            }
            ++m_visible_chunks_last_frame;

            const std::size_t c_idx{
                static_cast<std::size_t>(cy) * static_cast<std::size_t>(chunks_x) +
                static_cast<std::size_t>(cx)};

            const std::int32_t start_x{cx * chunk_sz};
            const std::int32_t start_y{cy * chunk_sz};
            const std::int32_t end_x{std::min(start_x + chunk_sz, world.width())};
            const std::int32_t end_y{std::min(start_y + chunk_sz, world.height())};
            const Vec2f top_w{tile_to_world(TileCoord{start_x, start_y})};
            const Vec2f bot_w{tile_to_world(TileCoord{end_x - 1, end_y - 1})};
            const Vec2f left_w{tile_to_world(TileCoord{start_x, end_y - 1})};
            const Vec2f right_w{tile_to_world(TileCoord{end_x - 1, start_y})};
            const Vec2f chunk_center{(left_w.x + right_w.x) * 0.5f, (top_w.y + bot_w.y) * 0.5f};
            const float half_w{static_cast<float>(end_x - start_x) * ISO_HALF_WIDTH};
            const float half_h{static_cast<float>(end_y - start_y) * ISO_HALF_HEIGHT};

            if (zoom_tier == SemanticZoomTier::Macro) {
                ColorRgba macro_col{m_terrain.macro_color(c_idx)};
                if (map_mode == MapMode::PopulationStress && c_idx < m_chunk_pop.size() &&
                    (m_chunk_pop[c_idx] > 0u || m_chunk_predators[c_idx] > 0u)) {
                    const float avg_s{m_chunk_pop[c_idx] > 0u
                                          ? (m_chunk_stress_sum[c_idx] /
                                             static_cast<float>(m_chunk_pop[c_idx]))
                                          : 0.35f};
                    macro_col = lerp_color(ColorRgba{56u, 186u, 210u, 255u},
                                           ColorRgba{228u, 72u, 64u, 255u}, avg_s);
                } else if (map_mode == MapMode::Flora) {
                    const float avg_f{
                        clamp_unit(world.chunk_summary(ChunkCoord{cx, cy}).total_flora / 512.0f)};
                    macro_col = lerp_color(ColorRgba{52u, 52u, 48u, 255u},
                                           ColorRgba{74u, 214u, 108u, 255u}, avg_f);
                }
                backend.draw_filled_diamond(chunk_center, half_w, half_h, macro_col);
                backend.draw_diamond_outline(chunk_center, half_w, half_h, 1.5f,
                                             ColorRgba{255u, 255u, 255u, 32u});
                continue;
            }

            const ChunkTexture& cache{m_baker.chunk(c_idx)};
            if (cache.drawable()) {
                const float texel_size{1.0f / static_cast<float>(cache.bake_scale)};
                backend.draw_render_target(
                    cache.rt, Rectf{cache.world_origin.x, cache.world_origin.y,
                                    static_cast<float>(cache.tex_width) * texel_size,
                                    static_cast<float>(cache.tex_height) * texel_size});
            } else {
                backend.draw_filled_diamond(chunk_center, half_w, half_h,
                                            m_terrain.macro_color(c_idx));
            }

            if (map_mode == MapMode::PopulationStress && c_idx < m_chunk_pop.size()) {
                const std::uint16_t pop{m_chunk_pop[c_idx]};
                const std::uint16_t pred{m_chunk_predators[c_idx]};
                if (pop > 0u || pred > 0u) {
                    const float avg_stress{
                        pop > 0u ? (m_chunk_stress_sum[c_idx] / static_cast<float>(pop)) : 0.0f};
                    const float heat{clamp_unit(avg_stress + (m_chunk_grip[c_idx] > 0u ? 0.35f : 0.0f) +
                                                (pred > 0u ? 0.15f : 0.0f))};
                    ColorRgba tint{
                        heat >= 0.45f
                            ? lerp_color(ColorRgba{224u, 174u, 62u, 128u},
                                         ColorRgba{224u, 64u, 64u, 148u}, (heat - 0.45f) / 0.55f)
                            : lerp_color(ColorRgba{56u, 186u, 210u, 110u},
                                         ColorRgba{224u, 174u, 62u, 128u}, heat / 0.45f)};
                    backend.draw_filled_diamond(chunk_center, half_w, half_h, tint);
                }
            }
        }
    }
}

void WorldRenderer::render_water_shimmer(IRenderBackend& backend, const WorldGrid& world,
                                         const Rectf& world_bounds) const {
    const std::int32_t w{world.width()};
    const std::int32_t chunks_x{world.chunks_x()};
    const std::int32_t chunks_y{world.chunks_y()};
    const std::int32_t chunk_sz{WorldGrid::CHUNK_SIZE};

    for (std::int32_t cy{0}; cy < chunks_y; ++cy) {
        for (std::int32_t cx{0}; cx < chunks_x; ++cx) {
            if (!rect_intersects(compute_chunk_world_aabb(world, cx, cy), world_bounds)) {
                continue;
            }
            const std::int32_t start_x{cx * chunk_sz};
            const std::int32_t start_y{cy * chunk_sz};
            const std::int32_t end_x{std::min(start_x + chunk_sz, world.width())};
            const std::int32_t end_y{std::min(start_y + chunk_sz, world.height())};

            for (std::int32_t y{start_y}; y < end_y; ++y) {
                for (std::int32_t x{start_x}; x < end_x; ++x) {
                    const std::size_t t_idx{
                        static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                        static_cast<std::size_t>(x)};
                    const CachedTileVisual& vis{m_terrain.tile(t_idx)};
                    if (!vis.is_water || ((x + y) & 3) != 0 || (vis.variant & 1u) != 0u) {
                        continue;
                    }
                    const Vec2f base{tile_to_world(TileCoord{x, y})};
                    if (!point_in_rect(base, world_bounds)) {
                        continue;
                    }
                    const float phase{
                        (m_anim_time * 2.1f) + (static_cast<float>(vis.variant) * 0.05f)};
                    if (std::sin(phase) > 0.35f) {
                        const float wx{base.x - 4.0f + static_cast<float>(vis.variant % 7u)};
                        const float wy{base.y - vis.elev_px - 1.5f +
                                       static_cast<float>((vis.variant >> 3u) % 4u)};
                        backend.draw_line(Vec2f{wx, wy}, Vec2f{wx + 4.5f, wy}, 1.0f,
                                          ColorRgba{176u, 224u, 250u, 135u});
                    }
                }
            }
        }
    }
}

void WorldRenderer::render_tile_highlights(IRenderBackend& backend, const WorldGrid& world,
                                           std::optional<TileCoord> selected_tile,
                                           std::optional<TileCoord> hovered_tile,
                                           bool show_brush_preview,
                                           ColorRgba brush_preview_color) const {
    if (hovered_tile.has_value()) {
        const float elev{tile_elevation_px(world, *hovered_tile)};
        const Vec2f raw{tile_to_world(*hovered_tile)};
        const Vec2f center{raw.x, raw.y - elev};
        const float pulse{0.8f + (0.2f * std::sin(m_anim_time * 5.0f))};
        const ColorRgba outline{
            show_brush_preview
                ? brush_preview_color
                : ColorRgba{255u, 238u, 152u, static_cast<std::uint8_t>(190.0f * pulse)}};
        if (show_brush_preview) {
            backend.draw_filled_diamond(
                center, ISO_HALF_WIDTH - 1.5f, ISO_HALF_HEIGHT - 1.0f,
                ColorRgba{brush_preview_color.r, brush_preview_color.g, brush_preview_color.b, 55u});
        }
        backend.draw_diamond_outline(center, ISO_HALF_WIDTH, ISO_HALF_HEIGHT, 1.8f, outline);
    }

    if (selected_tile.has_value()) {
        const float elev{tile_elevation_px(world, *selected_tile)};
        const Vec2f raw{tile_to_world(*selected_tile)};
        const Vec2f center{raw.x, raw.y - elev};
        backend.draw_diamond_outline(center, ISO_HALF_WIDTH, ISO_HALF_HEIGHT, 2.2f,
                                     ColorRgba{84u, 240u, 255u, 235u});
    }
}

void WorldRenderer::render_meso_scene(IRenderBackend& backend, const WorldGrid& world,
                                      const PersonStorage& people, const ChunkGrid& people_grid,
                                      const WildlifeStorage& wildlife,
                                      const WildlifeChunkGrid& wildlife_grid,
                                      const BandStorage& bands,
                                      const SettlementStorage& settlements,
                                      const NameTable& name_table, const VisualTracker& tracker,
                                      const LodState& lod, const Rectf& world_bounds,
                                      std::optional<PersonId> selected_person,
                                      std::optional<SettlementId> selected_settlement,
                                      std::optional<TileCoord> hovered_tile,
                                      bool highlight_group) {
    const SemanticZoomTier zoom_tier{lod.tier};
    const LeaderGroupHighlight leader_highlight{
        resolve_leader_group_highlight(people, bands, settlements, selected_person,
                                       highlight_group)};
    if (lod.entity_detail == EntityDetail::Marker) {
        // Squares instead of circles when the visible chunks hold a crowd: an on-screen count,
        // read from bucket sizes, so it never depends on people far off screen.
        std::size_t people_in_view{0u};
        for (const ChunkCoord cc : m_visible_chunk_list) {
            people_in_view += people_grid.chunk_occupants(cc).size();
        }
        const bool dense_crowd{people_in_view > 400u};
        const auto w_pos{wildlife.positions()};
        const auto w_kinds{wildlife.kinds()};
        for_each_visible(wildlife, wildlife_grid, [&](std::size_t i) {
            const Vec2f pos{tile_to_world(w_pos[i])};
            if (!point_in_rect(pos, world_bounds)) {
                return;
            }
            const bool is_pred{w_kinds[i] == WildlifeKind::Predator};
            const ColorRgba col{
                is_pred ? ColorRgba{226u, 74u, 64u, 230u} : ColorRgba{224u, 194u, 130u, 210u}};
            if (dense_crowd) {
                backend.draw_filled_rect(Rectf{pos.x - 5.0f, pos.y - 5.0f, 10.0f, 10.0f}, col);
            } else {
                backend.draw_filled_circle(pos, 6.0f, col);
            }
        });

        const auto p_ids{people.ids()};
        const auto p_pos{people.positions()};
        const auto p_types{people.cognitive_types()};
        const auto p_flags{people.flags()};
        for_each_visible(people, people_grid, [&](std::size_t i) {
            const Vec2f pos{tile_to_world(p_pos[i])};
            if (!point_in_rect(pos, world_bounds)) {
                return;
            }
            const bool is_sel{selected_person.has_value() && p_ids[i] == *selected_person};
            const bool is_grp{is_member_of_highlighted_group(
                p_ids[i], i, selected_person, people, leader_highlight, highlight_group)};
            const ColorRgba tunic{tunic_color_for_type(p_types[i])};
            if (is_grp) {
                backend.draw_filled_circle(pos, 12.5f, ColorRgba{76u, 236u, 118u, 85u});
                backend.draw_circle_outline(pos, 12.5f, 2.2f, ColorRgba{86u, 248u, 128u, 240u});
            }
            if (dense_crowd && !is_sel && !is_grp) {
                backend.draw_filled_rect(Rectf{pos.x - 7.0f, pos.y - 7.0f, 14.0f, 14.0f}, tunic);
            } else {
                backend.draw_filled_circle(pos, 9.0f, tunic);
                if (is_sel) {
                    backend.draw_circle_outline(pos, 11.0f, 2.5f,
                                                ColorRgba{84u, 242u, 255u, 255u});
                } else if (!dense_crowd) {
                    backend.draw_circle_outline(pos, 9.0f, 1.5f,
                                                ColorRgba{242u, 246u, 250u, 225u});
                }
            }
            if (has_flag(p_flags[i], PersonFlag::InInferiorGrip)) {
                backend.draw_rect_outline(Rectf{pos.x - 9.0f, pos.y - 9.0f, 18.0f, 18.0f}, 1.6f,
                                          ColorRgba{248u, 168u, 48u, 235u});
            }
        });
        draw_band_banners(backend, world, bands, name_table, world_bounds, zoom_tier);
        draw_settlement_banners(backend, world, settlements, name_table, world_bounds, zoom_tier,
                                selected_settlement);
        return;
    }

    // Meso lightweight static props: zero std::sort, zero shadows, 1 triangle per tree/boulder
    const std::int32_t w{world.width()};
    const std::int32_t chunks_x{world.chunks_x()};
    const std::int32_t chunks_y{world.chunks_y()};
    const std::int32_t chunk_sz{WorldGrid::CHUNK_SIZE};
    const std::int32_t max_diag{(chunks_x - 1) + (chunks_y - 1)};

    for (std::int32_t diag{0}; diag <= max_diag; ++diag) {
        const std::int32_t cx_min{std::max(0, diag - (chunks_y - 1))};
        const std::int32_t cx_max{std::min(chunks_x - 1, diag)};
        for (std::int32_t cx{cx_min}; cx <= cx_max; ++cx) {
            const std::int32_t cy{diag - cx};
            if (!rect_intersects(compute_chunk_world_aabb(world, cx, cy), world_bounds)) {
                continue;
            }
            const std::int32_t start_x{cx * chunk_sz};
            const std::int32_t start_y{cy * chunk_sz};
            const std::int32_t end_x{std::min(start_x + chunk_sz, world.width())};
            const std::int32_t end_y{std::min(start_y + chunk_sz, world.height())};

            for (std::int32_t y{start_y}; y < end_y; ++y) {
                for (std::int32_t x{start_x}; x < end_x; ++x) {
                    const std::size_t t_idx{
                        static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                        static_cast<std::size_t>(x)};
                    const CachedTileVisual& vis{m_terrain.tile(t_idx)};
                    if (!vis.is_forest && !vis.is_mountain) {
                        continue;
                    }
                    if ((vis.variant % 3u) != 0u) {
                        continue;
                    }
                    const Vec2f base{tile_to_world(TileCoord{x, y})};
                    if (!point_in_rect(base, world_bounds)) {
                        continue;
                    }
                    const Vec2f c{base.x, base.y - vis.elev_px};
                    if (vis.is_forest) {
                        backend.draw_filled_triangle(Vec2f{c.x, c.y - 15.0f},
                                                     Vec2f{c.x - 6.5f, c.y - 1.5f},
                                                     Vec2f{c.x + 6.5f, c.y - 1.5f},
                                                     ColorRgba{40u, 96u, 46u, 240u});
                    } else {
                        backend.draw_filled_triangle(Vec2f{c.x, c.y - 8.0f},
                                                     Vec2f{c.x - 5.0f, c.y},
                                                     Vec2f{c.x + 5.0f, c.y},
                                                     ColorRgba{126u, 130u, 138u, 240u});
                    }
                }
            }
        }
    }

    // Meso structures (lightweight silhouettes before wildlife/people)
    const auto all_settlements{settlements.settlements()};
    for (std::size_t s_idx{0u}; s_idx < all_settlements.size(); ++s_idx) {
        const SettlementData& settlement{all_settlements[s_idx]};
        for (std::size_t r_idx{0u}; r_idx < settlement.structures.size(); ++r_idx) {
            const StructureRecord& rec{settlement.structures[r_idx]};
            const Vec2f base{tile_to_world(rec.pos)};
            if (!point_in_rect(base, world_bounds)) {
                continue;
            }
            const float elev{tile_elevation_px(world, rec.pos)};
            const RenderItem item{
                base.y, RenderItemKind::Structure, static_cast<std::uint32_t>(s_idx), r_idx,
                Vec2f{base.x, base.y - elev}, 0.0f, true, false, false, false};
            draw_structure_sprite(backend, settlements, item, SemanticZoomTier::Meso);
        }
    }

    // Wildlife & people in Meso: full sprites when LodPolicy says so, else silhouettes.
    const SemanticZoomTier entity_detail{lod.entity_detail == EntityDetail::Sprite
                                             ? SemanticZoomTier::Micro
                                             : SemanticZoomTier::Meso};
    const auto w_ids{wildlife.ids()};
    const auto w_pos{wildlife.positions()};
    for_each_visible(wildlife, wildlife_grid, [&](std::size_t i) {
        const EntityVisualPose pose{tracker.wildlife_pose(w_ids[i], w_pos[i])};
        if (!point_in_rect(pose.world_pos, world_bounds)) {
            return;
        }
        const float elev{tile_elevation_px(world, w_pos[i])};
        const RenderItem item{
            pose.world_pos.y, RenderItemKind::Wildlife, static_cast<std::uint32_t>(i), 0u,
            Vec2f{pose.world_pos.x, pose.world_pos.y - elev}, pose.bob_offset_px,
            pose.facing_right, pose.is_moving, false, false};
        draw_wildlife_sprite(backend, wildlife, item, entity_detail);
    });

    const auto p_ids{people.ids()};
    const auto p_pos{people.positions()};
    std::optional<RenderItem> selected_item{};
    std::optional<RenderItem> hovered_item{};
    for_each_visible(people, people_grid, [&](std::size_t i) {
        const EntityVisualPose pose{tracker.person_pose(p_ids[i], p_pos[i])};
        if (!point_in_rect(pose.world_pos, world_bounds)) {
            return;
        }
        const float elev{tile_elevation_px(world, p_pos[i])};
        const bool is_sel{selected_person.has_value() && p_ids[i] == *selected_person};
        const bool is_hov{hovered_tile.has_value() && p_pos[i] == *hovered_tile};
        const bool is_grp{is_member_of_highlighted_group(
            p_ids[i], i, selected_person, people, leader_highlight, highlight_group)};
        const RenderItem item{
            pose.world_pos.y, RenderItemKind::Person, static_cast<std::uint32_t>(i), 0u,
            Vec2f{pose.world_pos.x, pose.world_pos.y - elev}, pose.bob_offset_px,
            pose.facing_right, pose.is_moving, is_sel, is_hov, is_grp};
        draw_person_sprite(backend, people, item, entity_detail);
        if (is_sel) {
            selected_item = item;
        } else if (is_hov && !hovered_item.has_value()) {
            hovered_item = item;
        }
    });
    if (hovered_item.has_value()) {
        draw_person_nameplate(backend, people, name_table, *hovered_item);
    }
    if (selected_item.has_value()) {
        draw_person_nameplate(backend, people, name_table, *selected_item);
    }
    draw_band_banners(backend, world, bands, name_table, world_bounds, zoom_tier);
    draw_settlement_banners(backend, world, settlements, name_table, world_bounds, zoom_tier,
                            selected_settlement);
}

void WorldRenderer::build_and_render_micro_scene(IRenderBackend& backend, const WorldGrid& world,
                                                 const PersonStorage& people,
                                                 const ChunkGrid& people_grid,
                                                 const WildlifeStorage& wildlife,
                                                 const WildlifeChunkGrid& wildlife_grid,
                                                 const BandStorage& bands,
                                                 const SettlementStorage& settlements,
                                                 const NameTable& name_table,
                                                 const VisualTracker& tracker,
                                                 const Rectf& world_bounds,
                                                 std::optional<PersonId> selected_person,
                                                 std::optional<TileCoord> hovered_tile,
                                                 bool highlight_group) {
    m_render_queue.clear();
    const LeaderGroupHighlight leader_highlight{
        resolve_leader_group_highlight(people, bands, settlements, selected_person,
                                       highlight_group)};
    const std::int32_t w{world.width()};
    const std::int32_t chunks_x{world.chunks_x()};
    const std::int32_t chunks_y{world.chunks_y()};
    const std::int32_t chunk_sz{WorldGrid::CHUNK_SIZE};

    for (std::int32_t cy{0}; cy < chunks_y; ++cy) {
        for (std::int32_t cx{0}; cx < chunks_x; ++cx) {
            if (!rect_intersects(compute_chunk_world_aabb(world, cx, cy), world_bounds)) {
                continue;
            }
            const std::int32_t start_x{cx * chunk_sz};
            const std::int32_t start_y{cy * chunk_sz};
            const std::int32_t end_x{std::min(start_x + chunk_sz, world.width())};
            const std::int32_t end_y{std::min(start_y + chunk_sz, world.height())};

            for (std::int32_t y{start_y}; y < end_y; ++y) {
                for (std::int32_t x{start_x}; x < end_x; ++x) {
                    const std::size_t t_idx{
                        static_cast<std::size_t>(y) * static_cast<std::size_t>(w) +
                        static_cast<std::size_t>(x)};
                    const CachedTileVisual& vis{m_terrain.tile(t_idx)};
                    if (vis.is_water) {
                        continue;
                    }
                    const Vec2f base{tile_to_world(TileCoord{x, y})};
                    if (!point_in_rect(base, world_bounds)) {
                        continue;
                    }
                    if (world.tile_structure(TileCoord{x, y}) != StructureKind::None) {
                        continue;
                    }
                    const Vec2f pos{base.x, base.y - vis.elev_px};

                    if (vis.is_forest && (vis.variant % 5u) != 0u) {
                        m_render_queue.push_back(RenderItem{
                            base.y + 0.1f, RenderItemKind::Tree, 0u, t_idx, pos, 0.0f, true, false,
                            false, false});
                    } else if ((vis.is_mountain && (vis.variant % 3u) == 0u) ||
                               vis.mineral_kind != 0u) {
                        m_render_queue.push_back(RenderItem{
                            base.y + 0.15f, RenderItemKind::Rock, 0u, t_idx, pos, 0.0f, true,
                            false, false, false});
                    } else if (vis.flora_stage >= 2u) {
                        m_render_queue.push_back(RenderItem{
                            base.y + 0.05f, RenderItemKind::Bush, 0u, t_idx, pos, 0.0f, true,
                            false, false, false});
                    }
                }
            }
        }
    }

    const auto all_settlements{settlements.settlements()};
    for (std::size_t s_idx{0u}; s_idx < all_settlements.size(); ++s_idx) {
        const SettlementData& settlement{all_settlements[s_idx]};
        for (std::size_t r_idx{0u}; r_idx < settlement.structures.size(); ++r_idx) {
            const StructureRecord& rec{settlement.structures[r_idx]};
            const Vec2f base{tile_to_world(rec.pos)};
            if (!point_in_rect(base, world_bounds)) {
                continue;
            }
            const float elev{tile_elevation_px(world, rec.pos)};
            const float depth_bias{rec.kind == StructureKind::CropPlot ? 0.02f : 0.28f};
            m_render_queue.push_back(RenderItem{
                base.y + depth_bias, RenderItemKind::Structure, static_cast<std::uint32_t>(s_idx),
                r_idx, Vec2f{base.x, base.y - elev}, 0.0f, true, false, false, false});
        }
    }

    const auto w_ids{wildlife.ids()};
    const auto w_pos{wildlife.positions()};
    for_each_visible(wildlife, wildlife_grid, [&](std::size_t i) {
        const EntityVisualPose pose{tracker.wildlife_pose(w_ids[i], w_pos[i])};
        if (!point_in_rect(pose.world_pos, world_bounds)) {
            return;
        }
        const float elev{tile_elevation_px(world, w_pos[i])};
        const Vec2f pos{pose.world_pos.x, pose.world_pos.y - elev};
        m_render_queue.push_back(RenderItem{
            pose.world_pos.y + 0.35f, RenderItemKind::Wildlife, static_cast<std::uint32_t>(i), 0u,
            pos, pose.bob_offset_px, pose.facing_right, pose.is_moving, false, false});
    });

    const auto p_ids{people.ids()};
    const auto p_pos{people.positions()};
    std::optional<std::size_t> selected_item_idx{};
    std::optional<std::size_t> hovered_item_idx{};
    for_each_visible(people, people_grid, [&](std::size_t i) {
        const EntityVisualPose pose{tracker.person_pose(p_ids[i], p_pos[i])};
        if (!point_in_rect(pose.world_pos, world_bounds)) {
            return;
        }
        const float elev{tile_elevation_px(world, p_pos[i])};
        const Vec2f pos{pose.world_pos.x, pose.world_pos.y - elev};
        const bool is_sel{selected_person.has_value() && p_ids[i] == *selected_person};
        const bool is_hov{hovered_tile.has_value() && p_pos[i] == *hovered_tile};
        const bool is_grp{is_member_of_highlighted_group(
            p_ids[i], i, selected_person, people, leader_highlight, highlight_group)};
        m_render_queue.push_back(RenderItem{
            pose.world_pos.y + 0.45f, RenderItemKind::Person, static_cast<std::uint32_t>(i), 0u,
            pos, pose.bob_offset_px, pose.facing_right, pose.is_moving, is_sel, is_hov, is_grp});
    });

    std::sort(m_render_queue.begin(), m_render_queue.end(),
              [](const RenderItem& a, const RenderItem& b) noexcept {
                  if (a.sort_y != b.sort_y) {
                      return a.sort_y < b.sort_y;
                  }
                  return static_cast<std::uint8_t>(a.kind) < static_cast<std::uint8_t>(b.kind);
              });

    for (std::size_t q{0u}; q < m_render_queue.size(); ++q) {
        const RenderItem& item{m_render_queue[q]};
        switch (item.kind) {
        case RenderItemKind::Tree:
            draw_prop_tree(backend, item);
            break;
        case RenderItemKind::Rock:
            draw_prop_rock(backend, item);
            break;
        case RenderItemKind::Bush:
            draw_prop_bush(backend, item);
            break;
        case RenderItemKind::Structure:
            draw_structure_sprite(backend, settlements, item, SemanticZoomTier::Micro);
            break;
        case RenderItemKind::Wildlife:
            draw_wildlife_sprite(backend, wildlife, item, SemanticZoomTier::Micro);
            break;
        case RenderItemKind::Person:
            draw_person_sprite(backend, people, item, SemanticZoomTier::Micro);
            if (item.is_selected) {
                selected_item_idx = q;
            } else if (item.is_hovered && !hovered_item_idx.has_value()) {
                hovered_item_idx = q;
            }
            break;
        }
    }

    if (hovered_item_idx.has_value()) {
        draw_person_nameplate(backend, people, name_table, m_render_queue[*hovered_item_idx]);
    }
    if (selected_item_idx.has_value()) {
        draw_person_nameplate(backend, people, name_table, m_render_queue[*selected_item_idx]);
    }
}

void WorldRenderer::draw_band_banners(IRenderBackend& backend, const WorldGrid& world,
                                      const BandStorage& bands, const NameTable& name_table,
                                      const Rectf& world_bounds,
                                      SemanticZoomTier zoom_tier) const {
    for (const BandData& band : bands.bands()) {
        if (band.members.empty()) {
            continue;
        }
        const Vec2f base{tile_to_world(band.camp_pos)};
        if (!point_in_rect(base, world_bounds)) {
            continue;
        }
        const float elev{tile_elevation_px(world, band.camp_pos)};
        const Vec2f c{base.x, base.y - elev};
        const ColorRgba accent{band_banner_color(band.color_index)};

        if (zoom_tier == SemanticZoomTier::Macro) {
            backend.draw_filled_diamond(c, 18.0f, 9.0f, ColorRgba{accent.r, accent.g, accent.b, 90u});
            backend.draw_diamond_outline(c, 18.0f, 9.0f, 2.0f, accent);
        } else {
            backend.draw_diamond_outline(
                c, ISO_HALF_WIDTH * 1.4f, ISO_HALF_HEIGHT * 1.4f, 1.6f,
                ColorRgba{accent.r, accent.g, accent.b, 190u});
        }

        const Vec2f pole_bot{c.x, c.y - 2.0f};
        const Vec2f pole_top{c.x, c.y - 24.0f};
        backend.draw_line(pole_bot, pole_top, 2.0f, ColorRgba{228u, 224u, 208u, 240u});
        backend.draw_filled_triangle(pole_top, Vec2f{pole_top.x + 12.0f, pole_top.y + 4.0f},
                                     Vec2f{pole_top.x, pole_top.y + 8.0f}, accent);

        const std::string_view b_name{name_table.resolve(band.name_id)};
        char label_buf[64]{};
        std::snprintf(label_buf, sizeof(label_buf), "%.*s (%zu)",
                      static_cast<int>(b_name.size()),
                      b_name.empty() ? "Band" : b_name.data(), band.members.size());
        m_name_scratch.assign(label_buf);

        static constexpr float FONT_SIZE{10.5f};
        const float text_w{backend.measure_text_width(m_name_scratch, FONT_SIZE)};
        const float pad_x{6.0f};
        const float pill_w{text_w + (pad_x * 2.0f)};
        const float pill_h{16.0f};
        const float pill_x{c.x - (pill_w * 0.5f)};
        const float pill_y{pole_top.y - 19.0f};

        const Rectf pill{pill_x, pill_y, pill_w, pill_h};
        backend.draw_filled_rect(pill, ColorRgba{18u, 24u, 34u, 232u});
        backend.draw_rect_outline(pill, 1.3f, accent);
        backend.draw_text(m_name_scratch, Vec2f{pill_x + pad_x, pill_y + 2.5f}, FONT_SIZE,
                          ColorRgba{238u, 244u, 250u, 255u});

        // Subtle cohesion bar under banner pill
        const Rectf coh_bg{pill_x + 2.0f, pill_y + pill_h + 1.5f, pill_w - 4.0f, 3.0f};
        backend.draw_filled_rect(coh_bg, ColorRgba{18u, 22u, 28u, 220u});
        backend.draw_filled_rect(
            Rectf{coh_bg.x, coh_bg.y, coh_bg.w * clamp_unit(band.cohesion), coh_bg.h}, accent);
    }
}

void WorldRenderer::draw_settlement_territories(
    IRenderBackend& backend, const WorldGrid& world, const SettlementStorage& settlements,
    const Rectf& world_bounds, SemanticZoomTier zoom_tier,
    std::optional<SettlementId> selected_settlement) const {
    if (settlements.empty()) {
        return;
    }

    if (zoom_tier == SemanticZoomTier::Macro) {
        for (const SettlementData& s : settlements.settlements()) {
            const Vec2f base{tile_to_world(s.center_pos)};
            const float hw{static_cast<float>(s.territory_radius) * ISO_HALF_WIDTH};
            const float hh{static_cast<float>(s.territory_radius) * ISO_HALF_HEIGHT};
            const Rectf disc_aabb{base.x - hw, base.y - hh, hw * 2.0f, hh * 2.0f};
            if (!rect_intersects(disc_aabb, world_bounds)) {
                continue;
            }
            const bool is_sel{selected_settlement.has_value() && *selected_settlement == s.id};
            const ColorRgba accent{settlement_color(s.color_index)};
            backend.draw_filled_diamond(
                base, hw, hh,
                ColorRgba{accent.r, accent.g, accent.b,
                          static_cast<std::uint8_t>(is_sel ? 64u : 38u)});
            backend.draw_diamond_outline(
                base, hw, hh, is_sel ? 2.6f : 1.8f,
                is_sel ? ColorRgba{255u, 244u, 150u, 240u}
                       : ColorRgba{accent.r, accent.g, accent.b, 200u});
        }
        return;
    }

    const std::int32_t chunks_x{world.chunks_x()};
    const std::int32_t chunks_y{world.chunks_y()};
    const std::int32_t chunk_sz{WorldGrid::CHUNK_SIZE};

    for (std::int32_t cy{0}; cy < chunks_y; ++cy) {
        for (std::int32_t cx{0}; cx < chunks_x; ++cx) {
            if (world.chunk_summary(ChunkCoord{cx, cy}).settled_tiles == 0u) {
                continue;
            }
            if (!rect_intersects(compute_chunk_world_aabb(world, cx, cy), world_bounds)) {
                continue;
            }

            const std::int32_t start_x{cx * chunk_sz};
            const std::int32_t start_y{cy * chunk_sz};
            const std::int32_t end_x{std::min(start_x + chunk_sz, world.width())};
            const std::int32_t end_y{std::min(start_y + chunk_sz, world.height())};

            for (std::int32_t y{start_y}; y < end_y; ++y) {
                for (std::int32_t x{start_x}; x < end_x; ++x) {
                    const TileCoord tile{x, y};
                    const SettlementId owner{world.settlement_owner(tile)};
                    if (!owner.is_valid()) {
                        continue;
                    }
                    const SettlementData* s{settlements.try_get(owner)};
                    if (s == nullptr) {
                        continue;
                    }
                    const Vec2f base{tile_to_world(tile)};
                    if (!point_in_rect(base, world_bounds)) {
                        continue;
                    }
                    const float elev{tile_elevation_px(world, tile)};
                    const Vec2f c{base.x, base.y - elev};
                    const bool is_sel{selected_settlement.has_value() && *selected_settlement == owner};
                    const ColorRgba accent{settlement_color(s->color_index)};

                    backend.draw_filled_diamond(
                        c, ISO_HALF_WIDTH - 0.5f, ISO_HALF_HEIGHT - 0.25f,
                        ColorRgba{accent.r, accent.g, accent.b,
                                  static_cast<std::uint8_t>(is_sel ? 44u : 24u)});

                    const ColorRgba edge_col{
                        is_sel ? ColorRgba{255u, 240u, 144u, 235u}
                               : ColorRgba{accent.r, accent.g, accent.b, 195u}};
                    const float edge_w{is_sel ? 2.1f : 1.5f};
                    const Vec2f top{c.x, c.y - ISO_HALF_HEIGHT};
                    const Vec2f right{c.x + ISO_HALF_WIDTH, c.y};
                    const Vec2f bot{c.x, c.y + ISO_HALF_HEIGHT};
                    const Vec2f left{c.x - ISO_HALF_WIDTH, c.y};

                    if (world.settlement_owner(TileCoord{x, y - 1}) != owner) {
                        backend.draw_line(top, right, edge_w, edge_col);
                    }
                    if (world.settlement_owner(TileCoord{x + 1, y}) != owner) {
                        backend.draw_line(right, bot, edge_w, edge_col);
                    }
                    if (world.settlement_owner(TileCoord{x, y + 1}) != owner) {
                        backend.draw_line(bot, left, edge_w, edge_col);
                    }
                    if (world.settlement_owner(TileCoord{x - 1, y}) != owner) {
                        backend.draw_line(left, top, edge_w, edge_col);
                    }
                }
            }
        }
    }
}

void WorldRenderer::draw_settlement_banners(
    IRenderBackend& backend, const WorldGrid& world, const SettlementStorage& settlements,
    const NameTable& name_table, const Rectf& world_bounds, SemanticZoomTier zoom_tier,
    std::optional<SettlementId> selected_settlement) const {
    for (const SettlementData& s : settlements.settlements()) {
        if (s.residents.empty()) {
            continue;
        }
        const Vec2f base{tile_to_world(s.center_pos)};
        if (!point_in_rect(base, world_bounds)) {
            continue;
        }
        const float elev{tile_elevation_px(world, s.center_pos)};
        const Vec2f c{base.x, base.y - elev};
        const bool is_sel{selected_settlement.has_value() && *selected_settlement == s.id};
        const ColorRgba accent{settlement_color(s.color_index)};

        if (zoom_tier == SemanticZoomTier::Macro) {
            backend.draw_filled_diamond(c, 20.0f, 10.0f,
                                        ColorRgba{accent.r, accent.g, accent.b, 120u});
            backend.draw_diamond_outline(
                c, 20.0f, 10.0f, is_sel ? 2.6f : 2.0f,
                is_sel ? ColorRgba{255u, 244u, 150u, 255u} : accent);
        }

        // Civic crest post
        const Vec2f pole_bot{c.x, c.y - 4.0f};
        const Vec2f pole_top{c.x, c.y - 30.0f};
        backend.draw_line(pole_bot, pole_top, 2.4f, ColorRgba{236u, 232u, 212u, 245u});
        backend.draw_filled_rect(Rectf{pole_top.x - 6.0f, pole_top.y, 12.0f, 9.0f}, accent);
        backend.draw_rect_outline(Rectf{pole_top.x - 6.0f, pole_top.y, 12.0f, 9.0f}, 1.0f,
                                  ColorRgba{28u, 24u, 22u, 235u});

        const std::string_view s_name{name_table.resolve(s.name_id)};
        char label_buf[72]{};
        std::snprintf(label_buf, sizeof(label_buf), "%.*s (%zu)",
                      static_cast<int>(s_name.size()),
                      s_name.empty() ? "Settlement" : s_name.data(), s.residents.size());
        m_name_scratch.assign(label_buf);

        static constexpr float FONT_SIZE{11.0f};
        const float text_w{backend.measure_text_width(m_name_scratch, FONT_SIZE)};
        const float pad_x{7.0f};
        const float pill_w{text_w + (pad_x * 2.0f)};
        const float pill_h{17.0f};
        const float pill_x{c.x - (pill_w * 0.5f)};
        const float pill_y{pole_top.y - 21.0f};

        const Rectf pill{pill_x, pill_y, pill_w, pill_h};
        backend.draw_filled_rect(pill, ColorRgba{16u, 22u, 32u, 238u});
        backend.draw_rect_outline(
            pill, is_sel ? 2.0f : 1.5f,
            is_sel ? ColorRgba{255u, 242u, 144u, 255u} : accent);
        backend.draw_text(m_name_scratch, Vec2f{pill_x + pad_x, pill_y + 2.5f}, FONT_SIZE,
                          ColorRgba{246u, 248u, 252u, 255u});

        // Stability bar under settlement banner pill
        const Rectf stab_bg{pill_x + 2.0f, pill_y + pill_h + 1.5f, pill_w - 4.0f, 3.2f};
        backend.draw_filled_rect(stab_bg, ColorRgba{18u, 22u, 28u, 225u});
        backend.draw_filled_rect(
            Rectf{stab_bg.x, stab_bg.y, stab_bg.w * clamp_unit(s.stability), stab_bg.h},
            s.stability >= 0.45f ? ColorRgba{94u, 212u, 128u, 255u}
                                 : ColorRgba{232u, 96u, 76u, 255u});
    }
}

void WorldRenderer::draw_structure_sprite(IRenderBackend& backend,
                                          const SettlementStorage& settlements,
                                          const RenderItem& item,
                                          SemanticZoomTier zoom_tier) const {
    const auto all_settlements{settlements.settlements()};
    if (item.entity_index >= all_settlements.size()) {
        return;
    }
    const SettlementData& s{all_settlements[item.entity_index]};
    if (item.tile_index >= s.structures.size()) {
        return;
    }
    const StructureRecord& rec{s.structures[item.tile_index]};
    const Vec2f c{item.world_pos};
    const ColorRgba accent{settlement_color(s.color_index)};
    const ColorRgba outline{24u, 20u, 22u, 240u};

    if (zoom_tier == SemanticZoomTier::Meso) {
        switch (rec.kind) {
        case StructureKind::CropPlot: {
            const ColorRgba crop_col{
                rec.progress >= 1.0f ? ColorRgba{224u, 198u, 72u, 235u}
                                     : ColorRgba{106u, 156u, 64u, 220u}};
            backend.draw_filled_diamond(c, 9.0f, 4.5f, crop_col);
            break;
        }
        case StructureKind::Hearth:
            backend.draw_filled_circle(Vec2f{c.x, c.y - 2.0f}, 3.5f,
                                       ColorRgba{244u, 146u, 52u, 245u});
            break;
        case StructureKind::Hut:
            backend.draw_filled_rect(Rectf{c.x - 4.5f, c.y - 6.0f, 9.0f, 6.0f},
                                     ColorRgba{168u, 134u, 88u, 245u});
            backend.draw_filled_triangle(Vec2f{c.x, c.y - 10.5f}, Vec2f{c.x - 5.5f, c.y - 5.5f},
                                         Vec2f{c.x + 5.5f, c.y - 5.5f}, accent);
            break;
        case StructureKind::Granary:
            backend.draw_filled_rect(Rectf{c.x - 4.5f, c.y - 8.0f, 9.0f, 8.0f},
                                     ColorRgba{194u, 166u, 112u, 245u});
            break;
        case StructureKind::Workshop:
            backend.draw_filled_rect(Rectf{c.x - 5.0f, c.y - 6.5f, 10.0f, 6.5f},
                                     ColorRgba{138u, 118u, 104u, 245u});
            break;
        case StructureKind::None:
        case StructureKind::Count:
            break;
        }
        return;
    }

    switch (rec.kind) {
    case StructureKind::CropPlot: {
        backend.draw_filled_diamond(c, 12.0f, 6.0f, ColorRgba{96u, 68u, 42u, 235u});
        backend.draw_diamond_outline(c, 12.0f, 6.0f, 1.0f, ColorRgba{68u, 48u, 30u, 230u});
        const float h{2.0f + (5.5f * clamp_unit(rec.progress))};
        const ColorRgba stalk{
            rec.progress >= 1.0f ? ColorRgba{236u, 204u, 74u, 255u}
                                 : ColorRgba{98u, 178u, 72u, 255u}};
        for (std::int32_t row{-1}; row <= 1; ++row) {
            const float rx{static_cast<float>(row) * 4.0f};
            const float ry{static_cast<float>(row) * 1.4f};
            backend.draw_line(Vec2f{c.x + rx - 3.0f, c.y + ry},
                              Vec2f{c.x + rx - 3.0f, c.y + ry - h}, 1.5f, stalk);
            backend.draw_line(Vec2f{c.x + rx + 2.5f, c.y - ry},
                              Vec2f{c.x + rx + 2.5f, c.y - ry - h}, 1.5f, stalk);
        }
        break;
    }
    case StructureKind::Hearth: {
        backend.draw_filled_ellipse(c, 7.0f, 3.8f, ColorRgba{112u, 114u, 122u, 255u});
        backend.draw_filled_ellipse(c, 4.6f, 2.4f, ColorRgba{56u, 36u, 28u, 255u});
        const float flicker{1.2f * std::sin(m_anim_time * 7.5f)};
        backend.draw_filled_triangle(Vec2f{c.x, c.y - 8.5f - flicker},
                                     Vec2f{c.x - 3.4f, c.y - 0.5f},
                                     Vec2f{c.x + 3.4f, c.y - 0.5f},
                                     ColorRgba{238u, 118u, 42u, 245u});
        backend.draw_filled_triangle(Vec2f{c.x + 0.5f, c.y - 6.2f + (0.6f * flicker)},
                                     Vec2f{c.x - 1.8f, c.y - 0.5f},
                                     Vec2f{c.x + 2.2f, c.y - 0.5f},
                                     ColorRgba{252u, 214u, 74u, 255u});
        break;
    }
    case StructureKind::Hut: {
        backend.draw_filled_diamond(Vec2f{c.x + 1.0f, c.y + 1.0f}, 10.5f, 5.2f,
                                    ColorRgba{0u, 0u, 0u, 80u});
        if (!rec.built) {
            backend.draw_rect_outline(Rectf{c.x - 7.0f, c.y - 9.0f, 14.0f, 9.0f}, 1.4f,
                                      ColorRgba{168u, 128u, 76u, 230u});
            backend.draw_line(Vec2f{c.x - 7.0f, c.y - 9.0f}, Vec2f{c.x, c.y - 14.0f}, 1.3f,
                              ColorRgba{168u, 128u, 76u, 230u});
            backend.draw_line(Vec2f{c.x + 7.0f, c.y - 9.0f}, Vec2f{c.x, c.y - 14.0f}, 1.3f,
                              ColorRgba{168u, 128u, 76u, 230u});
        } else {
            const Rectf wall{c.x - 7.5f, c.y - 10.0f, 15.0f, 10.0f};
            backend.draw_filled_rect(wall, ColorRgba{178u, 148u, 108u, 255u});
            backend.draw_rect_outline(wall, 1.0f, outline);
            backend.draw_filled_rect(Rectf{c.x - 2.0f, c.y - 5.5f, 4.0f, 5.5f},
                                     ColorRgba{54u, 38u, 28u, 255u});
            backend.draw_filled_triangle(Vec2f{c.x, c.y - 18.0f}, Vec2f{c.x - 9.5f, c.y - 9.2f},
                                         Vec2f{c.x + 9.5f, c.y - 9.2f},
                                         ColorRgba{198u, 162u, 94u, 255u});
            backend.draw_filled_triangle(Vec2f{c.x, c.y - 17.5f}, Vec2f{c.x - 8.2f, c.y - 9.6f},
                                         Vec2f{c.x, c.y - 9.6f},
                                         ColorRgba{222u, 186u, 114u, 255u});
            backend.draw_filled_rect(Rectf{c.x - 1.5f, c.y - 12.0f, 3.0f, 2.0f}, accent);
        }
        break;
    }
    case StructureKind::Granary: {
        backend.draw_filled_diamond(Vec2f{c.x + 1.0f, c.y + 1.0f}, 10.5f, 5.2f,
                                    ColorRgba{0u, 0u, 0u, 85u});
        const Rectf stilts{c.x - 6.0f, c.y - 3.0f, 12.0f, 3.0f};
        backend.draw_filled_rect(stilts, ColorRgba{106u, 74u, 46u, 255u});
        const Rectf silo{c.x - 7.0f, c.y - 14.0f, 14.0f, 11.5f};
        backend.draw_filled_rect(silo,
                                 rec.built ? ColorRgba{204u, 174u, 118u, 255u}
                                           : ColorRgba{152u, 124u, 82u, 170u});
        backend.draw_rect_outline(silo, 1.0f, outline);
        if (rec.built) {
            backend.draw_filled_triangle(Vec2f{c.x, c.y - 21.5f}, Vec2f{c.x - 8.5f, c.y - 13.5f},
                                         Vec2f{c.x + 8.5f, c.y - 13.5f}, accent);
        }
        break;
    }
    case StructureKind::Workshop: {
        backend.draw_filled_diamond(Vec2f{c.x + 1.0f, c.y + 1.0f}, 11.0f, 5.5f,
                                    ColorRgba{0u, 0u, 0u, 85u});
        const Rectf base_box{c.x - 8.5f, c.y - 9.0f, 17.0f, 9.0f};
        backend.draw_filled_rect(base_box,
                                 rec.built ? ColorRgba{138u, 118u, 102u, 255u}
                                           : ColorRgba{138u, 118u, 102u, 160u});
        backend.draw_rect_outline(base_box, 1.0f, outline);
        if (rec.built) {
            backend.draw_filled_rect(Rectf{c.x - 9.5f, c.y - 12.5f, 19.0f, 4.0f},
                                     ColorRgba{112u, 84u, 62u, 255u});
            backend.draw_filled_rect(Rectf{c.x - 3.0f, c.y - 5.0f, 6.0f, 3.5f},
                                     ColorRgba{164u, 168u, 176u, 255u});
        }
        break;
    }
    case StructureKind::None:
    case StructureKind::Count:
        break;
    }

    if (!rec.built && rec.kind != StructureKind::CropPlot) {
        const float bar_w{14.0f};
        const float bar_x{c.x - (bar_w * 0.5f)};
        const float bar_y{c.y - 17.0f};
        backend.draw_filled_rect(Rectf{bar_x - 1.0f, bar_y - 1.0f, bar_w + 2.0f, 4.0f},
                                 ColorRgba{18u, 20u, 24u, 230u});
        backend.draw_filled_rect(Rectf{bar_x, bar_y, bar_w * clamp_unit(rec.progress), 2.0f},
                                 accent);
    }
}

void WorldRenderer::draw_prop_tree(IRenderBackend& backend, const RenderItem& item) const {
    const CachedTileVisual& vis{m_terrain.tile(item.tile_index)};
    const float jitter_x{static_cast<float>(static_cast<int>(vis.variant % 5u) - 2) * 0.9f};
    const float scale{0.88f + (static_cast<float>((vis.variant >> 3u) % 4u) * 0.08f)};
    const Vec2f c{item.world_pos.x + jitter_x, item.world_pos.y};

    backend.draw_filled_diamond(Vec2f{c.x + 1.0f, c.y + 1.0f}, 6.5f * scale, 3.2f * scale,
                                ColorRgba{0u, 0u, 0u, 70u});
    backend.draw_filled_rect(Rectf{c.x - 1.8f, c.y - 5.5f, 3.6f, 5.5f},
                             ColorRgba{98u, 66u, 42u, 255u});

    const ColorRgba deep_leaf{34u, 82u, 42u, 255u};
    const ColorRgba mid_leaf{52u, 118u, 56u, 255u};
    const ColorRgba light_leaf{78u, 148u, 72u, 255u};

    backend.draw_filled_triangle(Vec2f{c.x, c.y - 14.5f * scale},
                                 Vec2f{c.x - 7.4f * scale, c.y - 3.8f},
                                 Vec2f{c.x + 7.4f * scale, c.y - 3.8f}, deep_leaf);
    backend.draw_filled_triangle(Vec2f{c.x, c.y - 21.2f * scale},
                                 Vec2f{c.x - 5.4f * scale, c.y - 10.2f * scale},
                                 Vec2f{c.x + 5.4f * scale, c.y - 10.2f * scale}, mid_leaf);
    backend.draw_filled_triangle(Vec2f{c.x, c.y - 20.8f * scale},
                                 Vec2f{c.x - 4.4f * scale, c.y - 11.0f * scale},
                                 Vec2f{c.x, c.y - 11.6f * scale}, light_leaf);
}

void WorldRenderer::draw_prop_rock(IRenderBackend& backend, const RenderItem& item) const {
    const CachedTileVisual& vis{m_terrain.tile(item.tile_index)};
    const Vec2f c{item.world_pos};

    backend.draw_filled_diamond(Vec2f{c.x + 0.5f, c.y + 1.0f}, 5.5f, 2.8f,
                                ColorRgba{0u, 0u, 0u, 65u});
    backend.draw_filled_triangle(Vec2f{c.x - 0.5f, c.y - 8.2f}, Vec2f{c.x - 5.4f, c.y - 0.4f},
                                 Vec2f{c.x + 5.0f, c.y - 0.4f}, ColorRgba{114u, 118u, 126u, 255u});
    backend.draw_filled_triangle(Vec2f{c.x - 0.5f, c.y - 7.8f}, Vec2f{c.x - 4.6f, c.y - 0.8f},
                                 Vec2f{c.x, c.y - 0.8f}, ColorRgba{154u, 158u, 166u, 255u});

    if (vis.mineral_kind != 0u) {
        const ColorRgba ore{color_for_mineral(static_cast<ResourceKind>(vis.mineral_kind))};
        backend.draw_filled_rect(Rectf{c.x + 0.5f, c.y - 4.2f, 2.4f, 2.2f}, ore);
        backend.draw_filled_rect(Rectf{c.x - 2.4f, c.y - 2.8f, 1.8f, 1.8f}, ore);
    }
}

void WorldRenderer::draw_prop_bush(IRenderBackend& backend, const RenderItem& item) const {
    const CachedTileVisual& vis{m_terrain.tile(item.tile_index)};
    const Vec2f c{item.world_pos};

    if (vis.flora_stage <= 1u) {
        backend.draw_line(Vec2f{c.x - 2.0f, c.y + 0.5f}, Vec2f{c.x - 3.0f, c.y - 2.5f}, 1.2f,
                          ColorRgba{64u, 128u, 54u, 220u});
        backend.draw_line(Vec2f{c.x + 1.0f, c.y + 0.5f}, Vec2f{c.x + 2.2f, c.y - 2.8f}, 1.2f,
                          ColorRgba{78u, 148u, 64u, 220u});
        return;
    }

    const float r{vis.flora_stage >= 3u ? 4.0f : 3.2f};
    backend.draw_filled_circle(Vec2f{c.x - 1.5f, c.y - 1.8f}, r, ColorRgba{24u, 52u, 26u, 240u});
    backend.draw_filled_circle(Vec2f{c.x - 1.5f, c.y - 2.0f}, r - 0.8f,
                               ColorRgba{48u, 118u, 48u, 255u});
    backend.draw_filled_circle(Vec2f{c.x + 1.6f, c.y - 1.4f}, r * 0.72f,
                               ColorRgba{64u, 138u, 58u, 255u});
    backend.draw_filled_circle(Vec2f{c.x - 2.2f, c.y - 2.6f}, 1.1f,
                               ColorRgba{224u, 68u, 68u, 250u});
    backend.draw_filled_circle(Vec2f{c.x + 1.2f, c.y - 2.0f}, 1.1f,
                               ColorRgba{224u, 68u, 68u, 250u});
    if (vis.flora_stage >= 3u) {
        backend.draw_filled_circle(Vec2f{c.x - 0.2f, c.y - 0.8f}, 1.0f,
                                   ColorRgba{236u, 96u, 76u, 250u});
    }
}

void WorldRenderer::draw_wildlife_sprite(IRenderBackend& backend, const WildlifeStorage& wildlife,
                                         const RenderItem& item,
                                         SemanticZoomTier zoom_tier) const {
    const std::size_t idx{item.entity_index};
    const bool is_pred{wildlife.kinds()[idx] == WildlifeKind::Predator};
    const float dir{item.facing_right ? 1.0f : -1.0f};
    const Vec2f base{item.world_pos};
    const Vec2f c{base.x, base.y + item.bob_px};

    if (zoom_tier == SemanticZoomTier::Meso) {
        const ColorRgba col{
            is_pred ? ColorRgba{106u, 110u, 122u, 255u} : ColorRgba{204u, 168u, 116u, 255u}};
        backend.draw_filled_circle(Vec2f{c.x, c.y - 3.0f}, 4.0f, col);
        backend.draw_circle_outline(Vec2f{c.x, c.y - 3.0f}, 4.0f, 1.0f,
                                    ColorRgba{24u, 22u, 26u, 220u});
        return;
    }

    backend.draw_filled_ellipse(Vec2f{base.x, base.y + 1.5f}, 5.5f, 2.6f,
                                ColorRgba{0u, 0u, 0u, 85u});

    const ColorRgba outline{24u, 22u, 26u, 240u};
    if (is_pred) {
        backend.draw_line(Vec2f{c.x - 3.2f, c.y - 1.5f}, Vec2f{c.x - 3.4f, c.y + 1.2f}, 1.4f,
                          outline);
        backend.draw_line(Vec2f{c.x + 2.8f, c.y - 1.5f}, Vec2f{c.x + 3.0f, c.y + 1.2f}, 1.4f,
                          outline);
        backend.draw_line(Vec2f{c.x - (4.2f * dir), c.y - 3.8f},
                          Vec2f{c.x - (7.2f * dir), c.y - 2.4f}, 1.8f,
                          ColorRgba{78u, 82u, 92u, 255u});
        backend.draw_filled_ellipse(Vec2f{c.x, c.y - 3.2f}, 5.4f, 3.0f, outline);
        backend.draw_filled_ellipse(Vec2f{c.x, c.y - 3.3f}, 4.6f, 2.3f,
                                    ColorRgba{110u, 114u, 124u, 255u});
        const Vec2f head{c.x + (4.2f * dir), c.y - 5.4f};
        backend.draw_filled_circle(head, 2.6f, ColorRgba{96u, 100u, 110u, 255u});
        backend.draw_filled_triangle(Vec2f{head.x - (1.2f * dir), head.y - 1.2f},
                                     Vec2f{head.x - (0.6f * dir), head.y - 4.4f},
                                     Vec2f{head.x + (0.8f * dir), head.y - 1.6f},
                                     ColorRgba{76u, 80u, 88u, 255u});
        backend.draw_filled_triangle(Vec2f{head.x + (1.2f * dir), head.y - 0.8f},
                                     Vec2f{head.x + (3.6f * dir), head.y + 0.4f},
                                     Vec2f{head.x + (0.8f * dir), head.y + 1.4f},
                                     ColorRgba{116u, 120u, 130u, 255u});
        backend.draw_filled_circle(Vec2f{head.x + (1.2f * dir), head.y - 0.3f}, 0.9f,
                                   ColorRgba{248u, 182u, 54u, 255u});
    } else {
        backend.draw_line(Vec2f{c.x - 2.8f, c.y - 1.5f}, Vec2f{c.x - 3.0f, c.y + 1.2f}, 1.2f,
                          outline);
        backend.draw_line(Vec2f{c.x + 2.6f, c.y - 1.5f}, Vec2f{c.x + 2.8f, c.y + 1.2f}, 1.2f,
                          outline);
        backend.draw_filled_ellipse(Vec2f{c.x, c.y - 3.2f}, 4.8f, 2.7f, outline);
        backend.draw_filled_ellipse(Vec2f{c.x, c.y - 3.3f}, 4.1f, 2.1f,
                                    ColorRgba{198u, 162u, 112u, 255u});
        const Vec2f head{c.x + (3.8f * dir), c.y - 6.4f};
        backend.draw_line(Vec2f{c.x + (2.4f * dir), c.y - 3.6f}, head, 2.2f,
                          ColorRgba{192u, 156u, 106u, 255u});
        backend.draw_filled_circle(head, 2.1f, ColorRgba{210u, 174u, 124u, 255u});
        backend.draw_line(Vec2f{head.x - (0.5f * dir), head.y - 1.6f},
                          Vec2f{head.x - (1.8f * dir), head.y - 3.6f}, 1.0f,
                          ColorRgba{152u, 122u, 82u, 255u});
    }
}

void WorldRenderer::draw_person_sprite(IRenderBackend& backend, const PersonStorage& people,
                                       const RenderItem& item, SemanticZoomTier zoom_tier) const {
    const std::size_t idx{item.entity_index};
    const PersonId pid{people.ids()[idx]};
    const BiologicalSex sex{people.sexes()[idx]};
    const CognitiveType type{people.cognitive_types()[idx]};
    const ActionId action{people.current_actions()[idx]};
    const float hp{people.health()[idx]};
    const std::uint8_t flag_mask{people.flags()[idx]};
    const PersonAppearance appear{VisualTracker::person_appearance(pid, sex)};
    const ColorRgba tunic{tunic_color_for_type(type)};
    const float dir{item.facing_right ? 1.0f : -1.0f};

    const Vec2f base{item.world_pos};
    const Vec2f c{base.x, base.y + item.bob_px};

    if (item.is_group_highlighted) {
        const float glow_pulse{0.78f + (0.22f * std::sin(m_anim_time * 4.5f))};
        backend.draw_filled_diamond(
            base, ISO_HALF_WIDTH * 0.92f, ISO_HALF_HEIGHT * 0.92f,
            ColorRgba{64u, 236u, 112u, static_cast<std::uint8_t>(92.0f * glow_pulse)});
        backend.draw_diamond_outline(
            base, ISO_HALF_WIDTH * 0.92f, ISO_HALF_HEIGHT * 0.92f, 1.8f,
            ColorRgba{96u, 252u, 138u, static_cast<std::uint8_t>(235.0f * glow_pulse)});
        backend.draw_circle_outline(
            Vec2f{c.x, c.y - 6.5f}, 10.5f, 1.6f,
            ColorRgba{86u, 248u, 128u, static_cast<std::uint8_t>(185.0f * glow_pulse)});
    }
    if (item.is_selected) {
        backend.draw_diamond_outline(base, ISO_HALF_WIDTH + 1.5f, ISO_HALF_HEIGHT + 1.0f, 2.2f,
                                     ColorRgba{84u, 242u, 255u, 255u});
    }

    if (zoom_tier == SemanticZoomTier::Meso) {
        backend.draw_filled_rect(Rectf{c.x - 3.5f, c.y - 8.0f, 7.0f, 8.0f}, tunic);
        backend.draw_rect_outline(Rectf{c.x - 3.5f, c.y - 8.0f, 7.0f, 8.0f}, 1.0f,
                                  ColorRgba{22u, 20u, 26u, 240u});
        backend.draw_filled_circle(Vec2f{c.x, c.y - 10.8f}, 3.1f, appear.skin);
        if (has_flag(flag_mask, PersonFlag::InInferiorGrip)) {
            backend.draw_filled_triangle(Vec2f{c.x - 5.5f, c.y - 12.0f},
                                         Vec2f{c.x - 8.0f, c.y - 16.5f},
                                         Vec2f{c.x - 3.0f, c.y - 16.5f},
                                         ColorRgba{250u, 168u, 42u, 255u});
        }
        return;
    }

    const float shadow_rx{item.is_moving ? 4.8f : 5.4f};
    backend.draw_filled_ellipse(Vec2f{base.x, base.y + 1.5f}, shadow_rx, 2.6f,
                                ColorRgba{0u, 0u, 0u, 95u});

    const ColorRgba outline{22u, 20u, 26u, 245u};
    const float stride{item.is_moving ? (item.bob_px * 0.45f) : 0.0f};

    backend.draw_filled_rect(Rectf{c.x - 2.6f - stride, c.y - 2.2f, 2.2f, 2.6f},
                             ColorRgba{74u, 52u, 36u, 255u});
    backend.draw_filled_rect(Rectf{c.x + 0.5f + stride, c.y - 2.2f, 2.2f, 2.6f},
                             ColorRgba{74u, 52u, 36u, 255u});

    const Rectf body{c.x - 3.8f, c.y - 9.2f, 7.6f, 7.4f};
    backend.draw_filled_rect(body, tunic);
    backend.draw_rect_outline(body, 1.0f, outline);
    backend.draw_filled_rect(Rectf{c.x - 3.3f, c.y - 5.2f, 6.6f, 1.4f},
                             ColorRgba{56u, 42u, 32u, 220u});
    backend.draw_filled_rect(Rectf{c.x - 3.4f, c.y - 9.3f, 6.8f, 2.0f},
                             shade_color(tunic, 26));

    const Vec2f head{c.x, c.y - 12.2f};
    backend.draw_filled_circle(head, 3.3f, appear.skin);
    backend.draw_circle_outline(head, 3.3f, 0.9f, outline);
    backend.draw_filled_ellipse(Vec2f{head.x - (0.3f * dir), head.y - 1.8f}, 3.3f, 1.8f,
                                appear.hair);
    if (appear.hair_style == 1u) {
        backend.draw_filled_rect(Rectf{head.x - (2.8f * dir) - 1.0f, head.y - 1.5f, 2.0f, 3.6f},
                                 appear.hair);
    }
    backend.draw_filled_rect(Rectf{head.x + (1.1f * dir) - 0.5f, head.y - 0.5f, 1.1f, 1.1f},
                             ColorRgba{30u, 26u, 28u, 255u});

    if (action == ActionId::Hunt || action == ActionId::Defend || action == ActionId::Attack) {
        const Vec2f shaft_lo{c.x - (3.5f * dir), c.y - 2.5f};
        const Vec2f shaft_hi{c.x + (6.8f * dir), c.y - 13.0f};
        backend.draw_line(shaft_lo, shaft_hi, 1.5f, ColorRgba{142u, 104u, 64u, 255u});
        backend.draw_filled_triangle(shaft_hi,
                                     Vec2f{shaft_hi.x - (2.2f * dir), shaft_hi.y + 0.6f},
                                     Vec2f{shaft_hi.x - (0.6f * dir), shaft_hi.y + 2.4f},
                                     ColorRgba{198u, 208u, 218u, 255u});
    } else if (action == ActionId::Forage) {
        backend.draw_filled_rect(Rectf{c.x + (3.2f * dir) - 2.0f, c.y - 6.0f, 4.0f, 3.4f},
                                 ColorRgba{168u, 124u, 72u, 255u});
        backend.draw_filled_circle(Vec2f{c.x + (3.2f * dir), c.y - 6.4f}, 1.2f,
                                   ColorRgba{224u, 72u, 72u, 255u});
    } else if (action == ActionId::Build || action == ActionId::Craft) {
        backend.draw_line(Vec2f{c.x + (3.5f * dir), c.y - 4.0f},
                          Vec2f{c.x + (5.5f * dir), c.y - 9.5f}, 1.4f,
                          ColorRgba{144u, 108u, 68u, 255u});
        backend.draw_filled_rect(Rectf{c.x + (4.2f * dir) - 1.5f, c.y - 10.5f, 3.2f, 2.0f},
                                 ColorRgba{156u, 164u, 174u, 255u});
    } else if (action == ActionId::Drink) {
        backend.draw_filled_circle(Vec2f{c.x + (4.2f * dir), c.y - 6.5f}, 1.7f,
                                   ColorRgba{76u, 196u, 255u, 240u});
    }

    const ColorRgba badge{badge_color_for_action(action)};
    backend.draw_filled_circle(Vec2f{c.x + 5.2f, c.y - 14.5f}, 2.4f, outline);
    backend.draw_filled_circle(Vec2f{c.x + 5.2f, c.y - 14.5f}, 1.7f, badge);

    if (has_flag(flag_mask, PersonFlag::InInferiorGrip)) {
        backend.draw_filled_triangle(Vec2f{c.x - 5.5f, c.y - 12.0f},
                                     Vec2f{c.x - 8.2f, c.y - 16.8f},
                                     Vec2f{c.x - 2.8f, c.y - 16.8f},
                                     ColorRgba{250u, 168u, 42u, 255u});
    }
    if (has_flag(flag_mask, PersonFlag::ThreatInterrupted)) {
        backend.draw_circle_outline(Vec2f{c.x, c.y - 7.0f}, 9.0f, 1.4f,
                                    ColorRgba{236u, 72u, 72u, 190u});
    }

    if (hp < 0.95f) {
        const float bar_w{13.0f};
        const float bar_x{c.x - (bar_w * 0.5f)};
        const float bar_y{c.y - 19.5f};
        backend.draw_filled_rect(Rectf{bar_x - 1.0f, bar_y - 1.0f, bar_w + 2.0f, 4.2f},
                                 ColorRgba{18u, 20u, 24u, 230u});
        backend.draw_filled_rect(Rectf{bar_x, bar_y, bar_w * clamp_unit(hp), 2.2f},
                                 hp < 0.35f ? ColorRgba{226u, 74u, 68u, 255u}
                                            : ColorRgba{76u, 214u, 96u, 255u});
    }
}

void WorldRenderer::draw_person_nameplate(IRenderBackend& backend, const PersonStorage& people,
                                          const NameTable& name_table,
                                          const RenderItem& item) const {
    const std::size_t idx{item.entity_index};
    name_table.format_name(people.name_tokens(idx), m_name_scratch);

    static constexpr float FONT_SIZE{10.0f};
    const float text_w{backend.measure_text_width(m_name_scratch, FONT_SIZE)};
    const float pad_x{6.0f};
    const float pill_w{text_w + (pad_x * 2.0f)};
    const float pill_h{14.0f};
    const float pill_x{item.world_pos.x - (pill_w * 0.5f)};
    const float pill_y{item.world_pos.y + item.bob_px - 34.0f};

    const Rectf pill{pill_x, pill_y, pill_w, pill_h};
    backend.draw_filled_rect(pill, ColorRgba{20u, 26u, 36u, 225u});
    backend.draw_rect_outline(
        pill, 1.0f,
        item.is_selected ? ColorRgba{84u, 240u, 255u, 240u} : ColorRgba{88u, 108u, 132u, 200u});
    backend.draw_text(m_name_scratch, Vec2f{pill_x + pad_x, pill_y + 2.0f}, FONT_SIZE,
                      ColorRgba{236u, 242u, 248u, 255u});
}

} // namespace sim::client
