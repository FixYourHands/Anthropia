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
      m_delta_hours{config.delta_hours > 0.0f ? config.delta_hours : 0.25f} {
    m_world.generate_procedural(config.seed);
    m_scratch_neighbors.reserve(64);
    m_scratch_wildlife.reserve(32);
    m_scratch_dead_people.reserve(32);
    m_scratch_dead_wildlife.reserve(32);
}

PersonId SimEngine::spawn_person(const PersonSpawnDesc& desc) {
    PersonSpawnDesc normalized{desc};
    normalized.position = m_world.normalize_coord(desc.position).value_or(desc.position);
    const PersonId id{m_people.spawn(normalized, m_rng)};
    m_chunk_grid.insert(id, normalized.position);
    return id;
}

bool SimEngine::despawn_person(PersonId id) noexcept {
    const auto idx{m_people.dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    const TileCoord pos{m_people.positions()[*idx]};
    m_chunk_grid.remove(id, pos);
    return m_people.despawn(id);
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

        step_wildlife();
        step_people();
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
            const ActionId chosen{m_people.evaluate_utility_action(
                i, threat_nearby, food_nearby, water_nearby, has_company)};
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
        } else {
            auto water{m_world.find_nearest_water(pos, LOCAL_SEARCH_RADIUS)};
            if (!water.has_value()) {
                water = m_world.find_nearest_water(pos, WIDE_SEARCH_RADIUS);
            }
            (void)move_toward_opt(water);
        }
        break;
    case ActionId::Forage:
        if (m_world.flora(pos) >= WorldGrid::MIN_HARVESTABLE_FLORA) {
            const float yielded{m_world.harvest_flora(pos, FORAGE_HARVEST_REQUEST)};
            if (yielded > 0.0f) {
                const bool was_hungry{m_people.hunger()[dense_idx] >= 0.50f};
                m_people.relieve_hunger(pid, yielded * PersonStorage::FORAGE_HUNGER_PER_FLORA);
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
    case ActionId::Hunt:
        if (nearby.prey_id.is_valid()) {
            if (nearby.prey_dist <= 1) {
                m_wildlife.apply_damage(nearby.prey_id, PERSON_HUNT_DAMAGE);
                const auto p_idx{m_wildlife.dense_index(nearby.prey_id)};
                if (p_idx.has_value() && m_wildlife.health()[*p_idx] <= 0.0f) {
                    m_people.relieve_hunger(pid, 0.45f);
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
        std::optional<TileCoord> nearest_ally{};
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
                nearest_ally = o_pos;
            }
        }
        if (nearest_ally.has_value() && best_dist <= 2) {
            m_people.relieve_social(pid, 0.30f * m_delta_hours);
        } else {
            (void)move_toward_opt(nearest_ally);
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
    case ActionId::SeekShelter:
    case ActionId::Experiment:
    case ActionId::Build:
    case ActionId::Craft:
    case ActionId::ShareFood:
    case ActionId::Teach:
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
