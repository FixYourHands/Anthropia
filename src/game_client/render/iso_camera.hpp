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

/// Smooth 2D isometric camera controller supporting WASD/arrow pan, mouse drag, and cursor zoom.
class IsoCamera final {
public:
    static constexpr float MIN_ZOOM{0.22f};
    static constexpr float MAX_ZOOM{4.0f};
    static constexpr float PAN_SPEED_PX_PER_SEC{560.0f};
    static constexpr float ZOOM_STEP_FACTOR{1.15f};
    static constexpr float MICRO_THRESHOLD{1.10f};
    static constexpr float MESO_THRESHOLD{0.50f};

    IsoCamera() = default;

    /// Centers the camera on a specific tile coordinate.
    void center_on_tile(TileCoord tile, std::int32_t screen_w, std::int32_t screen_h) noexcept;

    /// Updates camera offset, panning, and zoom from current input and frame delta.
    void update(const IRenderBackend& backend, const InputState& input, float dt_seconds) noexcept;

    [[nodiscard]] const Camera2DState& state() const noexcept { return m_state; }
    [[nodiscard]] SemanticZoomTier zoom_tier() const noexcept;

private:
    Camera2DState m_state{Vec2f{0.0f, 0.0f}, Vec2f{720.0f, 450.0f}, 1.25f};
};

} // namespace sim::client
