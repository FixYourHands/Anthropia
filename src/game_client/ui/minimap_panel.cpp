#include "game_client/ui/minimap_panel.hpp"

#include "game_client/render/iso_camera.hpp"
#include "game_client/render/iso_projection.hpp"
#include "game_client/render/render_palette.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/social/settlement_storage.hpp"
#include "sim_core/world/wildlife_storage.hpp"
#include "sim_core/world/world_grid.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace sim::client {

namespace {

[[nodiscard]] ColorRgba minimap_cell_color(const WorldGrid& world, TileCoord tile,
                                           MapMode mode) noexcept {
    const BiomeType biome{world.biome(tile)};
    if (mode == MapMode::Flora) {
        if (biome == BiomeType::Ocean || biome == BiomeType::River) {
            return ColorRgba{32u, 70u, 120u, 255u};
        }
        const float f{clamp_unit(world.flora(tile) / 0.85f)};
        return ColorRgba{
            static_cast<std::uint8_t>(48.0f + (24.0f * f)),
            static_cast<std::uint8_t>(52.0f + (158.0f * f)),
            static_cast<std::uint8_t>(46.0f + (58.0f * f)),
            255u
        };
    }
    if (mode == MapMode::Moisture) {
        if (biome == BiomeType::Ocean || biome == BiomeType::River) {
            return ColorRgba{42u, 134u, 206u, 255u};
        }
        const float m{world.moisture(tile)};
        return ColorRgba{
            static_cast<std::uint8_t>(184.0f - (126.0f * m)),
            static_cast<std::uint8_t>(120.0f + (68.0f * m)),
            static_cast<std::uint8_t>(64.0f + (152.0f * m)),
            255u
        };
    }
    return base_biome_color(biome);
}

void stamp_pixel(std::vector<std::uint8_t>& rgba, std::int32_t grid_res, std::int32_t world_w,
                 std::int32_t world_h, TileCoord pos, ColorRgba col) noexcept {
    const std::int32_t gx{std::clamp((pos.x * grid_res) / std::max(1, world_w), 0, grid_res - 1)};
    const std::int32_t gy{std::clamp((pos.y * grid_res) / std::max(1, world_h), 0, grid_res - 1)};
    const std::size_t idx{
        (static_cast<std::size_t>(gy) * static_cast<std::size_t>(grid_res) +
         static_cast<std::size_t>(gx)) *
        4u};
    rgba[idx + 0u] = col.r;
    rgba[idx + 1u] = col.g;
    rgba[idx + 2u] = col.b;
    rgba[idx + 3u] = col.a;
}

/// Where this frame's canvas sits, and the tile-to-canvas scale.
struct MinimapCanvas {
    ImVec2 p0{};
    ImVec2 p1{};
    ImVec2 size{};
    float inv_w{0.0f};
    float inv_h{0.0f};
};

constexpr ColorRgba TERRITORY_TINT{236u, 194u, 72u, 255u};

[[nodiscard]] std::size_t pixel_offset(std::int32_t gx, std::int32_t gy) noexcept {
    return (static_cast<std::size_t>(gy) * static_cast<std::size_t>(MinimapPanel::GRID_RES) +
            static_cast<std::size_t>(gx)) *
           4u;
}

/// Averages the RGB of one pixel with tint; alpha is kept.
void blend_pixel(std::vector<std::uint8_t>& rgba, std::size_t idx, ColorRgba tint) noexcept {
    const std::array<std::uint8_t, 3> channels{{tint.r, tint.g, tint.b}};
    for (std::size_t c{0u}; c < channels.size(); ++c) {
        rgba[idx + c] = static_cast<std::uint8_t>(
            (static_cast<unsigned>(rgba[idx + c]) + static_cast<unsigned>(channels[c])) / 2u);
    }
}

/// Centers the largest world-shaped canvas that fits the window's content region.
[[nodiscard]] MinimapCanvas place_canvas(const WorldGrid& world) {
    const ImVec2 avail{ImGui::GetContentRegionAvail()};
    const Vec2f size{
        MinimapPanel::fit_canvas_size(Vec2f{avail.x, avail.y}, world.width(), world.height())};
    const float offset_x{std::max(0.0f, (avail.x - size.x) * 0.5f)};
    const float offset_y{std::max(0.0f, (avail.y - size.y) * 0.5f)};
    if (offset_x > 0.0f || offset_y > 0.0f) {
        ImGui::SetCursorPos(
            ImVec2{ImGui::GetCursorPosX() + offset_x, ImGui::GetCursorPosY() + offset_y});
    }
    const ImVec2 p0{ImGui::GetCursorScreenPos()};
    return MinimapCanvas{p0, ImVec2{p0.x + size.x, p0.y + size.y}, ImVec2{size.x, size.y},
                         size.x / static_cast<float>(std::max(1, world.width())),
                         size.y / static_cast<float>(std::max(1, world.height()))};
}

void draw_canvas_image(const IRenderBackend& backend, TextureHandle texture,
                       const MinimapCanvas& canvas) {
    ImDrawList* dl{ImGui::GetWindowDrawList()};
    const std::uint64_t tex_id{backend.imgui_texture_id(texture)};
    if (tex_id != 0u) {
        dl->AddImage(static_cast<ImTextureID>(tex_id), canvas.p0, canvas.p1);
    } else {
        dl->AddRectFilled(canvas.p0, canvas.p1, IM_COL32(28, 36, 48, 255));
    }
}

/// O(1) highlight ring for the selected person.
void draw_selection_ring(const MinimapCanvas& canvas, const PersonStorage& people,
                         std::optional<PersonId> selected_person) {
    if (!selected_person.has_value()) {
        return;
    }
    const auto idx{people.dense_index(*selected_person)};
    if (!idx.has_value()) {
        return;
    }
    const TileCoord pos{people.positions()[*idx]};
    const ImVec2 pt{canvas.p0.x + (static_cast<float>(pos.x) * canvas.inv_w),
                    canvas.p0.y + (static_cast<float>(pos.y) * canvas.inv_h)};
    ImDrawList* dl{ImGui::GetWindowDrawList()};
    dl->AddCircleFilled(pt, 3.2f, IM_COL32(84, 242, 255, 255));
    dl->AddCircle(pt, 5.5f, IM_COL32(84, 242, 255, 230), 12, 1.5f);
}

/// The camera's screen corners projected onto the canvas, then the canvas border. The outline
/// is clipped to the canvas rather than clamped corner by corner, so a view partly off the
/// map keeps its shape (audit B25).
void draw_viewport_outline(const MinimapCanvas& canvas, const IRenderBackend& backend,
                           const IsoCamera& camera) {
    const Camera2DState& cam{camera.state()};
    const float sw{static_cast<float>(backend.screen_width())};
    const float sh{static_cast<float>(backend.screen_height())};
    const std::array<Vec2f, 4> corners_screen{{
        Vec2f{0.0f, 0.0f},
        Vec2f{sw, 0.0f},
        Vec2f{sw, sh},
        Vec2f{0.0f, sh}
    }};
    std::array<ImVec2, 4> corners_mini{};
    for (std::size_t i{0u}; i < 4u; ++i) {
        const Vec2f tile_f{world_to_tile_float(screen_to_world(corners_screen[i], cam))};
        corners_mini[i] = ImVec2{canvas.p0.x + (tile_f.x * canvas.inv_w),
                                 canvas.p0.y + (tile_f.y * canvas.inv_h)};
    }
    ImDrawList* dl{ImGui::GetWindowDrawList()};
    dl->PushClipRect(canvas.p0, canvas.p1, true);
    dl->AddPolyline(corners_mini.data(), 4, IM_COL32(255, 246, 178, 210), ImDrawFlags_Closed, 1.3f);
    dl->PopClipRect();
    dl->AddRect(canvas.p0, canvas.p1, IM_COL32(72, 92, 114, 255), 2.0f);
}

/// Click or drag on the canvas pans the camera to that tile.
void handle_canvas_drag(const MinimapCanvas& canvas, const WorldGrid& world,
                        const IRenderBackend& backend, IsoCamera& camera) {
    ImGui::InvisibleButton("MinimapCanvas", canvas.size);
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const ImVec2 mouse{ImGui::GetIO().MousePos};
        const float nx{std::clamp((mouse.x - canvas.p0.x) / canvas.size.x, 0.0f, 0.999f)};
        const float ny{std::clamp((mouse.y - canvas.p0.y) / canvas.size.y, 0.0f, 0.999f)};
        const TileCoord target{
            static_cast<std::int32_t>(nx * static_cast<float>(world.width())),
            static_cast<std::int32_t>(ny * static_cast<float>(world.height()))
        };
        camera.center_on_tile(target, backend.screen_width(), backend.screen_height());
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Click or drag to pan camera");
    }
}

} // namespace

Vec2f MinimapPanel::fit_canvas_size(Vec2f avail, std::int32_t world_w,
                                    std::int32_t world_h) noexcept {
    const float w{static_cast<float>(std::max(1, world_w))};
    const float h{static_cast<float>(std::max(1, world_h))};
    const float fit{std::min(avail.x / w, avail.y / h)};
    const float scale{std::max(MIN_CANVAS_PX / std::max(w, h), fit)};
    return Vec2f{w * scale, h * scale};
}

void MinimapPanel::invalidate() noexcept {
    m_dirty = true;
}

void MinimapPanel::destroy_resources(IRenderBackend& backend) {
    if (m_texture.is_valid()) {
        backend.destroy_texture(m_texture);
        m_texture = TextureHandle{};
    }
    m_terrain_pixels_rgba.clear();
    m_composite_pixels_rgba.clear();
    m_dirty = true;
}

void MinimapPanel::rebuild_terrain_cache(const WorldGrid& world, MapMode map_mode) {
    const std::size_t pixel_bytes{
        static_cast<std::size_t>(GRID_RES) * static_cast<std::size_t>(GRID_RES) * 4u};
    m_terrain_pixels_rgba.resize(pixel_bytes);

    const std::int32_t w{world.width()};
    const std::int32_t h{world.height()};
    for (std::int32_t gy{0}; gy < GRID_RES; ++gy) {
        const std::int32_t ty{std::min(h - 1, (gy * h) / GRID_RES)};
        for (std::int32_t gx{0}; gx < GRID_RES; ++gx) {
            const std::int32_t tx{std::min(w - 1, (gx * w) / GRID_RES)};
            const ColorRgba col{minimap_cell_color(world, TileCoord{tx, ty}, map_mode)};
            const std::size_t byte_idx{pixel_offset(gx, gy)};
            m_terrain_pixels_rgba[byte_idx + 0u] = col.r;
            m_terrain_pixels_rgba[byte_idx + 1u] = col.g;
            m_terrain_pixels_rgba[byte_idx + 2u] = col.b;
            m_terrain_pixels_rgba[byte_idx + 3u] = col.a;
        }
    }

    m_cached_world_w = w;
    m_cached_world_h = h;
    m_cached_mode = map_mode;
    m_dirty = false;
}

void MinimapPanel::upload_composite_texture(IRenderBackend& backend, const WorldGrid& world,
                                            const PersonStorage& people,
                                            const WildlifeStorage& wildlife,
                                            const SettlementStorage& settlements) {
    m_composite_pixels_rgba.resize(m_terrain_pixels_rgba.size());
    std::memcpy(m_composite_pixels_rgba.data(), m_terrain_pixels_rgba.data(),
                m_terrain_pixels_rgba.size());

    if (!settlements.empty()) {
        tint_territories(world);
    }
    stamp_entities(world, people, wildlife, settlements);

    if (!m_texture.is_valid()) {
        m_texture =
            backend.create_rgba_texture(GRID_RES, GRID_RES, m_composite_pixels_rgba.data());
    } else {
        backend.update_rgba_texture(m_texture, GRID_RES, GRID_RES, m_composite_pixels_rgba.data());
    }
}

void MinimapPanel::tint_territories(const WorldGrid& world) {
    const std::int32_t w{world.width()};
    const std::int32_t h{world.height()};
    for (std::int32_t gy{0}; gy < GRID_RES; ++gy) {
        const std::int32_t ty{std::min(h - 1, (gy * h) / GRID_RES)};
        for (std::int32_t gx{0}; gx < GRID_RES; ++gx) {
            const std::int32_t tx{std::min(w - 1, (gx * w) / GRID_RES)};
            if (world.settlement_owner(TileCoord{tx, ty}).is_valid()) {
                blend_pixel(m_composite_pixels_rgba, pixel_offset(gx, gy), TERRITORY_TINT);
            }
        }
    }
}

void MinimapPanel::stamp_entities(const WorldGrid& world, const PersonStorage& people,
                                  const WildlifeStorage& wildlife,
                                  const SettlementStorage& settlements) {
    const std::int32_t w{world.width()};
    const std::int32_t h{world.height()};

    const auto w_pos{wildlife.positions()};
    const auto w_kinds{wildlife.kinds()};
    for (std::size_t i{0u}; i < wildlife.size(); ++i) {
        const ColorRgba col{w_kinds[i] == WildlifeKind::Predator
                                ? ColorRgba{236u, 76u, 68u, 255u}
                                : ColorRgba{226u, 198u, 136u, 255u}};
        stamp_pixel(m_composite_pixels_rgba, GRID_RES, w, h, w_pos[i], col);
    }

    const auto p_pos{people.positions()};
    const auto p_flags{people.flags()};
    for (std::size_t i{0u}; i < people.size(); ++i) {
        const bool gripped{has_flag(p_flags[i], PersonFlag::InInferiorGrip)};
        const ColorRgba col{
            gripped ? ColorRgba{250u, 168u, 48u, 255u} : ColorRgba{244u, 248u, 252u, 255u}};
        stamp_pixel(m_composite_pixels_rgba, GRID_RES, w, h, p_pos[i], col);
    }

    for (const SettlementData& s : settlements.settlements()) {
        stamp_pixel(m_composite_pixels_rgba, GRID_RES, w, h, s.center_pos,
                    ColorRgba{252u, 214u, 78u, 255u});
        stamp_pixel(m_composite_pixels_rgba, GRID_RES, w, h,
                    TileCoord{std::min(w - 1, s.center_pos.x + 1), s.center_pos.y},
                    ColorRgba{252u, 214u, 78u, 255u});
    }
}

void MinimapPanel::refresh_texture(IRenderBackend& backend, const WorldGrid& world,
                                   const PersonStorage& people, const WildlifeStorage& wildlife,
                                   const SettlementStorage& settlements, MapMode map_mode,
                                   std::uint64_t sim_revision) {
    ++m_last_refresh_frame;
    const bool terrain_stale{m_dirty || m_cached_world_w != world.width() ||
                             m_cached_world_h != world.height() || m_cached_mode != map_mode ||
                             (m_last_refresh_frame % TERRAIN_REFRESH_FRAMES) == 0u};
    if (terrain_stale) {
        rebuild_terrain_cache(world, map_mode);
    }

    const bool sim_moved{sim_revision != m_stamped_revision};
    const bool interval_due{m_last_refresh_frame - m_last_stamp_frame >= ENTITY_REFRESH_FRAMES};
    const bool entities_stale{terrain_stale || !m_texture.is_valid() ||
                              (sim_moved && interval_due)};
    if (entities_stale) {
        upload_composite_texture(backend, world, people, wildlife, settlements);
        m_stamped_revision = sim_revision;
        m_last_stamp_frame = m_last_refresh_frame;
    }
}

void MinimapPanel::draw(IRenderBackend& backend, const WorldGrid& world,
                        const PersonStorage& people, const WildlifeStorage& wildlife,
                        const SettlementStorage& settlements, IsoCamera& camera, MapMode map_mode,
                        std::optional<PersonId> selected_person, std::uint64_t sim_revision,
                        bool& visible) {
    if (!visible) {
        return;
    }
    refresh_texture(backend, world, people, wildlife, settlements, map_mode, sim_revision);

    const ImGuiViewport* viewport{ImGui::GetMainViewport()};
    const ImVec2 def_size{CANVAS_SIZE_PX + 28.0f, CANVAS_SIZE_PX + 52.0f};
    const ImVec2 def_pos{viewport->WorkPos.x + 12.0f,
                         viewport->WorkPos.y + viewport->WorkSize.y - def_size.y - 12.0f};
    prepare_responsive_window(m_layout, def_pos, def_size, ImVec2{140.0f, 164.0f},
                              ImVec2{760.0f, 780.0f});

    const bool open{ImGui::Begin("World Minimap [M]", &visible)};
    record_responsive_window(m_layout);
    if (open) {
        const MinimapCanvas canvas{place_canvas(world)};
        draw_canvas_image(backend, m_texture, canvas);
        draw_selection_ring(canvas, people, selected_person);
        draw_viewport_outline(canvas, backend, camera);
        handle_canvas_drag(canvas, world, backend, camera);
    }
    ImGui::End();
}

} // namespace sim::client
