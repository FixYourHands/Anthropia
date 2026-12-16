#include "sim_core/sim_engine.hpp"

#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/core/rng_stream.hpp"
#include "sim_core/core/sim_random.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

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
constexpr float BIRTH_CHANCE_PER_TICK{0.15f};

[[nodiscard]] constexpr bool is_threat_response(ActionId action) noexcept {
    return action == ActionId::Flee || action == ActionId::Defend ||
           action == ActionId::Attack || action == ActionId::Rally ||
           action == ActionId::ProtectDependant || action == ActionId::SeekShelter;
}

} // namespace

template <typename Visitor>
void SimEngine::visit_nearby_people(TileCoord pos, std::uint64_t sampler, Visitor&& visitor,
                                    NeighborScanStats* stats) const {
    const std::uint64_t start{stream_key(m_seed, m_tick, sampler, RngPurpose::NeighborSample)};
    const std::size_t visited{m_chunk_grid.visit_chunk_radius(
        pos, 1, start, NEIGHBOR_SCAN_CAP, std::forward<Visitor>(visitor))};
    if (stats != nullptr) {
        ++stats->scans;
        stats->visits += visited;
        stats->max_visits_per_scan = std::max(stats->max_visits_per_scan, visited);
    }
}

template <typename Visitor>
void SimEngine::visit_nearby_people(TileCoord pos, std::uint64_t sampler, Visitor&& visitor) {
    visit_nearby_people(pos, sampler, std::forward<Visitor>(visitor), &m_scan_stats);
}

SimEngine::SimEngine(const SimConfig& config)
    : m_seed{config.seed},
      m_chunk_grid{config.world_width_tiles, config.world_height_tiles, config.wrap_x},
      m_wildlife_grid{config.world_width_tiles, config.world_height_tiles, config.wrap_x},
      m_world{config.world_width_tiles, config.world_height_tiles, config.wrap_x},
      m_delta_hours{config.delta_hours > 0.0f ? config.delta_hours : 0.25f},
      m_knowledge_preset{config.knowledge_preset},
      m_default_naming_rule_id{config.default_naming_rule_id} {
    m_world.generate_procedural(config.seed);
    m_scratch_wildlife.reserve(32);
    m_scratch_dead_people.reserve(32);
    m_scratch_dead_wildlife.reserve(32);
    m_scratch_band_ids.reserve(32);
    m_scratch_settlement_ids.reserve(16);
    m_scratch_birth_pairs.reserve(16);
    m_scratch_movers.reserve(32);
}

PersonId SimEngine::spawn_person(const PersonSpawnDesc& desc) {
    // A rejected spawn leaves the serial alone, so it changes no later draw (audit P1-11).
    if (!m_world.normalize_coord(desc.position).has_value()) {
        return PersonId{};
    }
    RngStream rng{stream_key(m_seed, m_tick, m_spawn_serial++, RngPurpose::PersonSpawn)};
    return spawn_person_from(desc, rng);
}

PersonId SimEngine::spawn_person_from(const PersonSpawnDesc& desc, RngStream& rng) {
    const auto norm_pos{m_world.normalize_coord(desc.position)};
    if (!norm_pos.has_value()) {
        return PersonId{};
    }
    PersonSpawnDesc normalized{desc};
    normalized.position = *norm_pos;
    const PersonId id{m_people.spawn(normalized, rng, &m_name_table, &m_knowledge_registry,
                                     m_knowledge_preset, m_tick)};
    m_social_graph.ensure_person(id);
    m_chunk_grid.insert(id, normalized.position);
    return id;
}

PersonId SimEngine::spawn_offspring(PersonId parent_a, PersonId parent_b, TileCoord pos) {
    const auto maybe_pos{m_world.normalize_coord(pos)};
    if (!maybe_pos.has_value()) {
        return PersonId{};
    }
    const TileCoord norm_pos{*maybe_pos};
    float status_a{0.0f};
    float status_b{0.0f};
    std::uint32_t settlement_name_id{NameTable::EMPTY_TOKEN_ID};

    auto resolve_status{[this, &settlement_name_id](PersonId pid) -> float {
        const auto idx{m_people.dense_index(pid)};
        if (!idx.has_value()) {
            return 0.0f;
        }
        const SettlementId sid{m_people.settlement_ids()[*idx]};
        if (const SettlementData* s{m_settlements.try_get(sid)}; s != nullptr) {
            if (settlement_name_id == NameTable::EMPTY_TOKEN_ID) {
                settlement_name_id = s->name_id;
            }
            return s->leader_id == pid ? 1.0f : 0.25f;
        }
        const BandId bid{m_people.band_ids()[*idx]};
        if (const BandData* b{m_bands.try_get(bid)}; b != nullptr) {
            return b->leader_id == pid ? 1.0f : 0.2f;
        }
        return 0.0f;
    }};

    status_a = resolve_status(parent_a);
    status_b = resolve_status(parent_b);

    RngStream rng{stream_key(m_seed, m_tick, handle_bits(parent_a), RngPurpose::Offspring)};
    const PersonId child{m_people.spawn_offspring(parent_a, parent_b, norm_pos, rng,
                                                  &m_name_table, status_a, status_b,
                                                  &m_knowledge_registry, m_knowledge_preset,
                                                  m_tick, settlement_name_id)};
    m_chunk_grid.insert(child, norm_pos);
    m_social_graph.register_birth(child, parent_a, parent_b, m_tick);

    SettlementId inherited_settlement{};
    if (const auto idx_a{m_people.dense_index(parent_a)}; idx_a.has_value()) {
        inherited_settlement = m_people.settlement_ids()[*idx_a];
    }
    if (!m_settlements.is_alive(inherited_settlement)) {
        if (const auto idx_b{m_people.dense_index(parent_b)}; idx_b.has_value()) {
            inherited_settlement = m_people.settlement_ids()[*idx_b];
        }
    }
    if (m_settlements.is_alive(inherited_settlement) &&
        transfer_residency(child, inherited_settlement)) {
        return child;
    }

    BandId inherited_band{};
    if (const auto idx_a{m_people.dense_index(parent_a)}; idx_a.has_value()) {
        inherited_band = m_people.band_ids()[*idx_a];
    }
    if (!m_bands.is_alive(inherited_band)) {
        if (const auto idx_b{m_people.dense_index(parent_b)}; idx_b.has_value()) {
            inherited_band = m_people.band_ids()[*idx_b];
        }
    }
    if (m_bands.is_alive(inherited_band)) {
        (void)transfer_residency(child, inherited_band);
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
    const SettlementId settlement_id{m_people.settlement_ids()[*idx]};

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

    leave_civic_containers(id, band_id, settlement_id);

    m_social_graph.remove_person(id);
    m_chunk_grid.remove(id, pos);
    return m_people.despawn(id);
}

void SimEngine::leave_civic_containers(PersonId id, BandId band_id,
                                       SettlementId settlement_id) noexcept {
    if (band_id.is_valid() && m_bands.remove_member(EngineKey{}, band_id, id)) {
        if (const BandData* b{m_bands.try_get(band_id)}; b != nullptr && b->members.empty()) {
            (void)m_bands.erase_band(band_id);
        }
    }
    if (settlement_id.is_valid() && m_settlements.remove_resident(EngineKey{}, settlement_id, id)) {
        if (const SettlementData* s{m_settlements.try_get(settlement_id)};
            s != nullptr && s->residents.empty()) {
            m_world.clear_settlement_territory(settlement_id);
            (void)m_settlements.erase_settlement(settlement_id);
        }
    }
}

bool SimEngine::transfer_residency(PersonId id, Residency to) {
    const auto idx{m_people.dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    const BandId* to_band{std::get_if<BandId>(&to)};
    const SettlementId* to_settlement{std::get_if<SettlementId>(&to)};
    if ((to_band != nullptr && !m_bands.is_alive(*to_band)) ||
        (to_settlement != nullptr && !m_settlements.is_alive(*to_settlement))) {
        return false;
    }

    const BandId from_band{m_people.band_ids()[*idx]};
    const SettlementId from_settlement{m_people.settlement_ids()[*idx]};
    if ((to_band != nullptr && *to_band == from_band) ||
        (to_settlement != nullptr && *to_settlement == from_settlement)) {
        return true;
    }

    leave_civic_containers(id, from_band, from_settlement);
    // set_band/set_settlement clear the other column, so the columns stay exclusive.
    if (to_band != nullptr) {
        (void)m_bands.add_member(EngineKey{}, *to_band, id);
        (void)m_people.set_band(EngineKey{}, id, *to_band);
    } else if (to_settlement != nullptr) {
        (void)m_settlements.add_resident(EngineKey{}, *to_settlement, id);
        (void)m_people.set_settlement(EngineKey{}, id, *to_settlement);
    } else {
        (void)m_people.set_band(EngineKey{}, id, BandId{});
        (void)m_people.set_settlement(EngineKey{}, id, SettlementId{});
    }
    return true;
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
    if (!m_chunk_grid.move(id, from, *norm)) {
        return false;
    }
    return m_people.set_position(EngineKey{}, id, *norm);
}

WildlifeId SimEngine::spawn_wildlife(const WildlifeSpawnDesc& desc) {
    const auto norm_pos{m_world.normalize_coord(desc.position)};
    if (!norm_pos.has_value()) {
        return WildlifeId{};
    }
    WildlifeSpawnDesc normalized{desc};
    normalized.position = *norm_pos;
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
    if (!m_wildlife_grid.move(id, from, *norm)) {
        return false;
    }
    return m_wildlife.set_position(EngineKey{}, id, *norm);
}

void SimEngine::populate_wildlife(std::size_t prey_count, std::size_t predator_count) {
    RngStream rng{stream_key(m_seed, m_tick, m_spawn_serial++, RngPurpose::WildlifePopulate)};
    const auto width{static_cast<std::uint32_t>(m_world.width())};
    const auto height{static_cast<std::uint32_t>(m_world.height())};

    auto spawn_kind{[&](std::size_t count, WildlifeKind kind, float aggression) {
        std::size_t spawned{0};
        std::size_t attempts{0};
        const std::size_t max_attempts{count * 16u + 32u};
        while (spawned < count && attempts < max_attempts) {
            ++attempts;
            const auto x{static_cast<std::int32_t>(uniform_below(rng, width))};
            const auto y{static_cast<std::int32_t>(uniform_below(rng, height))};
            const TileCoord candidate{x, y};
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
        if (!m_pending_commands.empty()) {
            apply_pending_commands();
        }
        m_world.advance_ecology(m_delta_hours);
        m_wildlife.advance_state(m_delta_hours);
        m_people.advance_needs_and_emotions(m_delta_hours);
        m_people.advance_aging(m_delta_hours, m_seed, m_tick);

        step_wildlife();
        // Remove needs, old-age and predator deaths before people sense their neighbors, so no
        // one socializes with, pairs with, feeds or teaches a corpse (audit P1-H). People cannot
        // kill people in step_people(), so the final prune below catches every later death.
        prune_dead_entities();
        step_people();
        step_social_and_bands();
        prune_dead_entities();

        ++m_tick;
    }
}

void SimEngine::enqueue(const SimCommand& command) {
    m_pending_commands.push_back(command);
}

void SimEngine::apply_pending_commands() {
    for (const SimCommand& command : m_pending_commands) {
        CommandRecord record{m_tick, static_cast<std::uint64_t>(m_command_log.size()), command};
        apply_command(record);
        m_command_log.push_back(record);
    }
    m_pending_commands.clear();
}

void SimEngine::apply_command(CommandRecord& record) {
    // Each command gets its own keyed stream, so a Director action never shifts another draw.
    const std::uint64_t key{stream_key(m_seed, record.tick, record.sequence,
                                       RngPurpose::DirectorSpawn)};
    const SimCommand& command{record.command};
    if (const auto* spawn{std::get_if<SpawnPerson>(&command)}; spawn != nullptr) {
        RngStream rng{key};
        record.first_spawned_person = spawn_person_from(spawn->desc, rng);
        record.spawned_people = record.first_spawned_person.is_valid() ? 1u : 0u;
    } else if (const auto* batch{std::get_if<SpawnBatch>(&command)}; batch != nullptr) {
        apply_spawn_batch(*batch, key, record);
    } else if (const auto* wild{std::get_if<SpawnWildlife>(&command)}; wild != nullptr) {
        (void)spawn_wildlife(wild->desc);
    } else if (const auto* paint{std::get_if<PaintBiome>(&command)}; paint != nullptr) {
        if (const auto tile{m_world.normalize_coord(paint->tile)}; tile.has_value()) {
            (void)m_world.set_biome(*tile, paint->biome);
        }
    } else if (const auto* stress{std::get_if<AdjustStress>(&command)}; stress != nullptr) {
        if (const auto idx{m_people.dense_index(stress->person)}; idx.has_value()) {
            (void)m_people.set_stress(stress->person, m_people.stress()[*idx] + stress->delta);
            m_people.update_inferior_grip(*idx);
        }
    } else if (const auto* threat{std::get_if<Threaten>(&command)}; threat != nullptr) {
        (void)m_people.apply_threat_interrupt(threat->person, DIRECTOR_THREAT_FEAR,
                                              DIRECTOR_THREAT_STRESS, threat->source, m_tick);
    }
}

void SimEngine::apply_spawn_batch(const SpawnBatch& batch, std::uint64_t key,
                                  CommandRecord& record) {
    // Positions and traits use separate streams derived from the command's key.
    RngStream position_rng{key};
    RngStream trait_rng{splitmix64(key)};
    m_people.reserve(m_people.size() + batch.count);

    auto spawn_at{[&](TileCoord tile) {
        const std::uint64_t spawn_index{batch.first_spawn_index + record.spawned_people};
        const SpawnIdentity identity{director_spawn_identity(spawn_index)};
        // Ages 18-35 in a cluster, 18-41 when scattered (the client's historical ranges).
        const std::uint64_t age_span{batch.layout == SpawnLayout::Cluster ? 18u : 24u};
        const float age{18.0f + static_cast<float>((spawn_index + 1u) % age_span)};
        const PersonId pid{spawn_person_from(
            PersonSpawnDesc{tile, identity.cognitive_type, identity.sex, age,
                            PersonStorage::DEFAULT_TRAIT_JITTER},
            trait_rng)};
        if (!pid.is_valid()) {
            return;
        }
        if (!record.first_spawned_person.is_valid()) {
            record.first_spawned_person = pid;
        }
        ++record.spawned_people;
    }};

    if (batch.layout == SpawnLayout::Cluster) {
        for (std::int32_t dy{-8}; dy <= 8 && record.spawned_people < batch.count; dy += 2) {
            for (std::int32_t dx{-8}; dx <= 8 && record.spawned_people < batch.count; dx += 2) {
                const auto tile{
                    m_world.normalize_coord(TileCoord{batch.anchor.x + dx, batch.anchor.y + dy})};
                if (tile.has_value() && m_world.is_walkable(*tile)) {
                    spawn_at(*tile);
                }
            }
        }
        return;
    }

    const auto width{static_cast<std::uint32_t>(m_world.width())};
    const auto height{static_cast<std::uint32_t>(m_world.height())};
    const std::uint64_t max_attempts{(static_cast<std::uint64_t>(batch.count) * 20u) + 64u};
    for (std::uint64_t attempt{0u};
         attempt < max_attempts && record.spawned_people < batch.count; ++attempt) {
        const auto x{static_cast<std::int32_t>(uniform_below(position_rng, width))};
        const auto y{static_cast<std::int32_t>(uniform_below(position_rng, height))};
        const TileCoord tile{x, y};
        if (m_world.is_walkable(tile)) {
            spawn_at(tile);
        }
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

        PersonId nearest_person{};
        TileCoord nearest_pos{};
        std::int32_t nearest_dist{PREDATOR_CHASE_RADIUS + 1};

        // Nearest person in a bounded sample; an adjacent one is as near as it matters (attack
        // and flee both act on dist <= 1), so the scan stops there.
        visit_nearby_people(pos, handle_bits(wid), [&](PersonId pid) {
            const auto p_idx{m_people.dense_index(pid)};
            if (!p_idx.has_value() || m_people.health()[*p_idx] <= 0.0f) {
                return false;
            }
            const TileCoord p_pos{m_people.positions()[*p_idx]};
            const std::int32_t dist{m_world.chebyshev_distance(pos, p_pos)};
            if (dist < nearest_dist) {
                nearest_dist = dist;
                nearest_person = pid;
                nearest_pos = p_pos;
            }
            return nearest_dist <= 1;
        });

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

        // Cadence and direction keyed on the animal, not its dense slot (audit P2-J).
        if ((m_tick + wid.index) % 3u == 0u) {
            const std::uint64_t key{
                stream_key(m_seed, m_tick, handle_bits(wid), RngPurpose::WildlifeWander)};
            if (const auto next{random_walkable_step(pos, key)}; next.has_value()) {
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
        const bool interrupted{has_flag(m_people.flags()[i], PersonFlag::ThreatInterrupted)};
        const std::int32_t threat_radius{interrupted ? THREAT_RELEASE_RADIUS
                                                     : THREAT_SENSE_RADIUS};
        const NearbyWildlife nearby{
            scan_nearby_wildlife(pos, PREY_HUNT_RADIUS, threat_radius, m_scratch_wildlife)};
        const bool threat_nearby{nearby.predator_id.is_valid() &&
                                 nearby.predator_dist <= threat_radius};

        if (threat_nearby) {
            if (!interrupted) {
                // A new threat: spike fear and stress once, break the lock, log the memory.
                m_people.apply_threat_interrupt(pid, 0.55f, 0.12f, nearby.predator_pos, m_tick);
            } else if (m_people.action_lock_ticks()[i] > 0u &&
                       !is_threat_response(m_people.current_actions()[i])) {
                // Same threat, but the agent locked into something else: re-plan, no new spike.
                (void)m_people.set_action(pid, m_people.current_actions()[i], 0u);
            }
        } else if (interrupted) {
            m_people.clear_threat_interrupt(pid);
        }

        if (m_people.action_lock_ticks()[i] == 0u) {
            const LocalContext ctx{build_local_context(i, nearby, threat_nearby, &m_scan_stats)};
            const ActionId chosen{m_people.evaluate_utility_action(i, ctx).action};
            m_people.set_action(pid, chosen, ACTION_METADATA[to_index(chosen)].min_lock_ticks);
        }

        execute_person_action(i, nearby);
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
    const TileCoord pos{m_people.positions()[*idx]};
    const bool interrupted{has_flag(m_people.flags()[*idx], PersonFlag::ThreatInterrupted)};
    const std::int32_t threat_radius{interrupted ? THREAT_RELEASE_RADIUS : THREAT_SENSE_RADIUS};
    std::vector<WildlifeId> scratch{};
    const NearbyWildlife nearby{
        scan_nearby_wildlife(pos, PREY_HUNT_RADIUS, threat_radius, scratch)};
    const bool threat_nearby{nearby.predator_id.is_valid() &&
                             nearby.predator_dist <= threat_radius};
    return build_local_context(*idx, nearby, threat_nearby, nullptr);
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

void SimEngine::execute_person_action(std::size_t dense_idx, const NearbyWildlife& nearby) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    // A person acts once per tick, so one wander stream per (tick, person) (audit P2-J/P2-K).
    auto wander_step{[this, pid, pos]() {
        return random_walkable_step(
            pos, stream_key(m_seed, m_tick, handle_bits(pid), RngPurpose::PersonWander));
    }};
    const ActionId action{m_people.current_actions()[dense_idx]};

    auto move_toward_opt{[this, dense_idx](std::optional<TileCoord> target) {
        return target.has_value() && step_person_toward(dense_idx, *target);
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
        const SettlementId sid{m_people.settlement_ids()[dense_idx]};
        if (m_people.hunger()[dense_idx] >= 0.45f) {
            if (const SettlementData* s{m_settlements.try_get(sid)};
                s != nullptr && s->stockpile.food >= 0.25f &&
                m_world.chebyshev_distance(pos, s->center_pos) <= s->territory_radius) {
                const float drawn{
                    m_settlements.withdraw_resource(sid, SettlementResource::Food, 0.35f)};
                if (drawn > 0.0f) {
                    (void)m_people.relieve_hunger(pid, drawn);
                    break;
                }
            }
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
                grant_xp_with_memory(pid, KnowledgeDomain::Botany, 0.22f * m_delta_hours, pos);
                if (m_people.hunger()[dense_idx] < 0.35f) {
                    if (m_settlements.is_alive(sid)) {
                        (void)m_settlements.deposit_resource(sid, SettlementResource::Food,
                                                             yielded * 0.6f);
                    } else if (m_bands.is_alive(band_id)) {
                        (void)m_bands.deposit_food(band_id, yielded * 0.6f);
                    }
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
                    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
                    if (m_settlements.is_alive(sid)) {
                        (void)m_settlements.deposit_resource(sid, SettlementResource::Food, 0.40f);
                    } else if (m_bands.is_alive(band_id)) {
                        (void)m_bands.deposit_food(band_id, 0.40f);
                    }
                    grant_xp_with_memory(pid, KnowledgeDomain::HuntingCombat, 0.50f, pos,
                                         XpFallback{KnowledgeDomain::Toolmaking, 0.35f});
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
            auto flora{m_world.find_nearest_flora(pos, LOCAL_SEARCH_RADIUS)};
            if (!flora.has_value()) {
                flora = m_world.find_nearest_flora(pos, WIDE_SEARCH_RADIUS);
            }
            (void)move_toward_opt(flora);
        }
        break;
    case ActionId::Rest: {
        m_people.recover_rest(pid, m_delta_hours);
        const SettlementId sid{m_people.settlement_ids()[dense_idx]};
        if (const SettlementData* s{m_settlements.try_get(sid)};
            s != nullptr &&
            m_world.chebyshev_distance(pos, s->center_pos) <= s->territory_radius &&
            (m_settlements.has_built_structure(sid, StructureKind::Hut) ||
             m_settlements.has_built_structure(sid, StructureKind::Hearth))) {
            m_people.recover_rest(pid, m_delta_hours * 0.35f);
        }
        break;
    }
    case ActionId::Flee:
        if (nearby.predator_id.is_valid()) {
            if (const auto next{m_world.step_away(pos, nearby.predator_pos)}; next.has_value()) {
                move_person(pid, *next);
            }
        } else if (const auto next{wander_step()}; next.has_value()) {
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
        visit_nearby_people(pos, handle_bits(pid), [&](PersonId ally) {
            const auto a_idx{m_people.dense_index(ally)};
            if (a_idx.has_value() &&
                m_world.chebyshev_distance(pos, m_people.positions()[*a_idx]) <= 6) {
                m_people.relieve_fear_and_stress(ally, 0.04f, 0.02f);
            }
            return false;
        });
        break;
    case ActionId::Socialize: {
        PersonId nearest_ally{};
        std::optional<TileCoord> nearest_pos{};
        std::int32_t best_dist{LOCAL_SEARCH_RADIUS + 1};
        visit_nearby_people(pos, handle_bits(pid), [&](PersonId other) {
            if (other == pid) {
                return false;
            }
            const auto o_idx{m_people.dense_index(other)};
            if (!o_idx.has_value()) {
                return false;
            }
            const TileCoord o_pos{m_people.positions()[*o_idx]};
            const std::int32_t d{m_world.chebyshev_distance(pos, o_pos)};
            if (d < best_dist) {
                best_dist = d;
                nearest_ally = other;
                nearest_pos = o_pos;
            }
            return best_dist <= 1;
        });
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
            if (const auto next{wander_step()}; next.has_value()) {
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
        const SettlementId sid{m_people.settlement_ids()[dense_idx]};
        if (m_bands.is_alive(band_id) || m_settlements.is_alive(sid)) {
            visit_nearby_people(pos, handle_bits(pid), [&](PersonId other) {
                if (other == pid) {
                    return false;
                }
                const auto o_idx{m_people.dense_index(other)};
                if (!o_idx.has_value() || m_people.hunger()[*o_idx] < 0.30f) {
                    return false;
                }
                if (m_world.chebyshev_distance(pos, m_people.positions()[*o_idx]) > TEACH_RADIUS) {
                    return false;
                }
                const float food{
                    m_settlements.is_alive(sid)
                        ? m_settlements.withdraw_resource(sid, SettlementResource::Food, 0.30f)
                        : m_bands.withdraw_food(band_id, 0.30f)};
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
        break;
    }
    case ActionId::Build:
        perform_settlement_build(dense_idx);
        break;
    case ActionId::Craft: {
        const SettlementId sid{m_people.settlement_ids()[dense_idx]};
        const auto granted{grant_xp_with_memory(
            pid, KnowledgeDomain::Pottery, 0.40f * m_delta_hours, pos,
            XpFallback{KnowledgeDomain::Toolmaking, 0.30f * m_delta_hours})};
        if (granted == KnowledgeDomain::Pottery && m_settlements.is_alive(sid)) {
            (void)m_settlements.withdraw_resource(sid, SettlementResource::Clay,
                                                  0.10f * m_delta_hours);
        }
        break;
    }
    case ActionId::SeekShelter: {
        const SettlementId sid{m_people.settlement_ids()[dense_idx]};
        if (const SettlementData* s{m_settlements.try_get(sid)};
            s != nullptr && m_world.chebyshev_distance(pos, s->center_pos) > 2) {
            (void)move_toward_opt(s->center_pos);
        } else if ((m_tick + pid.index) % 4u == 0u) {
            if (const auto next{wander_step()}; next.has_value()) {
                move_person(pid, *next);
            }
        }
        break;
    }
    case ActionId::Farm:
        perform_farm(dense_idx);
        break;
    case ActionId::GatherMaterial:
        perform_gather_material(dense_idx);
        break;
    case ActionId::Count:
        break;
    }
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

bool SimEngine::has_teachable_peer(std::size_t teacher_idx, NeighborScanStats* stats) const {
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

    // Same sampler as perform_teach(), so in one tick both look at the same sample.
    bool found{false};
    visit_nearby_people(pos, handle_bits(teacher_id), [&](PersonId other) {
        if (other == teacher_id) {
            return false;
        }
        const auto o_idx{m_people.dense_index(other)};
        if (!o_idx.has_value() ||
            m_world.chebyshev_distance(pos, m_people.positions()[*o_idx]) > TEACH_RADIUS) {
            return false;
        }
        const KnowledgeMap& student_kmap{m_people.knowledge()[*o_idx]};
        for (const KnowledgeEntry& entry : teacher_kmap.entries()) {
            if (entry.xp >= MIN_TEACHABLE_XP &&
                entry.xp > student_kmap.xp(entry.domain) + 5.0f &&
                m_knowledge_registry.can_learn(student_kmap, entry.domain, &teacher_kmap)) {
                found = true;
                return true;
            }
        }
        return false;
    }, stats);
    return found;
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
    const PersonId teacher_id{m_people.ids()[teacher_idx]};
    const TileCoord pos{m_people.positions()[teacher_idx]};
    const KnowledgeMap& teacher_kmap{m_people.knowledge()[teacher_idx]};

    PersonId best_student{};
    KnowledgeDomain best_domain{KnowledgeDomain::Foraging};
    float best_gap{0.0f};

    visit_nearby_people(pos, handle_bits(teacher_id), [&](PersonId other) {
        if (other == teacher_id) {
            return false;
        }
        const auto s_idx{m_people.dense_index(other)};
        if (!s_idx.has_value() ||
            m_world.chebyshev_distance(pos, m_people.positions()[*s_idx]) > TEACH_RADIUS) {
            return false;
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
        return false;
    });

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
                             m_people.positions()[*s_idx], std::nullopt, &teacher_kmap);
    }

    grant_xp_with_memory(teacher_id, KnowledgeDomain::Teaching, 0.45f * m_delta_hours, pos);

    m_social_graph.adjust_link(best_student, teacher_id, 0.05f, 0.06f, 0.0f, 0.08f, m_tick);
    m_social_graph.adjust_link(teacher_id, best_student, 0.04f, 0.04f, 0.0f, 0.02f, m_tick);
}

void SimEngine::step_social_and_bands() {
    if ((m_tick % 4u) != 0u) {
        return;
    }

    m_scratch_founded_settlements.clear();

    // 1. Unattached adults immigrate into nearby Settlements, or join/form Tier 1 Bands.
    // A stale id doesn't count as affiliated, or its holder could never join anything
    // (audit P2-D).
    const std::size_t pop{m_people.size()};
    for (std::size_t i{0u}; i < pop; ++i) {
        if (m_people.health()[i] <= 0.0f || m_bands.is_alive(m_people.band_ids()[i]) ||
            m_settlements.is_alive(m_people.settlement_ids()[i])) {
            continue;
        }
        if (m_people.ages()[i] < SocialGraph::MIN_ADULT_AGE_YEARS) {
            continue;
        }
        const PersonId pid{m_people.ids()[i]};
        const TileCoord pos{m_people.positions()[i]};

        SettlementId nearby_settlement{};
        for (const SettlementData& s : m_settlements.settlements()) {
            const std::size_t soft_cap{
                std::max<std::size_t>(12u, static_cast<std::size_t>(s.housing_capacity) + 4u)};
            if (s.residents.size() < soft_cap &&
                m_world.chebyshev_distance(pos, s.center_pos) <=
                    std::max(BAND_JOIN_RADIUS, s.territory_radius + 4)) {
                nearby_settlement = s.id;
                break;
            }
        }
        if (nearby_settlement.is_valid() && transfer_residency(pid, nearby_settlement)) {
            continue;
        }

        BandId target_band{};
        PersonId unbanded_peer{};
        visit_nearby_people(pos, handle_bits(pid), [&](PersonId other) {
            if (other == pid) {
                return false;
            }
            const auto o_idx{m_people.dense_index(other)};
            if (!o_idx.has_value() || m_people.health()[*o_idx] <= 0.0f ||
                m_world.chebyshev_distance(pos, m_people.positions()[*o_idx]) > BAND_JOIN_RADIUS) {
                return false;
            }
            const BandId other_band{m_people.band_ids()[*o_idx]};
            if (m_bands.is_alive(other_band)) {
                const BandData* b{m_bands.try_get(other_band)};
                if (b != nullptr && b->members.size() < BandStorage::IDEAL_MAX_SIZE) {
                    target_band = other_band;
                    return true;
                }
            } else if (!unbanded_peer.is_valid() &&
                       m_people.ages()[*o_idx] >= SocialGraph::MIN_ADULT_AGE_YEARS) {
                unbanded_peer = other;
            }
            return false;
        });

        if (target_band.is_valid()) {
            (void)transfer_residency(pid, target_band);
        } else if (unbanded_peer.is_valid()) {
            const NameTokens founder_names{m_people.name_tokens(i)};
            RngStream name_rng{
                stream_key(m_seed, m_tick, handle_bits(pid), RngPurpose::BandFoundName)};
            const std::uint32_t band_name{m_name_table.generate_band_name(
                founder_names.family_name_id, founder_names.given_name_id, name_rng)};
            const BandId created{m_bands.create_band(band_name, pos, m_tick, m_next_band_color++)};
            // The peer may be a Settlement resident (only band_ids is checked above), so it
            // must leave its residents list too (audit P1-9).
            (void)transfer_residency(pid, created);
            (void)transfer_residency(unbanded_peer, created);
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
        m_bands.refresh_metrics(bid, m_people, m_social_graph, m_world, m_delta_hours * 4.0f);
        const BandData* band{m_bands.try_get(bid)};
        if (band == nullptr) {
            continue;
        }
        if (band->members.empty()) {
            (void)m_bands.erase_band(bid);
            continue;
        }
        if (try_found_settlement_from_band(bid)) {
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
            RngStream name_rng{
                stream_key(m_seed, m_tick, handle_bits(bid), RngPurpose::BandSplitName)};
            const std::uint32_t child_name{m_name_table.generate_band_name(
                split_names.family_name_id, split_names.given_name_id, name_rng)};
            const BandId child_band{m_bands.split_band(EngineKey{}, bid, child_name, new_camp,
                                                       m_tick, m_next_band_color++, m_people,
                                                       m_social_graph, m_world)};
            // split_band moved the members; repoint their band_ids to match (audit P1-D).
            if (const BandData* cb{m_bands.try_get(child_band)}; cb != nullptr) {
                for (const PersonId mover : cb->members) {
                    (void)m_people.set_band(EngineKey{}, mover, child_band);
                    (void)m_people.set_action(mover, ActionId::Migrate, 24u);
                }
            }
        }
    }

    step_settlements();

    // 3. Compatible partnered couples reproduce deterministically when healthy & nearby.
    m_scratch_birth_pairs.clear();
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
        if (m_world.chebyshev_distance(m_people.positions()[i], m_people.positions()[*b_idx]) >
            4) {
            continue;
        }
        RngStream roll{stream_key(m_seed, m_tick, handle_bits(a), RngPurpose::BirthChance)};
        if (bernoulli(roll, BIRTH_CHANCE_PER_TICK)) {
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

std::optional<TileCoord> SimEngine::find_founding_site(TileCoord origin) const noexcept {
    constexpr std::int32_t SITE_SEARCH_RADIUS{8};
    constexpr std::int32_t WATER_SEARCH_RADIUS{6};
    constexpr float MIN_FOUNDING_FERTILITY{0.45f};

    std::optional<TileCoord> best{};
    float best_score{-1e9f};

    for (std::int32_t dy{-SITE_SEARCH_RADIUS}; dy <= SITE_SEARCH_RADIUS; ++dy) {
        for (std::int32_t dx{-SITE_SEARCH_RADIUS}; dx <= SITE_SEARCH_RADIUS; ++dx) {
            const auto cand{m_world.normalize_coord(TileCoord{origin.x + dx, origin.y + dy})};
            if (!cand.has_value() || !m_world.is_walkable(*cand) || m_world.is_water(*cand)) {
                continue;
            }
            const BiomeType biome{m_world.biome(*cand)};
            if (biome == BiomeType::Mountain || biome == BiomeType::Ocean) {
                continue;
            }
            const float fert{m_world.fertility(*cand)};
            if (fert < MIN_FOUNDING_FERTILITY) {
                continue;
            }
            const auto water{m_world.find_nearest_water(*cand, WATER_SEARCH_RADIUS)};
            if (!water.has_value()) {
                continue;
            }
            if (!m_world.is_territory_clear(*cand, SettlementStorage::BASE_TERRITORY_RADIUS + 4)) {
                continue;
            }
            const std::int32_t dist_origin{m_world.chebyshev_distance(origin, *cand)};
            const std::int32_t dist_water{m_world.chebyshev_distance(*cand, *water)};
            const float score{fert - (0.04f * static_cast<float>(dist_origin)) -
                              (0.05f * static_cast<float>(dist_water))};
            if (score > best_score) {
                best_score = score;
                best = *cand;
            }
        }
    }
    return best;
}

bool SimEngine::try_found_settlement_from_band(BandId band_id) {
    const BandData* band{m_bands.try_get(band_id)};
    if (band == nullptr || band->members.size() < SettlementStorage::MIN_FOUNDING_BAND_SIZE ||
        band->cohesion < SettlementStorage::MIN_FOUNDING_COHESION) {
        return false;
    }

    const bool has_agri{
        band->knowledge_union.level(KnowledgeDomain::Agriculture) >= 1u};
    const bool has_const{
        band->knowledge_union.level(KnowledgeDomain::PrimitiveConstruction) >= 1u};
    if (!has_agri && !has_const) {
        return false;
    }

    const auto site{find_founding_site(band->camp_pos)};
    if (!site.has_value()) {
        return false;
    }

    NameTokens founder_names{};
    const PersonId founder_id{
        band->leader_id.is_valid() ? band->leader_id : band->members.front()};
    if (const auto f_idx{m_people.dense_index(founder_id)}; f_idx.has_value()) {
        founder_names = m_people.name_tokens(*f_idx);
    }

    const bool near_river{m_world.find_nearest_water(*site, 4).has_value()};
    RngStream name_rng{
        stream_key(m_seed, m_tick, handle_bits(band_id), RngPurpose::SettlementName)};
    const std::uint32_t settlement_name{m_name_table.generate_settlement_name(
        founder_names.family_name_id, founder_names.given_name_id, m_world.biome(*site),
        near_river, name_rng)};

    const SettlementId sid{m_settlements.create_settlement(
        settlement_name, *site, m_tick, m_next_settlement_color++)};
    if (!sid.is_valid()) {
        return false;
    }

    if (m_settlements.place_structure(sid, StructureKind::Hearth, *site, true)) {
        (void)m_world.set_tile_structure(*site, StructureKind::Hearth);
    }
    if (band->pooled_food > 0.0f) {
        (void)m_settlements.deposit_resource(sid, SettlementResource::Food, band->pooled_food);
    }

    // Copy first: each transfer removes the member from the band, and the last one erases it.
    m_scratch_movers.assign(band->members.begin(), band->members.end());
    band = nullptr;
    for (const PersonId member : m_scratch_movers) {
        (void)transfer_residency(member, sid);
    }

    (void)m_settlements.elect_leader(sid, m_people, m_social_graph);
    m_settlements.refresh_metrics(sid, m_people, m_social_graph, m_world, 0.0f);
    // Claim after the refresh, which grows the radius with the residents just moved in.
    // step_settlements skips this settlement for the rest of the pass, so it is refreshed once
    // (audit P2-N).
    if (const SettlementData* s{m_settlements.try_get(sid)}; s != nullptr) {
        m_world.claim_territory_disc(*site, s->territory_radius, sid);
    }
    m_scratch_founded_settlements.push_back(sid);
    // Still alive only if it held dead members that the transfers skipped.
    (void)m_bands.erase_band(band_id);
    return true;
}

void SimEngine::step_settlements() {
    m_scratch_settlement_ids.clear();
    for (std::size_t i{0u}; i < m_settlements.size(); ++i) {
        m_scratch_settlement_ids.push_back(m_settlements.handle_at(i));
    }

    for (const SettlementId sid : m_scratch_settlement_ids) {
        // Founding refreshed it already this pass (audit P2-N). Founding is rare, so the list
        // is short.
        if (std::find(m_scratch_founded_settlements.begin(), m_scratch_founded_settlements.end(),
                      sid) != m_scratch_founded_settlements.end()) {
            continue;
        }
        const std::int32_t prev_radius{
            m_settlements.try_get(sid) != nullptr ? m_settlements.try_get(sid)->territory_radius
                                                  : 0};
        m_settlements.refresh_metrics(sid, m_people, m_social_graph, m_world, m_delta_hours * 4.0f);
        const SettlementData* s{m_settlements.try_get(sid)};
        if (s == nullptr) {
            continue;
        }
        if (s->residents.empty()) {
            m_world.clear_settlement_territory(sid);
            (void)m_settlements.erase_settlement(sid);
            continue;
        }
        if (s->territory_radius > prev_radius) {
            m_world.claim_territory_disc(s->center_pos, s->territory_radius, sid);
        } else if (s->territory_radius < prev_radius) {
            // A shrinking settlement gives up its outer ring, except built tiles (Pass 2A P3).
            m_world.release_territory_beyond(s->center_pos, s->territory_radius, sid);
        }
    }
}

std::optional<TileCoord> SimEngine::find_settlement_build_tile(const SettlementData& settlement,
                                                                 bool prefer_fertile) const noexcept {
    const std::int32_t radius{std::min(settlement.territory_radius, 5)};
    std::optional<TileCoord> best{};
    float best_score{-1e9f};

    for (std::int32_t dy{-radius}; dy <= radius; ++dy) {
        for (std::int32_t dx{-radius}; dx <= radius; ++dx) {
            const auto cand{m_world.normalize_coord(
                TileCoord{settlement.center_pos.x + dx, settlement.center_pos.y + dy})};
            if (!cand.has_value() || !m_world.is_walkable(*cand) || m_world.is_water(*cand)) {
                continue;
            }
            if (m_world.tile_structure(*cand) != StructureKind::None) {
                continue;
            }
            if (m_world.settlement_owner(*cand) != settlement.id) {
                continue;
            }
            const float fert{m_world.fertility(*cand)};
            if (prefer_fertile && fert < 0.35f) {
                continue;
            }
            const std::int32_t dist{m_world.chebyshev_distance(settlement.center_pos, *cand)};
            const float score{(prefer_fertile ? fert : 0.0f) -
                              (0.05f * static_cast<float>(dist))};
            if (score > best_score) {
                best_score = score;
                best = *cand;
            }
        }
    }
    return best;
}

void SimEngine::perform_farm(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    const SettlementData* s{m_settlements.try_get(sid)};
    if (s == nullptr) {
        return;
    }

    const KnowledgeMap& kmap{m_people.knowledge()[dense_idx]};
    if (const auto ripe{m_settlements.find_ripe_crop_plot(sid)}; ripe.has_value()) {
        if (m_world.chebyshev_distance(pos, *ripe) <= 1) {
            const std::uint8_t agri_lv{kmap.level(KnowledgeDomain::Agriculture)};
            const float mult{1.0f + (0.25f * static_cast<float>(agri_lv))};
            const float yield{m_settlements.harvest_crop_plot(sid, *ripe, mult)};
            if (yield > 0.0f) {
                if (agri_lv < 3u) {
                    (void)m_world.degrade_fertility(*ripe, 0.015f);
                }
                grant_xp_with_memory(pid, KnowledgeDomain::Agriculture, 0.45f, *ripe);
                if (m_people.hunger()[dense_idx] >= 0.35f) {
                    const float meal{
                        m_settlements.withdraw_resource(sid, SettlementResource::Food, 0.40f)};
                    (void)m_people.relieve_hunger(pid, meal);
                }
            }
        } else {
            (void)step_person_toward(dense_idx, *ripe);
        }
        return;
    }

    const std::size_t target_plots{
        std::max<std::size_t>(2u, s->residents.size() / 2u)};
    if (kmap.level(KnowledgeDomain::Agriculture) >= 1u &&
        m_settlements.count_structures(sid, StructureKind::CropPlot) < target_plots &&
        m_settlements.can_afford(sid, StructureKind::CropPlot)) {
        if (const auto plot_tile{find_settlement_build_tile(*s, true)}; plot_tile.has_value()) {
            if (m_world.chebyshev_distance(pos, *plot_tile) <= 1) {
                if (m_settlements.consume_structure_cost(sid, StructureKind::CropPlot) &&
                    m_settlements.place_structure(sid, StructureKind::CropPlot, *plot_tile)) {
                    (void)m_world.set_tile_structure(*plot_tile, StructureKind::CropPlot);
                    grant_xp_with_memory(pid, KnowledgeDomain::Agriculture, 0.35f * m_delta_hours,
                                         *plot_tile);
                }
            } else {
                (void)step_person_toward(dense_idx, *plot_tile);
            }
            return;
        }
    }

    for (const StructureRecord& rec : s->structures) {
        if (rec.kind == StructureKind::CropPlot) {
            if (m_world.chebyshev_distance(pos, rec.pos) <= 1) {
                grant_xp_with_memory(pid, KnowledgeDomain::Agriculture, 0.25f * m_delta_hours,
                                     rec.pos);
            } else {
                (void)step_person_toward(dense_idx, rec.pos);
            }
            return;
        }
    }
}

void SimEngine::perform_gather_material(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    const SettlementData* s{m_settlements.try_get(sid)};
    if (s == nullptr) {
        return;
    }

    // Select lowest stockpile material below reserve target.
    SettlementResource target_res{SettlementResource::Timber};
    float lowest{s->stockpile.timber};
    if (s->stockpile.stone < lowest) {
        lowest = s->stockpile.stone;
        target_res = SettlementResource::Stone;
    }
    if (s->stockpile.flint < lowest) {
        lowest = s->stockpile.flint;
        target_res = SettlementResource::Flint;
    }
    if (s->stockpile.clay < lowest) {
        target_res = SettlementResource::Clay;
    }

    std::optional<TileCoord> source{};
    KnowledgeDomain xp_domain{KnowledgeDomain::Toolmaking};

    constexpr std::int32_t MATERIAL_SEARCH_RADIUS{24};
    switch (target_res) {
    case SettlementResource::Timber:
        source = m_world.find_nearest_forest_flora(pos, LOCAL_SEARCH_RADIUS);
        if (!source.has_value()) {
            source = m_world.find_nearest_forest_flora(pos, MATERIAL_SEARCH_RADIUS);
        }
        if (!source.has_value()) {
            source = m_world.find_nearest_flora(pos, LOCAL_SEARCH_RADIUS);
        }
        break;
    case SettlementResource::Stone:
        source = m_world.find_nearest_mineral(pos, LOCAL_SEARCH_RADIUS, ResourceKind::Stone);
        if (!source.has_value()) {
            source = m_world.find_nearest_mineral(pos, MATERIAL_SEARCH_RADIUS, ResourceKind::Stone);
        }
        break;
    case SettlementResource::Flint:
        source = m_world.find_nearest_mineral(pos, LOCAL_SEARCH_RADIUS, ResourceKind::Flint);
        if (!source.has_value()) {
            source = m_world.find_nearest_mineral(pos, MATERIAL_SEARCH_RADIUS, ResourceKind::Flint);
        }
        break;
    case SettlementResource::Clay:
        source = m_world.find_nearest_clay_source(pos, LOCAL_SEARCH_RADIUS);
        if (!source.has_value()) {
            source = m_world.find_nearest_clay_source(pos, MATERIAL_SEARCH_RADIUS);
        }
        xp_domain = KnowledgeDomain::Pottery;
        break;
    case SettlementResource::Food:
    case SettlementResource::Count:
        break;
    }

    if (source.has_value()) {
        if (m_world.chebyshev_distance(pos, *source) <= 1) {
            float gathered{0.65f * m_delta_hours};
            if (target_res == SettlementResource::Timber) {
                gathered += m_world.harvest_flora(*source, 0.25f);
            }
            (void)m_settlements.deposit_resource(sid, target_res, gathered);
            grant_xp_with_memory(pid, xp_domain, 0.30f * m_delta_hours, *source,
                                 XpFallback{KnowledgeDomain::Toolmaking, 0.30f * m_delta_hours});
        } else {
            (void)step_person_toward(dense_idx, *source);
        }
        return;
    }

    // Surface scavenge fallback when rich deposits are absent in search radius.
    (void)m_settlements.deposit_resource(sid, target_res, 0.25f * m_delta_hours);
    grant_xp_with_memory(pid, xp_domain, 0.20f * m_delta_hours, pos,
                         XpFallback{KnowledgeDomain::Toolmaking, 0.20f * m_delta_hours});
}

void SimEngine::perform_settlement_build(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    const SettlementData* s{m_settlements.try_get(sid)};

    // Building without PrimitiveConstruction's prerequisites trains NaturalShelter instead.
    const XpFallback shelter_xp{KnowledgeDomain::NaturalShelter, 0.30f * m_delta_hours};
    if (s == nullptr) {
        grant_xp_with_memory(pid, KnowledgeDomain::PrimitiveConstruction, 0.40f * m_delta_hours,
                             pos, shelter_xp);
        return;
    }

    if (const auto pending{m_settlements.find_pending_structure(sid)}; pending.has_value()) {
        if (m_world.chebyshev_distance(pos, *pending) <= 2) {
            const float lv_bonus{
                1.0f + (0.20f * static_cast<float>(
                                    m_people.knowledge()[dense_idx].level(
                                        KnowledgeDomain::PrimitiveConstruction)))};
            (void)m_settlements.advance_structure_work(sid, *pending,
                                                       0.45f * m_delta_hours * lv_bonus);
            grant_xp_with_memory(pid, KnowledgeDomain::PrimitiveConstruction,
                                 0.45f * m_delta_hours, *pending, shelter_xp);
        } else {
            (void)step_person_toward(dense_idx, *pending);
        }
        return;
    }

    StructureKind desired{StructureKind::None};
    if (!m_settlements.has_built_structure(sid, StructureKind::Hearth)) {
        desired = StructureKind::Hearth;
    } else if (s->housing_capacity < static_cast<std::uint32_t>(s->residents.size())) {
        desired = StructureKind::Hut;
    } else if ((s->knowledge_union.level(KnowledgeDomain::Agriculture) >= 1u ||
                m_people.knowledge()[dense_idx].level(KnowledgeDomain::Agriculture) >= 1u) &&
               m_settlements.count_structures(sid, StructureKind::CropPlot) <
                   std::max<std::size_t>(2u, s->residents.size() / 2u)) {
        desired = StructureKind::CropPlot;
    } else if (m_settlements.count_structures(sid, StructureKind::Granary) <
               1u + (s->residents.size() / 12u)) {
        desired = StructureKind::Granary;
    } else if (!m_settlements.has_built_structure(sid, StructureKind::Workshop)) {
        desired = StructureKind::Workshop;
    }

    if (desired != StructureKind::None && m_settlements.can_afford(sid, desired)) {
        const bool prefer_fertile{desired == StructureKind::CropPlot};
        if (const auto tile{find_settlement_build_tile(*s, prefer_fertile)}; tile.has_value()) {
            if (m_settlements.consume_structure_cost(sid, desired) &&
                m_settlements.place_structure(sid, desired, *tile)) {
                (void)m_world.set_tile_structure(*tile, desired);
                grant_xp_with_memory(pid, KnowledgeDomain::PrimitiveConstruction,
                                     0.35f * m_delta_hours, *tile, shelter_xp);
                return;
            }
        }
    }

    grant_xp_with_memory(pid, KnowledgeDomain::PrimitiveConstruction, 0.30f * m_delta_hours, pos);
}

std::optional<TileCoord> SimEngine::random_walkable_step(TileCoord from, std::uint64_t key) {
    static constexpr std::array<TileCoord, 8> OFFSETS{{
        {1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}
    }};
    RngStream rng{key};
    const std::size_t start{uniform_below(rng, static_cast<std::uint32_t>(OFFSETS.size()))};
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
