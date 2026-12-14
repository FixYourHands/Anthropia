#include "game_client/render/raylib_render_backend.hpp"

#include <imgui.h>
#include <raylib.h>
#include <rlImGui.h>

#include <string>

namespace sim::client {

namespace {

[[nodiscard]] Color to_raylib_color(ColorRgba c) noexcept {
    return Color{c.r, c.g, c.b, c.a};
}

[[nodiscard]] Vector2 to_raylib_vec2(Vec2f v) noexcept {
    return Vector2{v.x, v.y};
}

[[nodiscard]] Camera2D to_raylib_camera(const Camera2DState& cam) noexcept {
    Camera2D out{};
    out.target = to_raylib_vec2(cam.target);
    out.offset = to_raylib_vec2(cam.offset);
    out.rotation = 0.0f;
    out.zoom = cam.zoom;
    return out;
}

[[nodiscard]] int to_raylib_key(KeyCode key) noexcept {
    switch (key) {
    case KeyCode::W:
        return KEY_W;
    case KeyCode::A:
        return KEY_A;
    case KeyCode::S:
        return KEY_S;
    case KeyCode::D:
        return KEY_D;
    case KeyCode::Up:
        return KEY_UP;
    case KeyCode::Down:
        return KEY_DOWN;
    case KeyCode::Left:
        return KEY_LEFT;
    case KeyCode::Right:
        return KEY_RIGHT;
    case KeyCode::Space:
        return KEY_SPACE;
    case KeyCode::One:
        return KEY_ONE;
    case KeyCode::Two:
        return KEY_TWO;
    case KeyCode::Three:
        return KEY_THREE;
    case KeyCode::Four:
        return KEY_FOUR;
    case KeyCode::Five:
        return KEY_FIVE;
    case KeyCode::Escape:
        return KEY_ESCAPE;
    }
    return KEY_NULL;
}

[[nodiscard]] int to_raylib_mouse(MouseButtonCode button) noexcept {
    switch (button) {
    case MouseButtonCode::Left:
        return MOUSE_BUTTON_LEFT;
    case MouseButtonCode::Right:
        return MOUSE_BUTTON_RIGHT;
    case MouseButtonCode::Middle:
        return MOUSE_BUTTON_MIDDLE;
    }
    return MOUSE_BUTTON_LEFT;
}

} // namespace

RaylibRenderBackend::~RaylibRenderBackend() {
    shutdown();
}

bool RaylibRenderBackend::initialize(const WindowConfig& config) {
    if (m_initialized) {
        return true;
    }
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    const std::string title_str{config.title};
    InitWindow(config.width, config.height, title_str.c_str());
    if (!IsWindowReady()) {
        return false;
    }
    SetExitKey(KEY_NULL);
    SetTargetFPS(config.target_fps);
    rlImGuiSetup(true);
    m_initialized = true;
    return true;
}

void RaylibRenderBackend::shutdown() {
    if (!m_initialized) {
        return;
    }
    rlImGuiShutdown();
    CloseWindow();
    m_initialized = false;
}

bool RaylibRenderBackend::should_close() const {
    return !m_initialized || WindowShouldClose();
}

float RaylibRenderBackend::frame_delta_seconds() const {
    return GetFrameTime();
}

std::int32_t RaylibRenderBackend::current_fps() const {
    return GetFPS();
}

std::int32_t RaylibRenderBackend::screen_width() const {
    return GetScreenWidth();
}

std::int32_t RaylibRenderBackend::screen_height() const {
    return GetScreenHeight();
}

InputState RaylibRenderBackend::poll_input() const {
    const Vector2 mouse{GetMousePosition()};
    const Vector2 delta{GetMouseDelta()};
    const ImGuiIO& io{ImGui::GetIO()};
    return InputState{
        Vec2f{mouse.x, mouse.y},
        Vec2f{delta.x, delta.y},
        GetMouseWheelMove(),
        io.WantCaptureMouse,
        io.WantCaptureKeyboard
    };
}

bool RaylibRenderBackend::is_key_down(KeyCode key) const {
    return IsKeyDown(to_raylib_key(key));
}

bool RaylibRenderBackend::is_key_pressed(KeyCode key) const {
    return IsKeyPressed(to_raylib_key(key));
}

bool RaylibRenderBackend::is_mouse_down(MouseButtonCode button) const {
    return IsMouseButtonDown(to_raylib_mouse(button));
}

bool RaylibRenderBackend::is_mouse_pressed(MouseButtonCode button) const {
    return IsMouseButtonPressed(to_raylib_mouse(button));
}

void RaylibRenderBackend::begin_frame(ColorRgba clear_color) {
    BeginDrawing();
    ClearBackground(to_raylib_color(clear_color));
}

void RaylibRenderBackend::begin_world_2d(const Camera2DState& camera) {
    BeginMode2D(to_raylib_camera(camera));
}

void RaylibRenderBackend::end_world_2d() {
    EndMode2D();
}

void RaylibRenderBackend::begin_imgui() {
    rlImGuiBegin();
}

void RaylibRenderBackend::end_imgui() {
    rlImGuiEnd();
}

void RaylibRenderBackend::end_frame() {
    EndDrawing();
}

Vec2f RaylibRenderBackend::screen_to_world(Vec2f screen_pos,
                                           const Camera2DState& camera) const {
    const Vector2 world{GetScreenToWorld2D(to_raylib_vec2(screen_pos), to_raylib_camera(camera))};
    return Vec2f{world.x, world.y};
}

Vec2f RaylibRenderBackend::world_to_screen(Vec2f world_pos,
                                           const Camera2DState& camera) const {
    const Vector2 screen{GetWorldToScreen2D(to_raylib_vec2(world_pos), to_raylib_camera(camera))};
    return Vec2f{screen.x, screen.y};
}

void RaylibRenderBackend::draw_filled_diamond(Vec2f center, float half_w, float half_h,
                                              ColorRgba fill) {
    const Vector2 top{center.x, center.y - half_h};
    const Vector2 right{center.x + half_w, center.y};
    const Vector2 bottom{center.x, center.y + half_h};
    const Vector2 left{center.x - half_w, center.y};
    const Color col{to_raylib_color(fill)};
    // Raylib DrawTriangle uses counter-clockwise winding in screen coordinates (Y-down).
    DrawTriangle(top, left, bottom, col);
    DrawTriangle(top, bottom, right, col);
}

void RaylibRenderBackend::draw_diamond_outline(Vec2f center, float half_w, float half_h,
                                               float thickness, ColorRgba stroke) {
    const Vector2 top{center.x, center.y - half_h};
    const Vector2 right{center.x + half_w, center.y};
    const Vector2 bottom{center.x, center.y + half_h};
    const Vector2 left{center.x - half_w, center.y};
    const Color col{to_raylib_color(stroke)};
    DrawLineEx(top, right, thickness, col);
    DrawLineEx(right, bottom, thickness, col);
    DrawLineEx(bottom, left, thickness, col);
    DrawLineEx(left, top, thickness, col);
}

void RaylibRenderBackend::draw_filled_circle(Vec2f center, float radius, ColorRgba fill) {
    DrawCircleV(to_raylib_vec2(center), radius, to_raylib_color(fill));
}

void RaylibRenderBackend::draw_circle_outline(Vec2f center, float radius, float thickness,
                                              ColorRgba stroke) {
    DrawRing(to_raylib_vec2(center), radius - thickness * 0.5f, radius + thickness * 0.5f, 0.0f,
             360.0f, 16, to_raylib_color(stroke));
}

void RaylibRenderBackend::draw_filled_rect(Rectf rect, ColorRgba fill) {
    DrawRectangleRec(Rectangle{rect.x, rect.y, rect.w, rect.h}, to_raylib_color(fill));
}

void RaylibRenderBackend::draw_rect_outline(Rectf rect, float thickness, ColorRgba stroke) {
    DrawRectangleLinesEx(Rectangle{rect.x, rect.y, rect.w, rect.h}, thickness,
                         to_raylib_color(stroke));
}

void RaylibRenderBackend::draw_filled_triangle(Vec2f p1, Vec2f p2, Vec2f p3, ColorRgba fill) {
    DrawTriangle(to_raylib_vec2(p1), to_raylib_vec2(p2), to_raylib_vec2(p3),
                 to_raylib_color(fill));
}

void RaylibRenderBackend::draw_line(Vec2f start, Vec2f end, float thickness, ColorRgba stroke) {
    DrawLineEx(to_raylib_vec2(start), to_raylib_vec2(end), thickness, to_raylib_color(stroke));
}

void RaylibRenderBackend::draw_text(std::string_view text, Vec2f pos, float font_size,
                                    ColorRgba color) {
    m_text_scratch.assign(text);
    const int size_px{static_cast<int>(font_size)};
    DrawText(m_text_scratch.c_str(), static_cast<int>(pos.x), static_cast<int>(pos.y), size_px,
             to_raylib_color(color));
}

} // namespace sim::client
