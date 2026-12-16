// SimEngine core: construction, spawning and despawning, residency, movement, the tick loop,
// Director commands and dead-entity pruning. The per-tick systems live in sibling translation
// units: sim_engine_agents.cpp (wildlife and people), sim_engine_actions.cpp (person actions),
// sim_engine_settlement_work.cpp (Farm, GatherMaterial, Build) and sim_engine_civic.cpp (bands,
// births, founding, settlements).

#include "sim_core/sim_engine.hpp"

#include "sim_core/core/rng_stream.hpp"
#include "sim_core/core/sim_random.hpp"

#include <array>
#include <cstddef>
#include <initializer_list>

namespace sim {

namespace {

constexpr float GRIEF_ON_PARTNER_DEATH{0.35f};
constexpr float GRIEF_ON_KIN_DEATH{0.25f};

/// Collects every entity with health <= 0 in dense order, then despawns each.
template <typename Storage, typename Id, typename Despawn>
void prune_dead(const Storage& storage, std::vector<Id>& scratch, Despawn&& despawn) {
    scratch.clear();
    const std::size_t count{storage.size()};
    for (std::size_t i{0u}; i < count; ++i) {
        if (storage.health()[i] <= 0.0f) {
            scratch.push_back(storage.ids()[i]);
        }
    }
    for (const Id dead_id : scratch) {
        despawn(dead_id);
    }
}

} // namespace

template <typename Id, typename Storage>
Id SimEngine::inherit_civic(const Storage& containers, std::span<const Id> ids,
                            PersonId parent_a, PersonId parent_b) const {
    for (const PersonId parent : {parent_a, parent_b}) {
        if (const auto idx{m_people.dense_index(parent)}; idx.has_value()) {
            if (containers.is_alive(ids[*idx])) {
                return ids[*idx];
            }
        }
    }
    return Id{};
}

void SimEngine::credit_food(std::size_t dense_idx, float amount) {
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    const BandId band_id{m_people.band_ids()[dense_idx]};
    if (m_settlements.is_alive(sid)) {
        (void)m_settlements.deposit_resource(sid, SettlementResource::Food, amount);
    } else if (m_bands.is_alive(band_id)) {
        (void)m_bands.deposit_food(band_id, amount);
    }
}

float SimEngine::draw_food(std::size_t dense_idx, float amount) {
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    const BandId band_id{m_people.band_ids()[dense_idx]};
    if (m_settlements.is_alive(sid)) {
        return m_settlements.withdraw_resource(sid, SettlementResource::Food, amount);
    }
    if (m_bands.is_alive(band_id)) {
        return m_bands.withdraw_food(band_id, amount);
    }
    return 0.0f;
}

bool SimEngine::wander(PersonId pid, TileCoord pos) {
    // A person acts once per tick, so one wander stream per (tick, person) (audit P2-J/P2-K).
    const auto next{random_walkable_step(
        pos, stream_key(m_seed, m_tick, handle_bits(pid), RngPurpose::PersonWander))};
    return next.has_value() && move_person(pid, *next);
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
    std::uint32_t settlement_name_id{NameTable::EMPTY_TOKEN_ID};
    const float status_a{parent_status(parent_a, settlement_name_id)};
    const float status_b{parent_status(parent_b, settlement_name_id)};

    RngStream rng{stream_key(m_seed, m_tick, handle_bits(parent_a), RngPurpose::Offspring)};
    const PersonId child{m_people.spawn_offspring(parent_a, parent_b, norm_pos, rng,
                                                  &m_name_table, status_a, status_b,
                                                  &m_knowledge_registry, m_knowledge_preset,
                                                  m_tick, settlement_name_id)};
    m_chunk_grid.insert(child, norm_pos);
    m_social_graph.register_birth(child, parent_a, parent_b, m_tick);

    const SettlementId inherited_settlement{
        inherit_civic(m_settlements, m_people.settlement_ids(), parent_a, parent_b)};
    if (inherited_settlement.is_valid() && transfer_residency(child, inherited_settlement)) {
        return child;
    }
    const BandId inherited_band{inherit_civic(m_bands, m_people.band_ids(), parent_a, parent_b)};
    if (inherited_band.is_valid()) {
        (void)transfer_residency(child, inherited_band);
    }
    return child;
}

float SimEngine::parent_status(PersonId pid, std::uint32_t& settlement_name_id) const {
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

    if (batch.layout == SpawnLayout::Cluster) {
        spawn_batch_cluster(batch, trait_rng, record);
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
            spawn_batch_member(batch, tile, trait_rng, record);
        }
    }
}

void SimEngine::spawn_batch_cluster(const SpawnBatch& batch, RngStream& trait_rng,
                                    CommandRecord& record) {
    for (std::int32_t dy{-8}; dy <= 8 && record.spawned_people < batch.count; dy += 2) {
        for (std::int32_t dx{-8}; dx <= 8 && record.spawned_people < batch.count; dx += 2) {
            const auto tile{
                m_world.normalize_coord(TileCoord{batch.anchor.x + dx, batch.anchor.y + dy})};
            if (tile.has_value() && m_world.is_walkable(*tile)) {
                spawn_batch_member(batch, *tile, trait_rng, record);
            }
        }
    }
}

void SimEngine::spawn_batch_member(const SpawnBatch& batch, TileCoord tile, RngStream& trait_rng,
                                   CommandRecord& record) {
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
    prune_dead(m_people, m_scratch_dead_people, [this](PersonId id) { despawn_person(id); });
    prune_dead(m_wildlife, m_scratch_dead_wildlife,
               [this](WildlifeId id) { despawn_wildlife(id); });
}

} // namespace sim
