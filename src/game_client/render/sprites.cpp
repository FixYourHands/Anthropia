#include "game_client/render/sprites.hpp"

#include "game_client/render/civic_overlay.hpp"
#include "game_client/render/iso_projection.hpp"
#include "game_client/render/render_palette.hpp"
#include "game_client/render/terrain_cache.hpp"
#include "game_client/render/visual_tracker.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/social/name_table.hpp"
#include "sim_core/social/settlement_storage.hpp"

#include <cmath>
#include <optional>

namespace sim::client {

namespace {

constexpr ColorRgba STRUCTURE_OUTLINE{24u, 20u, 22u, 240u};
constexpr ColorRgba GRIP_MARK{250u, 168u, 42u, 255u};

// --- Structures --------------------------------------------------------------------------

void draw_structure_meso(IRenderBackend& backend, const StructureRecord& rec, ColorRgba accent,
                         Vec2f c) {
    switch (rec.kind) {
    case StructureKind::CropPlot:
        backend.draw_filled_diamond(c, 9.0f, 4.5f,
                                    rec.progress >= 1.0f ? ColorRgba{224u, 198u, 72u, 235u}
                                                         : ColorRgba{106u, 156u, 64u, 220u});
        break;
    case StructureKind::Hearth:
        backend.draw_filled_circle(Vec2f{c.x, c.y - 2.0f}, 3.5f, ColorRgba{244u, 146u, 52u, 245u});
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
}

void draw_crop_plot(IRenderBackend& backend, const StructureRecord& rec, Vec2f c) {
    backend.draw_filled_diamond(c, 12.0f, 6.0f, ColorRgba{96u, 68u, 42u, 235u});
    backend.draw_diamond_outline(c, 12.0f, 6.0f, 1.0f, ColorRgba{68u, 48u, 30u, 230u});
    const float h{2.0f + (5.5f * clamp_unit(rec.progress))};
    const ColorRgba stalk{rec.progress >= 1.0f ? ColorRgba{236u, 204u, 74u, 255u}
                                               : ColorRgba{98u, 178u, 72u, 255u}};
    for (std::int32_t row{-1}; row <= 1; ++row) {
        const float rx{static_cast<float>(row) * 4.0f};
        const float ry{static_cast<float>(row) * 1.4f};
        backend.draw_line(Vec2f{c.x + rx - 3.0f, c.y + ry}, Vec2f{c.x + rx - 3.0f, c.y + ry - h},
                          1.5f, stalk);
        backend.draw_line(Vec2f{c.x + rx + 2.5f, c.y - ry}, Vec2f{c.x + rx + 2.5f, c.y - ry - h},
                          1.5f, stalk);
    }
}

void draw_hearth(IRenderBackend& backend, Vec2f c, float anim_time) {
    backend.draw_filled_ellipse(c, 7.0f, 3.8f, ColorRgba{112u, 114u, 122u, 255u});
    backend.draw_filled_ellipse(c, 4.6f, 2.4f, ColorRgba{56u, 36u, 28u, 255u});
    const float flicker{1.2f * std::sin(anim_time * 7.5f)};
    backend.draw_filled_triangle(Vec2f{c.x, c.y - 8.5f - flicker}, Vec2f{c.x - 3.4f, c.y - 0.5f},
                                 Vec2f{c.x + 3.4f, c.y - 0.5f}, ColorRgba{238u, 118u, 42u, 245u});
    backend.draw_filled_triangle(Vec2f{c.x + 0.5f, c.y - 6.2f + (0.6f * flicker)},
                                 Vec2f{c.x - 1.8f, c.y - 0.5f}, Vec2f{c.x + 2.2f, c.y - 0.5f},
                                 ColorRgba{252u, 214u, 74u, 255u});
}

void draw_hut(IRenderBackend& backend, const StructureRecord& rec, ColorRgba accent, Vec2f c) {
    backend.draw_filled_diamond(Vec2f{c.x + 1.0f, c.y + 1.0f}, 10.5f, 5.2f,
                                ColorRgba{0u, 0u, 0u, 80u});
    if (!rec.built) {
        const ColorRgba frame{168u, 128u, 76u, 230u};
        backend.draw_rect_outline(Rectf{c.x - 7.0f, c.y - 9.0f, 14.0f, 9.0f}, 1.4f, frame);
        backend.draw_line(Vec2f{c.x - 7.0f, c.y - 9.0f}, Vec2f{c.x, c.y - 14.0f}, 1.3f, frame);
        backend.draw_line(Vec2f{c.x + 7.0f, c.y - 9.0f}, Vec2f{c.x, c.y - 14.0f}, 1.3f, frame);
        return;
    }
    const Rectf wall{c.x - 7.5f, c.y - 10.0f, 15.0f, 10.0f};
    backend.draw_filled_rect(wall, ColorRgba{178u, 148u, 108u, 255u});
    backend.draw_rect_outline(wall, 1.0f, STRUCTURE_OUTLINE);
    backend.draw_filled_rect(Rectf{c.x - 2.0f, c.y - 5.5f, 4.0f, 5.5f},
                             ColorRgba{54u, 38u, 28u, 255u});
    backend.draw_filled_triangle(Vec2f{c.x, c.y - 18.0f}, Vec2f{c.x - 9.5f, c.y - 9.2f},
                                 Vec2f{c.x + 9.5f, c.y - 9.2f}, ColorRgba{198u, 162u, 94u, 255u});
    backend.draw_filled_triangle(Vec2f{c.x, c.y - 17.5f}, Vec2f{c.x - 8.2f, c.y - 9.6f},
                                 Vec2f{c.x, c.y - 9.6f}, ColorRgba{222u, 186u, 114u, 255u});
    backend.draw_filled_rect(Rectf{c.x - 1.5f, c.y - 12.0f, 3.0f, 2.0f}, accent);
}

void draw_granary(IRenderBackend& backend, const StructureRecord& rec, ColorRgba accent,
                  Vec2f c) {
    backend.draw_filled_diamond(Vec2f{c.x + 1.0f, c.y + 1.0f}, 10.5f, 5.2f,
                                ColorRgba{0u, 0u, 0u, 85u});
    backend.draw_filled_rect(Rectf{c.x - 6.0f, c.y - 3.0f, 12.0f, 3.0f},
                             ColorRgba{106u, 74u, 46u, 255u});
    const Rectf silo{c.x - 7.0f, c.y - 14.0f, 14.0f, 11.5f};
    backend.draw_filled_rect(silo, rec.built ? ColorRgba{204u, 174u, 118u, 255u}
                                             : ColorRgba{152u, 124u, 82u, 170u});
    backend.draw_rect_outline(silo, 1.0f, STRUCTURE_OUTLINE);
    if (rec.built) {
        backend.draw_filled_triangle(Vec2f{c.x, c.y - 21.5f}, Vec2f{c.x - 8.5f, c.y - 13.5f},
                                     Vec2f{c.x + 8.5f, c.y - 13.5f}, accent);
    }
}

void draw_workshop(IRenderBackend& backend, const StructureRecord& rec, Vec2f c) {
    backend.draw_filled_diamond(Vec2f{c.x + 1.0f, c.y + 1.0f}, 11.0f, 5.5f,
                                ColorRgba{0u, 0u, 0u, 85u});
    const Rectf base_box{c.x - 8.5f, c.y - 9.0f, 17.0f, 9.0f};
    backend.draw_filled_rect(base_box, rec.built ? ColorRgba{138u, 118u, 102u, 255u}
                                                 : ColorRgba{138u, 118u, 102u, 160u});
    backend.draw_rect_outline(base_box, 1.0f, STRUCTURE_OUTLINE);
    if (rec.built) {
        backend.draw_filled_rect(Rectf{c.x - 9.5f, c.y - 12.5f, 19.0f, 4.0f},
                                 ColorRgba{112u, 84u, 62u, 255u});
        backend.draw_filled_rect(Rectf{c.x - 3.0f, c.y - 5.0f, 6.0f, 3.5f},
                                 ColorRgba{164u, 168u, 176u, 255u});
    }
}

/// The progress bar over an unfinished building.
void draw_build_progress(IRenderBackend& backend, const StructureRecord& rec, ColorRgba accent,
                         Vec2f c) {
    const float bar_w{14.0f};
    const float bar_x{c.x - (bar_w * 0.5f)};
    const float bar_y{c.y - 17.0f};
    backend.draw_filled_rect(Rectf{bar_x - 1.0f, bar_y - 1.0f, bar_w + 2.0f, 4.0f},
                             ColorRgba{18u, 20u, 24u, 230u});
    backend.draw_filled_rect(Rectf{bar_x, bar_y, bar_w * clamp_unit(rec.progress), 2.0f},
                             accent);
}

// --- Wildlife ----------------------------------------------------------------------------

constexpr ColorRgba ANIMAL_OUTLINE{24u, 22u, 26u, 240u};

void draw_predator(IRenderBackend& backend, Vec2f c, float dir) {
    backend.draw_line(Vec2f{c.x - 3.2f, c.y - 1.5f}, Vec2f{c.x - 3.4f, c.y + 1.2f}, 1.4f,
                      ANIMAL_OUTLINE);
    backend.draw_line(Vec2f{c.x + 2.8f, c.y - 1.5f}, Vec2f{c.x + 3.0f, c.y + 1.2f}, 1.4f,
                      ANIMAL_OUTLINE);
    backend.draw_line(Vec2f{c.x - (4.2f * dir), c.y - 3.8f}, Vec2f{c.x - (7.2f * dir), c.y - 2.4f},
                      1.8f, ColorRgba{78u, 82u, 92u, 255u});
    backend.draw_filled_ellipse(Vec2f{c.x, c.y - 3.2f}, 5.4f, 3.0f, ANIMAL_OUTLINE);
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
}

void draw_prey(IRenderBackend& backend, Vec2f c, float dir) {
    backend.draw_line(Vec2f{c.x - 2.8f, c.y - 1.5f}, Vec2f{c.x - 3.0f, c.y + 1.2f}, 1.2f,
                      ANIMAL_OUTLINE);
    backend.draw_line(Vec2f{c.x + 2.6f, c.y - 1.5f}, Vec2f{c.x + 2.8f, c.y + 1.2f}, 1.2f,
                      ANIMAL_OUTLINE);
    backend.draw_filled_ellipse(Vec2f{c.x, c.y - 3.2f}, 4.8f, 2.7f, ANIMAL_OUTLINE);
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

// --- People ------------------------------------------------------------------------------

constexpr ColorRgba PERSON_OUTLINE{22u, 20u, 26u, 245u};

/// What a person sprite reads from storage, gathered once.
struct PersonLook {
    PersonAppearance appear{};
    ColorRgba tunic{};
    ActionId action{};
    float hp{1.0f};
    std::uint8_t flags{0u};
};

[[nodiscard]] PersonLook read_person_look(const PersonStorage& people, std::size_t idx) noexcept {
    return PersonLook{VisualTracker::person_appearance(people.ids()[idx], people.sexes()[idx]),
                      tunic_color_for_type(people.cognitive_types()[idx]),
                      people.current_actions()[idx], people.health()[idx], people.flags()[idx]};
}

/// Group glow and selection ring, drawn under the sprite at every detail level.
void draw_person_highlight(IRenderBackend& backend, const RenderItem& item, Vec2f c,
                           float anim_time) {
    const Vec2f base{item.world_pos};
    if (item.is_group_highlighted) {
        const float pulse{0.78f + (0.22f * std::sin(anim_time * 4.5f))};
        const float hw{ISO_HALF_WIDTH * 0.92f};
        const float hh{ISO_HALF_HEIGHT * 0.92f};
        backend.draw_filled_diamond(
            base, hw, hh, ColorRgba{64u, 236u, 112u, static_cast<std::uint8_t>(92.0f * pulse)});
        backend.draw_diamond_outline(
            base, hw, hh, 1.8f,
            ColorRgba{96u, 252u, 138u, static_cast<std::uint8_t>(235.0f * pulse)});
        backend.draw_circle_outline(
            Vec2f{c.x, c.y - 6.5f}, 10.5f, 1.6f,
            ColorRgba{86u, 248u, 128u, static_cast<std::uint8_t>(185.0f * pulse)});
    }
    if (item.is_selected) {
        backend.draw_diamond_outline(base, ISO_HALF_WIDTH + 1.5f, ISO_HALF_HEIGHT + 1.0f, 2.2f,
                                     ColorRgba{84u, 242u, 255u, 255u});
    }
}

void draw_person_meso(IRenderBackend& backend, const PersonLook& look, Vec2f c) {
    const Rectf body{c.x - 3.5f, c.y - 8.0f, 7.0f, 8.0f};
    backend.draw_filled_rect(body, look.tunic);
    backend.draw_rect_outline(body, 1.0f, ColorRgba{22u, 20u, 26u, 240u});
    backend.draw_filled_circle(Vec2f{c.x, c.y - 10.8f}, 3.1f, look.appear.skin);
    if (has_flag(look.flags, PersonFlag::InInferiorGrip)) {
        backend.draw_filled_triangle(Vec2f{c.x - 5.5f, c.y - 12.0f},
                                     Vec2f{c.x - 8.0f, c.y - 16.5f},
                                     Vec2f{c.x - 3.0f, c.y - 16.5f}, GRIP_MARK);
    }
}

/// Shadow, legs, tunic and head.
void draw_person_body(IRenderBackend& backend, const RenderItem& item, const PersonLook& look,
                      Vec2f c, float dir) {
    const Vec2f base{item.world_pos};
    backend.draw_filled_ellipse(Vec2f{base.x, base.y + 1.5f}, item.is_moving ? 4.8f : 5.4f,
                                2.6f, ColorRgba{0u, 0u, 0u, 95u});
    const float stride{item.is_moving ? (item.bob_px * 0.45f) : 0.0f};
    const ColorRgba boots{74u, 52u, 36u, 255u};
    backend.draw_filled_rect(Rectf{c.x - 2.6f - stride, c.y - 2.2f, 2.2f, 2.6f}, boots);
    backend.draw_filled_rect(Rectf{c.x + 0.5f + stride, c.y - 2.2f, 2.2f, 2.6f}, boots);

    const Rectf body{c.x - 3.8f, c.y - 9.2f, 7.6f, 7.4f};
    backend.draw_filled_rect(body, look.tunic);
    backend.draw_rect_outline(body, 1.0f, PERSON_OUTLINE);
    backend.draw_filled_rect(Rectf{c.x - 3.3f, c.y - 5.2f, 6.6f, 1.4f},
                             ColorRgba{56u, 42u, 32u, 220u});
    backend.draw_filled_rect(Rectf{c.x - 3.4f, c.y - 9.3f, 6.8f, 2.0f},
                             shade_color(look.tunic, 26));

    const Vec2f head{c.x, c.y - 12.2f};
    backend.draw_filled_circle(head, 3.3f, look.appear.skin);
    backend.draw_circle_outline(head, 3.3f, 0.9f, PERSON_OUTLINE);
    backend.draw_filled_ellipse(Vec2f{head.x - (0.3f * dir), head.y - 1.8f}, 3.3f, 1.8f,
                                look.appear.hair);
    if (look.appear.hair_style == 1u) {
        backend.draw_filled_rect(Rectf{head.x - (2.8f * dir) - 1.0f, head.y - 1.5f, 2.0f, 3.6f},
                                 look.appear.hair);
    }
    backend.draw_filled_rect(Rectf{head.x + (1.1f * dir) - 0.5f, head.y - 0.5f, 1.1f, 1.1f},
                             ColorRgba{30u, 26u, 28u, 255u});
}

/// The tool in hand for the current action: spear, basket, hammer or water.
void draw_person_tool(IRenderBackend& backend, ActionId action, Vec2f c, float dir) {
    if (action == ActionId::Hunt || action == ActionId::Defend || action == ActionId::Attack) {
        const Vec2f shaft_lo{c.x - (3.5f * dir), c.y - 2.5f};
        const Vec2f shaft_hi{c.x + (6.8f * dir), c.y - 13.0f};
        backend.draw_line(shaft_lo, shaft_hi, 1.5f, ColorRgba{142u, 104u, 64u, 255u});
        backend.draw_filled_triangle(shaft_hi, Vec2f{shaft_hi.x - (2.2f * dir), shaft_hi.y + 0.6f},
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
}

/// Action badge, grip and threat marks, and the health bar when hurt.
void draw_person_status(IRenderBackend& backend, const PersonLook& look, Vec2f c) {
    backend.draw_filled_circle(Vec2f{c.x + 5.2f, c.y - 14.5f}, 2.4f, PERSON_OUTLINE);
    backend.draw_filled_circle(Vec2f{c.x + 5.2f, c.y - 14.5f}, 1.7f,
                               badge_color_for_action(look.action));
    if (has_flag(look.flags, PersonFlag::InInferiorGrip)) {
        backend.draw_filled_triangle(Vec2f{c.x - 5.5f, c.y - 12.0f},
                                     Vec2f{c.x - 8.2f, c.y - 16.8f},
                                     Vec2f{c.x - 2.8f, c.y - 16.8f}, GRIP_MARK);
    }
    if (has_flag(look.flags, PersonFlag::ThreatInterrupted)) {
        backend.draw_circle_outline(Vec2f{c.x, c.y - 7.0f}, 9.0f, 1.4f,
                                    ColorRgba{236u, 72u, 72u, 190u});
    }
    if (look.hp >= 0.95f) {
        return;
    }
    const float bar_w{13.0f};
    const float bar_x{c.x - (bar_w * 0.5f)};
    const float bar_y{c.y - 19.5f};
    backend.draw_filled_rect(Rectf{bar_x - 1.0f, bar_y - 1.0f, bar_w + 2.0f, 4.2f},
                             ColorRgba{18u, 20u, 24u, 230u});
    backend.draw_filled_rect(Rectf{bar_x, bar_y, bar_w * clamp_unit(look.hp), 2.2f},
                             look.hp < 0.35f ? ColorRgba{226u, 74u, 68u, 255u}
                                             : ColorRgba{76u, 214u, 96u, 255u});
}

} // namespace

// --- Props -------------------------------------------------------------------------------

void draw_tree(IRenderBackend& backend, Vec2f pos, const CachedTileVisual& vis,
               SemanticZoomTier tier) {
    if (tier != SemanticZoomTier::Micro) {
        backend.draw_filled_triangle(Vec2f{pos.x, pos.y - 15.0f}, Vec2f{pos.x - 6.5f, pos.y - 1.5f},
                                     Vec2f{pos.x + 6.5f, pos.y - 1.5f},
                                     ColorRgba{40u, 96u, 46u, 240u});
        return;
    }
    const float jitter_x{static_cast<float>(static_cast<int>(vis.variant % 5u) - 2) * 0.9f};
    const float s{0.88f + (static_cast<float>((vis.variant >> 3u) % 4u) * 0.08f)};
    const Vec2f c{pos.x + jitter_x, pos.y};

    backend.draw_filled_diamond(Vec2f{c.x + 1.0f, c.y + 1.0f}, 6.5f * s, 3.2f * s,
                                ColorRgba{0u, 0u, 0u, 70u});
    backend.draw_filled_rect(Rectf{c.x - 1.8f, c.y - 5.5f, 3.6f, 5.5f},
                             ColorRgba{98u, 66u, 42u, 255u});
    backend.draw_filled_triangle(Vec2f{c.x, c.y - 14.5f * s}, Vec2f{c.x - 7.4f * s, c.y - 3.8f},
                                 Vec2f{c.x + 7.4f * s, c.y - 3.8f}, ColorRgba{34u, 82u, 42u, 255u});
    backend.draw_filled_triangle(Vec2f{c.x, c.y - 21.2f * s},
                                 Vec2f{c.x - 5.4f * s, c.y - 10.2f * s},
                                 Vec2f{c.x + 5.4f * s, c.y - 10.2f * s},
                                 ColorRgba{52u, 118u, 56u, 255u});
    backend.draw_filled_triangle(Vec2f{c.x, c.y - 20.8f * s},
                                 Vec2f{c.x - 4.4f * s, c.y - 11.0f * s},
                                 Vec2f{c.x, c.y - 11.6f * s}, ColorRgba{78u, 148u, 72u, 255u});
}

void draw_rock(IRenderBackend& backend, Vec2f pos, const CachedTileVisual& vis,
               SemanticZoomTier tier) {
    const Vec2f c{pos};
    if (tier != SemanticZoomTier::Micro) {
        backend.draw_filled_triangle(Vec2f{c.x, c.y - 8.0f}, Vec2f{c.x - 5.0f, c.y},
                                     Vec2f{c.x + 5.0f, c.y}, ColorRgba{126u, 130u, 138u, 240u});
        return;
    }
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

void draw_bush(IRenderBackend& backend, Vec2f pos, const CachedTileVisual& vis) {
    const Vec2f c{pos};
    if (vis.flora_stage <= 1u) {
        backend.draw_line(Vec2f{c.x - 2.0f, c.y + 0.5f}, Vec2f{c.x - 3.0f, c.y - 2.5f}, 1.2f,
                          ColorRgba{64u, 128u, 54u, 220u});
        backend.draw_line(Vec2f{c.x + 1.0f, c.y + 0.5f}, Vec2f{c.x + 2.2f, c.y - 2.8f}, 1.2f,
                          ColorRgba{78u, 148u, 64u, 220u});
        return;
    }
    const float r{vis.flora_stage >= 3u ? 4.0f : 3.2f};
    const ColorRgba berry{224u, 68u, 68u, 250u};
    backend.draw_filled_circle(Vec2f{c.x - 1.5f, c.y - 1.8f}, r, ColorRgba{24u, 52u, 26u, 240u});
    backend.draw_filled_circle(Vec2f{c.x - 1.5f, c.y - 2.0f}, r - 0.8f,
                               ColorRgba{48u, 118u, 48u, 255u});
    backend.draw_filled_circle(Vec2f{c.x + 1.6f, c.y - 1.4f}, r * 0.72f,
                               ColorRgba{64u, 138u, 58u, 255u});
    backend.draw_filled_circle(Vec2f{c.x - 2.2f, c.y - 2.6f}, 1.1f, berry);
    backend.draw_filled_circle(Vec2f{c.x + 1.2f, c.y - 2.0f}, 1.1f, berry);
    if (vis.flora_stage >= 3u) {
        backend.draw_filled_circle(Vec2f{c.x - 0.2f, c.y - 0.8f}, 1.0f,
                                   ColorRgba{236u, 96u, 76u, 250u});
    }
}

// --- Entities ----------------------------------------------------------------------------

void draw_structure(IRenderBackend& backend, const StructureRecord& rec, ColorRgba accent,
                    Vec2f pos, SemanticZoomTier tier, float anim_time) {
    if (tier != SemanticZoomTier::Micro) {
        draw_structure_meso(backend, rec, accent, pos);
        return;
    }
    switch (rec.kind) {
    case StructureKind::CropPlot:
        draw_crop_plot(backend, rec, pos);
        break;
    case StructureKind::Hearth:
        draw_hearth(backend, pos, anim_time);
        break;
    case StructureKind::Hut:
        draw_hut(backend, rec, accent, pos);
        break;
    case StructureKind::Granary:
        draw_granary(backend, rec, accent, pos);
        break;
    case StructureKind::Workshop:
        draw_workshop(backend, rec, pos);
        break;
    case StructureKind::None:
    case StructureKind::Count:
        break;
    }
    if (!rec.built && rec.kind != StructureKind::CropPlot) {
        draw_build_progress(backend, rec, accent, pos);
    }
}

void draw_wildlife(IRenderBackend& backend, bool is_predator, const RenderItem& item,
                   SemanticZoomTier tier) {
    const Vec2f base{item.world_pos};
    const Vec2f c{base.x, base.y + item.bob_px};
    if (tier != SemanticZoomTier::Micro) {
        const ColorRgba col{is_predator ? ColorRgba{106u, 110u, 122u, 255u}
                                        : ColorRgba{204u, 168u, 116u, 255u}};
        backend.draw_filled_circle(Vec2f{c.x, c.y - 3.0f}, 4.0f, col);
        backend.draw_circle_outline(Vec2f{c.x, c.y - 3.0f}, 4.0f, 1.0f,
                                    ColorRgba{24u, 22u, 26u, 220u});
        return;
    }
    backend.draw_filled_ellipse(Vec2f{base.x, base.y + 1.5f}, 5.5f, 2.6f,
                                ColorRgba{0u, 0u, 0u, 85u});
    const float dir{item.facing_right ? 1.0f : -1.0f};
    if (is_predator) {
        draw_predator(backend, c, dir);
    } else {
        draw_prey(backend, c, dir);
    }
}

void draw_person(IRenderBackend& backend, const PersonStorage& people, const RenderItem& item,
                 SemanticZoomTier tier, float anim_time) {
    const PersonLook look{read_person_look(people, item.entity_index)};
    const Vec2f c{item.world_pos.x, item.world_pos.y + item.bob_px};
    draw_person_highlight(backend, item, c, anim_time);
    if (tier != SemanticZoomTier::Micro) {
        draw_person_meso(backend, look, c);
        return;
    }
    const float dir{item.facing_right ? 1.0f : -1.0f};
    draw_person_body(backend, item, look, c, dir);
    draw_person_tool(backend, look.action, c, dir);
    draw_person_status(backend, look, c);
}

void draw_person_nameplate(IRenderBackend& backend, const PersonStorage& people,
                           const NameTable& name_table, const RenderItem& item,
                           std::string& scratch) {
    name_table.format_name(people.name_tokens(item.entity_index), scratch);
    const PillStyle style{10.0f, 6.0f, 14.0f, 2.0f, ColorRgba{20u, 26u, 36u, 225u},
                          ColorRgba{236u, 242u, 248u, 255u}, 1.0f,
                          item.is_selected ? ColorRgba{84u, 240u, 255u, 240u}
                                           : ColorRgba{88u, 108u, 132u, 200u}};
    draw_label_pill(backend, scratch,
                    Vec2f{item.world_pos.x, item.world_pos.y + item.bob_px - 34.0f}, style,
                    std::nullopt);
}

} // namespace sim::client
