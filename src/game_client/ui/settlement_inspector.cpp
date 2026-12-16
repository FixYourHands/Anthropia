#include "game_client/ui/settlement_inspector.hpp"

#include "game_client/ui/ui_theme.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/core/sim_calendar.hpp"
#include "sim_core/knowledge/knowledge_registry.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/social/name_table.hpp"
#include "sim_core/social/settlement_storage.hpp"

#include <imgui.h>

#include <cstdio>
#include <string_view>

namespace sim::client {

namespace {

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

void draw_structure_row(const StructureRecord& rec) {
    const double percent{static_cast<double>(rec.progress * 100.0f)};
    if (rec.kind == StructureKind::CropPlot) {
        ImGui::Text("Crop Plot (%d, %d) - %s (%.0f%%)", rec.pos.x, rec.pos.y,
                    rec.progress >= 1.0f ? "Ripe!" : "Growing", percent);
        return;
    }
    ImGui::Text("%s (%d, %d) - %s (%.0f%%)", structure_kind_name(rec.kind), rec.pos.x,
                rec.pos.y, rec.built ? "Built" : "Building", percent);
}

} // namespace

void SettlementInspector::draw(const SimEngine& engine, InspectorSelection& selection,
                               SettlementId settlement_id,
                               std::optional<TileCoord> selected_tile) {
    const SettlementData* s{engine.settlements().try_get(settlement_id)};
    if (s == nullptr) {
        return;
    }

    draw_header(engine, selection, *s);
    if (draw_civic_metrics(engine, selection, *s)) {
        return;
    }
    draw_stockpiles(*s);
    draw_structures(*s);
    if (draw_resident_list(engine, selection, *s)) {
        return;
    }
    draw_knowledge_union(engine, *s);

    if (selected_tile.has_value()) {
        ImGui::Separator();
        draw_tile_details(engine, *selected_tile);
    }
}

void SettlementInspector::draw_header(const SimEngine& engine, InspectorSelection& selection,
                                      const SettlementData& s) {
    const std::string_view label{civic_label(engine.name_table(), s.name_id, "Settlement")};
    ImGui::SetWindowFontScale(1.18f);
    ImGui::TextColored(ImVec4{0.96f, 0.82f, 0.38f, 1.0f}, "%.*s",
                       static_cast<int>(label.size()), label.data());
    ImGui::SetWindowFontScale(1.0f);
    same_line_if_fits(120.0f);
    draw_pill_badge("TIER 2 SETTLEMENT", IM_COL32(62, 52, 22, 255), IM_COL32(236, 194, 72, 255),
                    IM_COL32(252, 232, 162, 255));

    const CalendarDate founded_date{calendar_date_from_tick(s.founded_tick, engine.delta_hours())};
    format_calendar_date(founded_date, m_name_scratch);
    ImGui::TextWrapped("Center (%d, %d) | Radius %d | Founded %s (Day %llu)", s.center_pos.x,
                       s.center_pos.y, s.territory_radius, m_name_scratch.c_str(),
                       static_cast<unsigned long long>(founded_date.world_day));

    if (ImGui::SmallButton("Center Camera")) {
        selection.director.request_focus_tile = s.center_pos;
    }
    same_line_if_fits(110.0f);
    if (ImGui::SmallButton("Clear Selection")) {
        selection.settlement.reset();
    }
}

bool SettlementInspector::draw_civic_metrics(const SimEngine& engine,
                                             InspectorSelection& selection,
                                             const SettlementData& s) {
    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Civic Metrics & Governance");
    ImGui::TextWrapped("Residents: %zu  |  Housing Capacity: %u  |  Avg Stress: %.2f",
                       s.residents.size(), s.housing_capacity, static_cast<double>(s.avg_stress));
    if (s.leader_id.is_valid() && engine.people().is_alive(s.leader_id)) {
        engine.resolve_person_name(s.leader_id, m_name_scratch);
        ImGui::Text("Leader: %s", m_name_scratch.c_str());
        if (inspect_person_button(engine, selection, s.leader_id, 104.0f)) {
            return true;
        }
    } else {
        ImGui::TextDisabled("Leader: None");
    }

    draw_threshold_bar("Stability", s.stability, ImVec4{0.28f, 0.78f, 0.46f, 1.0f}, 0.45f, "Low",
                       s.stability < 0.45f);
    draw_threshold_bar("Unrest", s.unrest, ImVec4{0.86f, 0.36f, 0.32f, 1.0f});
    return false;
}

void SettlementInspector::draw_stockpiles(const SettlementData& s) {
    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Permanent Stockpiles");
    draw_stockpile_bar("Food", s.stockpile.food, s.stockpile.food_cap,
                       ImVec4{0.42f, 0.78f, 0.32f, 1.0f});
    draw_stockpile_bar("Timber", s.stockpile.timber, s.stockpile.material_cap,
                       ImVec4{0.68f, 0.48f, 0.24f, 1.0f});
    draw_stockpile_bar("Stone", s.stockpile.stone, s.stockpile.material_cap,
                       ImVec4{0.58f, 0.62f, 0.68f, 1.0f});
    draw_stockpile_bar("Flint", s.stockpile.flint, s.stockpile.material_cap,
                       ImVec4{0.34f, 0.40f, 0.48f, 1.0f});
    draw_stockpile_bar("Clay", s.stockpile.clay, s.stockpile.material_cap,
                       ImVec4{0.76f, 0.44f, 0.28f, 1.0f});
}

void SettlementInspector::draw_structures(const SettlementData& s) {
    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Structures & Crop Plots (%zu)",
                       s.structures.size());
    if (s.structures.empty()) {
        ImGui::TextDisabled("No structures built yet.");
        return;
    }
    for (const StructureRecord& rec : s.structures) {
        draw_structure_row(rec);
    }
}

bool SettlementInspector::draw_resident_list(const SimEngine& engine,
                                             InspectorSelection& selection,
                                             const SettlementData& s) {
    ImGui::Separator();
    if (!ImGui::CollapsingHeader("Residents", ImGuiTreeNodeFlags_DefaultOpen)) {
        return false;
    }
    const std::optional<PersonId> clicked{draw_person_list(
        engine, s.residents, s.leader_id, PersonListRow::ActionAndLeader, m_name_scratch)};
    if (!clicked.has_value()) {
        return false;
    }
    select_and_focus_person(engine, selection, *clicked);
    return true;
}

void SettlementInspector::draw_knowledge_union(const SimEngine& engine, const SettlementData& s) {
    if (!ImGui::CollapsingHeader("Knowledge Union")) {
        return;
    }
    if (s.knowledge_union.empty()) {
        ImGui::TextDisabled("No recorded knowledge yet.");
        return;
    }
    draw_knowledge_entries(engine.knowledge_registry(), s.knowledge_union,
                           ImVec4{0.28f, 0.76f, 0.44f, 1.0f});
}

} // namespace sim::client
