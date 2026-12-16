#pragma once

#include <cstdint>
#include <string_view>

namespace sim::client {

/// Portable 8-bit RGBA color value independent of any rendering backend.
struct ColorRgba {
    std::uint8_t r{0u};
    std::uint8_t g{0u};
    std::uint8_t b{0u};
    std::uint8_t a{255u};
};

/// 2D floating-point coordinate or offset.
struct Vec2f {
    float x{0.0f};
    float y{0.0f};
};

/// Axis-aligned floating-point rectangle in world or screen space.
struct Rectf {
    float x{0.0f};
    float y{0.0f};
    float w{0.0f};
    float h{0.0f};
};

/// Platform-neutral keyboard codes used by camera and time controls.
enum class KeyCode : std::uint8_t {
    W = 0,
    A,
    S,
    D,
    Up,
    Down,
    Left,
    Right,
    Space,
    One,
    Two,
    Three,
    Four,
    Five,
    Escape,
    M,
    F1,
    F2,
    F3,
    F4
};

/// Platform-neutral mouse button codes.
enum class MouseButtonCode : std::uint8_t {
    Left = 0,
    Right,
    Middle
};

/// 2D camera state passed into the render backend for world-space transforms. The mapping is
/// fixed by sim::client::screen_to_world (iso_camera.hpp); begin_world_2d must match it.
struct Camera2DState {
    Vec2f target{0.0f, 0.0f};
    Vec2f offset{0.0f, 0.0f};
    float zoom{1.0f};
};

/// Per-frame mouse and UI-capture snapshot returned by IRenderBackend::poll_input().
struct InputState {
    Vec2f mouse_screen{0.0f, 0.0f};
    Vec2f mouse_delta{0.0f, 0.0f};
    float wheel_move{0.0f};
    bool imgui_captures_mouse{false};
    bool imgui_captures_keyboard{false};
};

/// Initial window configuration for initializing a render backend.
struct WindowConfig {
    std::int32_t width{1440};
    std::int32_t height{900};
    std::string_view title{"Anthropia — Phase 0 Observer"};
    std::int32_t target_fps{60};
};

/// Opaque backend handle for an offscreen 2D render target (e.g., baked terrain chunk).
struct RenderTargetHandle {
    std::uint32_t id{0u};

    [[nodiscard]] constexpr bool is_valid() const noexcept { return id != 0u; }
};

/// Opaque backend handle for an uploaded RGBA texture (e.g., minimap).
struct TextureHandle {
    std::uint32_t id{0u};

    [[nodiscard]] constexpr bool is_valid() const noexcept { return id != 0u; }
};

/// Thin abstraction boundary isolating windowing, input, 2D primitives, and Dear ImGui hooks
/// so Raylib can be swapped for SDL3 later without touching sim_core or UI panels.
class IRenderBackend {
public:
    virtual ~IRenderBackend() = default;

    /// Opens the window, graphics context, and ImGui backend.
    [[nodiscard]] virtual bool initialize(const WindowConfig& config) = 0;

    /// Tears down the ImGui backend and closes the window.
    virtual void shutdown() = 0;

    [[nodiscard]] virtual bool should_close() const = 0;
    [[nodiscard]] virtual float frame_delta_seconds() const = 0;
    [[nodiscard]] virtual std::int32_t current_fps() const = 0;
    [[nodiscard]] virtual std::int32_t screen_width() const = 0;
    [[nodiscard]] virtual std::int32_t screen_height() const = 0;

    [[nodiscard]] virtual InputState poll_input() const = 0;
    [[nodiscard]] virtual bool is_key_down(KeyCode key) const = 0;
    [[nodiscard]] virtual bool is_key_pressed(KeyCode key) const = 0;
    [[nodiscard]] virtual bool is_mouse_down(MouseButtonCode button) const = 0;
    [[nodiscard]] virtual bool is_mouse_pressed(MouseButtonCode button) const = 0;

    virtual void begin_frame(ColorRgba clear_color) = 0;
    virtual void begin_world_2d(const Camera2DState& camera) = 0;
    virtual void end_world_2d() = 0;
    virtual void begin_imgui() = 0;
    virtual void end_imgui() = 0;
    virtual void end_frame() = 0;

    virtual void draw_filled_diamond(Vec2f center, float half_w, float half_h,
                                     ColorRgba fill) = 0;
    virtual void draw_diamond_outline(Vec2f center, float half_w, float half_h, float thickness,
                                      ColorRgba stroke) = 0;
    virtual void draw_filled_circle(Vec2f center, float radius, ColorRgba fill) = 0;
    virtual void draw_circle_outline(Vec2f center, float radius, float thickness,
                                     ColorRgba stroke) = 0;
    virtual void draw_filled_rect(Rectf rect, ColorRgba fill) = 0;
    virtual void draw_rect_outline(Rectf rect, float thickness, ColorRgba stroke) = 0;
    virtual void draw_filled_triangle(Vec2f p1, Vec2f p2, Vec2f p3, ColorRgba fill) = 0;
    virtual void draw_filled_quad(Vec2f p1, Vec2f p2, Vec2f p3, Vec2f p4, ColorRgba fill) = 0;
    virtual void draw_filled_ellipse(Vec2f center, float rx, float ry, ColorRgba fill) = 0;
    virtual void draw_line(Vec2f start, Vec2f end, float thickness, ColorRgba stroke) = 0;
    virtual void draw_text(std::string_view text, Vec2f pos, float font_size,
                           ColorRgba color) = 0;
    [[nodiscard]] virtual float measure_text_width(std::string_view text,
                                                   float font_size) const = 0;

    [[nodiscard]] virtual RenderTargetHandle create_render_target(std::int32_t width,
                                                                  std::int32_t height) = 0;
    virtual void destroy_render_target(RenderTargetHandle target) = 0;
    /// Starts drawing world-space primitives into `target`: `world_origin` lands on texel (0, 0)
    /// and one world unit spans `texels_per_unit` texels (an integer scale for crisp bakes).
    virtual void begin_render_target(RenderTargetHandle target, Vec2f world_origin,
                                     std::int32_t texels_per_unit, ColorRgba clear_color) = 0;
    virtual void end_render_target() = 0;
    /// Draws the whole of `target` stretched over `world_rect`.
    virtual void draw_render_target(RenderTargetHandle target, Rectf world_rect) = 0;

    [[nodiscard]] virtual TextureHandle create_rgba_texture(std::int32_t width,
                                                            std::int32_t height,
                                                            const std::uint8_t* pixels_rgba) = 0;
    virtual void update_rgba_texture(TextureHandle texture, std::int32_t width,
                                     std::int32_t height, const std::uint8_t* pixels_rgba) = 0;
    virtual void destroy_texture(TextureHandle texture) = 0;
    [[nodiscard]] virtual std::uint64_t imgui_texture_id(TextureHandle texture) const = 0;
};

} // namespace sim::client
