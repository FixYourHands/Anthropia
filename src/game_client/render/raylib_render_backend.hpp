#pragma once

#include "game_client/render/render_backend.hpp"

#include <raylib.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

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
    void draw_filled_quad(Vec2f p1, Vec2f p2, Vec2f p3, Vec2f p4, ColorRgba fill) override;
    void draw_filled_ellipse(Vec2f center, float rx, float ry, ColorRgba fill) override;
    void draw_line(Vec2f start, Vec2f end, float thickness, ColorRgba stroke) override;
    void draw_text(std::string_view text, Vec2f pos, float font_size, ColorRgba color) override;
    [[nodiscard]] float measure_text_width(std::string_view text,
                                           float font_size) const override;

    [[nodiscard]] RenderTargetHandle create_render_target(std::int32_t width,
                                                          std::int32_t height) override;
    void destroy_render_target(RenderTargetHandle target) override;
    void begin_render_target(RenderTargetHandle target, Vec2f world_origin,
                             ColorRgba clear_color) override;
    void end_render_target() override;
    void draw_render_target(RenderTargetHandle target, Vec2f world_origin) override;

    [[nodiscard]] TextureHandle create_rgba_texture(std::int32_t width, std::int32_t height,
                                                    const std::uint8_t* pixels_rgba) override;
    void update_rgba_texture(TextureHandle texture, std::int32_t width, std::int32_t height,
                             const std::uint8_t* pixels_rgba) override;
    void destroy_texture(TextureHandle texture) override;
    [[nodiscard]] std::uint64_t imgui_texture_id(TextureHandle texture) const override;

private:
    struct RenderTargetSlot {
        RenderTexture2D rt{};
        bool active{false};
    };

    struct TextureSlot {
        Texture2D tex{};
        bool active{false};
    };

    bool m_initialized{false};
    mutable std::string m_text_scratch{};
    std::vector<RenderTargetSlot> m_render_targets{};
    std::vector<TextureSlot> m_textures{};
};

} // namespace sim::client
