#pragma once

#include "game_client/render/render_backend.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace sim::client {

/// Raylib + rlImGui implementation of IRenderBackend for Phase 0.
class RaylibRenderBackend final : public IRenderBackend {
public:
    RaylibRenderBackend() = default;
    ~RaylibRenderBackend() override;

    RaylibRenderBackend(const RaylibRenderBackend&) = delete;
    RaylibRenderBackend& operator=(const RaylibRenderBackend&) = delete;
    RaylibRenderBackend(RaylibRenderBackend&&) = delete;
    RaylibRenderBackend& operator=(RaylibRenderBackend&&) = delete;

    [[nodiscard]] bool initialize(const WindowConfig& config) override;
    void shutdown() override;

    [[nodiscard]] bool should_close() const override;
    [[nodiscard]] float frame_delta_seconds() const override;
    [[nodiscard]] std::int32_t current_fps() const override;
    [[nodiscard]] std::int32_t screen_width() const override;
    [[nodiscard]] std::int32_t screen_height() const override;

    [[nodiscard]] InputState poll_input() const override;
    [[nodiscard]] bool is_key_down(KeyCode key) const override;
    [[nodiscard]] bool is_key_pressed(KeyCode key) const override;
    [[nodiscard]] bool is_mouse_down(MouseButtonCode button) const override;
    [[nodiscard]] bool is_mouse_pressed(MouseButtonCode button) const override;

    void begin_frame(ColorRgba clear_color) override;
    void begin_world_2d(const Camera2DState& camera) override;
    void end_world_2d() override;
    void begin_imgui() override;
    void end_imgui() override;
    void end_frame() override;

    [[nodiscard]] Vec2f screen_to_world(Vec2f screen_pos,
                                        const Camera2DState& camera) const override;
    [[nodiscard]] Vec2f world_to_screen(Vec2f world_pos,
                                        const Camera2DState& camera) const override;

    void draw_filled_diamond(Vec2f center, float half_w, float half_h, ColorRgba fill) override;
    void draw_diamond_outline(Vec2f center, float half_w, float half_h, float thickness,
                              ColorRgba stroke) override;
    void draw_filled_circle(Vec2f center, float radius, ColorRgba fill) override;
    void draw_circle_outline(Vec2f center, float radius, float thickness,
                             ColorRgba stroke) override;
    void draw_filled_rect(Rectf rect, ColorRgba fill) override;
    void draw_rect_outline(Rectf rect, float thickness, ColorRgba stroke) override;
    void draw_filled_triangle(Vec2f p1, Vec2f p2, Vec2f p3, ColorRgba fill) override;
    void draw_line(Vec2f start, Vec2f end, float thickness, ColorRgba stroke) override;
    void draw_text(std::string_view text, Vec2f pos, float font_size, ColorRgba color) override;

private:
    bool m_initialized{false};
    std::string m_text_scratch{};
};

} // namespace sim::client
