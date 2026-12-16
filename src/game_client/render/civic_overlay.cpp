#include "game_client/render/civic_overlay.hpp"

#include "game_client/render/iso_projection.hpp"
#include "game_client/render/render_palette.hpp"
#include "sim_core/social/band_storage.hpp"
#include "sim_core/social/name_table.hpp"
#include "sim_core/social/settlement_storage.hpp"

#include <cstdio>

namespace sim::client {

namespace {

constexpr ColorRgba SELECTED_GOLD{255u, 244u, 150u, 240u};

/// Writes "<name> (<count>)" into scratch, with `fallback` for an unnamed group.
void format_civic_label(std::string_view name, std::string_view fallback, std::size_t count,
                        std::string& scratch) {
    const std::string_view shown{name.empty() ? fallback : name};
    char buf[96]{};
    std::snprintf(buf, sizeof(buf), "%.*s (%zu)", static_cast<int>(shown.size()), shown.data(),
                  count);
    scratch.assign(buf);
}

void draw_territory_discs(IRenderBackend& backend, const FrameView& view,
                          const SettlementStorage& settlements,
                          std::optional<SettlementId> selected_settlement) {
    for (const SettlementData& s : settlements.settlements()) {
        const Vec2f base{tile_to_world(s.center_pos)};
        const float hw{static_cast<float>(s.territory_radius) * ISO_HALF_WIDTH};
        const float hh{static_cast<float>(s.territory_radius) * ISO_HALF_HEIGHT};
        if (!rect_intersects(Rectf{base.x - hw, base.y - hh, hw * 2.0f, hh * 2.0f},
                             view.bounds)) {
            continue;
        }
        const bool is_sel{selected_settlement.has_value() && *selected_settlement == s.id};
        const ColorRgba accent{settlement_color(s.color_index)};
        backend.draw_filled_diamond(
            base, hw, hh,
            ColorRgba{accent.r, accent.g, accent.b, static_cast<std::uint8_t>(is_sel ? 64u : 38u)});
        backend.draw_diamond_outline(base, hw, hh, is_sel ? 2.6f : 1.8f,
                                     is_sel ? SELECTED_GOLD
                                            : ColorRgba{accent.r, accent.g, accent.b, 200u});
    }
}

/// Lines along the sides of a claimed tile whose neighbour has another owner.
void draw_territory_edges(IRenderBackend& backend, const WorldGrid& world, TileCoord tile,
                          Vec2f c, float width, ColorRgba color) {
    const SettlementId owner{world.settlement_owner(tile)};
    const Vec2f top{c.x, c.y - ISO_HALF_HEIGHT};
    const Vec2f right{c.x + ISO_HALF_WIDTH, c.y};
    const Vec2f bot{c.x, c.y + ISO_HALF_HEIGHT};
    const Vec2f left{c.x - ISO_HALF_WIDTH, c.y};
    if (world.settlement_owner(TileCoord{tile.x, tile.y - 1}) != owner) {
        backend.draw_line(top, right, width, color);
    }
    if (world.settlement_owner(TileCoord{tile.x + 1, tile.y}) != owner) {
        backend.draw_line(right, bot, width, color);
    }
    if (world.settlement_owner(TileCoord{tile.x, tile.y + 1}) != owner) {
        backend.draw_line(bot, left, width, color);
    }
    if (world.settlement_owner(TileCoord{tile.x - 1, tile.y}) != owner) {
        backend.draw_line(left, top, width, color);
    }
}

void draw_territory_tile(IRenderBackend& backend, const FrameView& view,
                         const SettlementStorage& settlements, TileCoord tile,
                         std::optional<SettlementId> selected_settlement) {
    const SettlementId owner{view.world.settlement_owner(tile)};
    if (!owner.is_valid()) {
        return;
    }
    const SettlementData* s{settlements.try_get(owner)};
    if (s == nullptr || !point_in_rect(tile_to_world(tile), view.bounds)) {
        return;
    }
    const Vec2f c{view.elevated_center(tile)};
    const bool is_sel{selected_settlement.has_value() && *selected_settlement == owner};
    const ColorRgba accent{settlement_color(s->color_index)};
    backend.draw_filled_diamond(
        c, ISO_HALF_WIDTH - 0.5f, ISO_HALF_HEIGHT - 0.25f,
        ColorRgba{accent.r, accent.g, accent.b, static_cast<std::uint8_t>(is_sel ? 44u : 24u)});
    draw_territory_edges(backend, view.world, tile, c, is_sel ? 2.1f : 1.5f,
                         is_sel ? ColorRgba{255u, 240u, 144u, 235u}
                                : ColorRgba{accent.r, accent.g, accent.b, 195u});
}

} // namespace

void draw_label_pill(IRenderBackend& backend, std::string_view label, Vec2f top_center,
                     const PillStyle& style, const std::optional<PillBar>& bar) {
    const float text_w{backend.measure_text_width(label, style.font_size)};
    const float pill_w{text_w + (style.pad_x * 2.0f)};
    const Rectf pill{top_center.x - (pill_w * 0.5f), top_center.y, pill_w, style.height};
    backend.draw_filled_rect(pill, style.fill);
    backend.draw_rect_outline(pill, style.outline_width, style.outline);
    backend.draw_text(label, Vec2f{pill.x + style.pad_x, pill.y + style.text_dy},
                      style.font_size, style.text);
    if (!bar.has_value()) {
        return;
    }
    const Rectf bg{pill.x + 2.0f, pill.y + pill.h + 1.5f, pill.w - 4.0f, bar->height};
    backend.draw_filled_rect(bg, bar->background);
    backend.draw_filled_rect(Rectf{bg.x, bg.y, bg.w * clamp_unit(bar->ratio), bg.h}, bar->fill);
}

void draw_settlement_territories(IRenderBackend& backend, const FrameView& view,
                                 const SettlementStorage& settlements,
                                 const VisibleChunks& chunks,
                                 std::optional<SettlementId> selected_settlement) {
    if (settlements.empty()) {
        return;
    }
    if (view.tier == SemanticZoomTier::Macro) {
        draw_territory_discs(backend, view, settlements, selected_settlement);
        return;
    }
    for (const ChunkCoord cc : chunks.chunks()) {
        if (view.world.chunk_summary(cc).settled_tiles == 0u) {
            continue;
        }
        for_each_chunk_tile(view.world, cc, [&](TileCoord tile, std::size_t /*t_idx*/) {
            draw_territory_tile(backend, view, settlements, tile, selected_settlement);
        });
    }
}

void draw_band_banners(IRenderBackend& backend, const FrameView& view, const BandStorage& bands,
                       const NameTable& name_table, std::string& scratch) {
    for (const BandData& band : bands.bands()) {
        if (band.members.empty() || !point_in_rect(tile_to_world(band.camp_pos), view.bounds)) {
            continue;
        }
        const Vec2f c{view.elevated_center(band.camp_pos)};
        const ColorRgba accent{band_banner_color(band.color_index)};
        if (view.tier == SemanticZoomTier::Macro) {
            backend.draw_filled_diamond(c, 18.0f, 9.0f,
                                        ColorRgba{accent.r, accent.g, accent.b, 90u});
            backend.draw_diamond_outline(c, 18.0f, 9.0f, 2.0f, accent);
        } else {
            backend.draw_diamond_outline(c, ISO_HALF_WIDTH * 1.4f, ISO_HALF_HEIGHT * 1.4f, 1.6f,
                                         ColorRgba{accent.r, accent.g, accent.b, 190u});
        }
        const Vec2f pole_top{c.x, c.y - 24.0f};
        backend.draw_line(Vec2f{c.x, c.y - 2.0f}, pole_top, 2.0f,
                          ColorRgba{228u, 224u, 208u, 240u});
        backend.draw_filled_triangle(pole_top, Vec2f{pole_top.x + 12.0f, pole_top.y + 4.0f},
                                     Vec2f{pole_top.x, pole_top.y + 8.0f}, accent);

        format_civic_label(name_table.resolve(band.name_id), "Band", band.members.size(),
                           scratch);
        const PillStyle style{10.5f, 6.0f, 16.0f, 2.5f, ColorRgba{18u, 24u, 34u, 232u},
                              ColorRgba{238u, 244u, 250u, 255u}, 1.3f, accent};
        draw_label_pill(backend, scratch, Vec2f{c.x, pole_top.y - 19.0f}, style,
                        PillBar{band.cohesion, 3.0f, ColorRgba{18u, 22u, 28u, 220u}, accent});
    }
}

void draw_settlement_banners(IRenderBackend& backend, const FrameView& view,
                             const SettlementStorage& settlements, const NameTable& name_table,
                             std::optional<SettlementId> selected_settlement,
                             std::string& scratch) {
    for (const SettlementData& s : settlements.settlements()) {
        if (s.residents.empty() || !point_in_rect(tile_to_world(s.center_pos), view.bounds)) {
            continue;
        }
        const Vec2f c{view.elevated_center(s.center_pos)};
        const bool is_sel{selected_settlement.has_value() && *selected_settlement == s.id};
        const ColorRgba accent{settlement_color(s.color_index)};
        if (view.tier == SemanticZoomTier::Macro) {
            backend.draw_filled_diamond(c, 20.0f, 10.0f,
                                        ColorRgba{accent.r, accent.g, accent.b, 120u});
            backend.draw_diamond_outline(c, 20.0f, 10.0f, is_sel ? 2.6f : 2.0f,
                                         is_sel ? ColorRgba{255u, 244u, 150u, 255u} : accent);
        }
        // Civic crest post
        const Vec2f pole_top{c.x, c.y - 30.0f};
        const Rectf crest{pole_top.x - 6.0f, pole_top.y, 12.0f, 9.0f};
        backend.draw_line(Vec2f{c.x, c.y - 4.0f}, pole_top, 2.4f,
                          ColorRgba{236u, 232u, 212u, 245u});
        backend.draw_filled_rect(crest, accent);
        backend.draw_rect_outline(crest, 1.0f, ColorRgba{28u, 24u, 22u, 235u});

        format_civic_label(name_table.resolve(s.name_id), "Settlement", s.residents.size(),
                           scratch);
        const PillStyle style{11.0f, 7.0f, 17.0f, 2.5f, ColorRgba{16u, 22u, 32u, 238u},
                              ColorRgba{246u, 248u, 252u, 255u}, is_sel ? 2.0f : 1.5f,
                              is_sel ? ColorRgba{255u, 242u, 144u, 255u} : accent};
        const ColorRgba stability{s.stability >= 0.45f ? ColorRgba{94u, 212u, 128u, 255u}
                                                       : ColorRgba{232u, 96u, 76u, 255u}};
        draw_label_pill(backend, scratch, Vec2f{c.x, pole_top.y - 21.0f}, style,
                        PillBar{s.stability, 3.2f, ColorRgba{18u, 22u, 28u, 225u}, stability});
    }
}

} // namespace sim::client
