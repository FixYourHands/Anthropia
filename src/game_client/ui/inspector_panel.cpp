#include "game_client/ui/inspector_panel.hpp"

#include "sim_core/agents/person_storage.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/social/name_table.hpp"
#include "sim_core/social/settlement_storage.hpp"

#include <imgui.h>

#include <algorithm>
#include <cfloat>
#include <string_view>

namespace sim::client {

void InspectorPanel::draw(SimEngine& engine, DirectorState& director,
                          std::optional<PersonId>& selected_person,
                          std::optional<SettlementId>& selected_settlement,
                          std::optional<TileCoord> selected_tile, SemanticZoomTier zoom_tier,
                          std::int32_t fps, std::size_t visible_chunks) {
    m_toolbar.draw(engine, director, zoom_tier, fps, visible_chunks);
    InspectorSelection selection{director, selected_person, selected_settlement};
    draw_inspector_window(engine, selection, selected_tile);
}

void InspectorPanel::draw_inspector_window(SimEngine& engine, InspectorSelection& selection,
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
    if (open && !draw_selected_person(engine, selection, selected_tile) &&
        !draw_selected_settlement(engine, selection, selected_tile)) {
        draw_empty_selection(engine, selection, selected_tile);
    }
    ImGui::End();
}

bool InspectorPanel::draw_selected_person(SimEngine& engine, InspectorSelection& selection,
                                          std::optional<TileCoord> selected_tile) {
    if (!selection.person.has_value()) {
        return false;
    }
    const PersonId person_id{*selection.person};
    const auto idx{engine.people().dense_index(person_id)};
    if (!idx.has_value()) {
        selection.person.reset();
        return false;
    }
    m_person.draw(engine, selection, person_id, *idx, selected_tile);
    return true;
}

bool InspectorPanel::draw_selected_settlement(const SimEngine& engine,
                                              InspectorSelection& selection,
                                              std::optional<TileCoord> selected_tile) {
    if (!selection.settlement.has_value()) {
        return false;
    }
    if (!engine.settlements().is_alive(*selection.settlement)) {
        selection.settlement.reset();
        return false;
    }
    m_settlement.draw(engine, selection, *selection.settlement, selected_tile);
    return true;
}

void InspectorPanel::draw_deceased_notice(DirectorState& director) {
    if (!director.deceased_selection.has_value()) {
        return;
    }
    ImGui::TextColored(ImVec4{0.96f, 0.62f, 0.42f, 1.0f},
                       "Person #%u died; the selection was cleared and Follow turned off.",
                       director.deceased_selection->index);
    if (ImGui::SmallButton("Dismiss")) {
        director.deceased_selection.reset();
    }
    ImGui::Separator();
}

void InspectorPanel::draw_empty_selection(const SimEngine& engine, InspectorSelection& selection,
                                          std::optional<TileCoord> selected_tile) {
    draw_deceased_notice(selection.director);
    ImGui::TextDisabled("No person or settlement selected.");
    ImGui::TextWrapped("Click any person or settlement territory on the map to inspect Utility AI "
                       "reasoning, vitals, stockpiles, structures, and memories.");
    if (!engine.people().empty() && ImGui::SmallButton("Inspect a Person")) {
        select_and_focus_person(engine, selection, engine.people().ids().front());
    }

    draw_settlement_index(engine, selection);

    if (selected_tile.has_value()) {
        ImGui::Separator();
        draw_tile_details(engine, *selected_tile);
    }
}

void InspectorPanel::draw_settlement_index(const SimEngine& engine,
                                           InspectorSelection& selection) {
    const auto& all_settlements{engine.settlements().settlements()};
    if (all_settlements.empty()) {
        return;
    }
    ImGui::Separator();
    ImGui::TextColored(ImVec4{0.94f, 0.80f, 0.36f, 1.0f}, "Tier 2 Settlements (%zu)",
                       all_settlements.size());
    ImGuiListClipper clipper{};
    clipper.Begin(static_cast<int>(all_settlements.size()));
    while (clipper.Step()) {
        for (int row{clipper.DisplayStart}; row < clipper.DisplayEnd; ++row) {
            const SettlementData& s{all_settlements[static_cast<std::size_t>(row)]};
            ImGui::PushID(row);
            if (small_button(civic_label(engine.name_table(), s.name_id, "Settlement"))) {
                selection.settlement = s.id;
                selection.director.request_focus_tile = s.center_pos;
            }
            same_line_if_fits(140.0f);
            ImGui::TextDisabled("%zu pop | %zu structs", s.residents.size(), s.structures.size());
            ImGui::PopID();
        }
    }
}

} // namespace sim::client
