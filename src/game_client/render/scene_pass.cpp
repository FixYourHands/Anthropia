#include "game_client/render/scene_pass.hpp"

#include "game_client/render/iso_projection.hpp"
#include "game_client/render/render_palette.hpp"
#include "game_client/render/visual_tracker.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/social/band_storage.hpp"
#include "sim_core/social/settlement_storage.hpp"
#include "sim_core/world/wildlife_storage.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>

namespace sim::client {

namespace {

// Depth biases within one tile row: ground cover first, then buildings, animals, people.
constexpr float BUSH_BIAS{0.05f};
constexpr float TREE_BIAS{0.1f};
constexpr float ROCK_BIAS{0.15f};
constexpr float CROP_BIAS{0.02f};
constexpr float BUILDING_BIAS{0.28f};
constexpr float WILDLIFE_BIAS{0.35f};
constexpr float PERSON_BIAS{0.45f};

/// The band or settlement whose members glow with the selected person.
struct GroupHighlight {
    BandId band_id{};
    SettlementId settlement_id{};
};

[[nodiscard]] GroupHighlight resolve_group_highlight(const SceneSources& src,
                                                     const SceneSelection& sel) noexcept {
    GroupHighlight result{};
    if (!sel.person.has_value()) {
        return result;
    }
    const auto idx{src.people.dense_index(*sel.person)};
    if (!idx.has_value()) {
        return result;
    }
    const SettlementId sid{src.people.settlement_ids()[*idx]};
    if (const SettlementData* s{src.settlements.try_get(sid)};
        s != nullptr && (sel.highlight_group || s->leader_id == *sel.person)) {
        result.settlement_id = sid;
        return result;
    }
    const BandId bid{src.people.band_ids()[*idx]};
    if (const BandData* b{src.bands.try_get(bid)};
        b != nullptr && (sel.highlight_group || b->leader_id == *sel.person)) {
        result.band_id = bid;
    }
    return result;
}

/// True when person `i` glows as part of the highlighted group. The selected person counts
/// only when the group toggle is on.
[[nodiscard]] bool in_highlighted_group(const PersonStorage& people, std::size_t i,
                                        const SceneSelection& sel,
                                        const GroupHighlight& group) noexcept {
    if (!sel.person.has_value()) {
        return false;
    }
    if (!sel.highlight_group && people.ids()[i] == *sel.person) {
        return false;
    }
    if (group.settlement_id.is_valid() && people.settlement_ids()[i] == group.settlement_id) {
        return true;
    }
    return group.band_id.is_valid() && people.band_ids()[i] == group.band_id;
}

// --- Macro markers ------------------------------------------------------------------------

void draw_wildlife_markers(IRenderBackend& backend, const FrameView& view,
                           const SceneSources& src, bool dense_crowd, VisibleChunks& chunks) {
    const auto w_pos{src.wildlife.positions()};
    const auto w_kinds{src.wildlife.kinds()};
    chunks.for_each_occupant(src.wildlife, src.wildlife_grid, [&](std::size_t i) {
        const Vec2f pos{tile_to_world(w_pos[i])};
        if (!point_in_rect(pos, view.bounds)) {
            return;
        }
        const ColorRgba col{w_kinds[i] == WildlifeKind::Predator
                                ? ColorRgba{226u, 74u, 64u, 230u}
                                : ColorRgba{224u, 194u, 130u, 210u}};
        if (dense_crowd) {
            backend.draw_filled_rect(Rectf{pos.x - 5.0f, pos.y - 5.0f, 10.0f, 10.0f}, col);
        } else {
            backend.draw_filled_circle(pos, 6.0f, col);
        }
    });
}

void draw_person_marker(IRenderBackend& backend, Vec2f pos, ColorRgba tunic, bool is_sel,
                        bool is_grp, bool dense_crowd) {
    if (is_grp) {
        backend.draw_filled_circle(pos, 12.5f, ColorRgba{76u, 236u, 118u, 85u});
        backend.draw_circle_outline(pos, 12.5f, 2.2f, ColorRgba{86u, 248u, 128u, 240u});
    }
    if (dense_crowd && !is_sel && !is_grp) {
        backend.draw_filled_rect(Rectf{pos.x - 7.0f, pos.y - 7.0f, 14.0f, 14.0f}, tunic);
        return;
    }
    backend.draw_filled_circle(pos, 9.0f, tunic);
    if (is_sel) {
        backend.draw_circle_outline(pos, 11.0f, 2.5f, ColorRgba{84u, 242u, 255u, 255u});
    } else if (!dense_crowd) {
        backend.draw_circle_outline(pos, 9.0f, 1.5f, ColorRgba{242u, 246u, 250u, 225u});
    }
}

void draw_person_markers(IRenderBackend& backend, const FrameView& view,
                         const SceneSources& src, const SceneSelection& sel, bool dense_crowd,
                         VisibleChunks& chunks) {
    const GroupHighlight group{resolve_group_highlight(src, sel)};
    const auto p_ids{src.people.ids()};
    const auto p_pos{src.people.positions()};
    const auto p_types{src.people.cognitive_types()};
    const auto p_flags{src.people.flags()};
    chunks.for_each_occupant(src.people, src.people_grid, [&](std::size_t i) {
        const Vec2f pos{tile_to_world(p_pos[i])};
        if (!point_in_rect(pos, view.bounds)) {
            return;
        }
        const bool is_sel{sel.person.has_value() && p_ids[i] == *sel.person};
        const bool is_grp{in_highlighted_group(src.people, i, sel, group)};
        draw_person_marker(backend, pos, tunic_color_for_type(p_types[i]), is_sel, is_grp,
                           dense_crowd);
        if (has_flag(p_flags[i], PersonFlag::InInferiorGrip)) {
            backend.draw_rect_outline(Rectf{pos.x - 9.0f, pos.y - 9.0f, 18.0f, 18.0f}, 1.6f,
                                      ColorRgba{248u, 168u, 48u, 235u});
        }
    });
}

// --- Queue collection ---------------------------------------------------------------------

[[nodiscard]] RenderItem prop_item(RenderItemKind kind, float sort_y, std::size_t t_idx,
                                   Vec2f pos) noexcept {
    return RenderItem{sort_y, kind, 0u, t_idx, pos, 0.0f, true, false, false, false, false};
}

/// The prop a tile shows at Micro, if any: trees, rocks and ore, and grown bushes.
void collect_micro_prop(std::vector<RenderItem>& queue, const FrameView& view, TileCoord tile,
                        std::size_t t_idx) {
    const CachedTileVisual& vis{view.terrain.tile(t_idx)};
    if (vis.is_water) {
        return;
    }
    const Vec2f base{tile_to_world(tile)};
    if (!point_in_rect(base, view.bounds) ||
        view.world.tile_structure(tile) != StructureKind::None) {
        return;
    }
    const Vec2f pos{base.x, base.y - vis.elev_px};
    if (vis.is_forest && (vis.variant % 5u) != 0u) {
        queue.push_back(prop_item(RenderItemKind::Tree, base.y + TREE_BIAS, t_idx, pos));
    } else if ((vis.is_mountain && (vis.variant % 3u) == 0u) || vis.mineral_kind != 0u) {
        queue.push_back(prop_item(RenderItemKind::Rock, base.y + ROCK_BIAS, t_idx, pos));
    } else if (vis.flora_stage >= 2u) {
        queue.push_back(prop_item(RenderItemKind::Bush, base.y + BUSH_BIAS, t_idx, pos));
    }
}

/// The prop a tile shows at Meso: one in three forest or mountain tiles.
void collect_meso_prop(std::vector<RenderItem>& queue, const FrameView& view, TileCoord tile,
                       std::size_t t_idx) {
    const CachedTileVisual& vis{view.terrain.tile(t_idx)};
    if ((!vis.is_forest && !vis.is_mountain) || (vis.variant % 3u) != 0u) {
        return;
    }
    const Vec2f base{tile_to_world(tile)};
    if (!point_in_rect(base, view.bounds)) {
        return;
    }
    const Vec2f pos{base.x, base.y - vis.elev_px};
    if (vis.is_forest) {
        queue.push_back(prop_item(RenderItemKind::Tree, base.y + TREE_BIAS, t_idx, pos));
    } else {
        queue.push_back(prop_item(RenderItemKind::Rock, base.y + ROCK_BIAS, t_idx, pos));
    }
}

void collect_props(std::vector<RenderItem>& queue, const FrameView& view,
                   const VisibleChunks& chunks) {
    const bool micro{view.tier == SemanticZoomTier::Micro};
    for (const ChunkCoord cc : chunks.chunks()) {
        for_each_chunk_tile(view.world, cc, [&](TileCoord tile, std::size_t t_idx) {
            if (micro) {
                collect_micro_prop(queue, view, tile, t_idx);
            } else {
                collect_meso_prop(queue, view, tile, t_idx);
            }
        });
    }
}

void collect_structures(std::vector<RenderItem>& queue, const FrameView& view,
                        const SettlementStorage& settlements) {
    const auto all{settlements.settlements()};
    for (std::size_t s_idx{0u}; s_idx < all.size(); ++s_idx) {
        const auto& structures{all[s_idx].structures};
        for (std::size_t r_idx{0u}; r_idx < structures.size(); ++r_idx) {
            const StructureRecord& rec{structures[r_idx]};
            const Vec2f base{tile_to_world(rec.pos)};
            if (!point_in_rect(base, view.bounds)) {
                continue;
            }
            const float bias{rec.kind == StructureKind::CropPlot ? CROP_BIAS : BUILDING_BIAS};
            queue.push_back(RenderItem{base.y + bias, RenderItemKind::Structure,
                                       static_cast<std::uint32_t>(s_idx), r_idx,
                                       view.elevated_center(rec.pos), 0.0f, true, false, false,
                                       false, false});
        }
    }
}

/// A moving entity's item: the interpolated pose, lifted by its tile's elevation.
[[nodiscard]] RenderItem entity_item(RenderItemKind kind, float bias, std::size_t i,
                                     const EntityVisualPose& pose, float elev) noexcept {
    return RenderItem{pose.world_pos.y + bias,
                      kind,
                      static_cast<std::uint32_t>(i),
                      0u,
                      Vec2f{pose.world_pos.x, pose.world_pos.y - elev},
                      pose.bob_offset_px,
                      pose.facing_right,
                      pose.is_moving,
                      false,
                      false,
                      false};
}

void collect_wildlife(std::vector<RenderItem>& queue, const FrameView& view,
                      const SceneSources& src, VisibleChunks& chunks) {
    const auto w_ids{src.wildlife.ids()};
    const auto w_pos{src.wildlife.positions()};
    chunks.for_each_occupant(src.wildlife, src.wildlife_grid, [&](std::size_t i) {
        const EntityVisualPose pose{src.tracker.wildlife_pose(w_ids[i], w_pos[i])};
        if (point_in_rect(pose.world_pos, view.bounds)) {
            queue.push_back(entity_item(RenderItemKind::Wildlife, WILDLIFE_BIAS, i, pose,
                                        view.terrain.elevation_px(view.world, w_pos[i])));
        }
    });
}

void collect_people(std::vector<RenderItem>& queue, const FrameView& view,
                    const SceneSources& src, const SceneSelection& sel, VisibleChunks& chunks) {
    const GroupHighlight group{resolve_group_highlight(src, sel)};
    const auto p_ids{src.people.ids()};
    const auto p_pos{src.people.positions()};
    chunks.for_each_occupant(src.people, src.people_grid, [&](std::size_t i) {
        const EntityVisualPose pose{src.tracker.person_pose(p_ids[i], p_pos[i])};
        if (!point_in_rect(pose.world_pos, view.bounds)) {
            return;
        }
        RenderItem item{entity_item(RenderItemKind::Person, PERSON_BIAS, i, pose,
                                    view.terrain.elevation_px(view.world, p_pos[i]))};
        item.is_selected = sel.person.has_value() && p_ids[i] == *sel.person;
        item.is_hovered = sel.hovered_tile.has_value() && p_pos[i] == *sel.hovered_tile;
        item.is_group_highlighted = in_highlighted_group(src.people, i, sel, group);
        queue.push_back(item);
    });
}

/// Back to front by depth; ties broken by kind, then indices, so equal-depth items keep one
/// order however dense storage is arranged.
[[nodiscard]] bool draws_before(const RenderItem& a, const RenderItem& b) noexcept {
    if (a.sort_y != b.sort_y) {
        return a.sort_y < b.sort_y;
    }
    if (a.kind != b.kind) {
        return static_cast<std::uint8_t>(a.kind) < static_cast<std::uint8_t>(b.kind);
    }
    if (a.entity_index != b.entity_index) {
        return a.entity_index < b.entity_index;
    }
    return a.tile_index < b.tile_index;
}

void draw_structure_item(IRenderBackend& backend, const FrameView& view,
                         const SettlementStorage& settlements, const RenderItem& item) {
    const auto all{settlements.settlements()};
    if (item.entity_index >= all.size()) {
        return;
    }
    const SettlementData& s{all[item.entity_index]};
    if (item.tile_index >= s.structures.size()) {
        return;
    }
    draw_structure(backend, s.structures[item.tile_index], settlement_color(s.color_index),
                   item.world_pos, view.tier, view.anim_time);
}

} // namespace

void ScenePass::draw(IRenderBackend& backend, const FrameView& view, const SceneSources& sources,
                     const SceneSelection& selection, EntityDetail entity_detail,
                     VisibleChunks& chunks) {
    if (entity_detail == EntityDetail::Marker) {
        // Squares instead of circles when the visible chunks hold a crowd: an on-screen count,
        // read from bucket sizes, so it never depends on people far off screen.
        const bool dense_crowd{chunks.occupant_count(sources.people_grid) > 400u};
        draw_wildlife_markers(backend, view, sources, dense_crowd, chunks);
        draw_person_markers(backend, view, sources, selection, dense_crowd, chunks);
        return;
    }
    m_queue.clear();
    collect_props(m_queue, view, chunks);
    collect_structures(m_queue, view, sources.settlements);
    collect_wildlife(m_queue, view, sources, chunks);
    collect_people(m_queue, view, sources, selection, chunks);
    // Wildlife and people get full sprites whenever LodPolicy says so, even at Meso.
    sort_and_draw(backend, view, sources,
                  entity_detail == EntityDetail::Sprite ? SemanticZoomTier::Micro
                                                        : SemanticZoomTier::Meso);
}

void ScenePass::sort_and_draw(IRenderBackend& backend, const FrameView& view,
                              const SceneSources& sources, SemanticZoomTier entity_tier) {
    std::sort(m_queue.begin(), m_queue.end(), draws_before);
    std::optional<std::size_t> selected_idx{};
    std::optional<std::size_t> hovered_idx{};
    for (std::size_t q{0u}; q < m_queue.size(); ++q) {
        const RenderItem& item{m_queue[q]};
        switch (item.kind) {
        case RenderItemKind::Tree:
            draw_tree(backend, item.world_pos, view.terrain.tile(item.tile_index), view.tier);
            break;
        case RenderItemKind::Rock:
            draw_rock(backend, item.world_pos, view.terrain.tile(item.tile_index), view.tier);
            break;
        case RenderItemKind::Bush:
            draw_bush(backend, item.world_pos, view.terrain.tile(item.tile_index));
            break;
        case RenderItemKind::Structure:
            draw_structure_item(backend, view, sources.settlements, item);
            break;
        case RenderItemKind::Wildlife:
            draw_wildlife(backend, sources.wildlife.kinds()[item.entity_index] ==
                                       WildlifeKind::Predator,
                          item, entity_tier);
            break;
        case RenderItemKind::Person:
            draw_person(backend, sources.people, item, entity_tier, view.anim_time);
            if (item.is_selected) {
                selected_idx = q;
            } else if (item.is_hovered && !hovered_idx.has_value()) {
                hovered_idx = q;
            }
            break;
        }
    }
    // Nameplates go on top of every sprite: hovered first, so the selected one wins overlap.
    for (const std::optional<std::size_t> idx : {hovered_idx, selected_idx}) {
        if (idx.has_value()) {
            draw_person_nameplate(backend, sources.people, sources.name_table, m_queue[*idx],
                                  m_name_scratch);
        }
    }
}

} // namespace sim::client
