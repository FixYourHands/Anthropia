#pragma once

#include "game_client/ui/inspector_widgets.hpp"
#include "sim_core/core/sim_types.hpp"

#include <optional>
#include <string>

namespace sim {
class SimEngine;
struct SettlementData;
} // namespace sim

namespace sim::client {

/// The Settlement view of the Inspector window: civic metrics, stockpiles, structures,
/// residents and knowledge.
class SettlementInspector final {
public:
    /// Draws settlement_id, which the caller has checked is alive.
    void draw(const SimEngine& engine, InspectorSelection& selection, SettlementId settlement_id,
              std::optional<TileCoord> selected_tile);

private:
    void draw_header(const SimEngine& engine, InspectorSelection& selection,
                     const SettlementData& s);
    /// Returns true when the selection moved to the leader: stop drawing this settlement.
    [[nodiscard]] bool draw_civic_metrics(const SimEngine& engine, InspectorSelection& selection,
                                          const SettlementData& s);
    static void draw_stockpiles(const SettlementData& s);
    static void draw_structures(const SettlementData& s);
    /// Returns true when the selection moved to a resident: stop drawing this settlement.
    [[nodiscard]] bool draw_resident_list(const SimEngine& engine, InspectorSelection& selection,
                                          const SettlementData& s);
    static void draw_knowledge_union(const SimEngine& engine, const SettlementData& s);

    std::string m_name_scratch{};
};

} // namespace sim::client
