// PersonInspector's Personality, Social and Skills & Tech tabs.
#include "game_client/ui/person_inspector.hpp"

#include "game_client/ui/ui_theme.hpp"
#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/core/sim_calendar.hpp"
#include "sim_core/knowledge/knowledge_registry.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/social/band_storage.hpp"
#include "sim_core/social/name_table.hpp"
#include "sim_core/social/settlement_storage.hpp"
#include "sim_core/social/social_graph.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <span>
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

void draw_trait_group(const char* title, const std::array<float, TRAIT_COUNT>& traits,
                      const PersonStorage& people, std::size_t dense_idx, bool show_base_tooltip,
                      std::span<const TraitGroupItem> items) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4{0.62f, 0.78f, 0.94f, 1.0f}, "%s", title);
    for (const TraitGroupItem& item : items) {
        const std::optional<float> base_val{
            show_base_tooltip ? std::optional<float>{people.trait_column(item.id)[dense_idx]}
                              : std::nullopt};
        draw_bipolar_trait_bar(item.negative_label, trait_name(item.id),
                               traits[to_index(item.id)], base_val);
    }
}

/// Four full-width Jungian stack cards; the inferior card is highlighted while gripped.
void draw_stack_cards(CognitiveType type, bool gripped) {
    static constexpr std::array<const char*, STACK_DEPTH> ROLES{{"Dom", "Aux", "Tert", "Inf"}};
    const auto& stack{TYPE_STACKS[to_index(type)]};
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
}

void draw_grip_banner(std::string_view inferior_name) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{0.28f, 0.11f, 0.11f, 0.92f});
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4{0.92f, 0.54f, 0.18f, 0.95f});
    if (ImGui::BeginChild("GripBanner", ImVec2{0.0f, 0.0f},
                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
        const ImVec2 p0{ImGui::GetCursorScreenPos()};
        ImDrawList* dl{ImGui::GetWindowDrawList()};
        dl->AddTriangleFilled(ImVec2{p0.x + 9.0f, p0.y + 4.0f}, ImVec2{p0.x + 1.0f, p0.y + 19.0f},
                              ImVec2{p0.x + 17.0f, p0.y + 19.0f}, IM_COL32(248, 174, 48, 255));
        dl->AddText(ImVec2{p0.x + 7.5f, p0.y + 6.0f}, IM_COL32(24, 16, 12, 255), "!");
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 24.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{0.99f, 0.72f, 0.28f, 1.0f});
        ImGui::TextWrapped("INFERIOR GRIP ACTIVE - %.*s Override (Stress > 0.85)",
                           static_cast<int>(inferior_name.size()), inferior_name.data());
        ImGui::PopStyleColor();
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 24.0f);
        ImGui::TextWrapped("Behavioral traits shifted until Stress drops below 0.65.");
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(2);
}

void draw_trait_groups(const PersonStorage& people, DirectorState& director,
                       std::size_t dense_idx, bool gripped) {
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
    draw_trait_group("BASELINE", traits, people, dense_idx, show_delta, BASELINE_TRAITS);
    draw_trait_group("SOCIAL", traits, people, dense_idx, show_delta, SOCIAL_TRAITS);
    draw_trait_group("RESOURCE & RISK", traits, people, dense_idx, show_delta, RESOURCE_TRAITS);
    draw_trait_group("MORAL & COGNITIVE", traits, people, dense_idx, show_delta, MORAL_TRAITS);
}

[[nodiscard]] bool has_kinship(const KinshipRecord* kin) noexcept {
    return kin != nullptr && (kin->partner.is_valid() || kin->parent_a.is_valid() ||
                              kin->parent_b.is_valid() || !kin->children.empty());
}

void draw_personal_mastery(const KnowledgeRegistry& registry, const KnowledgeMap& knowledge) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f},
                       "Personal Mastery XP (%zu / %zu domains)", knowledge.size(),
                       KNOWLEDGE_DOMAIN_COUNT);
    if (knowledge.empty()) {
        ImGui::TextDisabled("Zero Knowledge: no domains unlocked yet.");
        return;
    }
    for (const KnowledgeEntry& entry : knowledge.entries()) {
        const std::uint8_t lv{mastery_level_from_xp(entry.xp)};
        const ImVec4 bar_col{lv >= 3u   ? ImVec4{0.92f, 0.74f, 0.28f, 1.0f}
                             : lv == 2u ? ImVec4{0.34f, 0.84f, 0.48f, 1.0f}
                                        : ImVec4{0.26f, 0.74f, 0.40f, 1.0f}};
        draw_skill_progress_bar(registry.domain_name(entry.domain), lv, entry.xp,
                                KNOWLEDGE_MAX_XP, bar_col);
    }
}

void draw_civic_knowledge(const SimEngine& engine, std::size_t dense_idx) {
    const PersonStorage& people{engine.people()};
    const KnowledgeRegistry& reg{engine.knowledge_registry()};
    const ImVec4 bar_col{0.28f, 0.76f, 0.44f, 1.0f};
    if (const SettlementData* settlement{
            engine.settlements().try_get(people.settlement_ids()[dense_idx])};
        settlement != nullptr) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4{0.94f, 0.80f, 0.36f, 1.0f},
                           "Settlement Knowledge Union (%zu domains)",
                           settlement->knowledge_union.size());
        draw_knowledge_entries(reg, settlement->knowledge_union, bar_col);
    } else if (const BandData* band{engine.bands().try_get(people.band_ids()[dense_idx])};
               band != nullptr) {
        ImGui::Separator();
        ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Band Knowledge Union (%zu domains)",
                           band->knowledge_union.size());
        draw_knowledge_entries(reg, band->knowledge_union, bar_col);
    }
}

} // namespace

void PersonInspector::draw_personality_tab(const SimEngine& engine, DirectorState& director,
                                           std::size_t idx) {
    const PersonStorage& people{engine.people()};
    const CognitiveType type{people.cognitive_types()[idx]};
    const bool gripped{has_flag(people.flags()[idx], PersonFlag::InInferiorGrip)};

    ImGui::Spacing();
    draw_stack_cards(type, gripped);
    if (gripped) {
        draw_grip_banner(cognitive_function_name(TYPE_STACKS[to_index(type)][3]));
    }
    draw_trait_groups(people, director, idx, gripped);
}

void PersonInspector::draw_social_tab(const SimEngine& engine, InspectorSelection& selection,
                                      PersonId person_id, std::size_t idx) {
    const PersonStorage& people{engine.people()};
    const SettlementId settlement_id{people.settlement_ids()[idx]};

    ImGui::Spacing();
    bool selection_moved{false};
    if (const SettlementData* settlement{engine.settlements().try_get(settlement_id)};
        settlement != nullptr) {
        selection_moved =
            draw_settlement_residency(engine, selection, person_id, *settlement, settlement_id);
    } else {
        ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Tier 1 Band Membership");
        if (const BandData* band{engine.bands().try_get(people.band_ids()[idx])};
            band != nullptr) {
            selection_moved = draw_band_membership(engine, selection, person_id, *band);
        } else {
            ImGui::TextDisabled("Unbanded lone individual.");
        }
    }
    if (selection_moved) {
        return;
    }

    ImGui::Separator();
    draw_kinship(engine, selection, person_id);
    ImGui::Separator();
    draw_social_links(engine, selection, person_id);
}

bool PersonInspector::draw_settlement_residency(const SimEngine& engine,
                                                InspectorSelection& selection,
                                                PersonId person_id,
                                                const SettlementData& settlement,
                                                SettlementId settlement_id) {
    ImGui::TextColored(ImVec4{0.94f, 0.80f, 0.36f, 1.0f}, "Tier 2 Settlement Residency");
    const std::string_view label{
        civic_label(engine.name_table(), settlement.name_id, "Settlement")};
    ImGui::TextWrapped("%.*s (%zu residents, cap %u)  |  %s", static_cast<int>(label.size()),
                       label.data(), settlement.residents.size(), settlement.housing_capacity,
                       settlement.leader_id == person_id ? "Leader" : "Resident");
    ImGui::TextWrapped("Center (%d, %d)  |  Food: %.1f | Timber: %.1f | Stone: %.1f",
                       settlement.center_pos.x, settlement.center_pos.y,
                       static_cast<double>(settlement.stockpile.food),
                       static_cast<double>(settlement.stockpile.timber),
                       static_cast<double>(settlement.stockpile.stone));
    if (ImGui::SmallButton("Inspect Settlement")) {
        selection.settlement = settlement_id;
        selection.person.reset();
        return true;
    }
    const PersonId leader{settlement.leader_id};
    if (leader.is_valid() && leader != person_id && engine.people().is_alive(leader) &&
        inspect_person_button(engine, selection, leader, 110.0f)) {
        return true;
    }
    draw_threshold_bar("Stability", settlement.stability, ImVec4{0.28f, 0.78f, 0.46f, 1.0f},
                       0.45f, "Low", settlement.stability < 0.45f);
    return false;
}

bool PersonInspector::draw_band_membership(const SimEngine& engine,
                                           InspectorSelection& selection, PersonId person_id,
                                           const BandData& band) {
    const std::string_view label{civic_label(engine.name_table(), band.name_id, "Band")};
    ImGui::TextWrapped("%.*s (%zu members)  |  %s", static_cast<int>(label.size()), label.data(),
                       band.members.size(), band.leader_id == person_id ? "Leader" : "Member");
    ImGui::TextWrapped("Camp (%d, %d)  |  Pooled Food: %.2f", band.camp_pos.x, band.camp_pos.y,
                       static_cast<double>(band.pooled_food));
    if (band.leader_id.is_valid() && band.leader_id != person_id) {
        engine.resolve_person_name(band.leader_id, m_sub_name_scratch);
        ImGui::TextWrapped("Leader: %s", m_sub_name_scratch.c_str());
        if (engine.people().is_alive(band.leader_id) &&
            inspect_person_button(engine, selection, band.leader_id, 104.0f)) {
            return true;
        }
    }
    draw_threshold_bar("Cohesion", band.cohesion, ImVec4{0.32f, 0.72f, 0.92f, 1.0f},
                       BandStorage::SPLIT_COHESION_THRESHOLD, "Split",
                       band.cohesion < BandStorage::SPLIT_COHESION_THRESHOLD);
    if (!ImGui::CollapsingHeader("Band Members")) {
        return false;
    }
    const std::optional<PersonId> clicked{draw_person_list(
        engine, band.members, band.leader_id, PersonListRow::LeaderTag, m_sub_name_scratch)};
    if (!clicked.has_value()) {
        return false;
    }
    select_and_focus_person(engine, selection, *clicked);
    return true;
}

void PersonInspector::draw_kinship(const SimEngine& engine, InspectorSelection& selection,
                                   PersonId person_id) {
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Kinship & Family");
    const KinshipRecord* kin{engine.social_graph().kinship(person_id)};
    if (!has_kinship(kin)) {
        ImGui::TextDisabled("No recorded kinship ties yet.");
        return;
    }
    draw_kin_row(engine, selection, "Partner", kin->partner, 100);
    draw_kin_row(engine, selection, "Parent A", kin->parent_a, 101);
    draw_kin_row(engine, selection, "Parent B", kin->parent_b, 102);
    for (std::size_t c{0u}; c < kin->children.size(); ++c) {
        draw_kin_row(engine, selection, "Child", kin->children[c], 200 + static_cast<int>(c));
    }
}

void PersonInspector::draw_kin_row(const SimEngine& engine, InspectorSelection& selection,
                                   std::string_view role, PersonId relative, int button_id) {
    if (!relative.is_valid()) {
        return;
    }
    const int role_len{static_cast<int>(role.size())};
    const auto rel_idx{engine.people().dense_index(relative)};
    if (!rel_idx.has_value()) {
        // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage): %.*s bounds it
        ImGui::TextDisabled("%.*s: Deceased (#%u)", role_len, role.data(), relative.index);
        return;
    }
    engine.resolve_person_name(relative, m_sub_name_scratch);
    const CalendarDate rel_date{
        calendar_date_from_tick(engine.people().entry_ticks()[*rel_idx], engine.delta_hours())};
    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage): %.*s bounds it
    ImGui::Text("%.*s: %s (#%u, Day %llu)", role_len, role.data(), m_sub_name_scratch.c_str(),
                relative.index, static_cast<unsigned long long>(rel_date.world_day));
    ImGui::SameLine();
    ImGui::PushID(button_id);
    if (ImGui::SmallButton("Inspect")) {
        select_and_focus_person(engine, selection, relative);
    }
    ImGui::PopID();
}

void PersonInspector::draw_social_links(const SimEngine& engine, InspectorSelection& selection,
                                        PersonId person_id) {
    const auto links{engine.social_graph().links_for(person_id)};
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Social Graph Links (%zu)",
                       links.size());
    if (links.empty()) {
        ImGui::TextDisabled("No interpersonal bonds formed yet.");
        return;
    }
    for (std::size_t i{0u}; i < links.size(); ++i) {
        const SocialLink& link{links[i]};
        if (!engine.people().is_alive(link.target)) {
            continue;
        }
        engine.resolve_person_name(link.target, m_sub_name_scratch);
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::SmallButton(m_sub_name_scratch.c_str())) {
            select_and_focus_person(engine, selection, link.target);
        }
        same_line_if_fits(220.0f);
        ImGui::TextWrapped("Aff %+.2f | Tru %+.2f | Fer %.2f | Rsp %+.2f",
                           static_cast<double>(link.affection), static_cast<double>(link.trust),
                           static_cast<double>(link.fear), static_cast<double>(link.respect));
        ImGui::PopID();
    }
}

void PersonInspector::draw_knowledge_tab(const SimEngine& engine, std::size_t idx) {
    const KnowledgeRegistry& reg{engine.knowledge_registry()};
    const KnowledgeMap& kmap{engine.people().knowledge()[idx]};
    draw_personal_mastery(reg, kmap);
    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "DAG Prerequisites & Next Unlocks");
    draw_next_unlocks(reg, kmap);
    draw_civic_knowledge(engine, idx);
}

void PersonInspector::draw_next_unlocks(const KnowledgeRegistry& registry,
                                        const KnowledgeMap& knowledge) {
    for (const KnowledgeNodeDesc& node : registry.nodes()) {
        if (knowledge.xp(node.id) > 0.0f) {
            continue;
        }
        if (registry.can_learn(knowledge, node.id)) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{0.48f, 0.86f, 0.56f, 1.0f});
            ImGui::TextWrapped("[Ready] %.*s (%.*s)", static_cast<int>(node.name.size()),
                               node.name.data(), static_cast<int>(node.branch.size()),
                               node.branch.data());
            ImGui::PopStyleColor();
        } else if (node.prereq_count > 0u) {
            const std::string_view req_name{registry.domain_name(node.prereqs[0].domain)};
            ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
            ImGui::TextWrapped("[Locked] %.*s <- %.*s (%.0f XP)",
                               static_cast<int>(node.name.size()), node.name.data(),
                               static_cast<int>(req_name.size()), req_name.data(),
                               static_cast<double>(node.prereqs[0].min_xp));
            ImGui::PopStyleColor();
        }
    }
}

} // namespace sim::client
