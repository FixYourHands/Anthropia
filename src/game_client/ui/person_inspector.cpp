#include "game_client/ui/person_inspector.hpp"

#include "game_client/ui/ui_theme.hpp"
#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/core/sim_calendar.hpp"
#include "sim_core/sim_command.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/social/band_storage.hpp"
#include "sim_core/social/name_table.hpp"
#include "sim_core/social/settlement_storage.hpp"

#include <imgui.h>

#include <cstdint>
#include <cstdio>
#include <string_view>

namespace sim::client {

namespace {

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

/// True when the person leads their settlement, or their band if they have no settlement.
[[nodiscard]] bool is_group_leader(const SimEngine& engine, PersonId person_id,
                                   std::size_t idx) {
    const PersonStorage& people{engine.people()};
    const SettlementData* settlement{engine.settlements().try_get(people.settlement_ids()[idx])};
    if (settlement != nullptr) {
        return settlement->leader_id == person_id;
    }
    const BandData* band{engine.bands().try_get(people.band_ids()[idx])};
    return band != nullptr && band->leader_id == person_id;
}

void draw_type_badge(CognitiveType type) {
    const ImVec4 type_col{cognitive_badge_color(type)};
    const ImU32 badge_bg{IM_COL32(static_cast<int>(type_col.x * 130.0f),
                                  static_cast<int>(type_col.y * 130.0f),
                                  static_cast<int>(type_col.z * 130.0f), 255)};
    const ImU32 badge_border{IM_COL32(static_cast<int>(type_col.x * 230.0f),
                                      static_cast<int>(type_col.y * 230.0f),
                                      static_cast<int>(type_col.z * 230.0f), 255)};
    draw_pill_badge(cognitive_type_name(type), badge_bg, badge_border,
                    IM_COL32(236, 244, 250, 255), 48.0f);
}

void draw_stack_badge(CognitiveType type) {
    const auto& stack{TYPE_STACKS[to_index(type)]};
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
}

void draw_civic_badge(const SimEngine& engine, std::size_t idx) {
    const PersonStorage& people{engine.people()};
    const SettlementData* settlement{engine.settlements().try_get(people.settlement_ids()[idx])};
    const BandData* band{engine.bands().try_get(people.band_ids()[idx])};
    if (settlement == nullptr && band == nullptr) {
        return;
    }
    const std::string_view label{
        settlement != nullptr ? civic_label(engine.name_table(), settlement->name_id, "Settlement")
                              : civic_label(engine.name_table(), band->name_id, "Band")};
    same_line_if_fits(ImGui::CalcTextSize(label.data(), label.data() + label.size()).x + 20.0f);
    if (settlement != nullptr) {
        draw_pill_badge(label, IM_COL32(62, 52, 22, 255), IM_COL32(236, 194, 72, 255),
                        IM_COL32(252, 232, 162, 255));
    } else {
        draw_pill_badge(label, IM_COL32(30, 56, 72, 255), IM_COL32(78, 174, 224, 255),
                        IM_COL32(184, 232, 252, 255));
    }
}

void draw_score_breakdown(const DecisionExplanation& explanation) {
    char score_buf[32]{};
    const ScoreBreakdown& score{explanation.score};
    std::snprintf(score_buf, sizeof(score_buf), "Score now: %.2f",
                  static_cast<double>(score.total));
    const float score_w{ImGui::CalcTextSize(score_buf).x + 20.0f};
    ImGui::SameLine();
    if (ImGui::GetContentRegionAvail().x >= score_w) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (ImGui::GetContentRegionAvail().x - score_w));
    } else {
        ImGui::NewLine();
    }
    draw_pill_badge(score_buf, IM_COL32(26, 56, 74, 255), IM_COL32(68, 174, 202, 255),
                    IM_COL32(180, 236, 248, 255));

    ImGui::TextWrapped("Breakdown: Urgency %.2f  x  Context %.2f  x  Knowledge %.2f",
                       static_cast<double>(score.base_urgency),
                       static_cast<double>(score.local_context),
                       static_cast<double>(score.knowledge_gate));
    if (score.total > 0.0f) {
        ImGui::TextWrapped("  x  Trait %.2f  x  Lens %.2f  x  Momentum %.2f",
                           static_cast<double>(score.trait_multiplier),
                           static_cast<double>(score.appraisal_lens),
                           static_cast<double>(score.momentum));
    } else {
        ImGui::TextDisabled("Gated to 0 now (no urgency, context or knowledge).");
    }

    const std::string_view t1{trait_name(explanation.top_trait_1)};
    const std::string_view t2{trait_name(explanation.top_trait_2)};
    ImGui::TextWrapped("Drivers: %.*s (%+.2f)  |  %.*s (%+.2f)", static_cast<int>(t1.size()),
                       t1.data(), static_cast<double>(explanation.top_trait_1_contrib),
                       static_cast<int>(t2.size()), t2.data(),
                       static_cast<double>(explanation.top_trait_2_contrib));
}

} // namespace

void PersonInspector::draw(SimEngine& engine, InspectorSelection& selection, PersonId person_id,
                           std::size_t idx, std::optional<TileCoord> selected_tile) {
    draw_header(engine, person_id, idx);
    ImGui::Spacing();
    draw_action_buttons(engine, selection.director, person_id, engine.people().positions()[idx]);
    ImGui::Separator();
    draw_tabs(engine, selection, person_id, idx, selected_tile);
}

void PersonInspector::draw_header(const SimEngine& engine, PersonId person_id, std::size_t idx) {
    const PersonStorage& people{engine.people()};
    const std::uint8_t flags{people.flags()[idx]};
    // Concept-matched Header Card: Portrait + Identity + Type & Status Badges
    draw_procedural_portrait(person_id, people.sexes()[idx], people.cognitive_types()[idx],
                             has_flag(flags, PersonFlag::InInferiorGrip),
                             has_flag(flags, PersonFlag::ThreatInterrupted), 64.0f);
    ImGui::SameLine(0.0f, 12.0f);
    ImGui::BeginGroup();
    draw_identity_line(engine, person_id, idx);
    draw_life_lines(engine, person_id, idx);
    draw_status_badges(engine, idx);
    ImGui::EndGroup();
}

void PersonInspector::draw_identity_line(const SimEngine& engine, PersonId person_id,
                                         std::size_t idx) {
    engine.resolve_person_name(person_id, m_name_scratch);
    ImGui::SetWindowFontScale(1.18f);
    ImGui::TextUnformatted(m_name_scratch.c_str());
    ImGui::SetWindowFontScale(1.0f);
    if (is_group_leader(engine, person_id, idx)) {
        same_line_if_fits(66.0f);
        draw_pill_badge("Leader", IM_COL32(24, 68, 38, 255), IM_COL32(86, 248, 128, 255),
                        IM_COL32(174, 252, 196, 255));
    }
    same_line_if_fits(56.0f);
    draw_type_badge(engine.people().cognitive_types()[idx]);
}

void PersonInspector::draw_life_lines(const SimEngine& engine, PersonId person_id,
                                      std::size_t idx) {
    const PersonStorage& people{engine.people()};
    const TileCoord pos{people.positions()[idx]};
    ImGui::TextWrapped("Age %.0f  |  %s  |  #%u  |  Tile (%d, %d)",
                       static_cast<double>(people.ages()[idx]),
                       people.sexes()[idx] == BiologicalSex::Female ? "Female" : "Male",
                       person_id.index, pos.x, pos.y);

    const CalendarDate entry_date{
        calendar_date_from_tick(people.entry_ticks()[idx], engine.delta_hours())};
    format_calendar_date(entry_date, m_sub_name_scratch);
    const bool native_born{has_flag(people.flags()[idx], PersonFlag::NativeBorn)};
    ImGui::TextWrapped("%s: %s (Day %llu)", native_born ? "Born" : "Entered World",
                       m_sub_name_scratch.c_str(),
                       static_cast<unsigned long long>(entry_date.world_day));
}

void PersonInspector::draw_status_badges(const SimEngine& engine, std::size_t idx) {
    const PersonStorage& people{engine.people()};
    draw_pill_badge(action_participle(people.current_actions()[idx]), IM_COL32(28, 66, 86, 255),
                    IM_COL32(72, 198, 224, 255), IM_COL32(138, 236, 252, 255));
    draw_stack_badge(people.cognitive_types()[idx]);
    draw_civic_badge(engine, idx);
    if (has_flag(people.flags()[idx], PersonFlag::InInferiorGrip)) {
        same_line_if_fits(106.0f);
        draw_pill_badge("INFERIOR GRIP", IM_COL32(82, 46, 22, 255), IM_COL32(246, 168, 48, 255),
                        IM_COL32(252, 204, 104, 255));
    }
    if (has_flag(people.flags()[idx], PersonFlag::ThreatInterrupted)) {
        same_line_if_fits(66.0f);
        draw_pill_badge("THREAT", IM_COL32(86, 28, 32, 255), IM_COL32(236, 76, 76, 255),
                        IM_COL32(252, 178, 178, 255));
    }
}

void PersonInspector::draw_action_buttons(SimEngine& engine, DirectorState& director,
                                          PersonId person_id, TileCoord pos) {
    // Queued, not applied: the sim changes only at a tick boundary (audit P1-O).
    if (ImGui::SmallButton("Spike Stress +0.35")) {
        engine.enqueue(AdjustStress{person_id, DIRECTOR_STRESS_SPIKE});
    }
    same_line_if_fits(74.0f);
    if (ImGui::SmallButton("Threaten")) {
        engine.enqueue(Threaten{person_id, pos});
    }
    same_line_if_fits(96.0f);
    if (ImGui::SmallButton("Snap Camera")) {
        director.request_focus_tile = pos;
    }
    ImGui::Checkbox("Highlight Group", &director.highlight_group);
    same_line_if_fits(120.0f);
    ImGui::Checkbox("Follow Camera", &director.follow_selected);
}

void PersonInspector::draw_tabs(const SimEngine& engine, InspectorSelection& selection,
                                PersonId person_id, std::size_t idx,
                                std::optional<TileCoord> selected_tile) {
    if (!ImGui::BeginTabBar("PersonInspectorTabs")) {
        return;
    }
    if (ImGui::BeginTabItem("Overview")) {
        draw_overview_tab(engine, idx, person_id);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Personality")) {
        draw_personality_tab(engine, selection.director, idx);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Social")) {
        draw_social_tab(engine, selection, person_id, idx);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Skills & Tech")) {
        draw_knowledge_tab(engine, idx);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Memory & Tile")) {
        draw_memory_and_tile_tab(engine, idx, engine.people().positions()[idx], selected_tile);
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}

void PersonInspector::draw_overview_tab(const SimEngine& engine, std::size_t idx,
                                        PersonId person_id) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Current Action & Utility AI - Why?");
    draw_decision_card(engine, idx, person_id);
    draw_vitals(engine.people(), idx);
}

void PersonInspector::draw_decision_card(const SimEngine& engine, std::size_t idx,
                                         PersonId person_id) {
    const PersonStorage& people{engine.people()};
    const ActionId action{people.current_actions()[idx]};
    // Re-scored now by the simulation's own scorer, with the context it would see now.
    std::optional<DecisionExplanation> explanation{};
    if (const auto ctx{engine.local_context(person_id)}; ctx.has_value()) {
        explanation = people.explain_decision(person_id, action, *ctx);
    }

    if (ImGui::BeginChild("ActionWhyCard", ImVec2{0.0f, 0.0f},
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("Action:");
        ImGui::SameLine();
        draw_pill_badge(action_name(action), IM_COL32(28, 66, 86, 255),
                        IM_COL32(72, 198, 224, 255), IM_COL32(138, 236, 252, 255));
        same_line_if_fits(64.0f);
        ImGui::TextDisabled("(lock %u)", static_cast<unsigned>(people.action_lock_ticks()[idx]));
        if (explanation.has_value()) {
            draw_score_breakdown(*explanation);
        }
    }
    ImGui::EndChild();
}

void PersonInspector::draw_vitals(const PersonStorage& people, std::size_t idx) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Biological Vitals & Needs");
    draw_threshold_bar("Health", people.health()[idx], ImVec4{0.26f, 0.78f, 0.36f, 1.0f});
    draw_threshold_bar("Hunger", people.hunger()[idx], ImVec4{0.86f, 0.50f, 0.18f, 1.0f});
    draw_threshold_bar("Thirst", people.thirst()[idx], ImVec4{0.22f, 0.62f, 0.92f, 1.0f});
    draw_threshold_bar("Fatigue", people.fatigue()[idx], ImVec4{0.58f, 0.44f, 0.86f, 1.0f});
    draw_threshold_bar("Warmth", people.warmth()[idx], ImVec4{0.88f, 0.70f, 0.28f, 1.0f});
    draw_threshold_bar("Social", people.social_need()[idx], ImVec4{0.24f, 0.72f, 0.66f, 1.0f});

    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Emotional & Crisis States");
    draw_threshold_bar("Fear", people.fear()[idx], ImVec4{0.84f, 0.68f, 0.26f, 1.0f});
    const bool gripped{has_flag(people.flags()[idx], PersonFlag::InInferiorGrip)};
    draw_threshold_bar("Stress", people.stress()[idx],
                       gripped ? ImVec4{0.94f, 0.26f, 0.24f, 1.0f}
                               : ImVec4{0.88f, 0.42f, 0.34f, 1.0f},
                       PersonStorage::INFERIOR_GRIP_ENTER_THRESHOLD, "0.85 Grip", gripped);
    draw_threshold_bar("Anger", people.anger()[idx], ImVec4{0.82f, 0.24f, 0.26f, 1.0f});
    draw_threshold_bar("Grief", people.grief()[idx], ImVec4{0.44f, 0.52f, 0.64f, 1.0f});
}

void PersonInspector::draw_memory_and_tile_tab(const SimEngine& engine, std::size_t idx,
                                               TileCoord person_pos,
                                               std::optional<TileCoord> selected_tile) {
    const MemoryRingBuffer& mems{engine.people().memories()[idx]};
    ImGui::Spacing();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Short-Term Memory (%u / %zu)",
                       static_cast<unsigned>(mems.count), MemoryRingBuffer::CAPACITY);
    if (mems.count == 0u) {
        ImGui::TextDisabled("No episodic memories recorded yet.");
    }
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

    ImGui::Separator();
    draw_tile_details(engine, selected_tile.value_or(person_pos));
}

} // namespace sim::client
