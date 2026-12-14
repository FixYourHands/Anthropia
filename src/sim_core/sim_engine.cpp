#include "sim_core/sim_engine.hpp"

#include "sim_core/agents/utility_ai_tables.hpp"

#include <array>
#include <cstddef>

namespace sim {

namespace {

constexpr std::int32_t THREAT_SENSE_RADIUS{8};
constexpr std::int32_t PREY_HUNT_RADIUS{12};
constexpr std::int32_t PREDATOR_CHASE_RADIUS{10};
constexpr std::int32_t PREY_FLEE_RADIUS{5};
constexpr std::int32_t LOCAL_SEARCH_RADIUS{16};
constexpr std::int32_t WIDE_SEARCH_RADIUS{64};
constexpr float PREDATOR_ATTACK_DAMAGE{0.22f};
constexpr float PERSON_ATTACK_DAMAGE{0.35f};
constexpr float PERSON_DEFEND_DAMAGE{0.28f};
constexpr float PERSON_HUNT_DAMAGE{0.60f};
constexpr float FORAGE_HARVEST_REQUEST{0.25f};
constexpr std::int32_t BAND_JOIN_RADIUS{12};
constexpr std::int32_t TEACH_RADIUS{3};
constexpr float MIN_TEACHABLE_XP{15.0f};
constexpr float GRIEF_ON_PARTNER_DEATH{0.35f};
constexpr float GRIEF_ON_KIN_DEATH{0.25f};

[[nodiscard]] constexpr bool is_threat_response(ActionId action) noexcept {
    return action == ActionId::Flee || action == ActionId::Defend ||
           action == ActionId::Attack || action == ActionId::Rally ||
           action == ActionId::ProtectDependant;
}

} // namespace

SimEngine::SimEngine(const SimConfig& config)
    : m_rng{config.seed},
      m_chunk_grid{config.world_width_tiles, config.world_height_tiles, config.wrap_x},
      m_wildlife_grid{config.world_width_tiles, config.world_height_tiles, config.wrap_x},
      m_world{config.world_width_tiles, config.world_height_tiles, config.wrap_x},
      m_delta_hours{config.delta_hours > 0.0f ? config.delta_hours : 0.25f},
      m_knowledge_preset{config.knowledge_preset},
      m_default_naming_rule_id{config.default_naming_rule_id} {
    m_world.generate_procedural(config.seed);
    m_scratch_neighbors.reserve(64);
    m_scratch_wildlife.reserve(32);
    m_scratch_dead_people.reserve(32);
    m_scratch_dead_wildlife.reserve(32);
    m_scratch_band_ids.reserve(32);
    m_scratch_birth_pairs.reserve(16);
}

PersonId SimEngine::spawn_person(const PersonSpawnDesc& desc) {
    PersonSpawnDesc normalized{desc};
    normalized.position = m_world.normalize_coord(desc.position).value_or(desc.position);
    const PersonId id{m_people.spawn(normalized, m_rng, &m_name_table, &m_knowledge_registry,
                                     m_knowledge_preset, m_tick)};
    m_social_graph.ensure_person(id);
    m_chunk_grid.insert(id, normalized.position);
    return id;
}

PersonId SimEngine::spawn_offspring(PersonId parent_a, PersonId parent_b, TileCoord pos) {
    const TileCoord norm_pos{m_world.normalize_coord(pos).value_or(pos)};
    float status_a{0.0f};
    float status_b{0.0f};

    if (const auto idx_a{m_people.dense_index(parent_a)}; idx_a.has_value()) {
        const BandId band_a{m_people.band_ids()[*idx_a]};
        if (const BandData* b{m_bands.try_get(band_a)}; b != nullptr) {
            status_a = b->leader_id == parent_a ? 1.0f : 0.2f;
        }
    }
    if (const auto idx_b{m_people.dense_index(parent_b)}; idx_b.has_value()) {
        const BandId band_b{m_people.band_ids()[*idx_b]};
        if (const BandData* b{m_bands.try_get(band_b)}; b != nullptr) {
            status_b = b->leader_id == parent_b ? 1.0f : 0.2f;
        }
    }

    const PersonId child{m_people.spawn_offspring(parent_a, parent_b, norm_pos, m_rng,
                                                  &m_name_table, status_a, status_b,
                                                  &m_knowledge_registry, m_knowledge_preset,
                                                  m_tick)};
    m_chunk_grid.insert(child, norm_pos);
    m_social_graph.register_birth(child, parent_a, parent_b, m_tick);

    BandId inherited_band{};
    if (const auto idx_a{m_people.dense_index(parent_a)}; idx_a.has_value()) {
        inherited_band = m_people.band_ids()[*idx_a];
    }
    if (!m_bands.is_alive(inherited_band)) {
        if (const auto idx_b{m_people.dense_index(parent_b)}; idx_b.has_value()) {
            inherited_band = m_people.band_ids()[*idx_b];
        }
    }
    if (m_bands.is_alive(inherited_band) && m_bands.add_member(inherited_band, child)) {
        (void)m_people.set_band(child, inherited_band);
    }

    return child;
}

bool SimEngine::despawn_person(PersonId id) noexcept {
    const auto idx{m_people.dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    const TileCoord pos{m_people.positions()[*idx]};
    const BandId band_id{m_people.band_ids()[*idx]};

    if (const KinshipRecord* kin{m_social_graph.kinship(id)}; kin != nullptr) {
        auto apply_grief{[this](PersonId rel, float grief_delta) {
            if (const auto r_idx{m_people.dense_index(rel)}; r_idx.has_value()) {
                (void)m_people.set_grief(rel, m_people.grief()[*r_idx] + grief_delta);
                (void)m_people.set_stress(rel, m_people.stress()[*r_idx] + (grief_delta * 0.4f));
            }
        }};
        if (kin->partner.is_valid()) {
            apply_grief(kin->partner, GRIEF_ON_PARTNER_DEATH);
        }
        if (kin->parent_a.is_valid()) {
            apply_grief(kin->parent_a, GRIEF_ON_KIN_DEATH);
        }
        if (kin->parent_b.is_valid()) {
            apply_grief(kin->parent_b, GRIEF_ON_KIN_DEATH);
        }
        for (const PersonId child : kin->children) {
            apply_grief(child, GRIEF_ON_KIN_DEATH);
        }
    }

    if (band_id.is_valid() && m_bands.remove_member(band_id, id)) {
        if (const BandData* b{m_bands.try_get(band_id)}; b != nullptr && b->members.empty()) {
            (void)m_bands.erase_band(band_id);
        }
    }

    m_social_graph.remove_person(id);
    m_chunk_grid.remove(id, pos);
    return m_people.despawn(id);
}

void SimEngine::resolve_person_name(PersonId id, std::string& out) const {
    const auto idx{m_people.dense_index(id)};
    if (!idx.has_value()) {
        out.assign("Unknown");
        return;
    }
    m_name_table.format_name(m_people.name_tokens(*idx), out);
}

bool SimEngine::move_person(PersonId id, TileCoord to) {
    const auto idx{m_people.dense_index(id)};
    const auto norm{m_world.normalize_coord(to)};
    if (!idx.has_value() || !norm.has_value()) {
        return false;
    }
    const TileCoord from{m_people.positions()[*idx]};
    m_chunk_grid.move(id, from, *norm);
    return m_people.set_position(id, *norm);
}

WildlifeId SimEngine::spawn_wildlife(const WildlifeSpawnDesc& desc) {
    WildlifeSpawnDesc normalized{desc};
    normalized.position = m_world.normalize_coord(desc.position).value_or(desc.position);
    const WildlifeId id{m_wildlife.spawn(normalized)};
    m_wildlife_grid.insert(id, normalized.position);
    return id;
}

bool SimEngine::despawn_wildlife(WildlifeId id) noexcept {
    const auto idx{m_wildlife.dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    const TileCoord pos{m_wildlife.positions()[*idx]};
    m_wildlife_grid.remove(id, pos);
    return m_wildlife.despawn(id);
}

bool SimEngine::move_wildlife(WildlifeId id, TileCoord to) {
    const auto idx{m_wildlife.dense_index(id)};
    const auto norm{m_world.normalize_coord(to)};
    if (!idx.has_value() || !norm.has_value()) {
        return false;
    }
    const TileCoord from{m_wildlife.positions()[*idx]};
    m_wildlife_grid.move(id, from, *norm);
    return m_wildlife.set_position(id, *norm);
}

void SimEngine::populate_wildlife(std::size_t prey_count, std::size_t predator_count) {
    std::uniform_int_distribution<std::int32_t> x_dist{0, m_world.width() - 1};
    std::uniform_int_distribution<std::int32_t> y_dist{0, m_world.height() - 1};

    auto spawn_kind{[this, &x_dist, &y_dist](std::size_t count, WildlifeKind kind,
                                             float aggression) {
        std::size_t spawned{0};
        std::size_t attempts{0};
        const std::size_t max_attempts{count * 16u + 32u};
        while (spawned < count && attempts < max_attempts) {
            ++attempts;
            const TileCoord candidate{x_dist(m_rng), y_dist(m_rng)};
            if (!m_world.is_walkable(candidate)) {
                continue;
            }
            (void)spawn_wildlife(WildlifeSpawnDesc{candidate, kind, 1.0f, aggression});
            ++spawned;
        }
    }};

    spawn_kind(prey_count, WildlifeKind::Prey, 0.1f);
    spawn_kind(predator_count, WildlifeKind::Predator, 0.8f);
}

void SimEngine::step(std::uint64_t ticks) {
    for (std::uint64_t t{0}; t < ticks; ++t) {
        m_world.advance_ecology(m_delta_hours);
        m_wildlife.advance_state(m_delta_hours);
        m_people.advance_needs_and_emotions(m_delta_hours);
        m_people.advance_aging(m_delta_hours, m_rng);

        step_wildlife();
        step_people();
        step_social_and_bands();
        prune_dead_entities();

        ++m_tick;
    }
}

void SimEngine::step_wildlife() {
    const std::size_t count{m_wildlife.size()};
    for (std::size_t i{0}; i < count; ++i) {
        if (m_wildlife.health()[i] <= 0.0f) {
            continue;
        }
        const WildlifeId wid{m_wildlife.ids()[i]};
        const TileCoord pos{m_wildlife.positions()[i]};
        const WildlifeKind kind{m_wildlife.kinds()[i]};

        m_chunk_grid.query_chunk_radius(pos, 1, m_scratch_neighbors);
        PersonId nearest_person{};
        TileCoord nearest_pos{};
        std::int32_t nearest_dist{PREDATOR_CHASE_RADIUS + 1};

        for (const PersonId pid : m_scratch_neighbors) {
            const auto p_idx{m_people.dense_index(pid)};
            if (!p_idx.has_value() || m_people.health()[*p_idx] <= 0.0f) {
                continue;
            }
            const TileCoord p_pos{m_people.positions()[*p_idx]};
            const std::int32_t dist{m_world.chebyshev_distance(pos, p_pos)};
            if (dist < nearest_dist) {
                nearest_dist = dist;
                nearest_person = pid;
                nearest_pos = p_pos;
            }
        }

        if (kind == WildlifeKind::Predator) {
            if (nearest_person.is_valid() && nearest_dist <= 1) {
                if (m_wildlife.attack_cooldowns()[i] == 0u) {
                    m_people.apply_damage(nearest_person, PREDATOR_ATTACK_DAMAGE);
                    m_people.apply_threat_interrupt(nearest_person, 0.70f, 0.18f, pos, m_tick);
                    m_wildlife.set_attack_cooldown(
                        wid, WildlifeStorage::PREDATOR_ATTACK_COOLDOWN_TICKS);
                }
                continue;
            }
            if (nearest_person.is_valid() && nearest_dist <= PREDATOR_CHASE_RADIUS) {
                if (const auto next{m_world.step_toward(pos, nearest_pos)}; next.has_value()) {
                    move_wildlife(wid, *next);
                }
                continue;
            }
        } else if (nearest_person.is_valid() && nearest_dist <= PREY_FLEE_RADIUS) {
            if (const auto next{m_world.step_away(pos, nearest_pos)}; next.has_value()) {
                move_wildlife(wid, *next);
            }
            continue;
        }

        if ((m_tick + i) % 3u == 0u) {
            if (const auto next{random_walkable_step(pos)}; next.has_value()) {
                move_wildlife(wid, *next);
            }
        }
    }
}

void SimEngine::step_people() {
    const std::size_t pop{m_people.size()};
    for (std::size_t i{0}; i < pop; ++i) {
        if (m_people.health()[i] <= 0.0f) {
            continue;
        }

        const PersonId pid{m_people.ids()[i]};
        const TileCoord pos{m_people.positions()[i]};
        const NearbyWildlife nearby{scan_nearby_wildlife(pos, PREY_HUNT_RADIUS)};
        const bool threat_nearby{nearby.predator_id.is_valid() &&
                                 nearby.predator_dist <= THREAT_SENSE_RADIUS};

        if (threat_nearby) {
            const bool interrupted{
                has_flag(m_people.flags()[i], PersonFlag::ThreatInterrupted)};
            const bool locked_non_threat{m_people.action_lock_ticks()[i] > 0u &&
                                         !is_threat_response(m_people.current_actions()[i])};
            if (!interrupted || locked_non_threat) {
                m_people.apply_threat_interrupt(pid, 0.55f, 0.12f, nearby.predator_pos, m_tick);
            }
        } else if (has_flag(m_people.flags()[i], PersonFlag::ThreatInterrupted)) {
            m_people.clear_threat_interrupt(pid);
        }

        if (m_people.action_lock_ticks()[i] == 0u) {
            m_chunk_grid.query_chunk_radius(pos, 1, m_scratch_neighbors);
            const bool has_company{m_scratch_neighbors.size() > 1u};
            const bool food_nearby{m_world.has_flora_in_chunk_radius(pos, 1) ||
                                   nearby.prey_id.is_valid()};
            const bool water_nearby{m_world.has_water_in_chunk_radius(pos, 1)};
            const bool can_teach{has_company && has_teachable_peer(i)};
            const ActionId chosen{m_people.evaluate_utility_action(
                i, threat_nearby, food_nearby, water_nearby, has_company, can_teach)};
            m_people.set_action(pid, chosen, ACTION_METADATA[to_index(chosen)].min_lock_ticks);
        }

        execute_person_action(i, nearby);
    }
}

SimEngine::NearbyWildlife SimEngine::scan_nearby_wildlife(TileCoord pos,
                                                          std::int32_t max_radius) {
    NearbyWildlife result{};
    result.predator_dist = max_radius + 1;
    result.prey_dist = max_radius + 1;

    m_wildlife_grid.query_chunk_radius(pos, 1, m_scratch_wildlife);
    for (const WildlifeId wid : m_scratch_wildlife) {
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

void SimEngine::execute_person_action(std::size_t dense_idx, const NearbyWildlife& nearby) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    const ActionId action{m_people.current_actions()[dense_idx]};

    auto move_toward_opt{[this, pid, pos](std::optional<TileCoord> target) {
        if (!target.has_value()) {
            return false;
        }
        if (const auto next{m_world.step_toward(pos, *target)}; next.has_value()) {
            return move_person(pid, *next);
        }
        return false;
    }};

    switch (action) {
    case ActionId::Drink:
        if (m_world.has_adjacent_water(pos)) {
            m_people.relieve_thirst(pid, PersonStorage::DRINK_THIRST_RELIEF_PER_HOUR * m_delta_hours);
            grant_xp_with_memory(pid, KnowledgeDomain::WaterSeeking, 0.15f * m_delta_hours, pos);
        } else {
            auto water{m_world.find_nearest_water(pos, LOCAL_SEARCH_RADIUS)};
            if (!water.has_value()) {
                water = m_world.find_nearest_water(pos, WIDE_SEARCH_RADIUS);
            }
            (void)move_toward_opt(water);
        }
        break;
    case ActionId::Forage: {
        const BandId band_id{m_people.band_ids()[dense_idx]};
        if (m_people.hunger()[dense_idx] >= 0.45f && m_bands.is_alive(band_id)) {
            if (const BandData* band{m_bands.try_get(band_id)};
                band != nullptr && band->pooled_food >= 0.25f &&
                m_world.chebyshev_distance(pos, band->camp_pos) <= 6) {
                const float drawn{m_bands.withdraw_food(band_id, 0.35f)};
                if (drawn > 0.0f) {
                    (void)m_people.relieve_hunger(pid, drawn);
                    break;
                }
            }
        }
        if (m_world.flora(pos) >= WorldGrid::MIN_HARVESTABLE_FLORA) {
            const float yielded{m_world.harvest_flora(pos, FORAGE_HARVEST_REQUEST)};
            if (yielded > 0.0f) {
                const bool was_hungry{m_people.hunger()[dense_idx] >= 0.50f};
                const float mastery_bonus{
                    1.0f + (0.25f * static_cast<float>(
                                        m_people.knowledge()[dense_idx].level(KnowledgeDomain::Foraging)))};
                m_people.relieve_hunger(
                    pid, yielded * PersonStorage::FORAGE_HUNGER_PER_FLORA * mastery_bonus);
                grant_xp_with_memory(pid, KnowledgeDomain::Foraging, 0.35f * m_delta_hours, pos);
                if (m_knowledge_registry.can_learn(m_people.knowledge()[dense_idx],
                                                   KnowledgeDomain::Botany)) {
                    grant_xp_with_memory(pid, KnowledgeDomain::Botany, 0.22f * m_delta_hours, pos);
                }
                if (m_bands.is_alive(band_id) && m_people.hunger()[dense_idx] < 0.35f) {
                    (void)m_bands.deposit_food(band_id, yielded * 0.6f);
                }
                if (was_hungry) {
                    m_people.record_memory(
                        pid, MemoryEntry{m_tick, PersonId{}, pos, yielded, MemoryKind::FoodFound});
                }
            }
        } else {
            auto flora{m_world.find_nearest_flora(pos, LOCAL_SEARCH_RADIUS)};
            if (!flora.has_value()) {
                flora = m_world.find_nearest_flora(pos, WIDE_SEARCH_RADIUS);
            }
            (void)move_toward_opt(flora);
        }
        break;
    }
    case ActionId::Hunt:
        if (nearby.prey_id.is_valid()) {
            if (nearby.prey_dist <= 1) {
                m_wildlife.apply_damage(nearby.prey_id, PERSON_HUNT_DAMAGE);
                const auto p_idx{m_wildlife.dense_index(nearby.prey_id)};
                if (p_idx.has_value() && m_wildlife.health()[*p_idx] <= 0.0f) {
                    m_people.relieve_hunger(pid, 0.45f);
                    const BandId band_id{m_people.band_ids()[dense_idx]};
                    if (m_bands.is_alive(band_id)) {
                        (void)m_bands.deposit_food(band_id, 0.40f);
                    }
                    if (m_knowledge_registry.can_learn(m_people.knowledge()[dense_idx],
                                                       KnowledgeDomain::HuntingCombat)) {
                        grant_xp_with_memory(pid, KnowledgeDomain::HuntingCombat, 0.50f, pos);
                    } else {
                        grant_xp_with_memory(pid, KnowledgeDomain::Toolmaking, 0.35f, pos);
                    }
                    m_people.record_memory(
                        pid, MemoryEntry{m_tick, PersonId{}, pos, 1.0f, MemoryKind::FoodFound});
                }
            } else {
                (void)move_toward_opt(nearby.prey_pos);
            }
        } else if (m_world.flora(pos) >= WorldGrid::MIN_HARVESTABLE_FLORA) {
            const float yielded{m_world.harvest_flora(pos, FORAGE_HARVEST_REQUEST)};
            m_people.relieve_hunger(pid, yielded * PersonStorage::FORAGE_HUNGER_PER_FLORA);
        } else {
            (void)move_toward_opt(m_world.find_nearest_flora(pos, LOCAL_SEARCH_RADIUS));
        }
        break;
    case ActionId::Rest:
        m_people.recover_rest(pid, m_delta_hours);
        break;
    case ActionId::Flee:
        if (nearby.predator_id.is_valid()) {
            if (const auto next{m_world.step_away(pos, nearby.predator_pos)}; next.has_value()) {
                move_person(pid, *next);
            }
        } else if (const auto next{random_walkable_step(pos)}; next.has_value()) {
            move_person(pid, *next);
        }
        break;
    case ActionId::Defend:
    case ActionId::Attack:
    case ActionId::ProtectDependant:
        if (nearby.predator_id.is_valid()) {
            if (nearby.predator_dist <= 1) {
                const float dmg{action == ActionId::Attack ? PERSON_ATTACK_DAMAGE
                                                           : PERSON_DEFEND_DAMAGE};
                m_wildlife.apply_damage(nearby.predator_id, dmg);
            } else if (action == ActionId::Attack || nearby.predator_dist <= 3) {
                (void)move_toward_opt(nearby.predator_pos);
            }
        }
        break;
    case ActionId::Rally:
        m_chunk_grid.query_chunk_radius(pos, 1, m_scratch_neighbors);
        for (const PersonId ally : m_scratch_neighbors) {
            const auto a_idx{m_people.dense_index(ally)};
            if (a_idx.has_value() &&
                m_world.chebyshev_distance(pos, m_people.positions()[*a_idx]) <= 6) {
                m_people.relieve_fear_and_stress(ally, 0.04f, 0.02f);
            }
        }
        break;
    case ActionId::Socialize: {
        m_chunk_grid.query_chunk_radius(pos, 1, m_scratch_neighbors);
        PersonId nearest_ally{};
        std::optional<TileCoord> nearest_pos{};
        std::int32_t best_dist{LOCAL_SEARCH_RADIUS + 1};
        for (const PersonId other : m_scratch_neighbors) {
            if (other == pid) {
                continue;
            }
            const auto o_idx{m_people.dense_index(other)};
            if (!o_idx.has_value()) {
                continue;
            }
            const TileCoord o_pos{m_people.positions()[*o_idx]};
            const std::int32_t d{m_world.chebyshev_distance(pos, o_pos)};
            if (d < best_dist) {
                best_dist = d;
                nearest_ally = other;
                nearest_pos = o_pos;
            }
        }
        if (nearest_pos.has_value() && best_dist <= 2) {
            m_people.relieve_social(pid, 0.30f * m_delta_hours);
            m_social_graph.adjust_mutual(pid, nearest_ally, 0.06f * m_delta_hours,
                                         0.04f * m_delta_hours, 0.0f, 0.02f * m_delta_hours,
                                         m_tick);
            if (m_social_graph.can_pair(m_people, pid, nearest_ally)) {
                (void)m_social_graph.form_partnership(pid, nearest_ally, m_tick);
            }
        } else {
            (void)move_toward_opt(nearest_pos);
        }
        break;
    }
    case ActionId::Migrate: {
        auto target{m_people.thirst()[dense_idx] >= m_people.hunger()[dense_idx]
                        ? m_world.find_nearest_water(pos, WIDE_SEARCH_RADIUS)
                        : m_world.find_nearest_flora(pos, WIDE_SEARCH_RADIUS)};
        if (!move_toward_opt(target)) {
            if (const auto next{random_walkable_step(pos)}; next.has_value()) {
                move_person(pid, *next);
            }
        }
        break;
    }
    case ActionId::Experiment:
        perform_experiment(dense_idx);
        break;
    case ActionId::Teach:
        perform_teach(dense_idx);
        break;
    case ActionId::ShareFood: {
        const BandId band_id{m_people.band_ids()[dense_idx]};
        if (m_bands.is_alive(band_id)) {
            m_chunk_grid.query_chunk_radius(pos, 1, m_scratch_neighbors);
            for (const PersonId other : m_scratch_neighbors) {
                if (other == pid) {
                    continue;
                }
                const auto o_idx{m_people.dense_index(other)};
                if (!o_idx.has_value() || m_people.hunger()[*o_idx] < 0.30f) {
                    continue;
                }
                if (m_world.chebyshev_distance(pos, m_people.positions()[*o_idx]) > TEACH_RADIUS) {
                    continue;
                }
                const float food{m_bands.withdraw_food(band_id, 0.30f)};
                if (food > 0.0f) {
                    (void)m_people.relieve_hunger(other, food);
                    m_social_graph.adjust_link(other, pid, 0.12f, 0.10f, 0.0f, 0.06f, m_tick);
                    m_social_graph.adjust_link(pid, other, 0.06f, 0.04f, 0.0f, 0.02f, m_tick);
                    (void)m_bands.adjust_cohesion(band_id, 0.02f);
                    break;
                }
            }
        }
        break;
    }
    case ActionId::Build:
        if (m_knowledge_registry.can_learn(m_people.knowledge()[dense_idx],
                                           KnowledgeDomain::PrimitiveConstruction)) {
            grant_xp_with_memory(pid, KnowledgeDomain::PrimitiveConstruction,
                                 0.40f * m_delta_hours, pos);
        } else {
            grant_xp_with_memory(pid, KnowledgeDomain::NaturalShelter, 0.30f * m_delta_hours, pos);
        }
        break;
    case ActionId::Craft:
        if (m_knowledge_registry.can_learn(m_people.knowledge()[dense_idx],
                                           KnowledgeDomain::Pottery)) {
            grant_xp_with_memory(pid, KnowledgeDomain::Pottery, 0.40f * m_delta_hours, pos);
        } else {
            grant_xp_with_memory(pid, KnowledgeDomain::Toolmaking, 0.30f * m_delta_hours, pos);
        }
        break;
    case ActionId::SeekShelter:
        if ((m_tick + dense_idx) % 4u == 0u) {
            if (const auto next{random_walkable_step(pos)}; next.has_value()) {
                move_person(pid, *next);
            }
        }
        break;
    case ActionId::Count:
        break;
    }
}

void SimEngine::grant_xp_with_memory(PersonId pid, KnowledgeDomain domain, float delta_xp,
                                     TileCoord pos) {
    if (m_people.add_knowledge_xp(pid, domain, delta_xp)) {
        (void)m_people.record_memory(
            pid, MemoryEntry{m_tick, PersonId{}, pos, 1.0f, MemoryKind::LearnedSkill});
    }
}

bool SimEngine::has_teachable_peer(std::size_t teacher_idx) const noexcept {
    const PersonId teacher_id{m_people.ids()[teacher_idx]};
    const TileCoord pos{m_people.positions()[teacher_idx]};
    const KnowledgeMap& teacher_kmap{m_people.knowledge()[teacher_idx]};

    bool has_mastery{false};
    for (const KnowledgeEntry& entry : teacher_kmap.entries()) {
        if (entry.xp >= MIN_TEACHABLE_XP) {
            has_mastery = true;
            break;
        }
    }
    if (!has_mastery) {
        return false;
    }

    for (const PersonId other : m_scratch_neighbors) {
        if (other == teacher_id) {
            continue;
        }
        const auto o_idx{m_people.dense_index(other)};
        if (!o_idx.has_value() ||
            m_world.chebyshev_distance(pos, m_people.positions()[*o_idx]) > TEACH_RADIUS) {
            continue;
        }
        const KnowledgeMap& student_kmap{m_people.knowledge()[*o_idx]};
        for (const KnowledgeEntry& entry : teacher_kmap.entries()) {
            if (entry.xp >= MIN_TEACHABLE_XP &&
                entry.xp > student_kmap.xp(entry.domain) + 5.0f &&
                m_knowledge_registry.can_learn(student_kmap, entry.domain, &teacher_kmap)) {
                return true;
            }
        }
    }
    return false;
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
        const KnowledgeDomain cand{eligible[(m_tick + dense_idx + k) % eligible_count]};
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
    const PersonId teacher_id{m_people.ids()[teacher_idx]};
    const TileCoord pos{m_people.positions()[teacher_idx]};
    const KnowledgeMap& teacher_kmap{m_people.knowledge()[teacher_idx]};

    m_chunk_grid.query_chunk_radius(pos, 1, m_scratch_neighbors);
    PersonId best_student{};
    KnowledgeDomain best_domain{KnowledgeDomain::Foraging};
    float best_gap{0.0f};

    for (const PersonId other : m_scratch_neighbors) {
        if (other == teacher_id) {
            continue;
        }
        const auto s_idx{m_people.dense_index(other)};
        if (!s_idx.has_value() ||
            m_world.chebyshev_distance(pos, m_people.positions()[*s_idx]) > TEACH_RADIUS) {
            continue;
        }
        const KnowledgeMap& student_kmap{m_people.knowledge()[*s_idx]};
        for (const KnowledgeEntry& entry : teacher_kmap.entries()) {
            if (entry.xp < MIN_TEACHABLE_XP) {
                continue;
            }
            const float gap{entry.xp - student_kmap.xp(entry.domain)};
            if (gap > 5.0f && gap > best_gap &&
                m_knowledge_registry.can_learn(student_kmap, entry.domain, &teacher_kmap)) {
                best_gap = gap;
                best_student = other;
                best_domain = entry.domain;
            }
        }
    }

    if (!best_student.is_valid()) {
        return;
    }

    const auto s_idx{m_people.dense_index(best_student)};
    if (!s_idx.has_value()) {
        return;
    }

    const float teaching_skill{teacher_kmap.xp(KnowledgeDomain::Teaching)};
    const float student_curiosity{m_people.trait_column(TraitId::Curiosity)[*s_idx]};
    const float transfer{
        (1.40f + (teaching_skill * 0.02f)) * std::max(0.5f, 1.0f + (0.4f * student_curiosity)) *
        m_delta_hours};

    const float teacher_cap{teacher_kmap.xp(best_domain)};
    const float student_cur{m_people.knowledge()[*s_idx].xp(best_domain)};
    const float capped_delta{std::min(transfer, std::max(0.0f, teacher_cap - student_cur))};
    if (capped_delta > 0.0f) {
        grant_xp_with_memory(best_student, best_domain, capped_delta,
                             m_people.positions()[*s_idx]);
    }

    if (m_knowledge_registry.can_learn(teacher_kmap, KnowledgeDomain::Teaching)) {
        grant_xp_with_memory(teacher_id, KnowledgeDomain::Teaching, 0.45f * m_delta_hours, pos);
    }

    m_social_graph.adjust_link(best_student, teacher_id, 0.05f, 0.06f, 0.0f, 0.08f, m_tick);
    m_social_graph.adjust_link(teacher_id, best_student, 0.04f, 0.04f, 0.0f, 0.02f, m_tick);
}

void SimEngine::step_social_and_bands() {
    if ((m_tick % 4u) != 0u) {
        return;
    }

    // 1. Unbanded adults join nearby Bands or form a new Tier 1 Band together.
    const std::size_t pop{m_people.size()};
    for (std::size_t i{0u}; i < pop; ++i) {
        if (m_people.health()[i] <= 0.0f || m_people.band_ids()[i].is_valid()) {
            continue;
        }
        if (m_people.ages()[i] < SocialGraph::MIN_ADULT_AGE_YEARS) {
            continue;
        }
        const PersonId pid{m_people.ids()[i]};
        const TileCoord pos{m_people.positions()[i]};
        m_chunk_grid.query_chunk_radius(pos, 1, m_scratch_neighbors);

        BandId target_band{};
        PersonId unbanded_peer{};
        for (const PersonId other : m_scratch_neighbors) {
            if (other == pid) {
                continue;
            }
            const auto o_idx{m_people.dense_index(other)};
            if (!o_idx.has_value() || m_people.health()[*o_idx] <= 0.0f ||
                m_world.chebyshev_distance(pos, m_people.positions()[*o_idx]) > BAND_JOIN_RADIUS) {
                continue;
            }
            const BandId other_band{m_people.band_ids()[*o_idx]};
            if (m_bands.is_alive(other_band)) {
                const BandData* b{m_bands.try_get(other_band)};
                if (b != nullptr && b->members.size() < BandStorage::IDEAL_MAX_SIZE) {
                    target_band = other_band;
                    break;
                }
            } else if (!unbanded_peer.is_valid() &&
                       m_people.ages()[*o_idx] >= SocialGraph::MIN_ADULT_AGE_YEARS) {
                unbanded_peer = other;
            }
        }

        if (target_band.is_valid()) {
            if (m_bands.add_member(target_band, pid)) {
                (void)m_people.set_band(pid, target_band);
            }
        } else if (unbanded_peer.is_valid()) {
            const NameTokens founder_names{m_people.name_tokens(i)};
            const std::uint32_t band_name{m_name_table.generate_band_name(
                founder_names.family_name_id, founder_names.given_name_id, m_rng)};
            const BandId created{m_bands.create_band(band_name, pos, m_tick, m_next_band_color++)};
            if (m_bands.add_member(created, pid)) {
                (void)m_people.set_band(pid, created);
            }
            if (m_bands.add_member(created, unbanded_peer)) {
                (void)m_people.set_band(unbanded_peer, created);
            }
            m_social_graph.adjust_mutual(pid, unbanded_peer, 0.10f, 0.10f, 0.0f, 0.05f, m_tick);
            (void)m_bands.elect_leader(created, m_people, m_social_graph);
        }
    }

    // 2. Refresh Band metrics, elect leaders, and split low-cohesion or overcrowded Bands.
    m_scratch_band_ids.clear();
    for (std::size_t i{0u}; i < m_bands.size(); ++i) {
        m_scratch_band_ids.push_back(m_bands.handle_at(i));
    }

    for (const BandId bid : m_scratch_band_ids) {
        m_bands.refresh_metrics(bid, m_people, m_social_graph, m_delta_hours * 4.0f);
        const BandData* band{m_bands.try_get(bid)};
        if (band == nullptr) {
            continue;
        }
        if (band->members.empty()) {
            (void)m_bands.erase_band(bid);
            continue;
        }
        if (m_bands.should_split(bid)) {
            const TileCoord old_camp{band->camp_pos};
            const TileCoord offset_target{
                m_world.normalize_coord(TileCoord{old_camp.x + 24, old_camp.y + 16})
                    .value_or(old_camp)};
            const TileCoord new_camp{
                m_world.find_nearest_flora(offset_target, LOCAL_SEARCH_RADIUS)
                    .value_or(offset_target)};

            NameTokens split_names{};
            if (const auto lead_idx{m_people.dense_index(band->members.back())};
                lead_idx.has_value()) {
                split_names = m_people.name_tokens(*lead_idx);
            }
            const std::uint32_t child_name{m_name_table.generate_band_name(
                split_names.family_name_id, split_names.given_name_id, m_rng)};
            const BandId child_band{m_bands.split_band(bid, child_name, new_camp, m_tick,
                                                       m_next_band_color++, m_people,
                                                       m_social_graph)};
            if (const BandData* cb{m_bands.try_get(child_band)}; cb != nullptr) {
                for (const PersonId mover : cb->members) {
                    (void)m_people.set_band(mover, child_band);
                    (void)m_people.set_action(mover, ActionId::Migrate, 24u);
                }
            }
        }
    }

    // 3. Compatible partnered couples reproduce deterministically when healthy & nearby.
    m_scratch_birth_pairs.clear();
    std::bernoulli_distribution birth_chance{0.15};
    for (std::size_t i{0u}; i < m_people.size(); ++i) {
        const PersonId a{m_people.ids()[i]};
        const KinshipRecord* kin{m_social_graph.kinship(a)};
        if (kin == nullptr || !kin->partner.is_valid() || a.index >= kin->partner.index) {
            continue;
        }
        const PersonId b{kin->partner};
        if (!m_social_graph.can_reproduce(m_people, a, b, m_tick)) {
            continue;
        }
        const auto b_idx{m_people.dense_index(b)};
        if (!b_idx.has_value()) {
            continue;
        }
        if (m_world.chebyshev_distance(m_people.positions()[i], m_people.positions()[*b_idx]) <=
                4 &&
            birth_chance(m_rng)) {
            m_scratch_birth_pairs.emplace_back(a, b);
        }
    }

    for (const auto& [parent_a, parent_b] : m_scratch_birth_pairs) {
        const auto a_idx{m_people.dense_index(parent_a)};
        if (a_idx.has_value()) {
            (void)spawn_offspring(parent_a, parent_b, m_people.positions()[*a_idx]);
        }
    }
}

std::optional<TileCoord> SimEngine::random_walkable_step(TileCoord from) {
    static constexpr std::array<TileCoord, 8> OFFSETS{{
        {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}
    }};
    std::uniform_int_distribution<std::size_t> dir_dist{0u, OFFSETS.size() - 1u};
    const std::size_t start{dir_dist(m_rng)};
    for (std::size_t k{0}; k < OFFSETS.size(); ++k) {
        const TileCoord off{OFFSETS[(start + k) % OFFSETS.size()]};
        const auto norm{m_world.normalize_coord(TileCoord{from.x + off.x, from.y + off.y})};
        if (norm.has_value() && m_world.is_walkable(*norm)) {
            return norm;
        }
    }
    return std::nullopt;
}

void SimEngine::prune_dead_entities() noexcept {
    m_scratch_dead_people.clear();
    const std::size_t pop{m_people.size()};
    for (std::size_t i{0}; i < pop; ++i) {
        if (m_people.health()[i] <= 0.0f) {
            m_scratch_dead_people.push_back(m_people.ids()[i]);
        }
    }
    for (const PersonId dead_id : m_scratch_dead_people) {
        despawn_person(dead_id);
    }

    m_scratch_dead_wildlife.clear();
    const std::size_t w_count{m_wildlife.size()};
    for (std::size_t i{0}; i < w_count; ++i) {
        if (m_wildlife.health()[i] <= 0.0f) {
            m_scratch_dead_wildlife.push_back(m_wildlife.ids()[i]);
        }
    }
    for (const WildlifeId dead_id : m_scratch_dead_wildlife) {
        despawn_wildlife(dead_id);
    }
}

} // namespace sim
