#include "game_client/render/visual_tracker.hpp"

#include "game_client/render/iso_projection.hpp"
#include "game_client/render/terrain_cache.hpp"
#include "sim_core/world/wildlife_storage.hpp"
#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace sim::client {

namespace {

constexpr float PI_F{3.14159265359f};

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

/// The lift the renderer gives this tile's top face; stored positions are always in bounds.
[[nodiscard]] float tile_lift_px(const WorldGrid& world, TileCoord tile) noexcept {
    if (!world.in_bounds(tile)) {
        return 0.0f;
    }
    return compute_visual_elev_px(world.biome(tile), world.elevation(tile));
}

[[nodiscard]] float lerp_f(float a, float b, float t) noexcept {
    return a + ((b - a) * t);
}

} // namespace

void VisualTracker::reset() noexcept {
    m_clock = 0.0;
    m_person_motion.clear();
    m_wildlife_motion.clear();
}

void VisualTracker::advance_clock(float dt_seconds) noexcept {
    m_clock += static_cast<double>(std::max(0.0f, dt_seconds));
}

void VisualTracker::sync(const WorldGrid& world, const PersonStorage& people,
                         const WildlifeStorage& wildlife, float tick_duration_seconds,
                         bool snap_immediately) {
    SyncTarget target{};
    target.clock = m_clock;
    target.duration_seconds = std::max(0.02f, tick_duration_seconds);
    target.snap_immediately = snap_immediately;

    const auto p_ids{people.ids()};
    const auto p_pos{people.positions()};
    for (std::size_t i{0u}; i < p_ids.size(); ++i) {
        if (!p_ids[i].is_valid()) {
            continue;
        }
        target.tile = p_pos[i];
        target.elev_px = tile_lift_px(world, p_pos[i]);
        sync_slot(m_person_motion, p_ids[i].index, p_ids[i].generation, target);
    }

    const auto w_ids{wildlife.ids()};
    const auto w_pos{wildlife.positions()};
    for (std::size_t i{0u}; i < w_ids.size(); ++i) {
        if (!w_ids[i].is_valid()) {
            continue;
        }
        target.tile = w_pos[i];
        target.elev_px = tile_lift_px(world, w_pos[i]);
        sync_slot(m_wildlife_motion, w_ids[i].index, w_ids[i].generation, target);
    }
}

float VisualTracker::progress_at(const TrackedMotion& slot, double clock) noexcept {
    if (slot.duration <= 0.0f) {
        return 1.0f;
    }
    const double t{(clock - slot.start_time) / static_cast<double>(slot.duration)};
    return static_cast<float>(std::clamp(t, 0.0, 1.0));
}

void VisualTracker::sync_slot(std::vector<TrackedMotion>& slots, std::uint32_t index,
                              std::uint32_t generation, const SyncTarget& target) {
    if (index >= slots.size()) {
        slots.resize(static_cast<std::size_t>(index) + 1u);
    }

    TrackedMotion& slot{slots[index]};
    const Vec2f target_w{tile_to_world(target.tile)};
    const auto settle{[&slot, &target, target_w]() noexcept {
        slot.start_world = target_w;
        slot.target_world = target_w;
        slot.start_elev = target.elev_px;
        slot.target_elev = target.elev_px;
        slot.duration = 0.0f;
    }};

    if (slot.generation != generation) {
        slot.generation = generation;
        slot.last_tile = target.tile;
        slot.facing_right = (index % 2u) == 0u;
        settle();
        return;
    }

    const std::int32_t dist{std::abs(target.tile.x - slot.last_tile.x) +
                            std::abs(target.tile.y - slot.last_tile.y)};
    slot.last_tile = target.tile;
    if (target.snap_immediately || dist > 3) {
        settle();
        return;
    }
    if (dist == 0) {
        // Same tile: keep any glide in flight, but land on the tile's current lift.
        slot.target_elev = target.elev_px;
        if (slot.duration <= 0.0f) {
            slot.start_elev = target.elev_px;
        }
        return;
    }

    retarget(slot, target, target_w);
}

void VisualTracker::retarget(TrackedMotion& slot, const SyncTarget& target,
                             Vec2f target_world) noexcept {
    // Start from where the entity is drawn now, so a glide never jumps.
    const float t{smoothstep_unit(progress_at(slot, target.clock))};
    const Vec2f current_w{lerp_f(slot.start_world.x, slot.target_world.x, t),
                          lerp_f(slot.start_world.y, slot.target_world.y, t)};
    if (const float dx_world{target_world.x - current_w.x}; std::abs(dx_world) > 0.25f) {
        slot.facing_right = dx_world > 0.0f;
    }
    slot.start_elev = lerp_f(slot.start_elev, slot.target_elev, t);
    slot.target_elev = target.elev_px;
    slot.start_world = current_w;
    slot.target_world = target_world;
    slot.start_time = target.clock;
    slot.duration = target.duration_seconds;
}

EntityVisualPose VisualTracker::evaluate_slot(const std::vector<TrackedMotion>& slots,
                                              std::uint32_t index, std::uint32_t generation,
                                              TileCoord fallback_tile, double clock) noexcept {
    if (index < slots.size() && slots[index].generation == generation) {
        const TrackedMotion& slot{slots[index]};
        const float progress{progress_at(slot, clock)};
        const float t{smoothstep_unit(progress)};
        const Vec2f pos{lerp_f(slot.start_world.x, slot.target_world.x, t),
                        lerp_f(slot.start_world.y, slot.target_world.y, t)};
        const float elev{lerp_f(slot.start_elev, slot.target_elev, t)};
        const bool moving{progress < 0.999f};
        const float bob{moving ? (-std::abs(std::sin(progress * PI_F)) * 2.2f) : 0.0f};
        return EntityVisualPose{pos, elev, bob, slot.facing_right, moving};
    }
    return EntityVisualPose{tile_to_world(fallback_tile), 0.0f, 0.0f, (index % 2u) == 0u, false};
}

EntityVisualPose VisualTracker::person_pose(PersonId id, TileCoord fallback_tile) const noexcept {
    if (!id.is_valid()) {
        return EntityVisualPose{tile_to_world(fallback_tile), 0.0f, 0.0f, true, false};
    }
    return evaluate_slot(m_person_motion, id.index, id.generation, fallback_tile, m_clock);
}

EntityVisualPose VisualTracker::wildlife_pose(WildlifeId id,
                                              TileCoord fallback_tile) const noexcept {
    if (!id.is_valid()) {
        return EntityVisualPose{tile_to_world(fallback_tile), 0.0f, 0.0f, true, false};
    }
    return evaluate_slot(m_wildlife_motion, id.index, id.generation, fallback_tile, m_clock);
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
