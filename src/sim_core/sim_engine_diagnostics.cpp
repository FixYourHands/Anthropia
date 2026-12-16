// SimEngine regression diagnostics: state_hash() and validate_invariants().
// Neither function is called by the tick loop; both are read-only.

#include "sim_core/sim_engine.hpp"

#include "sim_core/core/fnv1a.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace sim {

namespace {

void hash_knowledge(Fnv1aHasher& h, const KnowledgeMap& map) noexcept {
    h.add_size(map.size());
    for (const KnowledgeEntry& entry : map.entries()) {
        h.add_enum(entry.domain);
        h.add_f32(entry.xp);
    }
}

void hash_memories(Fnv1aHasher& h, const MemoryRingBuffer& ring) noexcept {
    h.add_byte(ring.head);
    h.add_byte(ring.count);
    for (const MemoryEntry& entry : ring.entries) {
        h.add_u64(entry.tick);
        h.add_handle(entry.subject_id);
        h.add_coord(entry.location);
        h.add_f32(entry.intensity);
        h.add_enum(entry.kind);
    }
}

void hash_person_core(Fnv1aHasher& h, const PersonStorage& people, std::size_t i) noexcept {
    h.add_handle(people.ids()[i]);
    h.add_coord(people.positions()[i]);
    h.add_enum(people.sexes()[i]);
    h.add_f32(people.ages()[i]);
    h.add_u64(people.entry_ticks()[i]);
    h.add_byte(people.flags()[i]);
    h.add_enum(people.cognitive_types()[i]);
    for (std::size_t t{0}; t < TRAIT_COUNT; ++t) {
        h.add_f32(people.trait_column(static_cast<TraitId>(t))[i]);
    }
    h.add_f32(people.health()[i]);
    h.add_f32(people.hunger()[i]);
    h.add_f32(people.thirst()[i]);
    h.add_f32(people.fatigue()[i]);
    h.add_f32(people.warmth()[i]);
    h.add_f32(people.social_need()[i]);
    h.add_f32(people.fear()[i]);
    h.add_f32(people.stress()[i]);
    h.add_f32(people.anger()[i]);
    h.add_f32(people.grief()[i]);
    h.add_enum(people.current_actions()[i]);
    h.add_u32(people.action_lock_ticks()[i]);
    h.add_byte(people.detour_ticks()[i]);
    h.add_handle(people.band_ids()[i]);
    h.add_handle(people.settlement_ids()[i]);
    const NameTokens names{people.name_tokens(i)};
    h.add_u32(names.given_name_id);
    h.add_u32(names.middle_name_id);
    h.add_u32(names.family_name_id);
    h.add_u32(names.alias_or_epithet_id);
    h.add_byte(names.regnal_numeral);
    h.add_byte(names.naming_rule_id);
    hash_knowledge(h, people.knowledge()[i]);
    hash_memories(h, people.memories()[i]);
}

void hash_social(Fnv1aHasher& h, const SocialGraph& graph, PersonId id) noexcept {
    const auto links{graph.links_for(id)};
    h.add_size(links.size());
    for (const SocialLink& link : links) {
        h.add_handle(link.target);
        h.add_f32(link.affection);
        h.add_f32(link.trust);
        h.add_f32(link.fear);
        h.add_f32(link.respect);
        h.add_u64(link.last_interaction_tick);
    }
    const KinshipRecord* kin{graph.kinship(id)};
    h.add_bool(kin != nullptr);
    if (kin == nullptr) {
        return;
    }
    h.add_handle(kin->parent_a);
    h.add_handle(kin->parent_b);
    h.add_handle(kin->partner);
    h.add_size(kin->children.size());
    for (const PersonId child : kin->children) {
        h.add_handle(child);
    }
    h.add_u64(kin->next_fertile_tick);
}

void hash_wildlife(Fnv1aHasher& h, const WildlifeStorage& wildlife) noexcept {
    h.add_size(wildlife.size());
    for (std::size_t i{0}; i < wildlife.size(); ++i) {
        h.add_handle(wildlife.ids()[i]);
        h.add_coord(wildlife.positions()[i]);
        h.add_enum(wildlife.kinds()[i]);
        h.add_f32(wildlife.health()[i]);
        h.add_f32(wildlife.hunger()[i]);
        h.add_f32(wildlife.aggression()[i]);
        h.add_u32(wildlife.attack_cooldowns()[i]);
    }
}

void hash_bands(Fnv1aHasher& h, const BandStorage& bands) noexcept {
    h.add_size(bands.size());
    for (std::size_t b{0}; b < bands.size(); ++b) {
        const BandData& band{bands.bands()[b]};
        h.add_handle(bands.handle_at(b));
        h.add_handle(band.id);
        h.add_u32(band.name_id);
        h.add_coord(band.camp_pos);
        h.add_handle(band.leader_id);
        h.add_size(band.members.size());
        for (const PersonId member : band.members) {
            h.add_handle(member);
        }
        h.add_f32(band.pooled_food);
        h.add_f32(band.cohesion);
        h.add_f32(band.avg_stress);
        h.add_u64(band.founded_tick);
        h.add_byte(band.color_index);
        hash_knowledge(h, band.knowledge_union);
    }
}

void hash_stockpile(Fnv1aHasher& h, const StockpileInventory& stock) noexcept {
    h.add_f32(stock.food);
    h.add_f32(stock.timber);
    h.add_f32(stock.stone);
    h.add_f32(stock.flint);
    h.add_f32(stock.clay);
    h.add_f32(stock.food_cap);
    h.add_f32(stock.material_cap);
}

void hash_settlements(Fnv1aHasher& h, const SettlementStorage& settlements) noexcept {
    h.add_size(settlements.size());
    for (std::size_t s{0}; s < settlements.size(); ++s) {
        const SettlementData& data{settlements.settlements()[s]};
        h.add_handle(settlements.handle_at(s));
        h.add_handle(data.id);
        h.add_u32(data.name_id);
        h.add_coord(data.center_pos);
        h.add_i32(data.territory_radius);
        h.add_i32(data.base_radius);
        h.add_u64(data.founded_tick);
        h.add_byte(data.color_index);
        h.add_handle(data.leader_id);
        h.add_size(data.residents.size());
        for (const PersonId resident : data.residents) {
            h.add_handle(resident);
        }
        hash_stockpile(h, data.stockpile);
        h.add_size(data.structures.size());
        for (const StructureRecord& rec : data.structures) {
            h.add_enum(rec.kind);
            h.add_coord(rec.pos);
            h.add_f32(rec.hp);
            h.add_f32(rec.progress);
            h.add_byte(rec.level);
            h.add_bool(rec.built);
        }
        h.add_u32(data.housing_capacity);
        h.add_f32(data.avg_stress);
        h.add_f32(data.stability);
        h.add_f32(data.unrest);
        hash_knowledge(h, data.knowledge_union);
    }
}

/// Hashes mutable tile state only. Elevation, moisture and temperature are fixed by the seed
/// after generation; ChunkSummary is derived data plus render bookkeeping, so it is excluded.
void hash_world(Fnv1aHasher& h, const WorldGrid& world) noexcept {
    h.add_i32(world.width());
    h.add_i32(world.height());
    h.add_bool(world.wrap_x());
    const std::size_t tiles{world.tile_count()};
    for (std::size_t t{0}; t < tiles; ++t) {
        h.add_enum(world.biomes()[t]);
        h.add_enum(world.minerals()[t]);
        h.add_f32(world.floras()[t]);
        h.add_f32(world.fertilities()[t]);
        h.add_handle(world.settlement_owners()[t]);
        h.add_enum(world.tile_structures()[t]);
    }
}

/// Reports each occupant of chunk that is stale, stored outside chunk, or already seen in
/// another bucket, and marks the live ones seen.
template <typename Storage, typename Grid>
void check_chunk_bucket(const Storage& storage, const Grid& grid, ChunkCoord chunk,
                        InvariantKind kind, std::vector<std::uint8_t>& seen,
                        InvariantReport& report) {
    for (const auto id : grid.chunk_occupants(chunk)) {
        const auto idx{storage.dense_index(id)};
        if (!idx.has_value()) {
            report.add(kind, id.index, id.generation);
            continue;
        }
        const bool wrong_bucket{grid.world_to_chunk(storage.positions()[*idx]) != chunk};
        if (wrong_bucket || seen[*idx] != 0u) {
            report.add(kind, id.index, id.generation);
        }
        seen[*idx] = 1u;
    }
}

/// Checks that every grid occupant is a live entity bucketed under its stored position, that
/// no entity is bucketed twice, and that every live entity is bucketed. O(entities + chunks).
template <typename Storage, typename Grid>
void check_grid_sync(const Storage& storage, const Grid& grid, InvariantKind kind,
                     InvariantReport& report) {
    std::vector<std::uint8_t> seen(storage.size(), std::uint8_t{0u});
    for (std::int32_t cy{0}; cy < grid.chunks_y(); ++cy) {
        for (std::int32_t cx{0}; cx < grid.chunks_x(); ++cx) {
            check_chunk_bucket(storage, grid, ChunkCoord{cx, cy}, kind, seen, report);
        }
    }
    for (std::size_t i{0}; i < storage.size(); ++i) {
        if (seen[i] == 0u) {
            report.add(kind, storage.ids()[i].index, storage.ids()[i].generation);
        }
    }
}

template <typename Storage>
void check_positions(const Storage& storage, const WorldGrid& world, InvariantKind kind,
                     InvariantReport& report) {
    for (std::size_t i{0}; i < storage.size(); ++i) {
        const TileCoord pos{storage.positions()[i]};
        const auto norm{world.normalize_coord(pos)};
        if (!norm.has_value() || *norm != pos) {
            report.add(kind, storage.ids()[i].index, storage.ids()[i].generation);
        }
    }
}

/// Forward pass: every listed member is alive, points back at its container, is listed once,
/// and sits where the storage's membership index records it. Reverse pass: every person whose
/// civic id is set is listed in that live container. `Containers` is BandStorage or
/// SettlementStorage; `members_of` / `ids_of` / `position_of` pick the fields.
template <typename Containers, typename MembersOf, typename IdsOf, typename PositionOf>
void check_civic_membership(const Containers& containers, const PersonStorage& people,
                            MembersOf members_of, IdsOf ids_of, PositionOf position_of,
                            InvariantKind kind, InvariantReport& report) {
    const auto person_civic_ids{ids_of(people)};
    std::vector<std::uint8_t> listed(people.size(), std::uint8_t{0u});
    for (std::size_t c{0}; c < containers.size(); ++c) {
        const auto container_id{containers.handle_at(c)};
        const auto members{members_of(containers, c)};
        for (std::size_t m{0}; m < members.size(); ++m) {
            const PersonId member{members[m]};
            const auto idx{people.dense_index(member)};
            if (!idx.has_value() || person_civic_ids[*idx] != container_id ||
                listed[*idx] != 0u || position_of(containers, container_id, member) != m) {
                report.add(kind, member.index, member.generation);
                continue;
            }
            listed[*idx] = 1u;
        }
    }
    for (std::size_t i{0}; i < people.size(); ++i) {
        if (person_civic_ids[i].is_valid() && listed[i] == 0u) {
            report.add(kind, people.ids()[i].index, people.ids()[i].generation);
        }
    }
}

} // namespace

std::uint64_t SimEngine::state_hash() const noexcept {
    Fnv1aHasher h{};
    h.add_u64(m_tick);
    h.add_f32(m_delta_hours);
    h.add_enum(m_knowledge_preset);
    h.add_byte(m_default_naming_rule_id);
    h.add_byte(m_next_band_color);
    h.add_byte(m_next_settlement_color);
    h.add_size(m_name_table.token_count());

    // The only random-draw state: every other draw is keyed on (seed, tick, handle) (B14).
    h.add_u64(m_seed);
    h.add_u64(m_spawn_serial);

    h.add_size(m_people.size());
    for (std::size_t i{0}; i < m_people.size(); ++i) {
        hash_person_core(h, m_people, i);
        hash_social(h, m_social_graph, m_people.ids()[i]);
    }
    hash_wildlife(h, m_wildlife);
    hash_bands(h, m_bands);
    hash_settlements(h, m_settlements);
    hash_world(h, m_world);
    return h.value();
}

InvariantReport SimEngine::validate_invariants() const {
    InvariantReport report{};
    check_positions(m_people, m_world, InvariantKind::PersonPositionOutOfBounds, report);
    check_positions(m_wildlife, m_world, InvariantKind::WildlifePositionOutOfBounds, report);
    check_grid_sync(m_people, m_chunk_grid, InvariantKind::PersonGridMismatch, report);
    check_grid_sync(m_wildlife, m_wildlife_grid, InvariantKind::WildlifeGridMismatch, report);

    check_civic_membership(
        m_bands, m_people,
        [](const BandStorage& bands, std::size_t c) { return std::span{bands.bands()[c].members}; },
        [](const PersonStorage& people) { return people.band_ids(); },
        [](const BandStorage& bands, BandId band, PersonId member) {
            return bands.member_position(band, member);
        },
        InvariantKind::BandMembershipMismatch, report);
    check_civic_membership(
        m_settlements, m_people,
        [](const SettlementStorage& settlements, std::size_t c) {
            return std::span{settlements.settlements()[c].residents};
        },
        [](const PersonStorage& people) { return people.settlement_ids(); },
        [](const SettlementStorage& settlements, SettlementId settlement, PersonId resident) {
            return settlements.resident_position(settlement, resident);
        },
        InvariantKind::SettlementResidencyMismatch, report);

    for (std::size_t i{0}; i < m_people.size(); ++i) {
        if (m_people.band_ids()[i].is_valid() && m_people.settlement_ids()[i].is_valid()) {
            report.add(InvariantKind::CivicExclusivity, m_people.ids()[i].index,
                       m_people.ids()[i].generation);
        }
    }
    return report;
}

} // namespace sim
