#pragma once

#include "game_client/render/render_backend.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/core/sim_types.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sim {
class WildlifeStorage;
} // namespace sim

namespace sim::client {

/// Client-only interpolated position, facing, and walk bobbing state for one entity.
struct EntityVisualPose {
    Vec2f world_pos{0.0f, 0.0f};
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

/// Tracks client-side movement interpolation, facing, and deterministic display flavor
/// without modifying or storing UI state inside sim_core.
class VisualTracker final {
public:
    /// Clears all tracked entity poses (e.g., on world reseed).
    void reset() noexcept;

    /// Advances smooth tile-to-tile interpolation and updates facing directions.
    void update(const PersonStorage& people, const WildlifeStorage& wildlife, float dt_seconds,
                float tick_duration_seconds, bool snap_immediately);

    /// Returns the interpolated world position and facing pose for a live person.
    [[nodiscard]] EntityVisualPose person_pose(PersonId id, TileCoord fallback_tile) const noexcept;

    /// Returns the interpolated world position and facing pose for a live wildlife entity.
    [[nodiscard]] EntityVisualPose wildlife_pose(WildlifeId id,
                                                 TileCoord fallback_tile) const noexcept;

    /// Returns a deterministic first name for a PersonId + BiologicalSex (Option A Phase 0).
    [[nodiscard]] static std::string_view person_first_name(PersonId id,
                                                            BiologicalSex sex) noexcept;

    /// Formats "<Name> (#<index>)" into out without allocating once buffer capacity suffices.
    static void format_display_name(PersonId id, BiologicalSex sex, std::string& out);

    /// Returns deterministic skin/hair colors and hair style for sprites and portraits.
    [[nodiscard]] static PersonAppearance person_appearance(PersonId id,
                                                            BiologicalSex sex) noexcept;

private:
    struct TrackedMotion {
        std::uint32_t generation{0u};
        Vec2f start_world{0.0f, 0.0f};
        Vec2f target_world{0.0f, 0.0f};
        TileCoord last_tile{0, 0};
        float progress{1.0f};
        bool facing_right{true};
    };

    static void update_slot(std::vector<TrackedMotion>& slots, std::uint32_t index,
                            std::uint32_t generation, TileCoord tile, float dt_seconds,
                            float duration_seconds, bool snap_immediately);
    [[nodiscard]] static EntityVisualPose evaluate_slot(const std::vector<TrackedMotion>& slots,
                                                        std::uint32_t index,
                                                        std::uint32_t generation,
                                                        TileCoord fallback_tile) noexcept;

    std::vector<TrackedMotion> m_person_motion{};
    std::vector<TrackedMotion> m_wildlife_motion{};
};

} // namespace sim::client
