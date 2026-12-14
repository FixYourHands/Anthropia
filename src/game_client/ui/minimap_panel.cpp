#include "game_client/ui/minimap_panel.hpp"

#include "game_client/render/iso_camera.hpp"
#include "game_client/render/iso_projection.hpp"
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

[[nodiscard]] ColorRgba minimap_biome_color(BiomeType biome) noexcept {
    switch (biome) {
    case BiomeType::Ocean:
        return ColorRgba{34u, 78u, 134u, 255u};
    case BiomeType::River:
        return ColorRgba{62u, 144u, 202u, 255u};
    case BiomeType::Grassland:
        return ColorRgba{98u, 158u, 78u, 255u};
    case BiomeType::Forest:
        return ColorRgba{52u, 108u, 56u, 255u};
    case BiomeType::Savanna:
        return ColorRgba{160u, 154u, 80u, 255u};
    case BiomeType::Desert:
        return ColorRgba{200u, 174u, 114u, 255u};
    case BiomeType::Mountain:
        return ColorRgba{130u, 128u, 136u, 255u};
    case BiomeType::Tundra:
        return ColorRgba{186u, 200u, 208u, 255u};
    case BiomeType::Count:
        break;
    }
    return ColorRgba{100u, 100u, 100u, 255u};
}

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
    return minimap_biome_color(biome);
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

} // namespace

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
            const std::size_t byte_idx{
                (static_cast<std::size_t>(gy) * static_cast<std::size_t>(GRID_RES) +
                 static_cast<std::size_t>(gx)) *
                4u};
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

    const std::int32_t w{world.width()};
    const std::int32_t h{world.height()};

    if (!settlements.empty()) {
        for (std::int32_t gy{0}; gy < GRID_RES; ++gy) {
            const std::int32_t ty{std::min(h - 1, (gy * h) / GRID_RES)};
            for (std::int32_t gx{0}; gx < GRID_RES; ++gx) {
                const std::int32_t tx{std::min(w - 1, (gx * w) / GRID_RES)};
                if (world.settlement_owner(TileCoord{tx, ty}).is_valid()) {
                    const std::size_t idx{
                        (static_cast<std::size_t>(gy) * static_cast<std::size_t>(GRID_RES) +
                         static_cast<std::size_t>(gx)) *
                        4u};
                    m_composite_pixels_rgba[idx + 0u] = static_cast<std::uint8_t>(
                        (static_cast<std::uint16_t>(m_composite_pixels_rgba[idx + 0u]) + 236u) / 2u);
                    m_composite_pixels_rgba[idx + 1u] = static_cast<std::uint8_t>(
                        (static_cast<std::uint16_t>(m_composite_pixels_rgba[idx + 1u]) + 194u) / 2u);
                    m_composite_pixels_rgba[idx + 2u] = static_cast<std::uint8_t>(
                        (static_cast<std::uint16_t>(m_composite_pixels_rgba[idx + 2u]) + 72u) / 2u);
                }
            }
        }
    }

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

    if (!m_texture.is_valid()) {
        m_texture =
            backend.create_rgba_texture(GRID_RES, GRID_RES, m_composite_pixels_rgba.data());
    } else {
        backend.update_rgba_texture(m_texture, GRID_RES, GRID_RES, m_composite_pixels_rgba.data());
    }
    m_cached_pop_count = people.size();
    m_cached_wildlife_count = wildlife.size();
    m_cached_settlement_count = settlements.size();
}

void MinimapPanel::draw(IRenderBackend& backend, const WorldGrid& world,
                        const PersonStorage& people, const WildlifeStorage& wildlife,
                        const SettlementStorage& settlements, IsoCamera& camera, MapMode map_mode,
                        std::optional<PersonId> selected_person, bool& visible) {
    if (!visible) {
        return;
    }

    ++m_last_refresh_frame;
    const bool terrain_stale{m_dirty || m_cached_world_w != world.width() ||
                             m_cached_world_h != world.height() || m_cached_mode != map_mode ||
                             (m_last_refresh_frame % TERRAIN_REFRESH_FRAMES) == 0u};
    if (terrain_stale) {
        rebuild_terrain_cache(world, map_mode);
    }

    const bool entities_stale{terrain_stale || !m_texture.is_valid() ||
                              m_cached_pop_count != people.size() ||
                              m_cached_wildlife_count != wildlife.size() ||
                              m_cached_settlement_count != settlements.size() ||
                              (m_last_refresh_frame % ENTITY_REFRESH_FRAMES) == 0u};
    if (entities_stale) {
        upload_composite_texture(backend, world, people, wildlife, settlements);
    }

    const ImGuiViewport* viewport{ImGui::GetMainViewport()};
    const ImVec2 def_size{CANVAS_SIZE_PX + 28.0f, CANVAS_SIZE_PX + 52.0f};
    const ImVec2 def_pos{viewport->WorkPos.x + 12.0f,
                         viewport->WorkPos.y + viewport->WorkSize.y - def_size.y - 12.0f};
    prepare_responsive_window(m_layout, def_pos, def_size, ImVec2{140.0f, 164.0f},
                              ImVec2{760.0f, 780.0f});

    const bool open{ImGui::Begin("World Minimap [M]", &visible)};
    record_responsive_window(m_layout);
    if (!open) {
        ImGui::End();
        return;
    }

    const ImVec2 avail{ImGui::GetContentRegionAvail()};
    const float canvas_sz{std::max(96.0f, std::min(avail.x, avail.y))};
    const float offset_x{std::max(0.0f, (avail.x - canvas_sz) * 0.5f)};
    const float offset_y{std::max(0.0f, (avail.y - canvas_sz) * 0.5f)};
    if (offset_x > 0.0f || offset_y > 0.0f) {
        ImGui::SetCursorPos(
            ImVec2{ImGui::GetCursorPosX() + offset_x, ImGui::GetCursorPosY() + offset_y});
    }

    const ImVec2 p0{ImGui::GetCursorScreenPos()};
    const ImVec2 p1{p0.x + canvas_sz, p0.y + canvas_sz};
    ImDrawList* dl{ImGui::GetWindowDrawList()};

    const std::uint64_t tex_id{backend.imgui_texture_id(m_texture)};
    if (tex_id != 0u) {
        dl->AddImage(static_cast<ImTextureID>(tex_id), p0, p1);
    } else {
        dl->AddRectFilled(p0, p1, IM_COL32(28, 36, 48, 255));
    }

    const float inv_w{canvas_sz / static_cast<float>(std::max(1, world.width()))};
    const float inv_h{canvas_sz / static_cast<float>(std::max(1, world.height()))};

    // O(1) highlight ring for selected person
    if (selected_person.has_value()) {
        if (const auto idx{people.dense_index(*selected_person)}; idx.has_value()) {
            const TileCoord pos{people.positions()[*idx]};
            const ImVec2 pt{p0.x + (static_cast<float>(pos.x) * inv_w),
                            p0.y + (static_cast<float>(pos.y) * inv_h)};
            dl->AddCircleFilled(pt, 3.2f, IM_COL32(84, 242, 255, 255));
            dl->AddCircle(pt, 5.5f, IM_COL32(84, 242, 255, 230), 12, 1.5f);
        }
    }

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
        const Vec2f world_pt{backend.screen_to_world(corners_screen[i], cam)};
        const Vec2f tile_f{world_to_tile_float(world_pt)};
        corners_mini[i] = ImVec2{
            std::clamp(p0.x + (tile_f.x * inv_w), p0.x, p1.x),
            std::clamp(p0.y + (tile_f.y * inv_h), p0.y, p1.y)
        };
    }
    dl->AddPolyline(corners_mini.data(), 4, IM_COL32(255, 246, 178, 210), ImDrawFlags_Closed, 1.3f);
    dl->AddRect(p0, p1, IM_COL32(72, 92, 114, 255), 2.0f);

    ImGui::InvisibleButton("MinimapCanvas", ImVec2{canvas_sz, canvas_sz});
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const ImVec2 mouse{ImGui::GetIO().MousePos};
        const float nx{std::clamp((mouse.x - p0.x) / canvas_sz, 0.0f, 0.999f)};
        const float ny{std::clamp((mouse.y - p0.y) / canvas_sz, 0.0f, 0.999f)};
        const TileCoord target{
            static_cast<std::int32_t>(nx * static_cast<float>(world.width())),
            static_cast<std::int32_t>(ny * static_cast<float>(world.height()))
        };
        camera.center_on_tile(target, backend.screen_width(), backend.screen_height());
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Click or drag to pan camera");
    }

    ImGui::End();
}

} // namespace sim::client
