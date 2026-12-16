#pragma once

#include "game_client/render/render_backend.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/core/sim_types.hpp"

#include <cstdint>
#include <vector>

namespace sim {
class WildlifeStorage;
class WorldGrid;
} // namespace sim

namespace sim::client {

/// Client-only interpolated position, facing, and walk bobbing state for one entity.
struct EntityVisualPose {
    Vec2f world_pos{0.0f, 0.0f}; // ground position (tile plane), before the terrain lift
    float elevation_px{0.0f};    // terrain lift, interpolated with the glide (audit B25)
    float bob_offset_px{0.0f};
    bool facing_right{true};
    bool is_moving{false};
};

/// Deterministic client-only skin and hair appearance derived from PersonId and BiologicalSex.
struct PersonAppearance {
    ColorRgba skin{};
    ColorRgba skin_shadow{};
    ColorRgba hair{};
    std::uint8_t hair_style{0u};
};

/// Tracks client-side movement interpolation, facing, and deterministic visual appearance
/// without modifying or storing UI state inside sim_core. Per-entity work happens only in
/// sync(), once per sim tick; a frame costs advance_clock() plus one pose per drawn entity
/// (audit P2-S).
class VisualTracker final {
public:
    /// Clears all tracked entity poses (e.g., on world reseed).
    void reset() noexcept;

    /// Advances the animation clock by one frame. O(1): poses interpolate from it lazily.
    void advance_clock(float dt_seconds) noexcept;

    /// Starts a glide for every entity whose tile changed since the last sync. Call once after
    /// the sim tick advances, not every frame. With snap_immediately, everything jumps to its
    /// tile instead. The terrain lift (`compute_visual_elev_px`) glides with the position, so
    /// a step onto a hill climbs instead of jumping; a still entity takes its tile's current
    /// lift, so a painted biome lifts it at the next sync.
    void sync(const WorldGrid& world, const PersonStorage& people, const WildlifeStorage& wildlife,
              float tick_duration_seconds, bool snap_immediately);

    /// Returns the interpolated world position and facing pose for a live person. An entity
    /// that was never synced gets its fallback tile with no lift.
    [[nodiscard]] EntityVisualPose person_pose(PersonId id, TileCoord fallback_tile) const noexcept;

    /// Returns the interpolated world position and facing pose for a live wildlife entity.
    [[nodiscard]] EntityVisualPose wildlife_pose(WildlifeId id,
                                                 TileCoord fallback_tile) const noexcept;

    /// Returns deterministic skin/hair colors and hair style for sprites and portraits.
    [[nodiscard]] static PersonAppearance person_appearance(PersonId id,
                                                            BiologicalSex sex) noexcept;

private:
    struct TrackedMotion {
        std::uint32_t generation{0u};
        Vec2f start_world{0.0f, 0.0f};
        Vec2f target_world{0.0f, 0.0f};
        float start_elev{0.0f};
        float target_elev{0.0f};
        TileCoord last_tile{0, 0};
        double start_time{0.0};
        float duration{0.0f}; // 0: already at target_world
        bool facing_right{true};
    };

    [[nodiscard]] static float progress_at(const TrackedMotion& slot, double clock) noexcept;
    /// Where one sync moves a slot to: its tile, that tile's lift, and the glide settings.
    struct SyncTarget {
        TileCoord tile{0, 0};
        float elev_px{0.0f};
        double clock{0.0};
        float duration_seconds{0.0f};
        bool snap_immediately{false};
    };

    static void sync_slot(std::vector<TrackedMotion>& slots, std::uint32_t index,
                          std::uint32_t generation, const SyncTarget& target);
    /// Starts a glide to a new tile from the slot's current drawn position and lift.
    static void retarget(TrackedMotion& slot, const SyncTarget& target,
                         Vec2f target_world) noexcept;
    [[nodiscard]] static EntityVisualPose evaluate_slot(const std::vector<TrackedMotion>& slots,
                                                        std::uint32_t index,
                                                        std::uint32_t generation,
                                                        TileCoord fallback_tile,
                                                        double clock) noexcept;

    double m_clock{0.0};
    std::vector<TrackedMotion> m_person_motion{};
    std::vector<TrackedMotion> m_wildlife_motion{};
};

} // namespace sim::client
