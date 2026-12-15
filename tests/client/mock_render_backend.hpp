#pragma once

#include "game_client/render/render_backend.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace sim::client::test {

/// Headless IRenderBackend that draws nothing and counts render-target work. By default its
/// view covers the whole world, so every chunk counts as visible; follow_camera(true) switches
/// to Raylib's Camera2D mapping (no rotation), so the view moves with the camera.
class MockRenderBackend final : public IRenderBackend {
public:
    static constexpr float VIEW_EXTENT{1.0e7f};
    static constexpr std::int32_t SCREEN_W{1440};
    static constexpr std::int32_t SCREEN_H{900};

    [[nodiscard]] std::size_t bakes() const noexcept { return m_bakes; }
    [[nodiscard]] std::size_t live_targets() const noexcept { return m_live_targets; }
    [[nodiscard]] std::size_t peak_live_targets() const noexcept { return m_peak_live_targets; }
    [[nodiscard]] std::size_t targets_created() const noexcept { return m_targets_created; }
    void reset_counters() noexcept { m_bakes = 0u; }
    void follow_camera(bool enabled) noexcept { m_follow_camera = enabled; }

    [[nodiscard]] bool initialize(const WindowConfig& /*config*/) override { return true; }
    void shutdown() override {}

    [[nodiscard]] bool should_close() const override { return false; }
    [[nodiscard]] float frame_delta_seconds() const override { return 1.0f / 60.0f; }
    [[nodiscard]] std::int32_t current_fps() const override { return 60; }
    [[nodiscard]] std::int32_t screen_width() const override { return SCREEN_W; }
    [[nodiscard]] std::int32_t screen_height() const override { return SCREEN_H; }

    [[nodiscard]] InputState poll_input() const override { return InputState{}; }
    [[nodiscard]] bool is_key_down(KeyCode /*key*/) const override { return false; }
    [[nodiscard]] bool is_key_pressed(KeyCode /*key*/) const override { return false; }
    [[nodiscard]] bool is_mouse_down(MouseButtonCode /*button*/) const override { return false; }
    [[nodiscard]] bool is_mouse_pressed(MouseButtonCode /*button*/) const override {
        return false;
    }

    void begin_frame(ColorRgba /*clear_color*/) override {}
    void begin_world_2d(const Camera2DState& /*camera*/) override {}
    void end_world_2d() override {}
    void begin_imgui() override {}
    void end_imgui() override {}
    void end_frame() override {}

    /// Without follow_camera, maps the screen corners far outside any world, so the whole map
    /// is in view.
    [[nodiscard]] Vec2f screen_to_world(Vec2f screen_pos,
                                        const Camera2DState& camera) const override {
        if (m_follow_camera) {
            return Vec2f{camera.target.x + ((screen_pos.x - camera.offset.x) / camera.zoom),
                         camera.target.y + ((screen_pos.y - camera.offset.y) / camera.zoom)};
        }
        return Vec2f{screen_pos.x <= 0.0f ? -VIEW_EXTENT : VIEW_EXTENT,
                     screen_pos.y <= 0.0f ? -VIEW_EXTENT : VIEW_EXTENT};
    }
    [[nodiscard]] Vec2f world_to_screen(Vec2f world_pos,
                                        const Camera2DState& /*camera*/) const override {
        return world_pos;
    }

    void draw_filled_diamond(Vec2f /*c*/, float /*hw*/, float /*hh*/, ColorRgba /*f*/) override {}
    void draw_diamond_outline(Vec2f /*c*/, float /*hw*/, float /*hh*/, float /*t*/,
                              ColorRgba /*s*/) override {}
    void draw_filled_circle(Vec2f /*c*/, float /*r*/, ColorRgba /*f*/) override {}
    void draw_circle_outline(Vec2f /*c*/, float /*r*/, float /*t*/, ColorRgba /*s*/) override {}
    void draw_filled_rect(Rectf /*rect*/, ColorRgba /*f*/) override {}
    void draw_rect_outline(Rectf /*rect*/, float /*t*/, ColorRgba /*s*/) override {}
    void draw_filled_triangle(Vec2f /*a*/, Vec2f /*b*/, Vec2f /*c*/, ColorRgba /*f*/) override {}
    void draw_filled_quad(Vec2f /*a*/, Vec2f /*b*/, Vec2f /*c*/, Vec2f /*d*/,
                          ColorRgba /*f*/) override {}
    void draw_filled_ellipse(Vec2f /*c*/, float /*rx*/, float /*ry*/, ColorRgba /*f*/) override {}
    void draw_line(Vec2f /*a*/, Vec2f /*b*/, float /*t*/, ColorRgba /*s*/) override {}
    void draw_text(std::string_view /*text*/, Vec2f /*pos*/, float /*size*/,
                   ColorRgba /*color*/) override {}
    [[nodiscard]] float measure_text_width(std::string_view text,
                                           float font_size) const override {
        return static_cast<float>(text.size()) * font_size * 0.5f;
    }

    [[nodiscard]] RenderTargetHandle create_render_target(std::int32_t /*width*/,
                                                          std::int32_t /*height*/) override {
        ++m_live_targets;
        ++m_targets_created;
        if (m_live_targets > m_peak_live_targets) {
            m_peak_live_targets = m_live_targets;
        }
        return RenderTargetHandle{++m_next_id};
    }
    void destroy_render_target(RenderTargetHandle target) override {
        if (target.is_valid() && m_live_targets > 0u) {
            --m_live_targets;
        }
    }
    void begin_render_target(RenderTargetHandle /*target*/, Vec2f /*origin*/,
                             ColorRgba /*clear*/) override {
        ++m_bakes;
    }
    void end_render_target() override {}
    void draw_render_target(RenderTargetHandle /*target*/, Vec2f /*origin*/) override {}

    [[nodiscard]] TextureHandle create_rgba_texture(std::int32_t /*w*/, std::int32_t /*h*/,
                                                    const std::uint8_t* /*px*/) override {
        return TextureHandle{++m_next_id};
    }
    void update_rgba_texture(TextureHandle /*tex*/, std::int32_t /*w*/, std::int32_t /*h*/,
                             const std::uint8_t* /*px*/) override {}
    void destroy_texture(TextureHandle /*tex*/) override {}
    [[nodiscard]] std::uint64_t imgui_texture_id(TextureHandle texture) const override {
        return texture.id;
    }

private:
    std::uint32_t m_next_id{0u};
    std::size_t m_bakes{0u};
    std::size_t m_live_targets{0u};
    std::size_t m_peak_live_targets{0u};
    std::size_t m_targets_created{0u};
    bool m_follow_camera{false};
};

} // namespace sim::client::test
