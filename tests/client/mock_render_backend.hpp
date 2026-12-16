#pragma once

#include "game_client/render/render_backend.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace sim::client::test {

/// Headless IRenderBackend that draws nothing and counts render-target work. By default it
/// reports a screen far larger than any world, so a camera whose offset is half that screen
/// shows every chunk; follow_camera(true) reports a 1440x900 screen, or the size given to
/// set_screen_size.
class MockRenderBackend final : public IRenderBackend {
public:
    static constexpr std::int32_t WHOLE_VIEW_SCREEN{1 << 24};
    static constexpr std::int32_t SCREEN_W{1440};
    static constexpr std::int32_t SCREEN_H{900};

    [[nodiscard]] std::size_t bakes() const noexcept { return m_bakes; }
    [[nodiscard]] std::size_t live_targets() const noexcept { return m_live_targets; }
    [[nodiscard]] std::size_t peak_live_targets() const noexcept { return m_peak_live_targets; }
    [[nodiscard]] std::size_t targets_created() const noexcept { return m_targets_created; }
    /// Texels held by live render targets.
    [[nodiscard]] std::size_t live_texels() const noexcept { return m_live_texels; }
    [[nodiscard]] std::int32_t last_target_width() const noexcept { return m_last_target_w; }
    [[nodiscard]] std::int32_t last_target_height() const noexcept { return m_last_target_h; }
    /// texels_per_unit of the last begin_render_target.
    [[nodiscard]] std::int32_t last_bake_scale() const noexcept { return m_last_bake_scale; }
    /// draw_render_target calls since reset_counters, and the world box of the last one.
    [[nodiscard]] std::size_t target_draws() const noexcept { return m_target_draws; }
    [[nodiscard]] Rectf last_draw_rect() const noexcept { return m_last_draw_rect; }
    /// Shape and line draw calls (every draw_* but text and render targets) since
    /// reset_counters, and draw_text calls.
    [[nodiscard]] std::size_t shape_draws() const noexcept { return m_shape_draws; }
    [[nodiscard]] std::size_t text_draws() const noexcept { return m_text_draws; }
    void reset_counters() noexcept {
        m_bakes = 0u;
        m_target_draws = 0u;
        m_shape_draws = 0u;
        m_text_draws = 0u;
    }
    void follow_camera(bool enabled) noexcept { m_follow_camera = enabled; }
    /// Follows the camera with a screen of the given size.
    void set_screen_size(std::int32_t width, std::int32_t height) noexcept {
        m_follow_camera = true;
        m_screen_w = width;
        m_screen_h = height;
    }

    [[nodiscard]] bool initialize(const WindowConfig& /*config*/) override { return true; }
    void shutdown() override {}

    [[nodiscard]] bool should_close() const override { return false; }
    [[nodiscard]] float frame_delta_seconds() const override { return 1.0f / 60.0f; }
    [[nodiscard]] std::int32_t current_fps() const override { return 60; }
    [[nodiscard]] std::int32_t screen_width() const override {
        return m_follow_camera ? m_screen_w : WHOLE_VIEW_SCREEN;
    }
    [[nodiscard]] std::int32_t screen_height() const override {
        return m_follow_camera ? m_screen_h : WHOLE_VIEW_SCREEN;
    }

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

    void draw_filled_diamond(Vec2f /*c*/, float /*hw*/, float /*hh*/, ColorRgba /*f*/) override {
        ++m_shape_draws;
    }
    void draw_diamond_outline(Vec2f /*c*/, float /*hw*/, float /*hh*/, float /*t*/,
                              ColorRgba /*s*/) override {
        ++m_shape_draws;
    }
    void draw_filled_circle(Vec2f /*c*/, float /*r*/, ColorRgba /*f*/) override {
        ++m_shape_draws;
    }
    void draw_circle_outline(Vec2f /*c*/, float /*r*/, float /*t*/, ColorRgba /*s*/) override {
        ++m_shape_draws;
    }
    void draw_filled_rect(Rectf /*rect*/, ColorRgba /*f*/) override { ++m_shape_draws; }
    void draw_rect_outline(Rectf /*rect*/, float /*t*/, ColorRgba /*s*/) override {
        ++m_shape_draws;
    }
    void draw_filled_triangle(Vec2f /*a*/, Vec2f /*b*/, Vec2f /*c*/, ColorRgba /*f*/) override {
        ++m_shape_draws;
    }
    void draw_filled_quad(Vec2f /*a*/, Vec2f /*b*/, Vec2f /*c*/, Vec2f /*d*/,
                          ColorRgba /*f*/) override {
        ++m_shape_draws;
    }
    void draw_filled_ellipse(Vec2f /*c*/, float /*rx*/, float /*ry*/, ColorRgba /*f*/) override {
        ++m_shape_draws;
    }
    void draw_line(Vec2f /*a*/, Vec2f /*b*/, float /*t*/, ColorRgba /*s*/) override {
        ++m_shape_draws;
    }
    void draw_text(std::string_view /*text*/, Vec2f /*pos*/, float /*size*/,
                   ColorRgba /*color*/) override {
        ++m_text_draws;
    }
    [[nodiscard]] float measure_text_width(std::string_view text,
                                           float font_size) const override {
        return static_cast<float>(text.size()) * font_size * 0.5f;
    }

    [[nodiscard]] RenderTargetHandle create_render_target(std::int32_t width,
                                                          std::int32_t height) override {
        ++m_live_targets;
        ++m_targets_created;
        if (m_live_targets > m_peak_live_targets) {
            m_peak_live_targets = m_live_targets;
        }
        m_last_target_w = width;
        m_last_target_h = height;
        const std::size_t texels{static_cast<std::size_t>(width) *
                                 static_cast<std::size_t>(height)};
        m_live_texels += texels;
        m_target_texels.push_back(texels);
        return RenderTargetHandle{++m_next_id};
    }
    void destroy_render_target(RenderTargetHandle target) override {
        if (target.is_valid() && m_live_targets > 0u) {
            --m_live_targets;
        }
        if (target.is_valid() && target.id <= m_target_texels.size()) {
            std::size_t& texels{m_target_texels[target.id - 1u]};
            m_live_texels -= texels;
            texels = 0u;
        }
    }
    void begin_render_target(RenderTargetHandle /*target*/, Vec2f /*origin*/,
                             std::int32_t texels_per_unit, ColorRgba /*clear*/) override {
        ++m_bakes;
        m_last_bake_scale = texels_per_unit;
    }
    void end_render_target() override {}
    void draw_render_target(RenderTargetHandle /*target*/, Rectf world_rect) override {
        ++m_target_draws;
        m_last_draw_rect = world_rect;
    }

    [[nodiscard]] TextureHandle create_rgba_texture(std::int32_t /*w*/, std::int32_t /*h*/,
                                                    const std::uint8_t* /*px*/) override {
        m_target_texels.push_back(0u); // keeps ids and m_target_texels in step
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
    std::size_t m_live_texels{0u};
    std::vector<std::size_t> m_target_texels{}; // by handle id - 1; 0 once destroyed
    std::size_t m_target_draws{0u};
    std::size_t m_shape_draws{0u};
    std::size_t m_text_draws{0u};
    Rectf m_last_draw_rect{};
    std::int32_t m_last_target_w{0};
    std::int32_t m_last_target_h{0};
    std::int32_t m_last_bake_scale{0};
    std::int32_t m_screen_w{SCREEN_W};
    std::int32_t m_screen_h{SCREEN_H};
    bool m_follow_camera{false};
};

} // namespace sim::client::test
