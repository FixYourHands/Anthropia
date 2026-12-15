#pragma once

#include "sim_core/core/engine_key.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/core/slot_map.hpp"
#include "sim_core/knowledge/knowledge_registry.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace sim {

class PersonStorage;
class SocialGraph;
class WorldGrid;

/// Multi-resource permanent stockpile owned by a Tier 2 Settlement.
struct StockpileInventory {
    static constexpr float BASE_FOOD_CAP{80.0f};
    static constexpr float BASE_MATERIAL_CAP{60.0f};
    static constexpr float GRANARY_FOOD_BONUS{80.0f};
    static constexpr float GRANARY_MATERIAL_BONUS{40.0f};

    float food{0.0f};
    float timber{0.0f};
    float stone{0.0f};
    float flint{0.0f};
    float clay{0.0f};
    float food_cap{BASE_FOOD_CAP};
    float material_cap{BASE_MATERIAL_CAP};
};

/// Material cost required to initiate construction of a settlement structure.
struct StructureCost {
    float timber{0.0f};
    float stone{0.0f};
    float flint{0.0f};
    float clay{0.0f};
};

/// Returns the static material cost for constructing a given StructureKind.
[[nodiscard]] constexpr StructureCost structure_cost(StructureKind kind) noexcept {
    switch (kind) {
    case StructureKind::Hearth:
        return StructureCost{2.0f, 2.0f, 0.0f, 0.0f};
    case StructureKind::Hut:
        return StructureCost{6.0f, 0.0f, 0.0f, 2.0f};
    case StructureKind::Granary:
        return StructureCost{6.0f, 3.0f, 0.0f, 3.0f};
    case StructureKind::CropPlot:
        return StructureCost{1.0f, 0.0f, 1.0f, 0.0f};
    case StructureKind::Workshop:
        return StructureCost{5.0f, 3.0f, 1.0f, 2.0f};
    case StructureKind::None:
    case StructureKind::Count:
        break;
    }
    return StructureCost{};
}

/// Permanent structure or tended crop plot owned by a Settlement.
struct StructureRecord {
    StructureKind kind{StructureKind::None};
    TileCoord pos{0, 0};
    float hp{1.0f};
    float progress{0.0f};
    std::uint8_t level{1u};
    bool built{false};
};

/// Tier 2 permanent Settlement aggregating residents, territory, stockpiles, structures, and
/// cumulative knowledge.
struct SettlementData {
    SettlementId id{};
    std::uint32_t name_id{0u};
    TileCoord center_pos{0, 0};
    std::int32_t territory_radius{6};
    std::uint64_t founded_tick{0u};
    std::uint8_t color_index{0u};
    PersonId leader_id{};
    std::vector<PersonId> residents{};
    StockpileInventory stockpile{};
    std::vector<StructureRecord> structures{};
    std::uint32_t housing_capacity{0u};
    float avg_stress{0.0f};
    float stability{0.85f};
    float unrest{0.0f};
    KnowledgeMap knowledge_union{};
};

/// Contiguous generational storage for Tier 2 Settlements indexed by SettlementId.
class SettlementStorage final {
public:
    static constexpr std::int32_t BASE_TERRITORY_RADIUS{6};
    static constexpr std::int32_t MAX_TERRITORY_RADIUS{16};
    static constexpr std::size_t MIN_FOUNDING_BAND_SIZE{6u};
    static constexpr float MIN_FOUNDING_COHESION{0.55f};
    static constexpr std::uint32_t HUT_HOUSING_CAPACITY{4u};
    static constexpr float CROP_GROWTH_PER_HOUR{0.045f};
    static constexpr float BASE_CROP_HARVEST_YIELD{4.5f};
    static constexpr float FOOD_SPOILAGE_PER_HOUR{0.004f};

    /// Creates a new Tier 2 Settlement and returns its generational SettlementId.
    [[nodiscard]] SettlementId create_settlement(std::uint32_t name_id, TileCoord center_pos,
                                                 std::uint64_t founded_tick,
                                                 std::uint8_t color_index,
                                                 std::int32_t territory_radius =
                                                     BASE_TERRITORY_RADIUS);

    /// Removes a Settlement from storage.
    bool erase_settlement(SettlementId id) noexcept;

    /// Adds a resident if not already present. SimEngine only: PersonStorage::settlement_ids
    /// must follow.
    bool add_resident(EngineKey key, SettlementId settlement_id, PersonId person_id);

    /// Removes a resident from the Settlement and updates leadership if needed. SimEngine only.
    bool remove_resident(EngineKey key, SettlementId settlement_id, PersonId person_id) noexcept;

    /// Deposits a resource into the Settlement's stockpile (clamped to cap).
    bool deposit_resource(SettlementId settlement_id, SettlementResource kind,
                          float amount) noexcept;

    /// Withdraws up to requested amount from the Settlement's stockpile and returns actual yield.
    [[nodiscard]] float withdraw_resource(SettlementId settlement_id, SettlementResource kind,
                                          float requested) noexcept;

    /// Returns current stockpile quantity for a given resource.
    [[nodiscard]] float resource_amount(SettlementId settlement_id,
                                        SettlementResource kind) const noexcept;

    /// Returns true if the Settlement stockpile covers structure_cost(kind).
    [[nodiscard]] bool can_afford(SettlementId settlement_id, StructureKind kind) const noexcept;

    /// Deducts structure_cost(kind) from stockpile if affordable.
    bool consume_structure_cost(SettlementId settlement_id, StructureKind kind) noexcept;

    /// Places a new structure record on pos (fails if pos already holds a structure in this
    /// settlement or kind is None/Count).
    bool place_structure(SettlementId settlement_id, StructureKind kind, TileCoord pos,
                         bool start_built = false);

    /// Advances construction progress on an unbuilt structure at pos; returns true if finished.
    bool advance_structure_work(SettlementId settlement_id, TileCoord pos,
                                float progress_delta) noexcept;

    /// Harvests a ripe built CropPlot at pos, resets growth to 0, and deposits yield into food.
    [[nodiscard]] float harvest_crop_plot(SettlementId settlement_id, TileCoord pos,
                                          float yield_multiplier = 1.0f) noexcept;

    /// Returns coordinates of the first unfinished structure, if any.
    [[nodiscard]] std::optional<TileCoord> find_pending_structure(
        SettlementId settlement_id) const noexcept;

    /// Returns coordinates of the first ripe built CropPlot, if any.
    [[nodiscard]] std::optional<TileCoord> find_ripe_crop_plot(
        SettlementId settlement_id) const noexcept;

    /// Returns true if the settlement has at least one built structure of kind.
    [[nodiscard]] bool has_built_structure(SettlementId settlement_id,
                                           StructureKind kind) const noexcept;

    /// Counts structures of kind (optionally restricted to built ones).
    [[nodiscard]] std::size_t count_structures(SettlementId settlement_id, StructureKind kind,
                                               bool built_only = false) const noexcept;

    /// Re-evaluates emergent settlement leader using respect, ambition, boldness, and patience.
    PersonId elect_leader(SettlementId settlement_id, const PersonStorage& people,
                          const SocialGraph& social);

    /// Prunes dead residents and advances crop growth, spoilage, derived caps, and metrics.
    void refresh_metrics(SettlementId settlement_id, const PersonStorage& people,
                         const SocialGraph& social, const WorldGrid& world, float delta_hours);

    [[nodiscard]] bool is_alive(SettlementId id) const noexcept {
        return m_settlements.is_alive(id);
    }
    [[nodiscard]] SettlementData* try_get(SettlementId id) noexcept {
        return m_settlements.try_get(id);
    }
    [[nodiscard]] const SettlementData* try_get(SettlementId id) const noexcept {
        return m_settlements.try_get(id);
    }

    [[nodiscard]] std::span<const SettlementData> settlements() const noexcept {
        return m_settlements.values();
    }
    [[nodiscard]] std::span<SettlementData> settlements_mut() noexcept {
        return m_settlements.values();
    }
    [[nodiscard]] SettlementId handle_at(std::size_t dense_idx) const noexcept {
        return m_settlements.handle_at(dense_idx);
    }
    [[nodiscard]] std::size_t size() const noexcept { return m_settlements.size(); }
    [[nodiscard]] bool empty() const noexcept { return m_settlements.empty(); }

    void clear() noexcept { m_settlements.clear(); }

private:
    static void recompute_derived_caps(SettlementData& settlement) noexcept;

    SlotMap<SettlementData, SettlementId> m_settlements{};
};

} // namespace sim
