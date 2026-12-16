#pragma once

#include "game_client/ui/inspector_widgets.hpp"
#include "sim_core/core/sim_types.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace sim {
class KnowledgeMap;
class KnowledgeRegistry;
class PersonStorage;
class SimEngine;
struct BandData;
struct SettlementData;
} // namespace sim

namespace sim::client {

/// The Person view of the Inspector window: header card, Director buttons and five tabs.
/// The tabs live in person_inspector_tabs.cpp.
class PersonInspector final {
public:
    /// Draws person_id at dense index idx, which the caller resolved this frame. engine is
    /// mutable only to enqueue the Spike Stress and Threaten commands (audit P1-O).
    void draw(SimEngine& engine, InspectorSelection& selection, PersonId person_id,
              std::size_t idx, std::optional<TileCoord> selected_tile);

private:
    // Header card (person_inspector.cpp).
    void draw_header(const SimEngine& engine, PersonId person_id, std::size_t idx);
    void draw_identity_line(const SimEngine& engine, PersonId person_id, std::size_t idx);
    void draw_life_lines(const SimEngine& engine, PersonId person_id, std::size_t idx);
    static void draw_status_badges(const SimEngine& engine, std::size_t idx);
    static void draw_action_buttons(SimEngine& engine, DirectorState& director,
                                    PersonId person_id, TileCoord pos);
    void draw_tabs(const SimEngine& engine, InspectorSelection& selection, PersonId person_id,
                   std::size_t idx, std::optional<TileCoord> selected_tile);

    // Overview and Memory tabs (person_inspector.cpp).
    static void draw_overview_tab(const SimEngine& engine, std::size_t idx, PersonId person_id);
    static void draw_decision_card(const SimEngine& engine, std::size_t idx, PersonId person_id);
    static void draw_vitals(const PersonStorage& people, std::size_t idx);
    static void draw_memory_and_tile_tab(const SimEngine& engine, std::size_t idx,
                                         TileCoord person_pos,
                                         std::optional<TileCoord> selected_tile);

    // Personality, Social and Knowledge tabs (person_inspector_tabs.cpp).
    static void draw_personality_tab(const SimEngine& engine, DirectorState& director,
                                     std::size_t idx);
    void draw_social_tab(const SimEngine& engine, InspectorSelection& selection,
                         PersonId person_id, std::size_t idx);
    /// The settlement or band block. Returns true when the selection moved away from the person.
    [[nodiscard]] bool draw_settlement_residency(const SimEngine& engine,
                                                 InspectorSelection& selection,
                                                 PersonId person_id,
                                                 const SettlementData& settlement,
                                                 SettlementId settlement_id);
    [[nodiscard]] bool draw_band_membership(const SimEngine& engine,
                                            InspectorSelection& selection, PersonId person_id,
                                            const BandData& band);
    void draw_kinship(const SimEngine& engine, InspectorSelection& selection, PersonId person_id);
    void draw_kin_row(const SimEngine& engine, InspectorSelection& selection,
                      std::string_view role, PersonId relative, int button_id);
    void draw_social_links(const SimEngine& engine, InspectorSelection& selection,
                           PersonId person_id);
    static void draw_knowledge_tab(const SimEngine& engine, std::size_t idx);
    static void draw_next_unlocks(const KnowledgeRegistry& registry,
                                  const KnowledgeMap& knowledge);

    std::string m_name_scratch{};
    std::string m_sub_name_scratch{};
};

} // namespace sim::client
