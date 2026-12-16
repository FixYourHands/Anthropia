#include "game_client/render/terrain_pass.hpp"

#include "game_client/render/chunk_baker.hpp"
#include "game_client/render/render_palette.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/world/wildlife_storage.hpp"

#include <algorithm>
#include <cmath>

namespace sim::client {

namespace {

constexpr ColorRgba STRESS_CALM{56u, 186u, 210u, 255u};
constexpr ColorRgba STRESS_HOT{228u, 72u, 64u, 255u};

/// The overlay color of a baked chunk at `heat` (0 calm .. 1 hot), translucent.
[[nodiscard]] ColorRgba stress_tint(float heat) noexcept {
    constexpr ColorRgba COOL{56u, 186u, 210u, 110u};
    constexpr ColorRgba WARM{224u, 174u, 62u, 128u};
    constexpr ColorRgba HOT{224u, 64u, 64u, 148u};
    return heat >= 0.45f ? lerp_color(WARM, HOT, (heat - 0.45f) / 0.55f)
                         : lerp_color(COOL, WARM, heat / 0.45f);
}

} // namespace

ChunkDiamond chunk_diamond(const WorldGrid& world, ChunkCoord cc) noexcept {
    const ChunkTileRange r{chunk_tile_range(world, cc)};
    const Vec2f top_w{tile_to_world(TileCoord{r.x0, r.y0})};
    const Vec2f bot_w{tile_to_world(TileCoord{r.x1 - 1, r.y1 - 1})};
    const Vec2f left_w{tile_to_world(TileCoord{r.x0, r.y1 - 1})};
    const Vec2f right_w{tile_to_world(TileCoord{r.x1 - 1, r.y0})};
    return ChunkDiamond{Vec2f{(left_w.x + right_w.x) * 0.5f, (top_w.y + bot_w.y) * 0.5f},
                        static_cast<float>(r.x1 - r.x0) * ISO_HALF_WIDTH,
                        static_cast<float>(r.y1 - r.y0) * ISO_HALF_HEIGHT};
}

void TerrainPass::resize(std::size_t chunk_total) {
    m_chunk_pop.assign(chunk_total, 0u);
    m_chunk_grip.assign(chunk_total, 0u);
    m_chunk_predators.assign(chunk_total, 0u);
    m_chunk_stress_sum.assign(chunk_total, 0.0f);
}

void TerrainPass::compute_population_stats(const WorldGrid& world, const PersonStorage& people,
                                           const ChunkGrid& people_grid,
                                           const WildlifeStorage& wildlife,
                                           const WildlifeChunkGrid& wildlife_grid,
                                           VisibleChunks& chunks) {
    std::fill(m_chunk_pop.begin(), m_chunk_pop.end(), 0u);
    std::fill(m_chunk_grip.begin(), m_chunk_grip.end(), 0u);
    std::fill(m_chunk_predators.begin(), m_chunk_predators.end(), 0u);
    std::fill(m_chunk_stress_sum.begin(), m_chunk_stress_sum.end(), 0.0f);
    const std::size_t chunk_total{m_chunk_pop.size()};

    // Only visible chunks are drawn, so only their occupants are read.
    const auto p_pos{people.positions()};
    const auto p_stress{people.stress()};
    const auto p_flags{people.flags()};
    chunks.for_each_occupant(people, people_grid, [&](std::size_t i) {
        const std::size_t c_idx{chunk_index(world, world.tile_to_chunk(p_pos[i]))};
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
    chunks.for_each_occupant(wildlife, wildlife_grid, [&](std::size_t i) {
        if (w_kinds[i] != WildlifeKind::Predator) {
            return;
        }
        const std::size_t c_idx{chunk_index(world, world.tile_to_chunk(w_pos[i]))};
        if (c_idx < chunk_total) {
            ++m_chunk_predators[c_idx];
        }
    });
}

void TerrainPass::draw_terrain(IRenderBackend& backend, const FrameView& view,
                               const ChunkBaker& baker, const VisibleChunks& chunks,
                               MapMode map_mode) const {
    for (const ChunkCoord cc : chunks.chunks()) {
        if (view.tier == SemanticZoomTier::Macro) {
            draw_macro_chunk(backend, view, cc, map_mode);
            continue;
        }
        draw_baked_chunk(backend, view, baker, cc);
        if (map_mode == MapMode::PopulationStress) {
            draw_stress_tint(backend, view, cc);
        }
    }
}

bool TerrainPass::has_occupants(std::size_t c_idx) const noexcept {
    return c_idx < m_chunk_pop.size() &&
           (m_chunk_pop[c_idx] > 0u || m_chunk_predators[c_idx] > 0u);
}

void TerrainPass::draw_macro_chunk(IRenderBackend& backend, const FrameView& view,
                                   ChunkCoord cc, MapMode map_mode) const {
    const std::size_t c_idx{chunk_index(view.world, cc)};
    ColorRgba macro_col{view.terrain.macro_color(c_idx)};
    if (map_mode == MapMode::PopulationStress && has_occupants(c_idx)) {
        const float avg_s{m_chunk_pop[c_idx] > 0u
                              ? (m_chunk_stress_sum[c_idx] /
                                 static_cast<float>(m_chunk_pop[c_idx]))
                              : 0.35f};
        macro_col = lerp_color(STRESS_CALM, STRESS_HOT, avg_s);
    } else if (map_mode == MapMode::Flora) {
        const float avg_f{clamp_unit(view.world.chunk_summary(cc).total_flora / 512.0f)};
        macro_col = lerp_color(ColorRgba{52u, 52u, 48u, 255u}, ColorRgba{74u, 214u, 108u, 255u},
                               avg_f);
    }
    const ChunkDiamond d{chunk_diamond(view.world, cc)};
    backend.draw_filled_diamond(d.center, d.half_w, d.half_h, macro_col);
    backend.draw_diamond_outline(d.center, d.half_w, d.half_h, 1.5f,
                                 ColorRgba{255u, 255u, 255u, 32u});
}

void TerrainPass::draw_baked_chunk(IRenderBackend& backend, const FrameView& view,
                                   const ChunkBaker& baker, ChunkCoord cc) const {
    const std::size_t c_idx{chunk_index(view.world, cc)};
    const ChunkTexture& cache{baker.chunk(c_idx)};
    if (cache.drawable()) {
        const float texel_size{1.0f / static_cast<float>(cache.bake_scale)};
        backend.draw_render_target(
            cache.rt, Rectf{cache.world_origin.x, cache.world_origin.y,
                            static_cast<float>(cache.tex_width) * texel_size,
                            static_cast<float>(cache.tex_height) * texel_size});
        return;
    }
    const ChunkDiamond d{chunk_diamond(view.world, cc)};
    backend.draw_filled_diamond(d.center, d.half_w, d.half_h, view.terrain.macro_color(c_idx));
}

void TerrainPass::draw_stress_tint(IRenderBackend& backend, const FrameView& view,
                                   ChunkCoord cc) const {
    const std::size_t c_idx{chunk_index(view.world, cc)};
    if (!has_occupants(c_idx)) {
        return;
    }
    const std::uint16_t pop{m_chunk_pop[c_idx]};
    const float avg_stress{pop > 0u ? (m_chunk_stress_sum[c_idx] / static_cast<float>(pop))
                                    : 0.0f};
    const float heat{clamp_unit(avg_stress + (m_chunk_grip[c_idx] > 0u ? 0.35f : 0.0f) +
                                (m_chunk_predators[c_idx] > 0u ? 0.15f : 0.0f))};
    const ChunkDiamond d{chunk_diamond(view.world, cc)};
    backend.draw_filled_diamond(d.center, d.half_w, d.half_h, stress_tint(heat));
}

void TerrainPass::draw_water_shimmer(IRenderBackend& backend, const FrameView& view,
                                     const VisibleChunks& chunks) {
    const auto shimmer_tile{[&](TileCoord tile, std::size_t t_idx) {
        const CachedTileVisual& vis{view.terrain.tile(t_idx)};
        if (!vis.is_water || ((tile.x + tile.y) & 3) != 0 || (vis.variant & 1u) != 0u) {
            return;
        }
        const Vec2f base{tile_to_world(tile)};
        if (!point_in_rect(base, view.bounds)) {
            return;
        }
        const float phase{(view.anim_time * 2.1f) + (static_cast<float>(vis.variant) * 0.05f)};
        if (std::sin(phase) <= 0.35f) {
            return;
        }
        const float wx{base.x - 4.0f + static_cast<float>(vis.variant % 7u)};
        const float wy{base.y - vis.elev_px - 1.5f +
                       static_cast<float>((vis.variant >> 3u) % 4u)};
        backend.draw_line(Vec2f{wx, wy}, Vec2f{wx + 4.5f, wy}, 1.0f,
                          ColorRgba{176u, 224u, 250u, 135u});
    }};
    for (const ChunkCoord cc : chunks.chunks()) {
        for_each_chunk_tile(view.world, cc, shimmer_tile);
    }
}

void TerrainPass::draw_tile_highlights(IRenderBackend& backend, const FrameView& view,
                                       const TileHighlights& highlights) {
    if (highlights.hovered.has_value()) {
        const Vec2f center{view.elevated_center(*highlights.hovered)};
        const float pulse{0.8f + (0.2f * std::sin(view.anim_time * 5.0f))};
        const ColorRgba brush{highlights.brush_preview_color};
        const ColorRgba outline{
            highlights.show_brush_preview
                ? brush
                : ColorRgba{255u, 238u, 152u, static_cast<std::uint8_t>(190.0f * pulse)}};
        if (highlights.show_brush_preview) {
            backend.draw_filled_diamond(center, ISO_HALF_WIDTH - 1.5f, ISO_HALF_HEIGHT - 1.0f,
                                        ColorRgba{brush.r, brush.g, brush.b, 55u});
        }
        backend.draw_diamond_outline(center, ISO_HALF_WIDTH, ISO_HALF_HEIGHT, 1.8f, outline);
    }
    if (highlights.selected.has_value()) {
        backend.draw_diamond_outline(view.elevated_center(*highlights.selected), ISO_HALF_WIDTH,
                                     ISO_HALF_HEIGHT, 2.2f, ColorRgba{84u, 240u, 255u, 235u});
    }
}

} // namespace sim::client
