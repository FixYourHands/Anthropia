#pragma once

#include "game_client/render/render_backend.hpp"
#include "sim_core/core/sim_types.hpp"

#include <cstdint>

namespace sim::client {

/// Semantic zoom tiers matching Anthropia's Micro / Meso / Macro visual hierarchy.
enum class SemanticZoomTier : std::uint8_t {
    Micro = 0,
    Meso,
    Macro
};

/// Maps a screen pixel to world space: the view centre (offset) shows `target`, scaled by
/// `zoom`, with no rotation. Every backend's world pass must draw with this same mapping.
[[nodiscard]] constexpr Vec2f screen_to_world(Vec2f screen_pos,
                                              const Camera2DState& camera) noexcept {
    return Vec2f{camera.target.x + ((screen_pos.x - camera.offset.x) / camera.zoom),
                 camera.target.y + ((screen_pos.y - camera.offset.y) / camera.zoom)};
}

/// Inverse of screen_to_world.
[[nodiscard]] constexpr Vec2f world_to_screen(Vec2f world_pos,
                                              const Camera2DState& camera) noexcept {
    return Vec2f{camera.offset.x + ((world_pos.x - camera.target.x) * camera.zoom),
                 camera.offset.y + ((world_pos.y - camera.target.y) * camera.zoom)};
}

/// Smooth 2D isometric camera controller supporting WASD/arrow pan, mouse drag, and cursor zoom.
class IsoCamera final {
public:
    static constexpr float MIN_ZOOM{0.22f};
    static constexpr float MAX_ZOOM{4.0f};
    static constexpr float PAN_SPEED_PX_PER_SEC{560.0f};
    static constexpr float ZOOM_STEP_FACTOR{1.15f};
    static constexpr float MICRO_THRESHOLD{2.30f};
    static constexpr float MESO_THRESHOLD{0.50f};

    IsoCamera() = default;

    /// Centers the camera on a specific tile coordinate.
    void center_on_tile(TileCoord tile, std::int32_t screen_w, std::int32_t screen_h) noexcept;

    /// Updates camera offset, panning, and zoom from current input and frame delta.
    void update(const IRenderBackend& backend, const InputState& input, float dt_seconds) noexcept;

    [[nodiscard]] const Camera2DState& state() const noexcept { return m_state; }
    [[nodiscard]] SemanticZoomTier zoom_tier() const noexcept;

private:
    Camera2DState m_state{Vec2f{0.0f, 0.0f}, Vec2f{720.0f, 450.0f}, 2.35f};
};

} // namespace sim::client
