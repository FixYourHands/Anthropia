// SimEngine civic systems, run every fourth tick by step_social_and_bands: unaffiliated adults
// immigrate into a Settlement or join or form a Band; Bands refresh, found Settlements or split;
// Settlements refresh and claim or release territory; partnered couples have children.

#include "sim_core/sim_engine.hpp"

#include "sim_core/core/rng_stream.hpp"
#include "sim_core/core/sim_random.hpp"
#include "sim_core/sim_engine_internal.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace sim {

using detail::LOCAL_SEARCH_RADIUS;

namespace {

constexpr std::int32_t BAND_JOIN_RADIUS{12};
constexpr float BIRTH_CHANCE_PER_TICK{0.15f};

/// Copies every live handle, in dense order, so the caller can erase while iterating.
template <typename Storage, typename Id>
void snapshot_handles(const Storage& storage, std::vector<Id>& out) {
    out.clear();
    for (std::size_t i{0u}; i < storage.size(); ++i) {
        out.push_back(storage.handle_at(i));
    }
}

} // namespace

void SimEngine::step_social_and_bands() {
    if ((m_tick % 4u) != 0u) {
        return;
    }
    m_scratch_founded_settlements.clear();

    assign_unaffiliated_adults();
    update_bands();
    step_settlements();
    schedule_births();
    spawn_scheduled_births();
}

void SimEngine::assign_unaffiliated_adults() {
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
        const SettlementId nearby_settlement{find_settlement_to_join(m_people.positions()[i])};
        if (nearby_settlement.is_valid() &&
            transfer_residency(m_people.ids()[i], nearby_settlement)) {
            continue;
        }
        join_or_form_band(i);
    }
}

SettlementId SimEngine::find_settlement_to_join(TileCoord pos) const {
    for (const SettlementData& s : m_settlements.settlements()) {
        const std::size_t soft_cap{
            std::max<std::size_t>(12u, static_cast<std::size_t>(s.housing_capacity) + 4u)};
        if (s.residents.size() < soft_cap &&
            m_world.chebyshev_distance(pos, s.center_pos) <=
                std::max(BAND_JOIN_RADIUS, s.territory_radius + 4)) {
            return s.id;
        }
    }
    return SettlementId{};
}

void SimEngine::join_or_form_band(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    BandId target_band{};
    PersonId unbanded_peer{};
    for_each_peer(pos, pid, BAND_JOIN_RADIUS,
                  [&](PersonId other, std::size_t o_idx, TileCoord, std::int32_t) {
        const BandId other_band{m_people.band_ids()[o_idx]};
        if (m_bands.is_alive(other_band)) {
            const BandData* b{m_bands.try_get(other_band)};
            if (b != nullptr && b->members.size() < BandStorage::IDEAL_MAX_SIZE) {
                target_band = other_band;
                return true;
            }
        } else if (!unbanded_peer.is_valid() &&
                   m_people.ages()[o_idx] >= SocialGraph::MIN_ADULT_AGE_YEARS) {
            unbanded_peer = other;
        }
        return false;
    });

    if (target_band.is_valid()) {
        (void)transfer_residency(pid, target_band);
    } else if (unbanded_peer.is_valid()) {
        form_band(dense_idx, unbanded_peer);
    }
}

void SimEngine::form_band(std::size_t founder_idx, PersonId peer) {
    const PersonId pid{m_people.ids()[founder_idx]};
    const NameTokens founder_names{m_people.name_tokens(founder_idx)};
    RngStream name_rng{stream_key(m_seed, m_tick, handle_bits(pid), RngPurpose::BandFoundName)};
    const std::uint32_t band_name{m_name_table.generate_band_name(
        founder_names.family_name_id, founder_names.given_name_id, name_rng)};
    const BandId created{m_bands.create_band(band_name, m_people.positions()[founder_idx],
                                             m_tick, m_next_band_color++)};
    // The peer may be a Settlement resident (only band_ids is checked when choosing it), so it
    // must leave its residents list too (audit P1-9).
    (void)transfer_residency(pid, created);
    (void)transfer_residency(peer, created);
    m_social_graph.adjust_mutual(pid, peer, 0.10f, 0.10f, 0.0f, 0.05f, m_tick);
    (void)m_bands.elect_leader(created, m_people, m_social_graph);
}

void SimEngine::update_bands() {
    // Refresh Band metrics, elect leaders, and found Settlements or split Bands.
    snapshot_handles(m_bands, m_scratch_band_ids);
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
            split_band_at(bid);
        }
    }
}

void SimEngine::split_band_at(BandId bid) {
    const BandData* band{m_bands.try_get(bid)};
    if (band == nullptr) {
        return;
    }
    const TileCoord old_camp{band->camp_pos};
    const TileCoord offset_target{
        m_world.normalize_coord(TileCoord{old_camp.x + 24, old_camp.y + 16}).value_or(old_camp)};
    const TileCoord new_camp{
        m_world.find_nearest_flora(offset_target, LOCAL_SEARCH_RADIUS).value_or(offset_target)};

    NameTokens split_names{};
    if (const auto lead_idx{m_people.dense_index(band->members.back())}; lead_idx.has_value()) {
        split_names = m_people.name_tokens(*lead_idx);
    }
    RngStream name_rng{stream_key(m_seed, m_tick, handle_bits(bid), RngPurpose::BandSplitName)};
    const std::uint32_t child_name{m_name_table.generate_band_name(
        split_names.family_name_id, split_names.given_name_id, name_rng)};
    const BandId child_band{m_bands.split_band(EngineKey{}, bid, child_name, new_camp, m_tick,
                                               m_next_band_color++, m_people, m_social_graph,
                                               m_world)};
    // split_band moved the members; repoint their band_ids to match (audit P1-D).
    if (const BandData* cb{m_bands.try_get(child_band)}; cb != nullptr) {
        for (const PersonId mover : cb->members) {
            (void)m_people.set_band(EngineKey{}, mover, child_band);
            (void)m_people.set_action(mover, ActionId::Migrate, 24u);
        }
    }
}

void SimEngine::schedule_births() {
    // Compatible partnered couples reproduce deterministically when healthy and nearby.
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
}

void SimEngine::spawn_scheduled_births() {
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

bool SimEngine::can_found_settlement(const BandData& band) const noexcept {
    if (band.members.size() < SettlementStorage::MIN_FOUNDING_BAND_SIZE ||
        band.cohesion < SettlementStorage::MIN_FOUNDING_COHESION) {
        return false;
    }
    return band.knowledge_union.level(KnowledgeDomain::Agriculture) >= 1u ||
           band.knowledge_union.level(KnowledgeDomain::PrimitiveConstruction) >= 1u;
}

std::uint32_t SimEngine::name_founded_settlement(BandId band_id, const BandData& band,
                                                 TileCoord site) {
    NameTokens founder_names{};
    const PersonId founder_id{band.leader_id.is_valid() ? band.leader_id : band.members.front()};
    if (const auto f_idx{m_people.dense_index(founder_id)}; f_idx.has_value()) {
        founder_names = m_people.name_tokens(*f_idx);
    }
    const bool near_river{m_world.find_nearest_water(site, 4).has_value()};
    RngStream name_rng{
        stream_key(m_seed, m_tick, handle_bits(band_id), RngPurpose::SettlementName)};
    return m_name_table.generate_settlement_name(founder_names.family_name_id,
                                                 founder_names.given_name_id, m_world.biome(site),
                                                 near_river, name_rng);
}

bool SimEngine::try_found_settlement_from_band(BandId band_id) {
    const BandData* band{m_bands.try_get(band_id)};
    if (band == nullptr || !can_found_settlement(*band)) {
        return false;
    }
    const auto site{find_founding_site(band->camp_pos)};
    if (!site.has_value()) {
        return false;
    }
    const std::uint32_t settlement_name{name_founded_settlement(band_id, *band, *site)};
    const SettlementId sid{m_settlements.create_settlement(settlement_name, *site, m_tick,
                                                           m_next_settlement_color++)};
    if (!sid.is_valid()) {
        return false;
    }

    if (m_settlements.place_structure(sid, StructureKind::Hearth, *site, true)) {
        (void)m_world.set_tile_structure(*site, StructureKind::Hearth);
    }
    if (band->pooled_food > 0.0f) {
        (void)m_settlements.deposit_resource(sid, SettlementResource::Food, band->pooled_food);
    }
    // The last transfer may erase the band, so it is not read after this.
    move_band_into_settlement(*band, sid);
    band = nullptr;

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

void SimEngine::move_band_into_settlement(const BandData& band, SettlementId sid) {
    // Copy first: each transfer removes the member from the band, and the last one erases it.
    m_scratch_movers.assign(band.members.begin(), band.members.end());
    for (const PersonId member : m_scratch_movers) {
        (void)transfer_residency(member, sid);
    }
}

void SimEngine::step_settlements() {
    snapshot_handles(m_settlements, m_scratch_settlement_ids);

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

} // namespace sim
