#pragma once

#include "game_client/render/iso_camera.hpp"
#include "game_client/render/world_renderer.hpp"
#include "game_client/ui/ui_theme.hpp"
#include "sim_core/core/sim_types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace sim {
class SimEngine;
} // namespace sim

namespace sim::client {

/// Active mouse click tool in Observer / Director mode.
enum class DirectorBrush : std::uint8_t {
    Inspect = 0,
    SpawnPerson,
    SpawnPrey,
    SpawnPredator,
    PaintRiver,
    PaintGrassFlora,
    SpikeStress,
    TriggerThreat
};

/// Mutable UI state shared between ObserverApp and InspectorPanel.
struct DirectorState {
    bool paused{false};
    int speed_multiplier{1};
    bool request_step_once{false};
    bool request_reseed{false};
    std::uint64_t next_seed{42u};
    std::size_t request_spawn_people{0u};
    bool pop_locked{false};
    DirectorBrush brush{DirectorBrush::Inspect};
    MapMode map_mode{MapMode::Terrain};
    int spawn_cognitive_type_idx{-1};
    bool follow_selected{false};
    bool highlight_group{false};
    bool show_effective_traits{true};
    bool show_minimap{true};
    std::optional<TileCoord> request_focus_tile{};
};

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
    void draw_observer_toolbar(const SimEngine& engine, DirectorState& director,
                               SemanticZoomTier zoom_tier, std::int32_t fps,
                               std::size_t visible_chunks);
    void draw_inspector_window(SimEngine& engine, DirectorState& director,
                               std::optional<PersonId>& selected_person,
                               std::optional<SettlementId>& selected_settlement,
                               std::optional<TileCoord> selected_tile);
    void draw_settlement_inspector(const SimEngine& engine, DirectorState& director,
                                   SettlementId settlement_id,
                                   std::optional<PersonId>& selected_person,
                                   std::optional<SettlementId>& selected_settlement,
                                   std::optional<TileCoord> selected_tile);
    void draw_person_overview_tab(const SimEngine& engine, std::size_t dense_idx,
                                  PersonId person_id);
    void draw_person_personality_tab(const SimEngine& engine, DirectorState& director,
                                     std::size_t dense_idx);
    void draw_person_social_tab(const SimEngine& engine, DirectorState& director,
                                std::size_t dense_idx, PersonId person_id,
                                std::optional<PersonId>& selected_person,
                                std::optional<SettlementId>& selected_settlement);
    void draw_person_knowledge_tab(const SimEngine& engine, std::size_t dense_idx);
    void draw_person_memory_and_tile_tab(const SimEngine& engine, std::size_t dense_idx,
                                         TileCoord person_pos,
                                         std::optional<TileCoord> selected_tile);
    void draw_tile_details(const SimEngine& engine, TileCoord tile);

    std::string m_name_scratch{};
    std::string m_sub_name_scratch{};
    ViewportLayoutState m_toolbar_layout{};
    ViewportLayoutState m_inspector_layout{};
    int m_add_pop_amount{500};
};

} // namespace sim::client
