#include "game_client/ui/inspector_panel.hpp"

#include "game_client/render/visual_tracker.hpp"
#include "game_client/ui/ui_theme.hpp"
#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/core/sim_calendar.hpp"
#include "sim_core/knowledge/knowledge_registry.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/social/band_storage.hpp"
#include "sim_core/social/name_table.hpp"
#include "sim_core/social/settlement_storage.hpp"
#include "sim_core/social/social_graph.hpp"
#include "sim_core/world/wildlife_storage.hpp"
#include "sim_core/world/world_grid.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string_view>

namespace sim::client {

namespace {

struct TraitGroupItem {
    TraitId id;
    const char* negative_label;
};

constexpr std::array<TraitGroupItem, 3> BASELINE_TRAITS{{
    {TraitId::Aggression, "Peacefulness"},
    {TraitId::Boldness, "Caution"},
    {TraitId::Altruism, "Self-Interest"}
}};

constexpr std::array<TraitGroupItem, 5> SOCIAL_TRAITS{{
    {TraitId::Conformity, "Individualism"},
    {TraitId::Paranoia, "Credulity"},
    {TraitId::Sociability, "Solitude"},
    {TraitId::Deference, "Defiance"},
    {TraitId::Vengefulness, "Forgiveness"}
}};

constexpr std::array<TraitGroupItem, 4> RESOURCE_TRAITS{{
    {TraitId::Industriousness, "Sloth"},
    {TraitId::Frugality, "Prodigality"},
    {TraitId::Patience, "Impulsivity"},
    {TraitId::Curiosity, "Traditionalism"}
}};

constexpr std::array<TraitGroupItem, 4> MORAL_TRAITS{{
    {TraitId::Honesty, "Deceit"},
    {TraitId::Pragmatism, "Dogmatism"},
    {TraitId::Empathy, "Callousness"},
    {TraitId::Ambition, "Contentment"}
}};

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

[[nodiscard]] const char* memory_kind_name(MemoryKind kind) noexcept {
    switch (kind) {
    case MemoryKind::None:
        return "None";
    case MemoryKind::ThreatSeen:
        return "ThreatSeen";
    case MemoryKind::FoodFound:
        return "FoodFound";
    case MemoryKind::Starved:
        return "Starved";
    case MemoryKind::AttackedBy:
        return "AttackedBy";
    case MemoryKind::HelpedBy:
        return "HelpedBy";
    case MemoryKind::LearnedSkill:
        return "LearnedSkill";
    case MemoryKind::PathBlocked:
        return "PathBlocked";
    }
    return "Unknown";
}

[[nodiscard]] const char* resource_kind_name(ResourceKind kind) noexcept {
    switch (kind) {
    case ResourceKind::None:
        return "None";
    case ResourceKind::Flint:
        return "Flint";
    case ResourceKind::Stone:
        return "Stone";
    case ResourceKind::Clay:
        return "Clay";
    case ResourceKind::Copper:
        return "Copper";
    case ResourceKind::Tin:
        return "Tin";
    case ResourceKind::Iron:
        return "Iron";
    case ResourceKind::Coal:
        return "Coal";
    case ResourceKind::Oil:
        return "Oil";
    case ResourceKind::Count:
        break;
    }
    return "Unknown";
}

[[nodiscard]] const char* structure_kind_name(StructureKind kind) noexcept {
    switch (kind) {
    case StructureKind::None:
        return "None";
    case StructureKind::Hearth:
        return "Hearth";
    case StructureKind::Hut:
        return "Hut";
    case StructureKind::Granary:
        return "Granary";
    case StructureKind::CropPlot:
        return "Crop Plot";
    case StructureKind::Workshop:
        return "Workshop";
    case StructureKind::Count:
        break;
    }
    return "Unknown";
}

[[nodiscard]] constexpr std::string_view action_participle(ActionId action) noexcept {
    switch (action) {
    case ActionId::Drink:
        return "Drinking";
    case ActionId::Forage:
        return "Foraging";
    case ActionId::Hunt:
        return "Hunting";
    case ActionId::Rest:
        return "Resting";
    case ActionId::SeekShelter:
        return "Seeking Shelter";
    case ActionId::Flee:
        return "Fleeing";
    case ActionId::Defend:
        return "Defending";
    case ActionId::Attack:
        return "Attacking";
    case ActionId::Rally:
        return "Rallying";
    case ActionId::ProtectDependant:
        return "Protecting Dependant";
    case ActionId::Experiment:
        return "Experimenting";
    case ActionId::Build:
        return "Building";
    case ActionId::Craft:
        return "Crafting";
    case ActionId::Socialize:
        return "Socializing";
    case ActionId::ShareFood:
        return "Sharing Food";
    case ActionId::Teach:
        return "Teaching";
    case ActionId::Migrate:
        return "Migrating";
    case ActionId::Farm:
        return "Farming";
    case ActionId::GatherMaterial:
        return "Gathering Material";
    case ActionId::Count:
        break;
    }
    return "Idle";
}

void draw_stockpile_bar(const char* label, float value, float cap, ImVec4 fill_color) {
    const float ratio{cap > 0.0f ? clamp_unit(value / cap) : 0.0f};
    char overlay[32]{};
    std::snprintf(overlay, sizeof(overlay), "%.1f / %.0f", static_cast<double>(value),
                  static_cast<double>(cap));
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%-7s", label);
    ImGui::SameLine(72.0f);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, fill_color);
    ImGui::ProgressBar(ratio, ImVec2{-1.0f, 16.0f}, overlay);
    ImGui::PopStyleColor();
}

void select_and_focus_person(const SimEngine& engine, DirectorState& director, PersonId target,
                             std::optional<PersonId>& selected_person,
                             std::optional<SettlementId>& selected_settlement) {
    if (!target.is_valid()) {
        return;
    }
    const auto idx{engine.people().dense_index(target)};
    if (!idx.has_value()) {
        return;
    }
    selected_person = target;
    selected_settlement.reset();
    director.request_focus_tile = engine.people().positions()[*idx];
}

[[nodiscard]] float estimate_action_urgency(const PersonStorage& people, std::size_t idx,
                                            ActionId action) noexcept {
    const float hunger{people.hunger()[idx]};
    const float thirst{people.thirst()[idx]};
    const float fatigue{people.fatigue()[idx]};
    const float warmth_def{clamp_unit(1.0f - people.warmth()[idx])};
    const float social{people.social_need()[idx]};
    const float fear{people.fear()[idx]};
    const float anger{people.anger()[idx]};
    const float calm{calm_needs_factor(hunger, thirst, fear)};

    switch (action) {
    case ActionId::Drink:
        return quadratic_urgency(thirst);
    case ActionId::Forage:
        return quadratic_urgency(hunger);
    case ActionId::Hunt:
        return std::max(quadratic_urgency(hunger), 0.12f * calm);
    case ActionId::Rest:
        return std::max(quadratic_urgency(fatigue), 0.08f);
    case ActionId::SeekShelter:
        return std::max(quadratic_urgency(warmth_def), fear * 0.6f);
    case ActionId::Flee:
        return quadratic_urgency(fear);
    case ActionId::Defend:
        return 0.9f;
    case ActionId::Attack:
        return std::max(quadratic_urgency(anger), hunger * 0.5f);
    case ActionId::Rally:
        return 0.8f;
    case ActionId::ProtectDependant:
        return 0.7f * std::max(0.3f, fear);
    case ActionId::Experiment:
        return 0.15f * calm;
    case ActionId::Build:
        return std::max(warmth_def * 0.7f, 0.20f * calm);
    case ActionId::Craft:
        return 0.18f * calm;
    case ActionId::Socialize:
        return quadratic_urgency(social);
    case ActionId::ShareFood:
        return 0.20f;
    case ActionId::Teach:
        return 0.15f * calm;
    case ActionId::Migrate:
        return 0.45f;
    case ActionId::Farm:
        return std::max(hunger * 0.6f, 0.22f * calm);
    case ActionId::GatherMaterial:
        return 0.20f * calm;
    case ActionId::Count:
        break;
    }
    return 0.25f;
}

void draw_trait_group(const char* title, const std::array<float, TRAIT_COUNT>& traits,
                      const PersonStorage& people, std::size_t dense_idx, bool show_base_tooltip,
                      std::size_t count, const TraitGroupItem* items) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4{0.62f, 0.78f, 0.94f, 1.0f}, "%s", title);
    for (std::size_t i{0}; i < count; ++i) {
        const TraitId tid{items[i].id};
        const std::optional<float> base_val{
            show_base_tooltip ? std::optional<float>{people.trait_column(tid)[dense_idx]}
                              : std::nullopt};
        draw_bipolar_trait_bar(items[i].negative_label, trait_name(tid), traits[to_index(tid)],
                               base_val);
    }
}

void same_line_if_fits(float next_item_width) {
    if (ImGui::GetContentRegionAvail().x >= next_item_width) {
        ImGui::SameLine();
    }
}

} // namespace

void InspectorPanel::draw(SimEngine& engine, DirectorState& director,
                          std::optional<PersonId>& selected_person,
                          std::optional<SettlementId>& selected_settlement,
                          std::optional<TileCoord> selected_tile, SemanticZoomTier zoom_tier,
                          std::int32_t fps, std::size_t visible_chunks) {
    draw_observer_toolbar(engine, director, zoom_tier, fps, visible_chunks);
    draw_inspector_window(engine, director, selected_person, selected_settlement, selected_tile);
}

void InspectorPanel::draw_observer_toolbar(const SimEngine& engine, DirectorState& director,
                                           SemanticZoomTier zoom_tier, std::int32_t fps,
                                           std::size_t visible_chunks) {
    const ImGuiViewport* viewport{ImGui::GetMainViewport()};
    const ImVec2 def_pos{viewport->WorkPos.x + 12.0f, viewport->WorkPos.y + 12.0f};
    const ImVec2 def_size{640.0f, 232.0f};
    prepare_responsive_window(m_toolbar_layout, def_pos, def_size, ImVec2{280.0f, 130.0f},
                              ImVec2{FLT_MAX, FLT_MAX});

    const bool open{ImGui::Begin("Anthropia Observer & Director", nullptr)};
    record_responsive_window(m_toolbar_layout);
    if (!open) {
        ImGui::End();
        return;
    }

    const std::uint64_t tick{engine.tick()};
    const CalendarDate now_date{calendar_date_from_tick(tick, engine.delta_hours())};
    const std::string_view month_name{calendar_month_name(now_date.month)};

    std::size_t prey_count{0u};
    std::size_t pred_count{0u};
    for (const WildlifeKind kind : engine.wildlife().kinds()) {
        if (kind == WildlifeKind::Prey) {
            ++prey_count;
        } else {
            ++pred_count;
        }
    }

    ImGui::TextWrapped(
        "%.*s %u, Year %d (Day %llu, %02u:%02u) | Tick %llu | Pop: %zu | Bands: %zu | Settlements: %zu | Prey: %zu | Pred: %zu | %s (%d FPS, %zu chunks)",
        static_cast<int>(month_name.size()), month_name.data(),
        static_cast<unsigned>(now_date.day), now_date.year,
        static_cast<unsigned long long>(now_date.world_day),
        static_cast<unsigned>(now_date.hour), static_cast<unsigned>(now_date.minute),
        static_cast<unsigned long long>(tick), engine.people().size(), engine.bands().size(),
        engine.settlements().size(), prey_count, pred_count, zoom_tier_name(zoom_tier), fps,
        visible_chunks);

    ImGui::Separator();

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
        char buf[16]{};
        std::snprintf(buf, sizeof(buf), "%dx", spd);
        const bool active{!director.paused && director.speed_multiplier == spd};
        same_line_if_fits(44.0f);
        if (active) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{0.18f, 0.52f, 0.68f, 1.0f});
        }
        if (ImGui::Button(buf)) {
            director.speed_multiplier = spd;
            director.paused = false;
        }
        if (active) {
            ImGui::PopStyleColor();
        }
    }

    same_line_if_fits(76.0f);
    ImGui::Checkbox("Follow", &director.follow_selected);
    same_line_if_fits(108.0f);
    ImGui::Checkbox("Minimap [M]", &director.show_minimap);

    ImGui::Separator();

    const float toolbar_w{ImGui::GetContentRegionAvail().x};
    const float combo_w{std::clamp(toolbar_w * 0.24f, 110.0f, 180.0f)};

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

    const float seed_w{std::clamp(toolbar_w * 0.13f, 64.0f, 108.0f)};
    same_line_if_fits(seed_w + 116.0f);
    ImGui::SetNextItemWidth(seed_w);
    int seed_input{static_cast<int>(director.next_seed)};
    if (ImGui::InputInt("Seed", &seed_input, 0, 0)) {
        if (seed_input >= 1) {
            director.next_seed = static_cast<std::uint64_t>(seed_input);
        }
    }
    same_line_if_fits(66.0f);
    if (ImGui::Button("Reseed")) {
        director.request_reseed = true;
    }

    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Population Controls");
    ImGui::BeginGroup();
    ImGui::BeginDisabled(director.pop_locked);

    const float pop_ctrl_w{std::clamp(ImGui::GetContentRegionAvail().x * 0.55f, 140.0f, 340.0f)};
    ImGui::SetNextItemWidth(pop_ctrl_w);
    const bool enter_pressed{ImGui::InputInt("##AddPopInput", &m_add_pop_amount, 0, 0,
                                             ImGuiInputTextFlags_EnterReturnsTrue)};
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

    ImGui::End();
}

void InspectorPanel::draw_inspector_window(SimEngine& engine, DirectorState& director,
                                           std::optional<PersonId>& selected_person,
                                           std::optional<SettlementId>& selected_settlement,
                                           std::optional<TileCoord> selected_tile) {
    const ImGuiViewport* viewport{ImGui::GetMainViewport()};
    const float def_w{std::clamp(viewport->WorkSize.x * 0.33f, 300.0f, 450.0f)};
    const ImVec2 def_pos{viewport->WorkPos.x + viewport->WorkSize.x - def_w - 12.0f,
                         viewport->WorkPos.y + 12.0f};
    const ImVec2 def_size{def_w, viewport->WorkSize.y - 24.0f};
    prepare_responsive_window(m_inspector_layout, def_pos, def_size, ImVec2{280.0f, 240.0f},
                              ImVec2{FLT_MAX, FLT_MAX});

    const bool open{ImGui::Begin("Entity & Settlement Inspector")};
    record_responsive_window(m_inspector_layout);
    if (!open) {
        ImGui::End();
        return;
    }

    if (selected_person.has_value()) {
        const auto dense_opt{engine.people().dense_index(*selected_person)};
        if (!dense_opt.has_value()) {
            selected_person.reset();
        } else {
            const std::size_t idx{*dense_opt};
            const PersonStorage& people{engine.people()};
            const CognitiveType cog_type{people.cognitive_types()[idx]};
            const BiologicalSex sex{people.sexes()[idx]};
            const std::string_view type_str{cognitive_type_name(cog_type)};
            const auto& stack{TYPE_STACKS[to_index(cog_type)]};
            const bool gripped{has_flag(people.flags()[idx], PersonFlag::InInferiorGrip)};
            const bool threatened{has_flag(people.flags()[idx], PersonFlag::ThreatInterrupted)};
            const TileCoord pos{people.positions()[idx]};
            const BandId band_id{people.band_ids()[idx]};
            const SettlementId settlement_id{people.settlement_ids()[idx]};

            engine.resolve_person_name(*selected_person, m_name_scratch);
            const SettlementData* settlement{engine.settlements().try_get(settlement_id)};
            const BandData* band{engine.bands().try_get(band_id)};
            const bool is_group_leader{
                (settlement != nullptr && settlement->leader_id == *selected_person) ||
                (settlement == nullptr && band != nullptr && band->leader_id == *selected_person)};

            // Concept-matched Header Card: Portrait + Identity + Type & Status Badges
            draw_procedural_portrait(*selected_person, sex, cog_type, gripped, threatened, 64.0f);
            ImGui::SameLine(0.0f, 12.0f);
            ImGui::BeginGroup();

            ImGui::SetWindowFontScale(1.18f);
            ImGui::TextUnformatted(m_name_scratch.c_str());
            ImGui::SetWindowFontScale(1.0f);
            if (is_group_leader) {
                same_line_if_fits(66.0f);
                draw_pill_badge("Leader", IM_COL32(24, 68, 38, 255), IM_COL32(86, 248, 128, 255),
                                IM_COL32(174, 252, 196, 255));
            }
            same_line_if_fits(56.0f);

            const ImVec4 type_col{cognitive_badge_color(cog_type)};
            const ImU32 badge_bg{IM_COL32(static_cast<int>(type_col.x * 130.0f),
                                          static_cast<int>(type_col.y * 130.0f),
                                          static_cast<int>(type_col.z * 130.0f), 255)};
            const ImU32 badge_border{IM_COL32(static_cast<int>(type_col.x * 230.0f),
                                              static_cast<int>(type_col.y * 230.0f),
                                              static_cast<int>(type_col.z * 230.0f), 255)};
            draw_pill_badge(type_str, badge_bg, badge_border, IM_COL32(236, 244, 250, 255), 48.0f);

            ImGui::TextWrapped("Age %.0f  |  %s  |  #%u  |  Tile (%d, %d)",
                               static_cast<double>(people.ages()[idx]),
                               sex == BiologicalSex::Female ? "Female" : "Male",
                               selected_person->index, pos.x, pos.y);

            const CalendarDate entry_date{
                calendar_date_from_tick(people.entry_ticks()[idx], engine.delta_hours())};
            format_calendar_date(entry_date, m_sub_name_scratch);
            const bool native_born{has_flag(people.flags()[idx], PersonFlag::NativeBorn)};
            ImGui::TextWrapped("%s: %s (Day %llu)",
                               native_born ? "Born" : "Entered World",
                               m_sub_name_scratch.c_str(),
                               static_cast<unsigned long long>(entry_date.world_day));

            const std::string_view action_str{action_participle(people.current_actions()[idx])};
            draw_pill_badge(action_str, IM_COL32(28, 66, 86, 255), IM_COL32(72, 198, 224, 255),
                            IM_COL32(138, 236, 252, 255));

            char stack_buf[48]{};
            std::snprintf(stack_buf, sizeof(stack_buf), "%.*s-%.*s-%.*s-%.*s",
                          static_cast<int>(cognitive_function_name(stack[0]).size()),
                          cognitive_function_name(stack[0]).data(),
                          static_cast<int>(cognitive_function_name(stack[1]).size()),
                          cognitive_function_name(stack[1]).data(),
                          static_cast<int>(cognitive_function_name(stack[2]).size()),
                          cognitive_function_name(stack[2]).data(),
                          static_cast<int>(cognitive_function_name(stack[3]).size()),
                          cognitive_function_name(stack[3]).data());
            same_line_if_fits(ImGui::CalcTextSize(stack_buf).x + 20.0f);
            draw_pill_badge(stack_buf, IM_COL32(34, 46, 62, 255), IM_COL32(62, 82, 106, 255),
                            IM_COL32(182, 212, 232, 255));

            if (settlement != nullptr) {
                const std::string_view s_name{engine.name_table().resolve(settlement->name_id)};
                const std::string_view label{
                    s_name.empty() ? std::string_view{"Settlement"} : s_name};
                same_line_if_fits(ImGui::CalcTextSize(label.data(), label.data() + label.size()).x +
                                  20.0f);
                draw_pill_badge(label, IM_COL32(62, 52, 22, 255), IM_COL32(236, 194, 72, 255),
                                IM_COL32(252, 232, 162, 255));
            } else if (band != nullptr) {
                const std::string_view b_name{engine.name_table().resolve(band->name_id)};
                const std::string_view label{b_name.empty() ? std::string_view{"Band"} : b_name};
                same_line_if_fits(ImGui::CalcTextSize(label.data(), label.data() + label.size()).x +
                                  20.0f);
                draw_pill_badge(label, IM_COL32(30, 56, 72, 255), IM_COL32(78, 174, 224, 255),
                                IM_COL32(184, 232, 252, 255));
            }
            if (gripped) {
                same_line_if_fits(106.0f);
                draw_pill_badge("INFERIOR GRIP", IM_COL32(82, 46, 22, 255),
                                IM_COL32(246, 168, 48, 255), IM_COL32(252, 204, 104, 255));
            }
            if (threatened) {
                same_line_if_fits(66.0f);
                draw_pill_badge("THREAT", IM_COL32(86, 28, 32, 255),
                                IM_COL32(236, 76, 76, 255), IM_COL32(252, 178, 178, 255));
            }

            ImGui::EndGroup();

            ImGui::Spacing();
            if (ImGui::SmallButton("Spike Stress +0.35")) {
                const float next_stress{people.stress()[idx] + 0.35f};
                engine.people_mut().set_stress(*selected_person, next_stress);
                engine.people_mut().update_inferior_grip(idx);
            }
            same_line_if_fits(74.0f);
            if (ImGui::SmallButton("Threaten")) {
                engine.people_mut().apply_threat_interrupt(*selected_person, 0.75f, 0.25f, pos,
                                                           engine.tick());
            }
            same_line_if_fits(96.0f);
            if (ImGui::SmallButton("Snap Camera")) {
                director.request_focus_tile = pos;
            }
            ImGui::Checkbox("Highlight Group", &director.highlight_group);
            same_line_if_fits(120.0f);
            ImGui::Checkbox("Follow Camera", &director.follow_selected);

            ImGui::Separator();
            if (ImGui::BeginTabBar("PersonInspectorTabs")) {
                if (ImGui::BeginTabItem("Overview")) {
                    draw_person_overview_tab(engine, idx, *selected_person);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Personality")) {
                    draw_person_personality_tab(engine, director, idx);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Social")) {
                    draw_person_social_tab(engine, director, idx, *selected_person, selected_person,
                                           selected_settlement);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Skills & Tech")) {
                    draw_person_knowledge_tab(engine, idx);
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Memory & Tile")) {
                    draw_person_memory_and_tile_tab(engine, idx, pos, selected_tile);
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }

            ImGui::End();
            return;
        }
    }

    if (selected_settlement.has_value()) {
        if (engine.settlements().is_alive(*selected_settlement)) {
            draw_settlement_inspector(engine, director, *selected_settlement, selected_person,
                                      selected_settlement, selected_tile);
            ImGui::End();
            return;
        }
        selected_settlement.reset();
    }

    ImGui::TextDisabled("No person or settlement selected.");
    ImGui::TextWrapped("Click any person or settlement territory on the map to inspect Utility AI "
                       "reasoning, vitals, stockpiles, structures, and memories.");
    if (!engine.people().empty() && ImGui::SmallButton("Inspect a Person")) {
        select_and_focus_person(engine, director, engine.people().ids().front(), selected_person,
                                selected_settlement);
    }

    const auto& all_settlements{engine.settlements().settlements()};
    if (!all_settlements.empty()) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4{0.94f, 0.80f, 0.36f, 1.0f}, "Tier 2 Settlements (%zu)",
                           all_settlements.size());
        for (std::size_t i{0u}; i < all_settlements.size(); ++i) {
            const SettlementData& s{all_settlements[i]};
            const std::string_view s_name{engine.name_table().resolve(s.name_id)};
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::SmallButton(s_name.empty() ? "Settlement" : s_name.data())) {
                selected_settlement = s.id;
                director.request_focus_tile = s.center_pos;
            }
            same_line_if_fits(140.0f);
            ImGui::TextDisabled("%zu pop | %zu structs", s.residents.size(), s.structures.size());
            ImGui::PopID();
        }
    }

    if (selected_tile.has_value()) {
        ImGui::Separator();
        draw_tile_details(engine, *selected_tile);
    }
    ImGui::End();
}

void InspectorPanel::draw_settlement_inspector(const SimEngine& engine, DirectorState& director,
                                               SettlementId settlement_id,
                                               std::optional<PersonId>& selected_person,
                                               std::optional<SettlementId>& selected_settlement,
                                               std::optional<TileCoord> selected_tile) {
    const SettlementData* s{engine.settlements().try_get(settlement_id)};
    if (s == nullptr) {
        return;
    }

    const std::string_view s_name{engine.name_table().resolve(s->name_id)};
    ImGui::SetWindowFontScale(1.18f);
    ImGui::TextColored(ImVec4{0.96f, 0.82f, 0.38f, 1.0f}, "%.*s",
                       static_cast<int>(s_name.size()), s_name.empty() ? "Settlement" : s_name.data());
    ImGui::SetWindowFontScale(1.0f);
    same_line_if_fits(120.0f);
    draw_pill_badge("TIER 2 SETTLEMENT", IM_COL32(62, 52, 22, 255), IM_COL32(236, 194, 72, 255),
                    IM_COL32(252, 232, 162, 255));

    const CalendarDate founded_date{
        calendar_date_from_tick(s->founded_tick, engine.delta_hours())};
    format_calendar_date(founded_date, m_sub_name_scratch);
    ImGui::TextWrapped("Center (%d, %d) | Radius %d | Founded %s (Day %llu)", s->center_pos.x,
                       s->center_pos.y, s->territory_radius, m_sub_name_scratch.c_str(),
                       static_cast<unsigned long long>(founded_date.world_day));

    if (ImGui::SmallButton("Center Camera")) {
        director.request_focus_tile = s->center_pos;
    }
    same_line_if_fits(110.0f);
    if (ImGui::SmallButton("Clear Selection")) {
        selected_settlement.reset();
    }

    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Civic Metrics & Governance");
    ImGui::TextWrapped("Residents: %zu  |  Housing Capacity: %u  |  Avg Stress: %.2f",
                       s->residents.size(), s->housing_capacity,
                       static_cast<double>(s->avg_stress));
    if (s->leader_id.is_valid() && engine.people().is_alive(s->leader_id)) {
        engine.resolve_person_name(s->leader_id, m_sub_name_scratch);
        ImGui::Text("Leader: %s", m_sub_name_scratch.c_str());
        same_line_if_fits(104.0f);
        if (ImGui::SmallButton("Inspect Leader")) {
            select_and_focus_person(engine, director, s->leader_id, selected_person,
                                    selected_settlement);
            return;
        }
    } else {
        ImGui::TextDisabled("Leader: None");
    }

    draw_threshold_bar("Stability", s->stability, ImVec4{0.28f, 0.78f, 0.46f, 1.0f}, 0.45f,
                       "Low", s->stability < 0.45f);
    draw_threshold_bar("Unrest", s->unrest, ImVec4{0.86f, 0.36f, 0.32f, 1.0f});

    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Permanent Stockpiles");
    draw_stockpile_bar("Food", s->stockpile.food, s->stockpile.food_cap,
                       ImVec4{0.42f, 0.78f, 0.32f, 1.0f});
    draw_stockpile_bar("Timber", s->stockpile.timber, s->stockpile.material_cap,
                       ImVec4{0.68f, 0.48f, 0.24f, 1.0f});
    draw_stockpile_bar("Stone", s->stockpile.stone, s->stockpile.material_cap,
                       ImVec4{0.58f, 0.62f, 0.68f, 1.0f});
    draw_stockpile_bar("Flint", s->stockpile.flint, s->stockpile.material_cap,
                       ImVec4{0.34f, 0.40f, 0.48f, 1.0f});
    draw_stockpile_bar("Clay", s->stockpile.clay, s->stockpile.material_cap,
                       ImVec4{0.76f, 0.44f, 0.28f, 1.0f});

    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Structures & Crop Plots (%zu)",
                       s->structures.size());
    if (s->structures.empty()) {
        ImGui::TextDisabled("No structures built yet.");
    } else {
        for (const StructureRecord& rec : s->structures) {
            if (rec.kind == StructureKind::CropPlot) {
                ImGui::Text("Crop Plot (%d, %d) - %s (%.0f%%)", rec.pos.x, rec.pos.y,
                            rec.progress >= 1.0f ? "Ripe!" : "Growing",
                            static_cast<double>(rec.progress * 100.0f));
            } else {
                ImGui::Text("%s (%d, %d) - %s (%.0f%%)", structure_kind_name(rec.kind), rec.pos.x,
                            rec.pos.y, rec.built ? "Built" : "Building",
                            static_cast<double>(rec.progress * 100.0f));
            }
        }
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Residents", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (std::size_t i{0u}; i < s->residents.size(); ++i) {
            const PersonId pid{s->residents[i]};
            if (!engine.people().is_alive(pid)) {
                continue;
            }
            engine.resolve_person_name(pid, m_sub_name_scratch);
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::SmallButton(m_sub_name_scratch.c_str())) {
                select_and_focus_person(engine, director, pid, selected_person,
                                        selected_settlement);
                ImGui::PopID();
                return;
            }
            if (const auto r_idx{engine.people().dense_index(pid)}; r_idx.has_value()) {
                same_line_if_fits(140.0f);
                const std::string_view act{
                    action_name(engine.people().current_actions()[*r_idx])};
                ImGui::TextDisabled("%.*s%s", static_cast<int>(act.size()), act.data(),
                                    pid == s->leader_id ? " [Leader]" : "");
            }
            ImGui::PopID();
        }
    }

    if (ImGui::CollapsingHeader("Knowledge Union")) {
        const KnowledgeRegistry& reg{engine.knowledge_registry()};
        if (s->knowledge_union.empty()) {
            ImGui::TextDisabled("No recorded knowledge yet.");
        } else {
            for (const KnowledgeEntry& entry : s->knowledge_union.entries()) {
                const std::string_view d_name{reg.domain_name(entry.domain)};
                const std::uint8_t lv{mastery_level_from_xp(entry.xp)};
                draw_skill_progress_bar(d_name, lv, entry.xp, KNOWLEDGE_MAX_XP,
                                        ImVec4{0.28f, 0.76f, 0.44f, 1.0f});
            }
        }
    }

    if (selected_tile.has_value()) {
        ImGui::Separator();
        draw_tile_details(engine, *selected_tile);
    }
}

void InspectorPanel::draw_person_overview_tab(const SimEngine& engine, std::size_t dense_idx,
                                              PersonId person_id) {
    const PersonStorage& people{engine.people()};
    const ActionId action{people.current_actions()[dense_idx]};
    const float urgency{estimate_action_urgency(people, dense_idx, action)};
    const auto explanation{people.explain_decision(person_id, action, urgency)};

    ImGui::Spacing();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Current Action & Utility AI - Why?");

    if (ImGui::BeginChild("ActionWhyCard", ImVec2{0.0f, 0.0f},
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
        const std::string_view act_name{action_name(action)};
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("Action:");
        ImGui::SameLine();
        draw_pill_badge(act_name, IM_COL32(28, 66, 86, 255), IM_COL32(72, 198, 224, 255),
                        IM_COL32(138, 236, 252, 255));
        same_line_if_fits(64.0f);
        ImGui::TextDisabled("(lock %u)", static_cast<unsigned>(people.action_lock_ticks()[dense_idx]));

        if (explanation.has_value()) {
            char score_buf[32]{};
            std::snprintf(score_buf, sizeof(score_buf), "Score: %.2f",
                          static_cast<double>(explanation->total_score));
            const float score_w{ImGui::CalcTextSize(score_buf).x + 20.0f};
            ImGui::SameLine();
            if (ImGui::GetContentRegionAvail().x >= score_w) {
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
                                     (ImGui::GetContentRegionAvail().x - score_w));
            } else {
                ImGui::NewLine();
            }
            draw_pill_badge(score_buf, IM_COL32(26, 56, 74, 255), IM_COL32(68, 174, 202, 255),
                            IM_COL32(180, 236, 248, 255));

            ImGui::TextWrapped("Breakdown: Urgency %.2f  x  Trait %.2f  x  Lens %.2f",
                               static_cast<double>(explanation->base_urgency),
                               static_cast<double>(explanation->trait_multiplier),
                               static_cast<double>(explanation->appraisal_lens));

            const std::string_view t1{trait_name(explanation->top_trait_1)};
            const std::string_view t2{trait_name(explanation->top_trait_2)};
            ImGui::TextWrapped("Drivers: %.*s (%+.2f)  |  %.*s (%+.2f)",
                               static_cast<int>(t1.size()), t1.data(),
                               static_cast<double>(explanation->top_trait_1_contrib),
                               static_cast<int>(t2.size()), t2.data(),
                               static_cast<double>(explanation->top_trait_2_contrib));
        }
    }
    ImGui::EndChild();

    ImGui::Spacing();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Biological Vitals & Needs");
    draw_threshold_bar("Health", people.health()[dense_idx], ImVec4{0.26f, 0.78f, 0.36f, 1.0f});
    draw_threshold_bar("Hunger", people.hunger()[dense_idx], ImVec4{0.86f, 0.50f, 0.18f, 1.0f});
    draw_threshold_bar("Thirst", people.thirst()[dense_idx], ImVec4{0.22f, 0.62f, 0.92f, 1.0f});
    draw_threshold_bar("Fatigue", people.fatigue()[dense_idx], ImVec4{0.58f, 0.44f, 0.86f, 1.0f});
    draw_threshold_bar("Warmth", people.warmth()[dense_idx], ImVec4{0.88f, 0.70f, 0.28f, 1.0f});
    draw_threshold_bar("Social", people.social_need()[dense_idx],
                       ImVec4{0.24f, 0.72f, 0.66f, 1.0f});

    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Emotional & Crisis States");
    draw_threshold_bar("Fear", people.fear()[dense_idx], ImVec4{0.84f, 0.68f, 0.26f, 1.0f});
    const bool gripped{has_flag(people.flags()[dense_idx], PersonFlag::InInferiorGrip)};
    draw_threshold_bar("Stress", people.stress()[dense_idx],
                       gripped ? ImVec4{0.94f, 0.26f, 0.24f, 1.0f}
                               : ImVec4{0.88f, 0.42f, 0.34f, 1.0f},
                       PersonStorage::INFERIOR_GRIP_ENTER_THRESHOLD, "0.85 Grip", gripped);
    draw_threshold_bar("Anger", people.anger()[dense_idx], ImVec4{0.82f, 0.24f, 0.26f, 1.0f});
    draw_threshold_bar("Grief", people.grief()[dense_idx], ImVec4{0.44f, 0.52f, 0.64f, 1.0f});
}

void InspectorPanel::draw_person_personality_tab(const SimEngine& engine, DirectorState& director,
                                                 std::size_t dense_idx) {
    const PersonStorage& people{engine.people()};
    const CognitiveType type{people.cognitive_types()[dense_idx]};
    const auto& stack{TYPE_STACKS[to_index(type)]};
    const bool gripped{has_flag(people.flags()[dense_idx], PersonFlag::InInferiorGrip)};

    ImGui::Spacing();
    // 4 full-width Jungian Stack badge cards
    static constexpr std::array<const char*, STACK_DEPTH> ROLES{{"Dom", "Aux", "Tert", "Inf"}};
    const float total_w{ImGui::GetContentRegionAvail().x};
    const float card_w{std::max(52.0f, (total_w - 18.0f) / 4.0f)};
    for (std::size_t i{0u}; i < STACK_DEPTH; ++i) {
        const std::string_view fn_name{cognitive_function_name(stack[i])};
        char buf[24]{};
        std::snprintf(buf, sizeof(buf), "%s: %.*s", ROLES[i], static_cast<int>(fn_name.size()),
                      fn_name.data());
        const bool highlight_inf{gripped && i == 3u};
        const ImU32 bg{highlight_inf ? IM_COL32(72, 46, 20, 255) : IM_COL32(28, 38, 50, 255)};
        const ImU32 border{highlight_inf ? IM_COL32(246, 168, 48, 255)
                                         : IM_COL32(64, 84, 108, 255)};
        const ImU32 text_c{highlight_inf ? IM_COL32(252, 204, 102, 255)
                                         : IM_COL32(220, 232, 242, 255)};
        draw_pill_badge(buf, bg, border, text_c, card_w);
        if (i + 1u < STACK_DEPTH) {
            ImGui::SameLine(0.0f, 6.0f);
        }
    }

    if (gripped) {
        const std::string_view inf_name{cognitive_function_name(stack[3])};
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{0.28f, 0.11f, 0.11f, 0.92f});
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4{0.92f, 0.54f, 0.18f, 0.95f});
        if (ImGui::BeginChild("GripBanner", ImVec2{0.0f, 0.0f},
                              ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
            const ImVec2 p0{ImGui::GetCursorScreenPos()};
            ImDrawList* dl{ImGui::GetWindowDrawList()};
            dl->AddTriangleFilled(ImVec2{p0.x + 9.0f, p0.y + 4.0f},
                                  ImVec2{p0.x + 1.0f, p0.y + 19.0f},
                                  ImVec2{p0.x + 17.0f, p0.y + 19.0f},
                                  IM_COL32(248, 174, 48, 255));
            dl->AddText(ImVec2{p0.x + 7.5f, p0.y + 6.0f}, IM_COL32(24, 16, 12, 255), "!");
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 24.0f);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{0.99f, 0.72f, 0.28f, 1.0f});
            ImGui::TextWrapped("INFERIOR GRIP ACTIVE - %.*s Override (Stress > 0.85)",
                               static_cast<int>(inf_name.size()), inf_name.data());
            ImGui::PopStyleColor();
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 24.0f);
            ImGui::TextWrapped("Behavioral traits shifted until Stress drops below 0.65.");
        }
        ImGui::EndChild();
        ImGui::PopStyleColor(2);
    }

    ImGui::Checkbox("Show Effective Traits (incl. Grip)", &director.show_effective_traits);

    std::array<float, TRAIT_COUNT> traits{};
    if (director.show_effective_traits) {
        people.effective_traits(dense_idx, traits);
    } else {
        for (std::size_t t{0}; t < TRAIT_COUNT; ++t) {
            traits[t] = people.trait_column(static_cast<TraitId>(t))[dense_idx];
        }
    }

    const bool show_delta{director.show_effective_traits && gripped};
    draw_trait_group("BASELINE", traits, people, dense_idx, show_delta, BASELINE_TRAITS.size(),
                     BASELINE_TRAITS.data());
    draw_trait_group("SOCIAL", traits, people, dense_idx, show_delta, SOCIAL_TRAITS.size(),
                     SOCIAL_TRAITS.data());
    draw_trait_group("RESOURCE & RISK", traits, people, dense_idx, show_delta,
                     RESOURCE_TRAITS.size(), RESOURCE_TRAITS.data());
    draw_trait_group("MORAL & COGNITIVE", traits, people, dense_idx, show_delta,
                     MORAL_TRAITS.size(), MORAL_TRAITS.data());
}

void InspectorPanel::draw_person_social_tab(const SimEngine& engine, DirectorState& director,
                                            std::size_t dense_idx, PersonId person_id,
                                            std::optional<PersonId>& selected_person,
                                            std::optional<SettlementId>& selected_settlement) {
    const PersonStorage& people{engine.people()};
    const SocialGraph& social{engine.social_graph()};
    const BandId band_id{people.band_ids()[dense_idx]};
    const SettlementId settlement_id{people.settlement_ids()[dense_idx]};

    ImGui::Spacing();
    if (const SettlementData* settlement{engine.settlements().try_get(settlement_id)};
        settlement != nullptr) {
        ImGui::TextColored(ImVec4{0.94f, 0.80f, 0.36f, 1.0f}, "Tier 2 Settlement Residency");
        const std::string_view s_name{engine.name_table().resolve(settlement->name_id)};
        const bool is_leader{settlement->leader_id == person_id};
        ImGui::TextWrapped("%.*s (%zu residents, cap %u)  |  %s",
                           static_cast<int>(s_name.size()),
                           s_name.empty() ? "Settlement" : s_name.data(),
                           settlement->residents.size(), settlement->housing_capacity,
                           is_leader ? "Leader" : "Resident");
        ImGui::TextWrapped("Center (%d, %d)  |  Food: %.1f | Timber: %.1f | Stone: %.1f",
                           settlement->center_pos.x, settlement->center_pos.y,
                           static_cast<double>(settlement->stockpile.food),
                           static_cast<double>(settlement->stockpile.timber),
                           static_cast<double>(settlement->stockpile.stone));
        if (ImGui::SmallButton("Inspect Settlement")) {
            selected_settlement = settlement_id;
            selected_person.reset();
            return;
        }
        if (settlement->leader_id.is_valid() && settlement->leader_id != person_id &&
            people.is_alive(settlement->leader_id)) {
            same_line_if_fits(110.0f);
            if (ImGui::SmallButton("Inspect Leader")) {
                select_and_focus_person(engine, director, settlement->leader_id, selected_person,
                                        selected_settlement);
                return;
            }
        }
        draw_threshold_bar("Stability", settlement->stability, ImVec4{0.28f, 0.78f, 0.46f, 1.0f},
                           0.45f, "Low", settlement->stability < 0.45f);
    } else {
        ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Tier 1 Band Membership");
        if (const BandData* band{engine.bands().try_get(band_id)}; band != nullptr) {
            const std::string_view b_name{engine.name_table().resolve(band->name_id)};
            const bool is_leader{band->leader_id == person_id};
            ImGui::TextWrapped("%.*s (%zu members)  |  %s",
                               static_cast<int>(b_name.size()),
                               b_name.empty() ? "Band" : b_name.data(),
                               band->members.size(), is_leader ? "Leader" : "Member");
            ImGui::TextWrapped("Camp (%d, %d)  |  Pooled Food: %.2f",
                               band->camp_pos.x, band->camp_pos.y,
                               static_cast<double>(band->pooled_food));
            if (band->leader_id.is_valid() && band->leader_id != person_id) {
                engine.resolve_person_name(band->leader_id, m_sub_name_scratch);
                ImGui::TextWrapped("Leader: %s", m_sub_name_scratch.c_str());
                if (people.is_alive(band->leader_id)) {
                    same_line_if_fits(104.0f);
                    if (ImGui::SmallButton("Inspect Leader")) {
                        select_and_focus_person(engine, director, band->leader_id, selected_person,
                                                selected_settlement);
                        return;
                    }
                }
            }
            draw_threshold_bar("Cohesion", band->cohesion, ImVec4{0.32f, 0.72f, 0.92f, 1.0f},
                               BandStorage::SPLIT_COHESION_THRESHOLD, "Split",
                               band->cohesion < BandStorage::SPLIT_COHESION_THRESHOLD);
            if (ImGui::CollapsingHeader("Band Members")) {
                for (std::size_t m{0u}; m < band->members.size(); ++m) {
                    const PersonId mid{band->members[m]};
                    if (!people.is_alive(mid)) {
                        continue;
                    }
                    engine.resolve_person_name(mid, m_sub_name_scratch);
                    ImGui::PushID(static_cast<int>(m) + 1000);
                    if (ImGui::SmallButton(m_sub_name_scratch.c_str())) {
                        select_and_focus_person(engine, director, mid, selected_person,
                                                selected_settlement);
                        ImGui::PopID();
                        return;
                    }
                    if (mid == band->leader_id) {
                        ImGui::SameLine();
                        ImGui::TextDisabled("[Leader]");
                    }
                    ImGui::PopID();
                }
            }
        } else {
            ImGui::TextDisabled("Unbanded lone individual.");
        }
    }

    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Kinship & Family");
    const KinshipRecord* kin{social.kinship(person_id)};
    auto render_kin_row{[this, &engine, &director, &people, &selected_person,
                         &selected_settlement](const char* role, PersonId rel_id, int btn_id) {
        if (!rel_id.is_valid()) {
            return;
        }
        if (people.is_alive(rel_id)) {
            engine.resolve_person_name(rel_id, m_sub_name_scratch);
            if (const auto rel_idx{people.dense_index(rel_id)}; rel_idx.has_value()) {
                const CalendarDate rel_date{
                    calendar_date_from_tick(people.entry_ticks()[*rel_idx], engine.delta_hours())};
                ImGui::Text("%s: %s (#%u, Day %llu)", role, m_sub_name_scratch.c_str(),
                            rel_id.index, static_cast<unsigned long long>(rel_date.world_day));
            } else {
                ImGui::Text("%s: %s (#%u)", role, m_sub_name_scratch.c_str(), rel_id.index);
            }
            ImGui::SameLine();
            ImGui::PushID(btn_id);
            if (ImGui::SmallButton("Inspect")) {
                select_and_focus_person(engine, director, rel_id, selected_person,
                                        selected_settlement);
            }
            ImGui::PopID();
        } else {
            ImGui::TextDisabled("%s: Deceased (#%u)", role, rel_id.index);
        }
    }};

    if (kin == nullptr || (!kin->partner.is_valid() && !kin->parent_a.is_valid() &&
                           !kin->parent_b.is_valid() && kin->children.empty())) {
        ImGui::TextDisabled("No recorded kinship ties yet.");
    } else {
        render_kin_row("Partner", kin->partner, 100);
        render_kin_row("Parent A", kin->parent_a, 101);
        render_kin_row("Parent B", kin->parent_b, 102);
        for (std::size_t c{0u}; c < kin->children.size(); ++c) {
            render_kin_row("Child", kin->children[c], 200 + static_cast<int>(c));
        }
    }

    ImGui::Separator();
    const auto links{social.links_for(person_id)};
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Social Graph Links (%zu)",
                       links.size());
    if (links.empty()) {
        ImGui::TextDisabled("No interpersonal bonds formed yet.");
        return;
    }

    for (std::size_t i{0u}; i < links.size(); ++i) {
        const SocialLink& link{links[i]};
        if (!people.is_alive(link.target)) {
            continue;
        }
        engine.resolve_person_name(link.target, m_sub_name_scratch);
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::SmallButton(m_sub_name_scratch.c_str())) {
            select_and_focus_person(engine, director, link.target, selected_person,
                                    selected_settlement);
        }
        same_line_if_fits(220.0f);
        ImGui::TextWrapped("Aff %+.2f | Tru %+.2f | Fer %.2f | Rsp %+.2f",
                           static_cast<double>(link.affection), static_cast<double>(link.trust),
                           static_cast<double>(link.fear), static_cast<double>(link.respect));
        ImGui::PopID();
    }
}

void InspectorPanel::draw_person_knowledge_tab(const SimEngine& engine, std::size_t dense_idx) {
    const PersonStorage& people{engine.people()};
    const KnowledgeRegistry& reg{engine.knowledge_registry()};
    const KnowledgeMap& kmap{people.knowledge()[dense_idx]};

    ImGui::Spacing();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f},
                       "Personal Mastery XP (%zu / %zu domains)", kmap.size(),
                       KNOWLEDGE_DOMAIN_COUNT);
    if (kmap.empty()) {
        ImGui::TextDisabled("Zero Knowledge: no domains unlocked yet.");
    } else {
        for (const KnowledgeEntry& entry : kmap.entries()) {
            const std::string_view d_name{reg.domain_name(entry.domain)};
            const std::uint8_t lv{mastery_level_from_xp(entry.xp)};
            const ImVec4 bar_col{lv >= 3u   ? ImVec4{0.92f, 0.74f, 0.28f, 1.0f}
                                 : lv == 2u ? ImVec4{0.34f, 0.84f, 0.48f, 1.0f}
                                            : ImVec4{0.26f, 0.74f, 0.40f, 1.0f}};
            draw_skill_progress_bar(d_name, lv, entry.xp, KNOWLEDGE_MAX_XP, bar_col);
        }
    }

    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "DAG Prerequisites & Next Unlocks");
    for (const KnowledgeNodeDesc& node : reg.nodes()) {
        if (kmap.xp(node.id) > 0.0f) {
            continue;
        }
        const bool unlocked{reg.can_learn(kmap, node.id)};
        if (unlocked) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{0.48f, 0.86f, 0.56f, 1.0f});
            ImGui::TextWrapped("[Ready] %.*s (%.*s)",
                               static_cast<int>(node.name.size()), node.name.data(),
                               static_cast<int>(node.branch.size()), node.branch.data());
            ImGui::PopStyleColor();
        } else if (node.prereq_count > 0u) {
            const std::string_view req_name{reg.domain_name(node.prereqs[0].domain)};
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("[Locked] %.*s <- %.*s (%.0f XP)",
                               static_cast<int>(node.name.size()), node.name.data(),
                               static_cast<int>(req_name.size()), req_name.data(),
                               static_cast<double>(node.prereqs[0].min_xp));
            ImGui::PopStyleColor();
        }
    }

    const SettlementId settlement_id{people.settlement_ids()[dense_idx]};
    const BandId band_id{people.band_ids()[dense_idx]};
    if (const SettlementData* settlement{engine.settlements().try_get(settlement_id)};
        settlement != nullptr) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4{0.94f, 0.80f, 0.36f, 1.0f},
                           "Settlement Knowledge Union (%zu domains)",
                           settlement->knowledge_union.size());
        for (const KnowledgeEntry& entry : settlement->knowledge_union.entries()) {
            const std::string_view d_name{reg.domain_name(entry.domain)};
            const std::uint8_t lv{mastery_level_from_xp(entry.xp)};
            draw_skill_progress_bar(d_name, lv, entry.xp, KNOWLEDGE_MAX_XP,
                                    ImVec4{0.28f, 0.76f, 0.44f, 1.0f});
        }
    } else if (const BandData* band{engine.bands().try_get(band_id)}; band != nullptr) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f},
                           "Band Knowledge Union (%zu domains)",
                           band->knowledge_union.size());
        for (const KnowledgeEntry& entry : band->knowledge_union.entries()) {
            const std::string_view d_name{reg.domain_name(entry.domain)};
            const std::uint8_t lv{mastery_level_from_xp(entry.xp)};
            draw_skill_progress_bar(d_name, lv, entry.xp, KNOWLEDGE_MAX_XP,
                                    ImVec4{0.28f, 0.76f, 0.44f, 1.0f});
        }
    }
}

void InspectorPanel::draw_person_memory_and_tile_tab(const SimEngine& engine, std::size_t dense_idx,
                                                     TileCoord person_pos,
                                                     std::optional<TileCoord> selected_tile) {
    const MemoryRingBuffer& mems{engine.people().memories()[dense_idx]};
    ImGui::Spacing();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Short-Term Memory (%u / %zu)",
                       static_cast<unsigned>(mems.count), MemoryRingBuffer::CAPACITY);
    if (mems.count == 0u) {
        ImGui::TextDisabled("No episodic memories recorded yet.");
    } else {
        for (std::size_t i{0}; i < mems.count; ++i) {
            const MemoryEntry* entry{mems.recent(i)};
            if (entry == nullptr) {
                continue;
            }
            ImGui::Bullet();
            ImGui::SameLine();
            ImGui::TextWrapped("t=%llu | %s at (%d, %d) | intensity %.2f",
                               static_cast<unsigned long long>(entry->tick),
                               memory_kind_name(entry->kind), entry->location.x, entry->location.y,
                               static_cast<double>(entry->intensity));
        }
    }

    ImGui::Separator();
    draw_tile_details(engine, selected_tile.value_or(person_pos));
}

void InspectorPanel::draw_tile_details(const SimEngine& engine, TileCoord tile) {
    const WorldGrid& world{engine.world()};
    const auto norm{world.normalize_coord(tile)};
    if (!norm.has_value()) {
        ImGui::TextDisabled("Selected tile out of bounds.");
        return;
    }

    const std::string_view b_name{biome_name(world.biome(*norm))};
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Tile (%d, %d)", norm->x, norm->y);
    ImGui::TextWrapped("Biome: %.*s | Mineral: %s", static_cast<int>(b_name.size()), b_name.data(),
                       resource_kind_name(world.mineral(*norm)));
    ImGui::TextWrapped("Flora: %.2f / %.2f", static_cast<double>(world.flora(*norm)),
                       static_cast<double>(world.flora_max(*norm)));
    ImGui::TextWrapped("Elev: %.2f | Moist: %.2f | Temp: %.2f | Fert: %.2f",
                       static_cast<double>(world.elevation(*norm)),
                       static_cast<double>(world.moisture(*norm)),
                       static_cast<double>(world.temperature(*norm)),
                       static_cast<double>(world.fertility(*norm)));

    const SettlementId owner{world.settlement_owner(*norm)};
    const StructureKind tile_struct{world.tile_structure(*norm)};
    if (const SettlementData* s{engine.settlements().try_get(owner)}; s != nullptr) {
        const std::string_view s_name{engine.name_table().resolve(s->name_id)};
        ImGui::TextWrapped("Territory: %.*s | Structure: %s",
                           static_cast<int>(s_name.size()),
                           s_name.empty() ? "Settlement" : s_name.data(),
                           structure_kind_name(tile_struct));
    } else if (tile_struct != StructureKind::None) {
        ImGui::TextWrapped("Structure: %s", structure_kind_name(tile_struct));
    }
}

} // namespace sim::client
