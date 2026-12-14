#include "game_client/render/raylib_render_backend.hpp"

#include <imgui.h>
#include <raylib.h>
#include <rlImGui.h>

#include <array>
#include <cmath>
#include <cstring>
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
    case KeyCode::M:
        return KEY_M;
    case KeyCode::F1:
        return KEY_F1;
    case KeyCode::F2:
        return KEY_F2;
    case KeyCode::F3:
        return KEY_F3;
    case KeyCode::F4:
        return KEY_F4;
    }
    return KEY_NULL;
}

void draw_triangle_ccw(Vector2 a, Vector2 b, Vector2 c, Color color) noexcept {
    // Raylib culls clockwise triangles in Y-down screen space; enforce CCW winding.
    const float cross{((b.x - a.x) * (c.y - a.y)) - ((b.y - a.y) * (c.x - a.x))};
    if (cross > 0.0f) {
        DrawTriangle(a, c, b, color);
    } else {
        DrawTriangle(a, b, c, color);
    }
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
    for (RenderTargetSlot& slot : m_render_targets) {
        if (slot.active) {
            UnloadRenderTexture(slot.rt);
            slot.active = false;
        }
    }
    m_render_targets.clear();
    for (TextureSlot& slot : m_textures) {
        if (slot.active) {
            UnloadTexture(slot.tex);
            slot.active = false;
        }
    }
    m_textures.clear();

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
    draw_triangle_ccw(to_raylib_vec2(p1), to_raylib_vec2(p2), to_raylib_vec2(p3),
                      to_raylib_color(fill));
}

void RaylibRenderBackend::draw_filled_quad(Vec2f p1, Vec2f p2, Vec2f p3, Vec2f p4,
                                           ColorRgba fill) {
    const Vector2 v1{to_raylib_vec2(p1)};
    const Vector2 v2{to_raylib_vec2(p2)};
    const Vector2 v3{to_raylib_vec2(p3)};
    const Vector2 v4{to_raylib_vec2(p4)};
    const Color col{to_raylib_color(fill)};
    draw_triangle_ccw(v1, v2, v3, col);
    draw_triangle_ccw(v1, v3, v4, col);
}

void RaylibRenderBackend::draw_filled_ellipse(Vec2f center, float rx, float ry, ColorRgba fill) {
    static constexpr std::array<Vec2f, 8> UNIT_OCT{{
        Vec2f{1.0f, 0.0f},
        Vec2f{0.70710678f, 0.70710678f},
        Vec2f{0.0f, 1.0f},
        Vec2f{-0.70710678f, 0.70710678f},
        Vec2f{-1.0f, 0.0f},
        Vec2f{-0.70710678f, -0.70710678f},
        Vec2f{0.0f, -1.0f},
        Vec2f{0.70710678f, -0.70710678f}
    }};
    const Color col{to_raylib_color(fill)};
    const Vector2 c{to_raylib_vec2(center)};
    std::array<Vector2, 8> ring{};
    for (std::size_t i{0u}; i < UNIT_OCT.size(); ++i) {
        ring[i] = Vector2{center.x + (UNIT_OCT[i].x * rx), center.y + (UNIT_OCT[i].y * ry)};
    }
    for (std::size_t i{0u}; i < UNIT_OCT.size(); ++i) {
        const std::size_t next{(i + 1u) % UNIT_OCT.size()};
        draw_triangle_ccw(c, ring[next], ring[i], col);
    }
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

float RaylibRenderBackend::measure_text_width(std::string_view text, float font_size) const {
    m_text_scratch.assign(text);
    return static_cast<float>(MeasureText(m_text_scratch.c_str(), static_cast<int>(font_size)));
}

RenderTargetHandle RaylibRenderBackend::create_render_target(std::int32_t width,
                                                             std::int32_t height) {
    if (!m_initialized || width <= 0 || height <= 0) {
        return RenderTargetHandle{};
    }
    const RenderTexture2D rt{LoadRenderTexture(width, height)};
    if (rt.id == 0u) {
        return RenderTargetHandle{};
    }
    SetTextureFilter(rt.texture, TEXTURE_FILTER_BILINEAR);
    for (std::size_t i{0u}; i < m_render_targets.size(); ++i) {
        if (!m_render_targets[i].active) {
            m_render_targets[i] = RenderTargetSlot{rt, true};
            return RenderTargetHandle{static_cast<std::uint32_t>(i + 1u)};
        }
    }
    m_render_targets.push_back(RenderTargetSlot{rt, true});
    return RenderTargetHandle{static_cast<std::uint32_t>(m_render_targets.size())};
}

void RaylibRenderBackend::destroy_render_target(RenderTargetHandle target) {
    if (!target.is_valid()) {
        return;
    }
    const std::size_t idx{static_cast<std::size_t>(target.id - 1u)};
    if (idx < m_render_targets.size() && m_render_targets[idx].active) {
        UnloadRenderTexture(m_render_targets[idx].rt);
        m_render_targets[idx].active = false;
    }
}

void RaylibRenderBackend::begin_render_target(RenderTargetHandle target, Vec2f world_origin,
                                                ColorRgba clear_color) {
    if (!target.is_valid()) {
        return;
    }
    const std::size_t idx{static_cast<std::size_t>(target.id - 1u)};
    if (idx >= m_render_targets.size() || !m_render_targets[idx].active) {
        return;
    }
    BeginTextureMode(m_render_targets[idx].rt);
    ClearBackground(to_raylib_color(clear_color));
    Camera2D cam{};
    cam.target = to_raylib_vec2(world_origin);
    cam.offset = Vector2{0.0f, 0.0f};
    cam.rotation = 0.0f;
    cam.zoom = 1.0f;
    BeginMode2D(cam);
}

void RaylibRenderBackend::end_render_target() {
    EndMode2D();
    EndTextureMode();
}

void RaylibRenderBackend::draw_render_target(RenderTargetHandle target, Vec2f world_origin) {
    if (!target.is_valid()) {
        return;
    }
    const std::size_t idx{static_cast<std::size_t>(target.id - 1u)};
    if (idx >= m_render_targets.size() || !m_render_targets[idx].active) {
        return;
    }
    const Texture2D& tex{m_render_targets[idx].rt.texture};
    const float w{static_cast<float>(tex.width)};
    const float h{static_cast<float>(tex.height)};
    // OpenGL FBO textures are bottom-up, so negate source height to draw upright.
    DrawTexturePro(tex, Rectangle{0.0f, 0.0f, w, -h},
                   Rectangle{world_origin.x, world_origin.y, w, h}, Vector2{0.0f, 0.0f}, 0.0f,
                   WHITE);
}

TextureHandle RaylibRenderBackend::create_rgba_texture(std::int32_t width, std::int32_t height,
                                                       const std::uint8_t* pixels_rgba) {
    if (!m_initialized || width <= 0 || height <= 0 || pixels_rgba == nullptr) {
        return TextureHandle{};
    }
    Image img{GenImageColor(width, height, BLANK)};
    const std::size_t byte_count{
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u};
    std::memcpy(img.data, pixels_rgba, byte_count);
    const Texture2D tex{LoadTextureFromImage(img)};
    UnloadImage(img);
    if (tex.id == 0u) {
        return TextureHandle{};
    }
    SetTextureFilter(tex, TEXTURE_FILTER_POINT);
    for (std::size_t i{0u}; i < m_textures.size(); ++i) {
        if (!m_textures[i].active) {
            m_textures[i] = TextureSlot{tex, true};
            return TextureHandle{static_cast<std::uint32_t>(i + 1u)};
        }
    }
    m_textures.push_back(TextureSlot{tex, true});
    return TextureHandle{static_cast<std::uint32_t>(m_textures.size())};
}

void RaylibRenderBackend::update_rgba_texture(TextureHandle texture, std::int32_t width,
                                              std::int32_t height,
                                              const std::uint8_t* pixels_rgba) {
    if (!texture.is_valid() || pixels_rgba == nullptr) {
        return;
    }
    const std::size_t idx{static_cast<std::size_t>(texture.id - 1u)};
    if (idx < m_textures.size() && m_textures[idx].active &&
        m_textures[idx].tex.width == width && m_textures[idx].tex.height == height) {
        UpdateTexture(m_textures[idx].tex, pixels_rgba);
    }
}

void RaylibRenderBackend::destroy_texture(TextureHandle texture) {
    if (!texture.is_valid()) {
        return;
    }
    const std::size_t idx{static_cast<std::size_t>(texture.id - 1u)};
    if (idx < m_textures.size() && m_textures[idx].active) {
        UnloadTexture(m_textures[idx].tex);
        m_textures[idx].active = false;
    }
}

std::uint64_t RaylibRenderBackend::imgui_texture_id(TextureHandle texture) const {
    if (!texture.is_valid()) {
        return 0u;
    }
    const std::size_t idx{static_cast<std::size_t>(texture.id - 1u)};
    if (idx < m_textures.size() && m_textures[idx].active) {
        return static_cast<std::uint64_t>(m_textures[idx].tex.id);
    }
    return 0u;
}

} // namespace sim::client
