#include "game_client/render/iso_camera.hpp"

#include "game_client/render/iso_projection.hpp"
#include "sim_core/core/sim_types.hpp"

#include <cmath>

namespace sim::client {

void IsoCamera::center_on_tile(TileCoord tile, std::int32_t screen_w,
                               std::int32_t screen_h) noexcept {
    m_state.target = tile_to_world(tile);
    m_state.offset = Vec2f{
        static_cast<float>(screen_w) * 0.5f,
        static_cast<float>(screen_h) * 0.5f
    };
}

void IsoCamera::update(const IRenderBackend& backend, const InputState& input,
                       float dt_seconds) noexcept {
    m_state.offset = Vec2f{
        static_cast<float>(backend.screen_width()) * 0.5f,
        static_cast<float>(backend.screen_height()) * 0.5f
    };

    if (!input.imgui_captures_keyboard) {
        Vec2f move_dir{0.0f, 0.0f};
        if (backend.is_key_down(KeyCode::W) || backend.is_key_down(KeyCode::Up)) {
            move_dir.y -= 1.0f;
        }
        if (backend.is_key_down(KeyCode::S) || backend.is_key_down(KeyCode::Down)) {
            move_dir.y += 1.0f;
        }
        if (backend.is_key_down(KeyCode::A) || backend.is_key_down(KeyCode::Left)) {
            move_dir.x -= 1.0f;
        }
        if (backend.is_key_down(KeyCode::D) || backend.is_key_down(KeyCode::Right)) {
            move_dir.x += 1.0f;
        }
        if (move_dir.x != 0.0f || move_dir.y != 0.0f) {
            const float len{std::sqrt((move_dir.x * move_dir.x) + (move_dir.y * move_dir.y))};
            const float inv_zoom{1.0f / m_state.zoom};
            const float step{PAN_SPEED_PX_PER_SEC * dt_seconds * inv_zoom};
            m_state.target.x += (move_dir.x / len) * step;
            m_state.target.y += (move_dir.y / len) * step;
        }
    }

    if (!input.imgui_captures_mouse) {
        if (backend.is_mouse_down(MouseButtonCode::Middle) ||
            backend.is_mouse_down(MouseButtonCode::Right)) {
            m_state.target.x -= input.mouse_delta.x / m_state.zoom;
            m_state.target.y -= input.mouse_delta.y / m_state.zoom;
        }

        if (input.wheel_move != 0.0f) {
            const Vec2f world_before{backend.screen_to_world(input.mouse_screen, m_state)};
            const float factor{
                input.wheel_move > 0.0f ? ZOOM_STEP_FACTOR : (1.0f / ZOOM_STEP_FACTOR)};
            m_state.zoom = clamp_range(m_state.zoom * factor, MIN_ZOOM, MAX_ZOOM);
            const Vec2f world_after{backend.screen_to_world(input.mouse_screen, m_state)};
            m_state.target.x += (world_before.x - world_after.x);
            m_state.target.y += (world_before.y - world_after.y);
        }
    }
}

SemanticZoomTier IsoCamera::zoom_tier() const noexcept {
    if (m_state.zoom >= MICRO_THRESHOLD) {
        return SemanticZoomTier::Micro;
    }
    if (m_state.zoom >= MESO_THRESHOLD) {
        return SemanticZoomTier::Meso;
    }
    return SemanticZoomTier::Macro;
}

} // namespace sim::client
