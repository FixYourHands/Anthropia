#pragma once

#include "game_client/render/lod_policy.hpp"
#include "game_client/ui/director_toolbar.hpp"
#include "game_client/ui/inspector_widgets.hpp"
#include "game_client/ui/person_inspector.hpp"
#include "game_client/ui/settlement_inspector.hpp"
#include "game_client/ui/ui_theme.hpp"
#include "sim_core/core/sim_types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace sim {
class SimEngine;
} // namespace sim

namespace sim::client {

/// Dear ImGui Observer toolbar, Director brush controls, and Person/Settlement Inspector panel.
class InspectorPanel final {
public:
    /// Draws all Observer/Director ImGui windows for the current frame.
    void draw(SimEngine& engine, DirectorState& director,
              std::optional<PersonId>& selected_person,
              std::optional<SettlementId>& selected_settlement,
              std::optional<TileCoord> selected_tile, SemanticZoomTier zoom_tier,
              std::int32_t fps, std::size_t visible_chunks);

private:
    void draw_inspector_window(SimEngine& engine, InspectorSelection& selection,
                               std::optional<TileCoord> selected_tile);
    /// Each returns true when it drew its view; a dead selection is cleared and returns false.
    [[nodiscard]] bool draw_selected_person(SimEngine& engine, InspectorSelection& selection,
                                            std::optional<TileCoord> selected_tile);
    [[nodiscard]] bool draw_selected_settlement(const SimEngine& engine,
                                                InspectorSelection& selection,
                                                std::optional<TileCoord> selected_tile);
    /// Says that the selected person died, until dismissed or another person is selected.
    static void draw_deceased_notice(DirectorState& director);
    static void draw_empty_selection(const SimEngine& engine, InspectorSelection& selection,
                                     std::optional<TileCoord> selected_tile);
    static void draw_settlement_index(const SimEngine& engine, InspectorSelection& selection);

    DirectorToolbar m_toolbar{};
    PersonInspector m_person{};
    SettlementInspector m_settlement{};
    ViewportLayoutState m_inspector_layout{};
};

} // namespace sim::client
