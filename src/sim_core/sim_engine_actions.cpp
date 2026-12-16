// SimEngine action execution: execute_person_action dispatches the person's locked ActionId to
// one act_* function (a switch, no virtual dispatch), plus the teach, experiment, XP and
// movement helpers those functions share. Farm, GatherMaterial and Build are settlement work
// and live in sim_engine_settlement_work.cpp.

#include "sim_core/sim_engine.hpp"

#include "sim_core/sim_engine_internal.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace sim {

using detail::find_with_fallback;
using detail::LOCAL_SEARCH_RADIUS;

namespace {

constexpr std::int32_t WIDE_SEARCH_RADIUS{64};
constexpr float PERSON_ATTACK_DAMAGE{0.35f};
constexpr float PERSON_DEFEND_DAMAGE{0.28f};
constexpr float PERSON_HUNT_DAMAGE{0.60f};
constexpr float FORAGE_HARVEST_REQUEST{0.25f};
constexpr std::int32_t TEACH_RADIUS{3};
constexpr float MIN_TEACHABLE_XP{15.0f};

} // namespace

void SimEngine::execute_person_action(std::size_t dense_idx, const NearbyWildlife& nearby) {
    const ActionId action{m_people.current_actions()[dense_idx]};
    switch (action) {
    case ActionId::Drink:
        return act_drink(dense_idx);
    case ActionId::Forage:
        return act_forage(dense_idx);
    case ActionId::Hunt:
        return act_hunt(dense_idx, nearby);
    case ActionId::Rest:
        return act_rest(dense_idx);
    case ActionId::Flee:
        return act_flee(dense_idx, nearby);
    case ActionId::Defend:
    case ActionId::Attack:
    case ActionId::ProtectDependant:
        return act_combat(dense_idx, action, nearby);
    case ActionId::Rally:
        return act_rally(dense_idx);
    case ActionId::Socialize:
        return act_socialize(dense_idx);
    case ActionId::Migrate:
        return act_migrate(dense_idx);
    case ActionId::Experiment:
        return perform_experiment(dense_idx);
    case ActionId::Teach:
        return perform_teach(dense_idx);
    case ActionId::ShareFood:
        return act_share_food(dense_idx);
    case ActionId::Build:
        return perform_settlement_build(dense_idx);
    case ActionId::Craft:
        return act_craft(dense_idx);
    case ActionId::SeekShelter:
        return act_seek_shelter(dense_idx);
    case ActionId::Farm:
        return perform_farm(dense_idx);
    case ActionId::GatherMaterial:
        return perform_gather_material(dense_idx);
    case ActionId::Count:
        return;
    }
}

void SimEngine::act_drink(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    if (!m_world.has_adjacent_water(pos)) {
        (void)step_toward_found(dense_idx, find_with_fallback(
            [&](std::int32_t r) { return m_world.find_nearest_water(pos, r); },
            LOCAL_SEARCH_RADIUS, WIDE_SEARCH_RADIUS));
        return;
    }
    m_people.relieve_thirst(pid, PersonStorage::DRINK_THIRST_RELIEF_PER_HOUR * m_delta_hours);
    grant_xp_with_memory(pid, KnowledgeDomain::WaterSeeking, 0.15f * m_delta_hours, pos);
}

void SimEngine::act_forage(std::size_t dense_idx) {
    if (m_people.hunger()[dense_idx] >= 0.45f && eat_from_stores(dense_idx)) {
        return;
    }
    if (m_world.flora(m_people.positions()[dense_idx]) >= WorldGrid::MIN_HARVESTABLE_FLORA) {
        forage_here(dense_idx);
    } else {
        (void)seek_nearest_flora(dense_idx);
    }
}

bool SimEngine::eat_from_stores(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    if (const SettlementData* s{m_settlements.try_get(sid)};
        s != nullptr && s->stockpile.food >= 0.25f &&
        m_world.chebyshev_distance(pos, s->center_pos) <= s->territory_radius) {
        const float drawn{m_settlements.withdraw_resource(sid, SettlementResource::Food, 0.35f)};
        if (drawn > 0.0f) {
            (void)m_people.relieve_hunger(pid, drawn);
            return true;
        }
    }
    const BandId band_id{m_people.band_ids()[dense_idx]};
    if (const BandData* band{m_bands.try_get(band_id)};
        band != nullptr && band->pooled_food >= 0.25f &&
        m_world.chebyshev_distance(pos, band->camp_pos) <= 6) {
        const float drawn{m_bands.withdraw_food(band_id, 0.35f)};
        if (drawn > 0.0f) {
            (void)m_people.relieve_hunger(pid, drawn);
            return true;
        }
    }
    return false;
}

void SimEngine::forage_here(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    const float yielded{m_world.harvest_flora(pos, FORAGE_HARVEST_REQUEST)};
    if (yielded <= 0.0f) {
        return;
    }
    const bool was_hungry{m_people.hunger()[dense_idx] >= 0.50f};
    const auto mastery{m_people.knowledge()[dense_idx].level(KnowledgeDomain::Foraging)};
    const float mastery_bonus{1.0f + (0.25f * static_cast<float>(mastery))};
    m_people.relieve_hunger(pid, yielded * PersonStorage::FORAGE_HUNGER_PER_FLORA * mastery_bonus);
    grant_xp_with_memory(pid, KnowledgeDomain::Foraging, 0.35f * m_delta_hours, pos);
    grant_xp_with_memory(pid, KnowledgeDomain::Botany, 0.22f * m_delta_hours, pos);
    if (m_people.hunger()[dense_idx] < 0.35f) {
        credit_food(dense_idx, yielded * 0.6f);
    }
    if (was_hungry) {
        m_people.record_memory(
            pid, MemoryEntry{m_tick, PersonId{}, pos, yielded, MemoryKind::FoodFound});
    }
}

bool SimEngine::seek_nearest_flora(std::size_t dense_idx) {
    const TileCoord pos{m_people.positions()[dense_idx]};
    return step_toward_found(dense_idx, find_with_fallback(
        [&](std::int32_t r) { return m_world.find_nearest_flora(pos, r); },
        LOCAL_SEARCH_RADIUS, WIDE_SEARCH_RADIUS));
}

void SimEngine::act_hunt(std::size_t dense_idx, const NearbyWildlife& nearby) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    if (!nearby.prey_id.is_valid()) {
        // No prey in range: graze where possible (no Foraging mastery or XP), else find flora.
        if (m_world.flora(pos) >= WorldGrid::MIN_HARVESTABLE_FLORA) {
            const float yielded{m_world.harvest_flora(pos, FORAGE_HARVEST_REQUEST)};
            m_people.relieve_hunger(pid, yielded * PersonStorage::FORAGE_HUNGER_PER_FLORA);
        } else {
            (void)seek_nearest_flora(dense_idx);
        }
        return;
    }
    if (nearby.prey_dist > 1) {
        (void)step_person_toward(dense_idx, nearby.prey_pos);
        return;
    }
    m_wildlife.apply_damage(nearby.prey_id, PERSON_HUNT_DAMAGE);
    const auto p_idx{m_wildlife.dense_index(nearby.prey_id)};
    if (!(p_idx.has_value() && m_wildlife.health()[*p_idx] <= 0.0f)) {
        return;
    }
    m_people.relieve_hunger(pid, 0.45f);
    credit_food(dense_idx, 0.40f);
    grant_xp_with_memory(pid, KnowledgeDomain::HuntingCombat, 0.50f, pos,
                         XpFallback{KnowledgeDomain::Toolmaking, 0.35f});
    m_people.record_memory(pid,
                           MemoryEntry{m_tick, PersonId{}, pos, 1.0f, MemoryKind::FoodFound});
}

void SimEngine::act_rest(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    m_people.recover_rest(pid, m_delta_hours);
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    if (const SettlementData* s{m_settlements.try_get(sid)};
        s != nullptr && m_world.chebyshev_distance(pos, s->center_pos) <= s->territory_radius &&
        (m_settlements.has_built_structure(sid, StructureKind::Hut) ||
         m_settlements.has_built_structure(sid, StructureKind::Hearth))) {
        m_people.recover_rest(pid, m_delta_hours * 0.35f);
    }
}

void SimEngine::act_flee(std::size_t dense_idx, const NearbyWildlife& nearby) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    if (!nearby.predator_id.is_valid()) {
        (void)wander(pid, pos);
        return;
    }
    if (const auto next{m_world.step_away(pos, nearby.predator_pos)}; next.has_value()) {
        (void)move_person(pid, *next);
    }
}

void SimEngine::act_combat(std::size_t dense_idx, ActionId action, const NearbyWildlife& nearby) {
    if (!nearby.predator_id.is_valid()) {
        return;
    }
    if (nearby.predator_dist <= 1) {
        const float dmg{action == ActionId::Attack ? PERSON_ATTACK_DAMAGE : PERSON_DEFEND_DAMAGE};
        m_wildlife.apply_damage(nearby.predator_id, dmg);
    } else if (action == ActionId::Attack || nearby.predator_dist <= 3) {
        (void)step_person_toward(dense_idx, nearby.predator_pos);
    }
}

void SimEngine::act_rally(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    visit_nearby_people(pos, handle_bits(pid), [&](PersonId ally) {
        const auto a_idx{m_people.dense_index(ally)};
        if (a_idx.has_value() &&
            m_world.chebyshev_distance(pos, m_people.positions()[*a_idx]) <= 6) {
            m_people.relieve_fear_and_stress(ally, 0.04f, 0.02f);
        }
        return false;
    });
}

void SimEngine::act_socialize(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    PersonId nearest_ally{};
    std::optional<TileCoord> nearest_pos{};
    std::int32_t best_dist{LOCAL_SEARCH_RADIUS + 1};
    for_each_peer(pos, pid, LOCAL_SEARCH_RADIUS,
                  [&](PersonId other, std::size_t, TileCoord o_pos, std::int32_t d) {
        if (d < best_dist) {
            best_dist = d;
            nearest_ally = other;
            nearest_pos = o_pos;
        }
        return best_dist <= 1;
    });
    if (!nearest_pos.has_value() || best_dist > 2) {
        (void)step_toward_found(dense_idx, nearest_pos);
        return;
    }
    m_people.relieve_social(pid, 0.30f * m_delta_hours);
    m_social_graph.adjust_mutual(pid, nearest_ally, 0.06f * m_delta_hours, 0.04f * m_delta_hours,
                                 0.0f, 0.02f * m_delta_hours, m_tick);
    if (m_social_graph.can_pair(m_people, pid, nearest_ally)) {
        (void)m_social_graph.form_partnership(pid, nearest_ally, m_tick);
    }
}

void SimEngine::act_migrate(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    const auto target{m_people.thirst()[dense_idx] >= m_people.hunger()[dense_idx]
                          ? m_world.find_nearest_water(pos, WIDE_SEARCH_RADIUS)
                          : m_world.find_nearest_flora(pos, WIDE_SEARCH_RADIUS)};
    if (!step_toward_found(dense_idx, target)) {
        (void)wander(pid, pos);
    }
}

void SimEngine::act_share_food(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const BandId band_id{m_people.band_ids()[dense_idx]};
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    if (!m_bands.is_alive(band_id) && !m_settlements.is_alive(sid)) {
        return;
    }
    for_each_peer(m_people.positions()[dense_idx], pid, TEACH_RADIUS,
                  [&](PersonId other, std::size_t o_idx, TileCoord, std::int32_t) {
        if (m_people.hunger()[o_idx] < 0.30f) {
            return false;
        }
        const float food{draw_food(dense_idx, 0.30f)};
        if (food <= 0.0f) {
            return false;
        }
        (void)m_people.relieve_hunger(other, food);
        m_social_graph.adjust_link(other, pid, 0.12f, 0.10f, 0.0f, 0.06f, m_tick);
        m_social_graph.adjust_link(pid, other, 0.06f, 0.04f, 0.0f, 0.02f, m_tick);
        if (m_bands.is_alive(band_id)) {
            (void)m_bands.adjust_cohesion(band_id, 0.02f);
        }
        return true;
    });
}

void SimEngine::act_craft(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    const auto granted{grant_xp_with_memory(
        pid, KnowledgeDomain::Pottery, 0.40f * m_delta_hours, m_people.positions()[dense_idx],
        XpFallback{KnowledgeDomain::Toolmaking, 0.30f * m_delta_hours})};
    if (granted == KnowledgeDomain::Pottery && m_settlements.is_alive(sid)) {
        (void)m_settlements.withdraw_resource(sid, SettlementResource::Clay,
                                              0.10f * m_delta_hours);
    }
}

void SimEngine::act_seek_shelter(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    if (const SettlementData* s{m_settlements.try_get(sid)};
        s != nullptr && m_world.chebyshev_distance(pos, s->center_pos) > 2) {
        (void)step_person_toward(dense_idx, s->center_pos);
    } else if ((m_tick + pid.index) % 4u == 0u) {
        (void)wander(pid, pos);
    }
}

bool SimEngine::step_toward_found(std::size_t dense_idx, std::optional<TileCoord> target) {
    return target.has_value() && step_person_toward(dense_idx, *target);
}

bool SimEngine::step_person_toward(std::size_t dense_idx, TileCoord target) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    const std::int32_t dist{m_world.chebyshev_distance(pos, target)};
    if (dist == 0 || (dist == 1 && !m_world.is_walkable(target))) {
        return false;
    }
    if (m_people.detour_ticks()[dense_idx] == 0u) {
        if (const auto next{m_world.step_toward(pos, target)}; next.has_value()) {
            return move_person(pid, *next);
        }
    }
    if (const auto detour{m_world.step_toward_with_detour(pos, target)}; detour.has_value()) {
        const std::int32_t remaining{std::clamp(detour->path_length - 1, 0, 255)};
        (void)m_people.set_detour_ticks(pid, static_cast<std::uint8_t>(remaining));
        return move_person(pid, detour->next);
    }

    // Nothing reachable is nearer the target: re-plan next tick and remember why.
    (void)m_people.set_detour_ticks(pid, 0u);
    (void)m_people.set_action(pid, m_people.current_actions()[dense_idx], 0u);
    const MemoryEntry* newest{m_people.memories()[dense_idx].recent(0)};
    if (newest == nullptr || newest->kind != MemoryKind::PathBlocked ||
        newest->location != target) {
        (void)m_people.record_memory(
            pid, MemoryEntry{m_tick, PersonId{}, target, 1.0f, MemoryKind::PathBlocked});
    }
    return false;
}

std::optional<KnowledgeDomain> SimEngine::grant_xp_with_memory(
    PersonId pid, KnowledgeDomain domain, float delta_xp, TileCoord pos,
    std::optional<XpFallback> fallback, const KnowledgeMap* mentor) {
    const auto idx{m_people.dense_index(pid)};
    if (!idx.has_value()) {
        return std::nullopt;
    }
    const KnowledgeMap& kmap{m_people.knowledge()[*idx]};
    KnowledgeDomain granted{domain};
    float granted_xp{delta_xp};
    if (!m_knowledge_registry.can_learn(kmap, domain, mentor)) {
        if (!fallback.has_value() ||
            !m_knowledge_registry.can_learn(kmap, fallback->domain, mentor)) {
            return std::nullopt;
        }
        granted = fallback->domain;
        granted_xp = fallback->delta_xp;
    }
    if (m_people.add_knowledge_xp(pid, granted, granted_xp)) {
        (void)m_people.record_memory(
            pid, MemoryEntry{m_tick, PersonId{}, pos, 1.0f, MemoryKind::LearnedSkill});
    }
    return granted;
}

std::optional<SimEngine::TeachPlan> SimEngine::find_best_student(
    std::size_t teacher_idx, bool stop_at_first, NeighborScanStats* stats) const {
    const KnowledgeMap& teacher_kmap{m_people.knowledge()[teacher_idx]};
    const auto& entries{teacher_kmap.entries()};
    if (std::none_of(entries.begin(), entries.end(), [](const KnowledgeEntry& entry) {
            return entry.xp >= MIN_TEACHABLE_XP;
        })) {
        return std::nullopt;
    }

    // The sampler is the teacher, so in one tick the decision and the action see one sample.
    std::optional<TeachPlan> best{};
    const PersonId teacher_id{m_people.ids()[teacher_idx]};
    for_each_peer(m_people.positions()[teacher_idx], teacher_id, TEACH_RADIUS,
                  [&](PersonId other, std::size_t s_idx, TileCoord, std::int32_t) {
        const KnowledgeMap& student_kmap{m_people.knowledge()[s_idx]};
        for (const KnowledgeEntry& entry : entries) {
            const float gap{entry.xp - student_kmap.xp(entry.domain)};
            if (entry.xp >= MIN_TEACHABLE_XP && gap > 5.0f &&
                (!best.has_value() || gap > best->gap) &&
                m_knowledge_registry.can_learn(student_kmap, entry.domain, &teacher_kmap)) {
                best = TeachPlan{other, s_idx, entry.domain, gap};
            }
        }
        return stop_at_first && best.has_value();
    }, stats);
    return best;
}

bool SimEngine::has_teachable_peer(std::size_t teacher_idx, NeighborScanStats* stats) const {
    return find_best_student(teacher_idx, true, stats).has_value();
}

void SimEngine::perform_experiment(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    const KnowledgeMap& kmap{m_people.knowledge()[dense_idx]};

    std::array<KnowledgeDomain, KNOWLEDGE_DOMAIN_COUNT> eligible{};
    std::size_t eligible_count{0u};
    for (const KnowledgeNodeDesc& desc : m_knowledge_registry.nodes()) {
        if (kmap.xp(desc.id) < KNOWLEDGE_MAX_XP &&
            m_knowledge_registry.can_learn(kmap, desc.id)) {
            eligible[eligible_count++] = desc.id;
        }
    }
    if (eligible_count == 0u) {
        return;
    }

    // Prefer newly unlocked domains over already-mastered starter skills.
    KnowledgeDomain chosen{eligible[m_tick % eligible_count]};
    for (std::size_t k{0u}; k < eligible_count; ++k) {
        // Rotation keyed on the person's slot, not dense order (audit P2-J).
        const KnowledgeDomain cand{eligible[(m_tick + pid.index + k) % eligible_count]};
        if (kmap.xp(cand) < KNOWLEDGE_LV1_XP) {
            chosen = cand;
            break;
        }
    }

    const float curiosity{m_people.trait_column(TraitId::Curiosity)[dense_idx]};
    const float mult{std::max(0.4f, 1.0f + (0.6f * curiosity))};
    grant_xp_with_memory(pid, chosen, 1.25f * mult * m_delta_hours, pos);
}

void SimEngine::perform_teach(std::size_t teacher_idx) {
    const auto plan{find_best_student(teacher_idx, false, &m_scan_stats)};
    if (!plan.has_value()) {
        return;
    }
    const PersonId teacher_id{m_people.ids()[teacher_idx]};
    const TileCoord pos{m_people.positions()[teacher_idx]};
    const KnowledgeMap& teacher_kmap{m_people.knowledge()[teacher_idx]};
    const PersonId best_student{plan->student};
    const KnowledgeDomain best_domain{plan->domain};
    const std::size_t s_idx{plan->student_idx};

    const float teaching_skill{teacher_kmap.xp(KnowledgeDomain::Teaching)};
    const float student_curiosity{m_people.trait_column(TraitId::Curiosity)[s_idx]};
    const float transfer{
        (1.40f + (teaching_skill * 0.02f)) * std::max(0.5f, 1.0f + (0.4f * student_curiosity)) *
        m_delta_hours};

    const float teacher_cap{teacher_kmap.xp(best_domain)};
    const float student_cur{m_people.knowledge()[s_idx].xp(best_domain)};
    const float capped_delta{std::min(transfer, std::max(0.0f, teacher_cap - student_cur))};
    if (capped_delta > 0.0f) {
        grant_xp_with_memory(best_student, best_domain, capped_delta,
                             m_people.positions()[s_idx], std::nullopt, &teacher_kmap);
    }

    grant_xp_with_memory(teacher_id, KnowledgeDomain::Teaching, 0.45f * m_delta_hours, pos);

    m_social_graph.adjust_link(best_student, teacher_id, 0.05f, 0.06f, 0.0f, 0.08f, m_tick);
    m_social_graph.adjust_link(teacher_id, best_student, 0.04f, 0.04f, 0.0f, 0.02f, m_tick);
}

} // namespace sim
