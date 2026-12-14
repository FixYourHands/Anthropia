#include "game_client/ui/inspector_panel.hpp"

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

void draw_colored_progress_bar(const char* label, float value, ImVec4 fill_color,
                             const char* annotation = nullptr) {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%-8s", label);
    ImGui::SameLine(82.0f);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, fill_color);
    char overlay[32]{};
    if (annotation != nullptr) {
        std::snprintf(overlay, sizeof(overlay), "%.2f (%s)", static_cast<double>(value), annotation);
    } else {
        std::snprintf(overlay, sizeof(overlay), "%.2f", static_cast<double>(value));
    }
    ImGui::ProgressBar(clamp_unit(value), ImVec2(-1.0f, 16.0f), overlay);
    ImGui::PopStyleColor();
}

void draw_bipolar_trait_row(const char* negative_label, std::string_view positive_label,
                            float value) {
    const float clamped{clamp_trait(value)};
    ImGui::PushID(negative_label);

    ImGui::Text("%-14s", negative_label);
    ImGui::SameLine(104.0f);
    ImGui::TextDisabled("-1");
    ImGui::SameLine();

    const float bar_width{132.0f};
    const float bar_height{12.0f};
    const ImVec2 cursor{ImGui::GetCursorScreenPos()};
    const float mid_x{cursor.x + (bar_width * 0.5f)};

    ImDrawList* draw_list{ImGui::GetWindowDrawList()};
    draw_list->AddRectFilled(cursor, ImVec2{cursor.x + bar_width, cursor.y + bar_height},
                             IM_COL32(34, 42, 52, 255), 3.0f);
    draw_list->AddLine(ImVec2{mid_x, cursor.y - 1.0f}, ImVec2{mid_x, cursor.y + bar_height + 1.0f},
                       IM_COL32(160, 174, 190, 200), 1.0f);

    const float fill_px{std::abs(clamped) * (bar_width * 0.5f)};
    if (clamped >= 0.0f) {
        draw_list->AddRectFilled(ImVec2{mid_x, cursor.y + 2.0f},
                                 ImVec2{mid_x + fill_px, cursor.y + bar_height - 2.0f},
                                 IM_COL32(72, 202, 214, 255), 2.0f);
    } else {
        draw_list->AddRectFilled(ImVec2{mid_x - fill_px, cursor.y + 2.0f},
                                 ImVec2{mid_x, cursor.y + bar_height - 2.0f},
                                 IM_COL32(236, 172, 68, 255), 2.0f);
    }

    ImGui::Dummy(ImVec2{bar_width, bar_height});
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%s / %.*s: %+.2f", negative_label,
                          static_cast<int>(positive_label.size()), positive_label.data(),
                          static_cast<double>(clamped));
    }

    ImGui::SameLine();
    ImGui::TextDisabled("+1");
    ImGui::SameLine();
    ImGui::Text("%.*s", static_cast<int>(positive_label.size()), positive_label.data());

    ImGui::PopID();
}

void draw_trait_group(const char* title, const std::array<float, TRAIT_COUNT>& traits,
                      std::size_t count, const TraitGroupItem* items) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4{0.62f, 0.78f, 0.94f, 1.0f}, "%s", title);
    for (std::size_t i{0}; i < count; ++i) {
        const TraitId tid{items[i].id};
        draw_bipolar_trait_row(items[i].negative_label, trait_name(tid), traits[to_index(tid)]);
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
    ImGui::SetNextWindowSize(ImVec2{540.0f, 136.0f}, ImGuiCond_FirstUseEver);

    if (!ImGui::Begin("Anthropia Observer & Director")) {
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

    ImGui::Separator();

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
    ImGui::SetNextItemWidth(150.0f);
    if (ImGui::Combo("Brush", &brush_idx, BRUSH_NAMES.data(),
                     static_cast<int>(BRUSH_NAMES.size()))) {
        director.brush = static_cast<DirectorBrush>(brush_idx);
    }

    if (director.brush == DirectorBrush::SpawnPerson) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110.0f);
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
    ImGui::SetNextItemWidth(90.0f);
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

    ImGui::End();
}

void InspectorPanel::draw_inspector_window(SimEngine& engine, DirectorState& director,
                                           std::optional<PersonId>& selected_person,
                                           std::optional<TileCoord> selected_tile) {
    const ImGuiViewport* viewport{ImGui::GetMainViewport()};
    ImGui::SetNextWindowPos(ImVec2{viewport->WorkPos.x + viewport->WorkSize.x - 420.0f,
                                   viewport->WorkPos.y + 12.0f},
                            ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2{408.0f, viewport->WorkSize.y - 24.0f},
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
            const std::string_view type_str{cognitive_type_name(cog_type)};
            const auto& stack{TYPE_STACKS[to_index(cog_type)]};
            const bool gripped{has_flag(people.flags()[idx], PersonFlag::InInferiorGrip)};
            const bool threatened{has_flag(people.flags()[idx], PersonFlag::ThreatInterrupted)};
            const TileCoord pos{people.positions()[idx]};

            ImGui::Text("Person #%u (gen %u)", selected_person->index, selected_person->generation);
            ImGui::SameLine();
            ImGui::TextColored(ImVec4{0.46f, 0.86f, 0.92f, 1.0f}, "[%.*s: %.*s-%.*s-%.*s-%.*s]",
                               static_cast<int>(type_str.size()), type_str.data(),
                               static_cast<int>(cognitive_function_name(stack[0]).size()),
                               cognitive_function_name(stack[0]).data(),
                               static_cast<int>(cognitive_function_name(stack[1]).size()),
                               cognitive_function_name(stack[1]).data(),
                               static_cast<int>(cognitive_function_name(stack[2]).size()),
                               cognitive_function_name(stack[2]).data(),
                               static_cast<int>(cognitive_function_name(stack[3]).size()),
                               cognitive_function_name(stack[3]).data());

            ImGui::Text("Age %.1f | %s | Tile (%d, %d)",
                        static_cast<double>(people.ages()[idx]),
                        people.sexes()[idx] == BiologicalSex::Female ? "Female" : "Male", pos.x,
                        pos.y);

            if (gripped) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4{0.98f, 0.65f, 0.22f, 1.0f}, "[INFERIOR GRIP]");
            }
            if (threatened) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4{0.96f, 0.36f, 0.36f, 1.0f}, "[THREAT]");
            }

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

    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Current Action & Utility AI - Why?");
    const std::string_view act_name{action_name(action)};
    ImGui::Text("Action: %.*s (lock: %u ticks)", static_cast<int>(act_name.size()), act_name.data(),
                static_cast<unsigned>(people.action_lock_ticks()[dense_idx]));

    if (explanation.has_value()) {
        ImGui::Text("Score: %.2f  (Urgency %.2f x Trait %.2f x Lens %.2f)",
                    static_cast<double>(explanation->total_score),
                    static_cast<double>(explanation->base_urgency),
                    static_cast<double>(explanation->trait_multiplier),
                    static_cast<double>(explanation->appraisal_lens));
        const std::string_view t1{trait_name(explanation->top_trait_1)};
        const std::string_view t2{trait_name(explanation->top_trait_2)};
        ImGui::TextWrapped("Drivers: %.*s (%+.2f), %.*s (%+.2f)", static_cast<int>(t1.size()),
                           t1.data(), static_cast<double>(explanation->top_trait_1_contrib),
                           static_cast<int>(t2.size()), t2.data(),
                           static_cast<double>(explanation->top_trait_2_contrib));
    }

    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Biological Vitals & Needs");
    draw_colored_progress_bar("Health", people.health()[dense_idx],
                              ImVec4{0.26f, 0.78f, 0.36f, 1.0f});
    draw_colored_progress_bar("Hunger", people.hunger()[dense_idx],
                              ImVec4{0.86f, 0.50f, 0.18f, 1.0f});
    draw_colored_progress_bar("Thirst", people.thirst()[dense_idx],
                              ImVec4{0.22f, 0.62f, 0.92f, 1.0f});
    draw_colored_progress_bar("Fatigue", people.fatigue()[dense_idx],
                              ImVec4{0.58f, 0.44f, 0.86f, 1.0f});
    draw_colored_progress_bar("Warmth", people.warmth()[dense_idx],
                              ImVec4{0.88f, 0.70f, 0.28f, 1.0f});
    draw_colored_progress_bar("Social", people.social_need()[dense_idx],
                              ImVec4{0.24f, 0.72f, 0.66f, 1.0f});

    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Emotional & Crisis States");
    draw_colored_progress_bar("Fear", people.fear()[dense_idx],
                              ImVec4{0.84f, 0.68f, 0.26f, 1.0f});
    const bool gripped{has_flag(people.flags()[dense_idx], PersonFlag::InInferiorGrip)};
    draw_colored_progress_bar("Stress", people.stress()[dense_idx],
                              gripped ? ImVec4{0.94f, 0.26f, 0.24f, 1.0f}
                                      : ImVec4{0.88f, 0.42f, 0.36f, 1.0f},
                              gripped ? "GRIP >0.85" : "0.85 Grip");
    draw_colored_progress_bar("Anger", people.anger()[dense_idx],
                              ImVec4{0.82f, 0.24f, 0.26f, 1.0f});
    draw_colored_progress_bar("Grief", people.grief()[dense_idx],
                              ImVec4{0.44f, 0.52f, 0.64f, 1.0f});
}

void InspectorPanel::draw_person_personality_tab(const SimEngine& engine, DirectorState& director,
                                                 std::size_t dense_idx) {
    const PersonStorage& people{engine.people()};
    const CognitiveType type{people.cognitive_types()[dense_idx]};
    const auto& stack{TYPE_STACKS[to_index(type)]};
    const bool gripped{has_flag(people.flags()[dense_idx], PersonFlag::InInferiorGrip)};

    ImGui::Text("Stack:");
    ImGui::SameLine();
    static constexpr std::array<const char*, STACK_DEPTH> ROLES{{"Dom", "Aux", "Tert", "Inf"}};
    for (std::size_t i{0}; i < STACK_DEPTH; ++i) {
        const std::string_view fn_name{cognitive_function_name(stack[i])};
        const bool highlight_inf{gripped && i == 3u};
        if (highlight_inf) {
            ImGui::TextColored(ImVec4{0.98f, 0.65f, 0.22f, 1.0f}, "[%s: %.*s]", ROLES[i],
                               static_cast<int>(fn_name.size()), fn_name.data());
        } else {
            ImGui::Text("[%s: %.*s]", ROLES[i], static_cast<int>(fn_name.size()), fn_name.data());
        }
        if (i + 1u < STACK_DEPTH) {
            ImGui::SameLine();
        }
    }

    if (gripped) {
        const std::string_view inf_name{cognitive_function_name(stack[3])};
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{0.98f, 0.70f, 0.28f, 1.0f});
        ImGui::TextWrapped("INFERIOR GRIP ACTIVE - %.*s Override (Stress > 0.85, exit < 0.65)",
                           static_cast<int>(inf_name.size()), inf_name.data());
        ImGui::PopStyleColor();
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

    draw_trait_group("BASELINE", traits, BASELINE_TRAITS.size(), BASELINE_TRAITS.data());
    draw_trait_group("SOCIAL", traits, SOCIAL_TRAITS.size(), SOCIAL_TRAITS.data());
    draw_trait_group("RESOURCE & RISK", traits, RESOURCE_TRAITS.size(), RESOURCE_TRAITS.data());
    draw_trait_group("MORAL & COGNITIVE", traits, MORAL_TRAITS.size(), MORAL_TRAITS.data());
}

void InspectorPanel::draw_person_memory_and_tile_tab(const SimEngine& engine, std::size_t dense_idx,
                                                     TileCoord person_pos,
                                                     std::optional<TileCoord> selected_tile) {
    const MemoryRingBuffer& mems{engine.people().memories()[dense_idx]};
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
