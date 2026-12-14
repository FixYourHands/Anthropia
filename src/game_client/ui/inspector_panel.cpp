#include "game_client/ui/inspector_panel.hpp"

#include "game_client/render/visual_tracker.hpp"
#include "game_client/ui/ui_theme.hpp"
#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/world/wildlife_storage.hpp"
#include "sim_core/world/world_grid.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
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

} // namespace

void InspectorPanel::draw(SimEngine& engine, DirectorState& director,
                          std::optional<PersonId>& selected_person,
                          std::optional<TileCoord> selected_tile, SemanticZoomTier zoom_tier,
                          std::int32_t fps, std::size_t visible_chunks) {
    draw_observer_toolbar(engine, director, zoom_tier, fps, visible_chunks);
    draw_inspector_window(engine, director, selected_person, selected_tile);
}

void InspectorPanel::draw_observer_toolbar(const SimEngine& engine, DirectorState& director,
                                           SemanticZoomTier zoom_tier, std::int32_t fps,
                                           std::size_t visible_chunks) {
    ImGui::SetNextWindowPos(ImVec2{12.0f, 12.0f}, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2{630.0f, 0.0f}, ImGuiCond_FirstUseEver);

    if (!ImGui::Begin("Anthropia Observer & Director", nullptr,
                      ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::End();
        return;
    }

    const std::uint64_t tick{engine.tick()};
    const double total_hours{static_cast<double>(tick) * static_cast<double>(engine.delta_hours())};
    const int days{static_cast<int>(total_hours / 24.0)};
    const double hour_of_day{std::fmod(total_hours, 24.0)};

    std::size_t prey_count{0u};
    std::size_t pred_count{0u};
    for (const WildlifeKind kind : engine.wildlife().kinds()) {
        if (kind == WildlifeKind::Prey) {
            ++prey_count;
        } else {
            ++pred_count;
        }
    }

    ImGui::Text("Tick %llu (Day %d, %05.2fh) | Pop: %zu | Prey: %zu | Pred: %zu | %s (%d FPS, %zu chunks)",
                static_cast<unsigned long long>(tick), days, hour_of_day, engine.people().size(),
                prey_count, pred_count, zoom_tier_name(zoom_tier), fps, visible_chunks);

    ImGui::Separator();

    if (ImGui::Button(director.paused ? "Play" : "Pause")) {
        director.paused = !director.paused;
    }
    ImGui::SameLine();
    if (ImGui::Button("Step +1")) {
        director.paused = true;
        director.request_step_once = true;
    }
    ImGui::SameLine();

    static constexpr std::array<int, 5> SPEEDS{{1, 2, 5, 10, 50}};
    for (const int spd : SPEEDS) {
        char buf[16]{};
        std::snprintf(buf, sizeof(buf), "%dx", spd);
        const bool active{!director.paused && director.speed_multiplier == spd};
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
        ImGui::SameLine();
    }

    ImGui::Checkbox("Follow", &director.follow_selected);
    ImGui::SameLine();
    ImGui::Checkbox("Minimap [M]", &director.show_minimap);

    ImGui::Separator();

    static constexpr std::array<const char*, 4> MAP_MODE_NAMES{{
        "Terrain [F1]",
        "Flora & Food [F2]",
        "Moisture [F3]",
        "Pop & Stress [F4]"
    }};
    int mode_idx{static_cast<int>(director.map_mode)};
    ImGui::SetNextItemWidth(145.0f);
    if (ImGui::Combo("Map", &mode_idx, MAP_MODE_NAMES.data(),
                     static_cast<int>(MAP_MODE_NAMES.size()))) {
        director.map_mode = static_cast<MapMode>(mode_idx);
    }

    ImGui::SameLine();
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
    ImGui::SetNextItemWidth(145.0f);
    if (ImGui::Combo("Brush", &brush_idx, BRUSH_NAMES.data(),
                     static_cast<int>(BRUSH_NAMES.size()))) {
        director.brush = static_cast<DirectorBrush>(brush_idx);
    }

    if (director.brush == DirectorBrush::SpawnPerson) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(100.0f);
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

    ImGui::SameLine();
    ImGui::SetNextItemWidth(74.0f);
    int seed_input{static_cast<int>(director.next_seed)};
    if (ImGui::InputInt("Seed", &seed_input, 0, 0)) {
        if (seed_input >= 1) {
            director.next_seed = static_cast<std::uint64_t>(seed_input);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Reseed")) {
        director.request_reseed = true;
    }

    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Population Controls");
    ImGui::BeginGroup();
    ImGui::BeginDisabled(director.pop_locked);

    ImGui::SetNextItemWidth(220.0f);
    const bool enter_pressed{ImGui::InputInt("##AddPopInput", &m_add_pop_amount, 0, 0,
                                             ImGuiInputTextFlags_EnterReturnsTrue)};
    m_add_pop_amount = std::clamp(m_add_pop_amount, 1, 100000);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("Enter number of people to add (confirm with Enter or Add People)");
    }

    ImGui::SetNextItemWidth(220.0f);
    (void)ImGui::SliderInt("##AddPopSlider", &m_add_pop_amount, 1, 10000, "%d");

    const bool add_clicked{ImGui::Button("Add People", ImVec2{148.0f, 0.0f})};
    if (enter_pressed || add_clicked) {
        director.request_spawn_people += static_cast<std::size_t>(m_add_pop_amount);
    }

    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::Checkbox("Lock", &director.pop_locked);
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Lock population controls to prevent accidental changes");
    }
    ImGui::EndGroup();

    ImGui::End();
}

void InspectorPanel::draw_inspector_window(SimEngine& engine, DirectorState& director,
                                           std::optional<PersonId>& selected_person,
                                           std::optional<TileCoord> selected_tile) {
    const ImGuiViewport* viewport{ImGui::GetMainViewport()};
    ImGui::SetNextWindowPos(ImVec2{viewport->WorkPos.x + viewport->WorkSize.x - 442.0f,
                                   viewport->WorkPos.y + 12.0f},
                            ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2{430.0f, viewport->WorkSize.y - 24.0f},
                             ImGuiCond_FirstUseEver);

    if (!ImGui::Begin("Person Inspector")) {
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

            VisualTracker::format_display_name(*selected_person, sex, m_name_scratch);

            // Concept-matched Header Card: Portrait + Identity + Type & Status Badges
            draw_procedural_portrait(*selected_person, sex, cog_type, gripped, threatened, 64.0f);
            ImGui::SameLine(0.0f, 12.0f);
            ImGui::BeginGroup();

            ImGui::SetWindowFontScale(1.18f);
            ImGui::TextUnformatted(m_name_scratch.c_str());
            ImGui::SetWindowFontScale(1.0f);
            ImGui::SameLine();

            const ImVec4 type_col{cognitive_badge_color(cog_type)};
            const ImU32 badge_bg{IM_COL32(static_cast<int>(type_col.x * 130.0f),
                                          static_cast<int>(type_col.y * 130.0f),
                                          static_cast<int>(type_col.z * 130.0f), 255)};
            const ImU32 badge_border{IM_COL32(static_cast<int>(type_col.x * 230.0f),
                                              static_cast<int>(type_col.y * 230.0f),
                                              static_cast<int>(type_col.z * 230.0f), 255)};
            draw_pill_badge(type_str, badge_bg, badge_border, IM_COL32(236, 244, 250, 255), 48.0f);

            ImGui::TextDisabled("Age %.0f  |  %s  |  Tile (%d, %d)",
                                static_cast<double>(people.ages()[idx]),
                                sex == BiologicalSex::Female ? "Female" : "Male", pos.x, pos.y);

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
            draw_pill_badge(stack_buf, IM_COL32(34, 46, 62, 255), IM_COL32(62, 82, 106, 255),
                            IM_COL32(182, 212, 232, 255));

            if (gripped) {
                ImGui::SameLine();
                draw_pill_badge("INFERIOR GRIP", IM_COL32(82, 46, 22, 255),
                                IM_COL32(246, 168, 48, 255), IM_COL32(252, 204, 104, 255));
            }
            if (threatened) {
                ImGui::SameLine();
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
            ImGui::SameLine();
            if (ImGui::SmallButton("Threaten")) {
                engine.people_mut().apply_threat_interrupt(*selected_person, 0.75f, 0.25f, pos,
                                                           engine.tick());
            }
            ImGui::SameLine();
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

    ImGui::TextDisabled("No person selected.");
    ImGui::TextWrapped("Click any person on the map to inspect Utility AI reasoning, vitals, "
                       "Jungian cognitive stack, 16 traits, and episodic memories.");
    if (selected_tile.has_value()) {
        ImGui::Separator();
        draw_tile_details(engine, *selected_tile);
    }
    ImGui::End();
}

void InspectorPanel::draw_person_overview_tab(const SimEngine& engine, std::size_t dense_idx,
                                              PersonId person_id) {
    const PersonStorage& people{engine.people()};
    const ActionId action{people.current_actions()[dense_idx]};
    const float urgency{estimate_action_urgency(people, dense_idx, action)};
    const auto explanation{people.explain_decision(person_id, action, urgency)};

    ImGui::Spacing();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Current Action & Utility AI - Why?");

    if (ImGui::BeginChild("ActionWhyCard", ImVec2{0.0f, 86.0f}, ImGuiChildFlags_Borders)) {
        const std::string_view act_name{action_name(action)};
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("Action:");
        ImGui::SameLine();
        draw_pill_badge(act_name, IM_COL32(28, 66, 86, 255), IM_COL32(72, 198, 224, 255),
                        IM_COL32(138, 236, 252, 255));
        ImGui::SameLine();
        ImGui::TextDisabled("(lock %u)", static_cast<unsigned>(people.action_lock_ticks()[dense_idx]));

        if (explanation.has_value()) {
            char score_buf[32]{};
            std::snprintf(score_buf, sizeof(score_buf), "Score: %.2f",
                          static_cast<double>(explanation->total_score));
            const float score_w{ImGui::CalcTextSize(score_buf).x + 20.0f};
            const float right_x{ImGui::GetWindowContentRegionMax().x - score_w};
            if (right_x > ImGui::GetCursorPosX()) {
                ImGui::SameLine(right_x);
            } else {
                ImGui::SameLine();
            }
            draw_pill_badge(score_buf, IM_COL32(26, 56, 74, 255), IM_COL32(68, 174, 202, 255),
                            IM_COL32(180, 236, 248, 255));

            ImGui::TextDisabled("Breakdown: Urgency %.2f  x  Trait %.2f  x  Lens %.2f",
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
    const float card_w{std::max(64.0f, (total_w - 18.0f) / 4.0f)};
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
        if (ImGui::BeginChild("GripBanner", ImVec2{0.0f, 48.0f}, ImGuiChildFlags_Borders)) {
            const ImVec2 p0{ImGui::GetCursorScreenPos()};
            ImDrawList* dl{ImGui::GetWindowDrawList()};
            dl->AddTriangleFilled(ImVec2{p0.x + 9.0f, p0.y + 4.0f},
                                  ImVec2{p0.x + 1.0f, p0.y + 19.0f},
                                  ImVec2{p0.x + 17.0f, p0.y + 19.0f},
                                  IM_COL32(248, 174, 48, 255));
            dl->AddText(ImVec2{p0.x + 7.5f, p0.y + 6.0f}, IM_COL32(24, 16, 12, 255), "!");
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 24.0f);
            ImGui::TextColored(ImVec4{0.99f, 0.72f, 0.28f, 1.0f},
                               "INFERIOR GRIP ACTIVE - %.*s Override (Stress > 0.85)",
                               static_cast<int>(inf_name.size()), inf_name.data());
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 24.0f);
            ImGui::TextDisabled("Behavioral traits shifted until Stress drops below 0.65.");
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
            ImGui::BulletText("t=%llu | %s at (%d, %d) | intensity %.2f",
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
    ImGui::Text("Biome: %.*s | Mineral: %s", static_cast<int>(b_name.size()), b_name.data(),
                resource_kind_name(world.mineral(*norm)));
    ImGui::Text("Flora: %.2f / %.2f", static_cast<double>(world.flora(*norm)),
                static_cast<double>(world.flora_max(*norm)));
    ImGui::Text("Elev: %.2f | Moist: %.2f | Temp: %.2f | Fert: %.2f",
                static_cast<double>(world.elevation(*norm)),
                static_cast<double>(world.moisture(*norm)),
                static_cast<double>(world.temperature(*norm)),
                static_cast<double>(world.fertility(*norm)));
}

} // namespace sim::client
