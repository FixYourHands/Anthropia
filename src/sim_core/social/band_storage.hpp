#pragma once

#include "sim_core/core/engine_key.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/core/slot_map.hpp"
#include "sim_core/knowledge/knowledge_registry.hpp"
#include "sim_core/social/membership_index.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace sim {

class PersonStorage;
class SocialGraph;
class WorldGrid;

/// Tier 1 nomadic/early-society group (~2-30 people) aggregating shared camp, food, leadership,
/// cohesion, and practical knowledge union.
struct BandData {
    BandId id{};
    std::uint32_t name_id{0u};
    TileCoord camp_pos{0, 0};
    PersonId leader_id{};
    /// Change only through BandStorage, which keeps its membership index in step.
    std::vector<PersonId> members{};
    float pooled_food{0.0f};
    float cohesion{0.85f};
    float avg_stress{0.0f};
    std::uint64_t founded_tick{0u};
    std::uint8_t color_index{0u};
    KnowledgeMap knowledge_union{};
};

/// Contiguous generational storage for Tier 1 Bands indexed by BandId.
class BandStorage final {
public:
    static constexpr std::size_t MIN_BAND_SIZE{2u};
    static constexpr std::size_t IDEAL_MAX_SIZE{24u};
    static constexpr std::size_t HARD_SPLIT_SIZE{30u};
    static constexpr float MAX_POOLED_FOOD{40.0f};
    static constexpr float SPLIT_COHESION_THRESHOLD{0.35f};

    /// Creates a new Band and returns its generational BandId.
    [[nodiscard]] BandId create_band(std::uint32_t name_id, TileCoord camp_pos,
                                     std::uint64_t founded_tick, std::uint8_t color_index);

    /// Removes a Band from storage.
    bool erase_band(BandId id) noexcept;

    /// Adds a member in O(1). Refused if the person is already in this or another Band.
    /// SimEngine only: PersonStorage::band_ids must follow.
    bool add_member(EngineKey key, BandId band_id, PersonId person_id);

    /// Removes a member, keeping the order of the rest. SimEngine only: PersonStorage::band_ids
    /// must follow.
    bool remove_member(EngineKey key, BandId band_id, PersonId person_id) noexcept;

    /// Returns person_id's position in the Band's members in O(1), if it is a member.
    [[nodiscard]] std::optional<std::size_t> member_position(BandId band_id,
                                                             PersonId person_id) const noexcept;

    /// Members visited by linear-scan fallbacks since construction (diagnostic, audit P1-10).
    [[nodiscard]] std::uint64_t membership_scan_steps() const noexcept {
        return m_member_index.scan_steps();
    }

    /// Deposits food into the Band's shared stockpile (clamped to MAX_POOLED_FOOD).
    bool deposit_food(BandId band_id, float amount) noexcept;

    /// Withdraws up to requested food from the Band's stockpile and returns actual yield.
    [[nodiscard]] float withdraw_food(BandId band_id, float requested) noexcept;

    /// Adjusts cohesion by delta clamped to [0.0f, 1.0f].
    bool adjust_cohesion(BandId band_id, float delta) noexcept;

    /// Re-evaluates emergent leader using member respect, ambition, boldness, and sociability.
    /// Respect is summed in one pass over the members' outgoing links (audit P2-F).
    PersonId elect_leader(BandId band_id, const PersonStorage& people, const SocialGraph& social);

    /// Prunes dead members and updates camp centroid (seam-aware on wrap_x worlds), average
    /// stress, cohesion, leader, and Tier 1 knowledge union.
    void refresh_metrics(BandId band_id, const PersonStorage& people, const SocialGraph& social,
                         const WorldGrid& world, float delta_hours);

    /// Returns true if low cohesion or overcrowding warrants a Band schism/split.
    [[nodiscard]] bool should_split(BandId band_id) const noexcept;

    /// Splits a subgroup from parent_id into a newly created Band and transfers proportional food.
    /// SimEngine only: the movers' PersonStorage::band_ids must be repointed to the child.
    [[nodiscard]] BandId split_band(EngineKey key, BandId parent_id,
                                    std::uint32_t child_name_id, TileCoord new_camp,
                                    std::uint64_t tick, std::uint8_t color_index,
                                    const PersonStorage& people, const SocialGraph& social,
                                    const WorldGrid& world);

    [[nodiscard]] bool is_alive(BandId id) const noexcept { return m_bands.is_alive(id); }
    [[nodiscard]] BandData* try_get(BandId id) noexcept { return m_bands.try_get(id); }
    [[nodiscard]] const BandData* try_get(BandId id) const noexcept {
        return m_bands.try_get(id);
    }

    [[nodiscard]] std::span<const BandData> bands() const noexcept { return m_bands.values(); }
    [[nodiscard]] std::span<BandData> bands_mut() noexcept { return m_bands.values(); }
    [[nodiscard]] BandId handle_at(std::size_t dense_idx) const noexcept {
        return m_bands.handle_at(dense_idx);
    }
    [[nodiscard]] std::size_t size() const noexcept { return m_bands.size(); }
    [[nodiscard]] bool empty() const noexcept { return m_bands.empty(); }

    void clear() noexcept {
        m_bands.clear();
        m_member_index.clear();
    }

private:
    /// Fills m_scratch_respect[i] with the respect members[i] receives from the other members.
    void accumulate_respect(BandId band_id, std::span<const PersonId> members,
                            const SocialGraph& social);

    SlotMap<BandData, BandId> m_bands{};
    MembershipIndex<BandId> m_member_index{};
    std::vector<float> m_scratch_respect{};
};

} // namespace sim
