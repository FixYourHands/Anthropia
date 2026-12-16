// SimEngine per-tick agent systems: step_wildlife (predators hunt, prey flee, the rest wander)
// and step_people (sense wildlife, refresh the threat interrupt, choose and run an action), plus
// the sensing and LocalContext builders both they and local_context() use.

#include "sim_core/sim_engine.hpp"

#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/sim_engine_internal.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace sim {

namespace {

// Threat sensing hysteresis: a predator within THREAT_SENSE_RADIUS starts an interrupt, which
// holds until it is beyond THREAT_RELEASE_RADIUS (its chase range), so a fleeing agent does not
// re-trigger the fear spike every time the chaser crosses the inner line (audit P1-I).
constexpr std::int32_t THREAT_SENSE_RADIUS{8};
constexpr std::int32_t THREAT_RELEASE_RADIUS{10};
constexpr std::int32_t PREY_HUNT_RADIUS{12};
constexpr std::int32_t PREDATOR_CHASE_RADIUS{10};
constexpr std::int32_t PREY_FLEE_RADIUS{5};
constexpr float PREDATOR_ATTACK_DAMAGE{0.22f};

[[nodiscard]] constexpr bool is_threat_response(ActionId action) noexcept {
    return action == ActionId::Flee || action == ActionId::Defend ||
           action == ActionId::Attack || action == ActionId::Rally ||
           action == ActionId::ProtectDependant || action == ActionId::SeekShelter;
}

} // namespace

void SimEngine::step_wildlife() {
    const std::size_t count{m_wildlife.size()};
    for (std::size_t i{0}; i < count; ++i) {
        if (m_wildlife.health()[i] <= 0.0f) {
            continue;
        }
        const NearestPerson near{find_nearest_person(m_wildlife.positions()[i],
                                                     handle_bits(m_wildlife.ids()[i]))};
        const bool reacted{m_wildlife.kinds()[i] == WildlifeKind::Predator
                               ? step_predator(i, near)
                               : step_prey(i, near)};
        if (!reacted) {
            wander_wildlife(i);
        }
    }
}

SimEngine::NearestPerson SimEngine::find_nearest_person(TileCoord pos, std::uint64_t sampler) {
    NearestPerson nearest{};
    nearest.dist = PREDATOR_CHASE_RADIUS + 1;
    // Nearest person in a bounded sample; an adjacent one is as near as it matters (attack
    // and flee both act on dist <= 1), so the scan stops there.
    visit_nearby_people(pos, sampler, [&](PersonId pid) {
        const auto p_idx{m_people.dense_index(pid)};
        if (!p_idx.has_value() || m_people.health()[*p_idx] <= 0.0f) {
            return false;
        }
        const TileCoord p_pos{m_people.positions()[*p_idx]};
        const std::int32_t dist{m_world.chebyshev_distance(pos, p_pos)};
        if (dist < nearest.dist) {
            nearest.dist = dist;
            nearest.id = pid;
            nearest.pos = p_pos;
        }
        return nearest.dist <= 1;
    });
    return nearest;
}

bool SimEngine::step_predator(std::size_t dense_idx, const NearestPerson& near) {
    if (!near.id.is_valid()) {
        return false;
    }
    const WildlifeId wid{m_wildlife.ids()[dense_idx]};
    const TileCoord pos{m_wildlife.positions()[dense_idx]};
    if (near.dist <= 1) {
        if (m_wildlife.attack_cooldowns()[dense_idx] == 0u) {
            m_people.apply_damage(near.id, PREDATOR_ATTACK_DAMAGE);
            m_people.apply_threat_interrupt(near.id, 0.70f, 0.18f, pos, m_tick);
            m_wildlife.set_attack_cooldown(wid, WildlifeStorage::PREDATOR_ATTACK_COOLDOWN_TICKS);
        }
        return true;
    }
    if (near.dist > PREDATOR_CHASE_RADIUS) {
        return false;
    }
    if (const auto next{m_world.step_toward(pos, near.pos)}; next.has_value()) {
        (void)move_wildlife(wid, *next);
    }
    return true;
}

bool SimEngine::step_prey(std::size_t dense_idx, const NearestPerson& near) {
    if (!near.id.is_valid() || near.dist > PREY_FLEE_RADIUS) {
        return false;
    }
    const TileCoord pos{m_wildlife.positions()[dense_idx]};
    if (const auto next{m_world.step_away(pos, near.pos)}; next.has_value()) {
        (void)move_wildlife(m_wildlife.ids()[dense_idx], *next);
    }
    return true;
}

void SimEngine::wander_wildlife(std::size_t dense_idx) {
    const WildlifeId wid{m_wildlife.ids()[dense_idx]};
    // Cadence and direction keyed on the animal, not its dense slot (audit P2-J).
    if ((m_tick + wid.index) % 3u != 0u) {
        return;
    }
    const std::uint64_t key{
        stream_key(m_seed, m_tick, handle_bits(wid), RngPurpose::WildlifeWander)};
    if (const auto next{random_walkable_step(m_wildlife.positions()[dense_idx], key)};
        next.has_value()) {
        (void)move_wildlife(wid, *next);
    }
}

void SimEngine::step_people() {
    const std::size_t pop{m_people.size()};
    for (std::size_t i{0}; i < pop; ++i) {
        if (m_people.health()[i] <= 0.0f) {
            continue;
        }
        const WildlifeSense sense{sense_wildlife(i, m_scratch_wildlife)};
        refresh_threat_state(i, sense);

        if (m_people.action_lock_ticks()[i] == 0u) {
            const LocalContext ctx{
                build_local_context(i, sense.nearby, sense.threat_nearby, &m_scan_stats)};
            const ActionId chosen{m_people.evaluate_utility_action(i, ctx).action};
            m_people.set_action(m_people.ids()[i], chosen,
                                ACTION_METADATA[to_index(chosen)].min_lock_ticks);
        }

        execute_person_action(i, sense.nearby);
    }
}

SimEngine::WildlifeSense SimEngine::sense_wildlife(std::size_t dense_idx,
                                                   std::vector<WildlifeId>& scratch) const {
    const bool interrupted{has_flag(m_people.flags()[dense_idx], PersonFlag::ThreatInterrupted)};
    const std::int32_t threat_radius{interrupted ? THREAT_RELEASE_RADIUS : THREAT_SENSE_RADIUS};
    WildlifeSense sense{};
    sense.nearby = scan_nearby_wildlife(m_people.positions()[dense_idx], PREY_HUNT_RADIUS,
                                        threat_radius, scratch);
    sense.threat_nearby =
        sense.nearby.predator_id.is_valid() && sense.nearby.predator_dist <= threat_radius;
    return sense;
}

void SimEngine::refresh_threat_state(std::size_t dense_idx, const WildlifeSense& sense) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const bool interrupted{has_flag(m_people.flags()[dense_idx], PersonFlag::ThreatInterrupted)};
    if (!sense.threat_nearby) {
        if (interrupted) {
            m_people.clear_threat_interrupt(pid);
        }
        return;
    }
    if (!interrupted) {
        // A new threat: spike fear and stress once, break the lock, log the memory.
        m_people.apply_threat_interrupt(pid, 0.55f, 0.12f, sense.nearby.predator_pos, m_tick);
    } else if (m_people.action_lock_ticks()[dense_idx] > 0u &&
               !is_threat_response(m_people.current_actions()[dense_idx])) {
        // Same threat, but the agent locked into something else: re-plan, no new spike.
        (void)m_people.set_action(pid, m_people.current_actions()[dense_idx], 0u);
    }
}

LocalContext SimEngine::build_local_context(std::size_t dense_idx, const NearbyWildlife& nearby,
                                            bool threat_nearby,
                                            NeighborScanStats* stats) const {
    const std::size_t i{dense_idx};
    const TileCoord pos{m_people.positions()[i]};
    const SettlementId sid{m_people.settlement_ids()[i]};
    const SettlementData* settlement{m_settlements.try_get(sid)};
    // O(9) from bucket sizes. Everyone in the grid is alive during step_people: deaths so far
    // this tick were pruned before it, and people cannot kill people in it.
    // Allies are counted once here, from the same bucket sizes (audit P2-H).
    const std::size_t people_near{m_chunk_grid.count_chunk_radius(pos, 1)};
    const bool has_company{people_near > 1u};
    const bool has_hut{settlement != nullptr &&
                       m_settlements.has_built_structure(sid, StructureKind::Hut)};
    const bool has_crop_plots{settlement != nullptr &&
                              m_settlements.count_structures(sid, StructureKind::CropPlot) > 0u};
    const bool can_plant_crop{settlement != nullptr &&
                              m_people.knowledge()[i].level(KnowledgeDomain::Agriculture) >= 1u &&
                              m_settlements.can_afford(sid, StructureKind::CropPlot)};
    bool can_build_now{true};
    if (settlement != nullptr) {
        const bool has_pending{m_settlements.find_pending_structure(sid).has_value()};
        const bool can_afford_next{m_settlements.can_afford(sid, StructureKind::CropPlot) ||
                                   m_settlements.can_afford(sid, StructureKind::Hut) ||
                                   m_settlements.can_afford(sid, StructureKind::Granary) ||
                                   m_settlements.can_afford(sid, StructureKind::Workshop)};
        can_build_now = has_pending || can_afford_next;
    }

    LocalContext ctx{};
    ctx.threat_nearby = threat_nearby;
    ctx.food_nearby = m_world.has_flora_in_chunk_radius(pos, 1) || nearby.prey_id.is_valid() ||
                      (settlement != nullptr && settlement->stockpile.food >= 0.25f);
    ctx.water_nearby = m_world.has_water_in_chunk_radius(pos, 1);
    ctx.shelter_nearby = has_company || has_hut;
    ctx.can_teach = has_company && has_teachable_peer(i, stats);
    ctx.can_farm = has_crop_plots || can_plant_crop;
    ctx.can_gather_material =
        settlement != nullptr &&
        (settlement->stockpile.timber < 20.0f || settlement->stockpile.stone < 20.0f ||
         settlement->stockpile.flint < 20.0f || settlement->stockpile.clay < 20.0f);
    ctx.can_build_now = can_build_now;
    ctx.has_company = has_company;
    ctx.ally_count = static_cast<std::uint16_t>(
        std::min<std::size_t>(people_near > 0u ? people_near - 1u : 0u, UINT16_MAX));
    ctx.threat_count = threat_nearby ? nearby.threat_count : std::uint16_t{0u};
    return ctx;
}

std::optional<LocalContext> SimEngine::local_context(PersonId id) const {
    const auto idx{m_people.dense_index(id)};
    if (!idx.has_value()) {
        return std::nullopt;
    }
    std::vector<WildlifeId> scratch{};
    const WildlifeSense sense{sense_wildlife(*idx, scratch)};
    return build_local_context(*idx, sense.nearby, sense.threat_nearby, nullptr);
}

SimEngine::NearbyWildlife SimEngine::scan_nearby_wildlife(TileCoord pos, std::int32_t max_radius,
                                                          std::int32_t threat_radius,
                                                          std::vector<WildlifeId>& scratch) const {
    NearbyWildlife result{};
    result.predator_dist = max_radius + 1;
    result.prey_dist = max_radius + 1;

    m_wildlife_grid.query_chunk_radius(pos, 1, scratch);
    for (const WildlifeId wid : scratch) {
        const auto w_idx{m_wildlife.dense_index(wid)};
        if (!w_idx.has_value() || m_wildlife.health()[*w_idx] <= 0.0f) {
            continue;
        }
        const TileCoord w_pos{m_wildlife.positions()[*w_idx]};
        const std::int32_t dist{m_world.chebyshev_distance(pos, w_pos)};
        if (dist > max_radius) {
            continue;
        }
        if (m_wildlife.kinds()[*w_idx] == WildlifeKind::Predator) {
            if (dist <= threat_radius && result.threat_count < UINT16_MAX) {
                ++result.threat_count;
            }
            if (dist < result.predator_dist) {
                result.predator_dist = dist;
                result.predator_id = wid;
                result.predator_pos = w_pos;
            }
        } else if (dist < result.prey_dist) {
            result.prey_dist = dist;
            result.prey_id = wid;
            result.prey_pos = w_pos;
        }
    }
    return result;
}

} // namespace sim
