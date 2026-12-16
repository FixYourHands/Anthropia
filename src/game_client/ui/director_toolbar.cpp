#include "game_client/ui/director_toolbar.hpp"

#include "game_client/ui/inspector_widgets.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/core/sim_calendar.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/social/band_storage.hpp"
#include "sim_core/social/settlement_storage.hpp"
#include "sim_core/world/wildlife_storage.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstdio>
#include <string_view>

namespace sim::client {

namespace {

[[nodiscard]] const char* zoom_tier_name(SemanticZoomTier tier) noexcept {
    switch (tier) {
    case SemanticZoomTier::Micro:
        return "Micro";
    case SemanticZoomTier::Meso:
        return "Meso";
    case SemanticZoomTier::Macro:
        return "Macro";
    }
    return "Unknown";
}

void draw_speed_button(DirectorState& director, int speed) {
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%dx", speed);
    const bool active{!director.paused && director.speed_multiplier == speed};
    same_line_if_fits(44.0f);
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.18f, 0.52f, 0.68f, 1.0f});
    }
    if (ImGui::Button(buf)) {
        director.speed_multiplier = speed;
        director.paused = false;
    }
    if (active) {
        ImGui::PopStyleColor();
    }
}

void draw_spawn_type_combo(DirectorState& director, float toolbar_w) {
    const float type_w{std::clamp(toolbar_w * 0.16f, 84.0f, 130.0f)};
    same_line_if_fits(type_w + 44.0f);
    ImGui::SetNextItemWidth(type_w);
    static constexpr std::array<const char*, 17> TYPE_OPTIONS{{
        "Auto Cycle", "INTJ", "INTP", "ENTJ", "ENTP", "INFJ", "INFP", "ENFJ", "ENFP",
        "ISTJ", "ISFJ", "ESTJ", "ESFJ", "ISTP", "ISFP", "ESTP", "ESFP"
    }};
    int type_opt{director.spawn_cognitive_type_idx + 1};
    if (ImGui::Combo("Type", &type_opt, TYPE_OPTIONS.data(),
                     static_cast<int>(TYPE_OPTIONS.size()))) {
        director.spawn_cognitive_type_idx = type_opt - 1;
    }
}

} // namespace

void DirectorToolbar::draw(const SimEngine& engine, DirectorState& director,
                           SemanticZoomTier zoom_tier, std::int32_t fps,
                           std::size_t visible_chunks) {
    const ImGuiViewport* viewport{ImGui::GetMainViewport()};
    const ImVec2 def_pos{viewport->WorkPos.x + 12.0f, viewport->WorkPos.y + 12.0f};
    const ImVec2 def_size{640.0f, 232.0f};
    prepare_responsive_window(m_layout, def_pos, def_size, ImVec2{280.0f, 130.0f},
                              ImVec2{FLT_MAX, FLT_MAX});

    const bool open{ImGui::Begin("Anthropia Observer & Director", nullptr)};
    record_responsive_window(m_layout);
    if (!open) {
        ImGui::End();
        return;
    }

    draw_status_line(engine, zoom_tier, fps, visible_chunks);
    ImGui::Separator();
    draw_time_controls(director);
    ImGui::Separator();

    const float toolbar_w{ImGui::GetContentRegionAvail().x};
    const float combo_w{std::clamp(toolbar_w * 0.24f, 110.0f, 180.0f)};
    draw_map_and_brush(director, combo_w, toolbar_w);
    draw_seed_controls(director, toolbar_w);

    ImGui::Separator();
    draw_population_controls(director);
    ImGui::End();
}

void DirectorToolbar::draw_status_line(const SimEngine& engine, SemanticZoomTier zoom_tier,
                                       std::int32_t fps, std::size_t visible_chunks) {
    const std::uint64_t tick{engine.tick()};
    const CalendarDate now_date{calendar_date_from_tick(tick, engine.delta_hours())};
    const std::string_view month_name{calendar_month_name(now_date.month)};

    const std::size_t prey_count{engine.wildlife().count(WildlifeKind::Prey)};
    const std::size_t pred_count{engine.wildlife().count(WildlifeKind::Predator)};

    ImGui::TextWrapped(
        "%.*s %u, Year %d (Day %llu, %02u:%02u) | Tick %llu | Pop: %zu | Bands: %zu | Settlements: %zu | Prey: %zu | Pred: %zu | %s (%d FPS, %zu chunks)",
        static_cast<int>(month_name.size()), month_name.data(),
        static_cast<unsigned>(now_date.day), now_date.year,
        static_cast<unsigned long long>(now_date.world_day),
        static_cast<unsigned>(now_date.hour), static_cast<unsigned>(now_date.minute),
        static_cast<unsigned long long>(tick), engine.people().size(), engine.bands().size(),
        engine.settlements().size(), prey_count, pred_count, zoom_tier_name(zoom_tier), fps,
        visible_chunks);
}

void DirectorToolbar::draw_time_controls(DirectorState& director) {
    if (ImGui::Button(director.paused ? "Play" : "Pause")) {
        director.paused = !director.paused;
    }
    same_line_if_fits(70.0f);
    if (ImGui::Button("Step +1")) {
        director.paused = true;
        director.request_step_once = true;
    }

    static constexpr std::array<int, 5> SPEEDS{{1, 2, 5, 10, 50}};
    for (const int spd : SPEEDS) {
        draw_speed_button(director, spd);
    }

    same_line_if_fits(76.0f);
    ImGui::Checkbox("Follow", &director.follow_selected);
    same_line_if_fits(108.0f);
    ImGui::Checkbox("Minimap [M]", &director.show_minimap);
}

void DirectorToolbar::draw_map_and_brush(DirectorState& director, float combo_w,
                                         float toolbar_w) {
    static constexpr std::array<const char*, 4> MAP_MODE_NAMES{{
        "Terrain [F1]",
        "Flora & Food [F2]",
        "Moisture [F3]",
        "Pop & Stress [F4]"
    }};
    int mode_idx{static_cast<int>(director.map_mode)};
    ImGui::SetNextItemWidth(combo_w);
    if (ImGui::Combo("Map", &mode_idx, MAP_MODE_NAMES.data(),
                     static_cast<int>(MAP_MODE_NAMES.size()))) {
        director.map_mode = static_cast<MapMode>(mode_idx);
    }

    same_line_if_fits(combo_w + 48.0f);
    static constexpr std::array<const char*, 8> BRUSH_NAMES{{
        "Inspect",
        "Spawn Person",
        "Spawn Prey",
        "Spawn Predator",
        "Paint River",
        "Paint Grass+Flora",
        "Spike Stress",
        "Threaten"
    }};
    int brush_idx{static_cast<int>(director.brush)};
    ImGui::SetNextItemWidth(combo_w);
    if (ImGui::Combo("Brush", &brush_idx, BRUSH_NAMES.data(),
                     static_cast<int>(BRUSH_NAMES.size()))) {
        director.brush = static_cast<DirectorBrush>(brush_idx);
    }

    if (director.brush == DirectorBrush::SpawnPerson) {
        draw_spawn_type_combo(director, toolbar_w);
    }
}

void DirectorToolbar::draw_seed_controls(DirectorState& director, float toolbar_w) {
    const float seed_w{std::clamp(toolbar_w * 0.13f, 64.0f, 108.0f)};
    same_line_if_fits(seed_w + 116.0f);
    ImGui::SetNextItemWidth(seed_w);
    // InputScalar keeps all 64 bits; InputInt truncated seeds above 2^31-1 (audit B25).
    std::uint64_t seed_input{director.next_seed};
    if (ImGui::InputScalar("Seed", ImGuiDataType_U64, &seed_input) && seed_input >= 1u) {
        director.next_seed = seed_input;
    }
    same_line_if_fits(66.0f);
    if (ImGui::Button("Reseed")) {
        director.request_reseed = true;
    }
}

void DirectorToolbar::draw_population_controls(DirectorState& director) {
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Population Controls");
    ImGui::BeginGroup();
    ImGui::BeginDisabled(director.pop_locked);

    const float pop_ctrl_w{std::clamp(ImGui::GetContentRegionAvail().x * 0.55f, 140.0f, 340.0f)};
    ImGui::SetNextItemWidth(pop_ctrl_w);
    (void)ImGui::InputInt("##AddPopInput", &m_add_pop_amount, 0, 0);
    const bool enter_pressed{ImGui::IsItemDeactivated() &&
                             (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
                              ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))};
    m_add_pop_amount = std::clamp(m_add_pop_amount, 1, 100000);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("Enter number of people to add (confirm with Enter or Add People)");
    }

    ImGui::SetNextItemWidth(pop_ctrl_w);
    (void)ImGui::SliderInt("##AddPopSlider", &m_add_pop_amount, 1, 10000, "%d");

    const float btn_w{std::clamp(pop_ctrl_w * 0.65f, 100.0f, 200.0f)};
    const bool add_clicked{ImGui::Button("Add People", ImVec2{btn_w, 0.0f})};
    if (enter_pressed || add_clicked) {
        director.request_spawn_people += static_cast<std::size_t>(m_add_pop_amount);
    }

    ImGui::EndDisabled();
    same_line_if_fits(68.0f);
    ImGui::Checkbox("Lock", &director.pop_locked);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Lock population controls to prevent accidental changes");
    }
    ImGui::EndGroup();
}

bool drop_dead_selection(const PersonStorage& people, std::optional<PersonId>& selected,
                         DirectorState& director) noexcept {
    if (!selected.has_value()) {
        return false;
    }
    if (people.dense_index(*selected).has_value()) {
        director.deceased_selection.reset();
        return false;
    }
    director.deceased_selection = *selected;
    director.follow_selected = false;
    selected.reset();
    return true;
}

} // namespace sim::client
