#include "game_client/render/visual_tracker.hpp"

#include "game_client/render/iso_projection.hpp"
#include "sim_core/world/wildlife_storage.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

namespace sim::client {

namespace {

constexpr float PI_F{3.14159265359f};

constexpr std::array<std::string_view, 24> MALE_NAMES{{
    "Kael", "Tor", "Bram", "Dorian", "Rowan", "Orin", "Cael", "Alden",
    "Soren", "Garrick", "Fen", "Eryk", "Talon", "Corin", "Merek", "Vance",
    "Dain", "Lorn", "Beren", "Hakon", "Ronan", "Joren", "Theron", "Kieran"
}};

constexpr std::array<std::string_view, 24> FEMALE_NAMES{{
    "Mara", "Sera", "Lyra", "Talia", "Nera", "Kira", "Freya", "Mira",
    "Elara", "Yara", "Bryn", "Sylva", "Asha", "Daria", "Rhea", "Vesper",
    "Kaelen", "Nadia", "Faye", "Edda", "Lina", "Cora", "Iona", "Zara"
}};

constexpr std::array<ColorRgba, 5> SKIN_TONES{{
    ColorRgba{242u, 206u, 174u, 255u},
    ColorRgba{232u, 188u, 152u, 255u},
    ColorRgba{210u, 162u, 124u, 255u},
    ColorRgba{176u, 126u, 90u, 255u},
    ColorRgba{132u, 88u, 60u, 255u}
}};

constexpr std::array<ColorRgba, 6> HAIR_COLORS{{
    ColorRgba{44u, 34u, 30u, 255u},
    ColorRgba{78u, 52u, 36u, 255u},
    ColorRgba{128u, 76u, 42u, 255u},
    ColorRgba{182u, 144u, 78u, 255u},
    ColorRgba{96u, 44u, 34u, 255u},
    ColorRgba{64u, 68u, 78u, 255u}
}};

[[nodiscard]] std::uint32_t mix_hash(std::uint32_t val) noexcept {
    std::uint32_t h{val ^ 0x9E3779B9u};
    h ^= h >> 16u;
    h *= 0x85EBCA6Bu;
    h ^= h >> 13u;
    h *= 0xC2B2AE35u;
    h ^= h >> 16u;
    return h;
}

[[nodiscard]] ColorRgba darken_rgba(ColorRgba c, int amount) noexcept {
    const auto sub{[amount](std::uint8_t v) -> std::uint8_t {
        const int r{static_cast<int>(v) - amount};
        return static_cast<std::uint8_t>(r < 0 ? 0 : r);
    }};
    return ColorRgba{sub(c.r), sub(c.g), sub(c.b), c.a};
}

[[nodiscard]] float smoothstep_unit(float t) noexcept {
    const float c{clamp_unit(t)};
    return c * c * (3.0f - (2.0f * c));
}

} // namespace

void VisualTracker::reset() noexcept {
    m_person_motion.clear();
    m_wildlife_motion.clear();
}

void VisualTracker::update(const PersonStorage& people, const WildlifeStorage& wildlife,
                           float dt_seconds, float tick_duration_seconds, bool snap_immediately) {
    const float duration{std::max(0.02f, tick_duration_seconds)};

    const auto p_ids{people.ids()};
    const auto p_pos{people.positions()};
    for (std::size_t i{0u}; i < p_ids.size(); ++i) {
        if (!p_ids[i].is_valid()) {
            continue;
        }
        update_slot(m_person_motion, p_ids[i].index, p_ids[i].generation, p_pos[i], dt_seconds,
                    duration, snap_immediately);
    }

    const auto w_ids{wildlife.ids()};
    const auto w_pos{wildlife.positions()};
    for (std::size_t i{0u}; i < w_ids.size(); ++i) {
        if (!w_ids[i].is_valid()) {
            continue;
        }
        update_slot(m_wildlife_motion, w_ids[i].index, w_ids[i].generation, w_pos[i], dt_seconds,
                    duration, snap_immediately);
    }
}

void VisualTracker::update_slot(std::vector<TrackedMotion>& slots, std::uint32_t index,
                                std::uint32_t generation, TileCoord tile, float dt_seconds,
                                float duration_seconds, bool snap_immediately) {
    if (index >= slots.size()) {
        slots.resize(static_cast<std::size_t>(index) + 1u);
    }

    TrackedMotion& slot{slots[index]};
    const Vec2f target_w{tile_to_world(tile)};

    if (slot.generation != generation) {
        slot.generation = generation;
        slot.start_world = target_w;
        slot.target_world = target_w;
        slot.last_tile = tile;
        slot.progress = 1.0f;
        slot.facing_right = (index % 2u) == 0u;
        return;
    }

    if (tile != slot.last_tile) {
        const std::int32_t dist{
            std::abs(tile.x - slot.last_tile.x) + std::abs(tile.y - slot.last_tile.y)};
        if (snap_immediately || dist > 3) {
            slot.start_world = target_w;
            slot.target_world = target_w;
            slot.progress = 1.0f;
        } else {
            const float t{smoothstep_unit(slot.progress)};
            const Vec2f current_w{
                slot.start_world.x + (slot.target_world.x - slot.start_world.x) * t,
                slot.start_world.y + (slot.target_world.y - slot.start_world.y) * t
            };
            const float dx_world{target_w.x - current_w.x};
            if (std::abs(dx_world) > 0.25f) {
                slot.facing_right = dx_world > 0.0f;
            }
            slot.start_world = current_w;
            slot.target_world = target_w;
            slot.progress = 0.0f;
        }
        slot.last_tile = tile;
    }

    if (snap_immediately) {
        slot.start_world = target_w;
        slot.target_world = target_w;
        slot.progress = 1.0f;
    } else if (slot.progress < 1.0f) {
        slot.progress = std::min(1.0f, slot.progress + (dt_seconds / duration_seconds));
    }
}

EntityVisualPose VisualTracker::evaluate_slot(const std::vector<TrackedMotion>& slots,
                                              std::uint32_t index, std::uint32_t generation,
                                              TileCoord fallback_tile) noexcept {
    if (index < slots.size() && slots[index].generation == generation) {
        const TrackedMotion& slot{slots[index]};
        const float t{smoothstep_unit(slot.progress)};
        const Vec2f pos{
            slot.start_world.x + (slot.target_world.x - slot.start_world.x) * t,
            slot.start_world.y + (slot.target_world.y - slot.start_world.y) * t
        };
        const bool moving{slot.progress < 0.999f};
        const float bob{moving ? (-std::abs(std::sin(slot.progress * PI_F)) * 2.2f) : 0.0f};
        return EntityVisualPose{pos, bob, slot.facing_right, moving};
    }
    return EntityVisualPose{tile_to_world(fallback_tile), 0.0f, (index % 2u) == 0u, false};
}

EntityVisualPose VisualTracker::person_pose(PersonId id, TileCoord fallback_tile) const noexcept {
    if (!id.is_valid()) {
        return EntityVisualPose{tile_to_world(fallback_tile), 0.0f, true, false};
    }
    return evaluate_slot(m_person_motion, id.index, id.generation, fallback_tile);
}

EntityVisualPose VisualTracker::wildlife_pose(WildlifeId id,
                                              TileCoord fallback_tile) const noexcept {
    if (!id.is_valid()) {
        return EntityVisualPose{tile_to_world(fallback_tile), 0.0f, true, false};
    }
    return evaluate_slot(m_wildlife_motion, id.index, id.generation, fallback_tile);
}

std::string_view VisualTracker::person_first_name(PersonId id, BiologicalSex sex) noexcept {
    const std::uint32_t h{mix_hash(id.index + (id.generation * 17u))};
    if (sex == BiologicalSex::Female) {
        return FEMALE_NAMES[h % FEMALE_NAMES.size()];
    }
    return MALE_NAMES[h % MALE_NAMES.size()];
}

void VisualTracker::format_display_name(PersonId id, BiologicalSex sex, std::string& out) {
    const std::string_view first{person_first_name(id, sex)};
    char id_buf[24]{};
    std::snprintf(id_buf, sizeof(id_buf), " (#%u)", id.index);
    out.assign(first);
    out.append(id_buf);
}

PersonAppearance VisualTracker::person_appearance(PersonId id, BiologicalSex sex) noexcept {
    const std::uint32_t h{mix_hash(id.index ^ (id.generation * 31u))};
    const ColorRgba skin{SKIN_TONES[h % SKIN_TONES.size()]};
    const ColorRgba hair{HAIR_COLORS[(h >> 5u) % HAIR_COLORS.size()]};
    const std::uint8_t style_base{static_cast<std::uint8_t>((h >> 9u) % 4u)};
    const std::uint8_t hair_style{
        sex == BiologicalSex::Female ? static_cast<std::uint8_t>(style_base % 2u) : style_base};
    return PersonAppearance{skin, darken_rgba(skin, 28), hair, hair_style};
}

} // namespace sim::client
