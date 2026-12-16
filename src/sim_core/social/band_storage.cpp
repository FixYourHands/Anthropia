#include "sim_core/social/band_storage.hpp"

#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/social/social_graph.hpp"
#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>

namespace sim {

namespace {

/// Floor division for a positive divisor, so negative seam offsets round like positive sums.
[[nodiscard]] constexpr std::int64_t floor_div(std::int64_t value, std::int64_t divisor) noexcept {
    const std::int64_t quotient{value / divisor};
    return (value % divisor != 0 && value < 0) ? quotient - 1 : quotient;
}

} // namespace

BandId BandStorage::create_band(std::uint32_t name_id, TileCoord camp_pos,
                                std::uint64_t founded_tick, std::uint8_t color_index) {
    const BandId id{m_bands.emplace()};
    if (BandData* band{m_bands.try_get(id)}; band != nullptr) {
        band->id = id;
        band->name_id = name_id;
        band->camp_pos = camp_pos;
        band->pooled_food = 0.0f;
        band->cohesion = 0.85f;
        band->founded_tick = founded_tick;
        band->color_index = color_index;
    }
    return id;
}

bool BandStorage::erase_band(BandId id) noexcept {
    return m_bands.erase(id);
}

bool BandStorage::add_member(EngineKey /*key*/, BandId band_id, PersonId person_id) {
    if (!person_id.is_valid()) {
        return false;
    }
    BandData* band{m_bands.try_get(band_id)};
    if (band == nullptr) {
        return false;
    }
    // A person is in at most one Band, so a live record anywhere refuses the add (covers the
    // duplicate case without scanning members).
    if (const BandId held{m_member_index.recorded_owner(person_id)}; held.is_valid()) {
        if (const BandData* other{m_bands.try_get(held)};
            other != nullptr && m_member_index.find(held, other->members, person_id)) {
            return false;
        }
    }
    m_member_index.append(band_id, band->members, person_id);
    // Only a founder takes the seat by default; an empty seat otherwise waits for
    // refresh_metrics to elect (audit P2-B).
    if (band->members.size() == 1u) {
        band->leader_id = person_id;
    }
    return true;
}

bool BandStorage::remove_member(EngineKey /*key*/, BandId band_id,
                                PersonId person_id) noexcept {
    BandData* band{m_bands.try_get(band_id)};
    if (band == nullptr) {
        return false;
    }
    auto& members{band->members};
    const auto pos{m_member_index.find_or_scan(band_id, members, person_id)};
    if (!pos.has_value()) {
        return false;
    }
    m_member_index.erase_at(band_id, members, *pos);
    // Leave the seat empty so the next refresh_metrics elects a successor (audit P2-B).
    if (band->leader_id == person_id) {
        band->leader_id = PersonId{};
    }
    return true;
}

std::optional<std::size_t> BandStorage::member_position(BandId band_id,
                                                        PersonId person_id) const noexcept {
    const BandData* band{m_bands.try_get(band_id)};
    if (band == nullptr) {
        return std::nullopt;
    }
    return m_member_index.find(band_id, band->members, person_id);
}

bool BandStorage::deposit_food(BandId band_id, float amount) noexcept {
    if (amount <= 0.0f) {
        return false;
    }
    BandData* band{m_bands.try_get(band_id)};
    if (band == nullptr) {
        return false;
    }
    band->pooled_food = clamp_range(band->pooled_food + amount, 0.0f, MAX_POOLED_FOOD);
    return true;
}

float BandStorage::withdraw_food(BandId band_id, float requested) noexcept {
    if (requested <= 0.0f) {
        return 0.0f;
    }
    BandData* band{m_bands.try_get(band_id)};
    if (band == nullptr || band->pooled_food <= 0.0f) {
        return 0.0f;
    }
    const float taken{std::min(requested, band->pooled_food)};
    band->pooled_food -= taken;
    return taken;
}

bool BandStorage::adjust_cohesion(BandId band_id, float delta) noexcept {
    BandData* band{m_bands.try_get(band_id)};
    if (band == nullptr) {
        return false;
    }
    band->cohesion = clamp_unit(band->cohesion + delta);
    return true;
}

PersonId BandStorage::elect_leader(BandId band_id, const PersonStorage& people,
                                   const SocialGraph& social) {
    BandData* band{m_bands.try_get(band_id)};
    if (band == nullptr || band->members.empty()) {
        return PersonId{};
    }

    const auto col_amb{people.trait_column(TraitId::Ambition)};
    const auto col_bold{people.trait_column(TraitId::Boldness)};
    const auto col_soc{people.trait_column(TraitId::Sociability)};

    const auto& members{band->members};
    accumulate_respect(band_id, members, social);
    const float voters{static_cast<float>(members.size() - 1u)};

    PersonId best_leader{};
    float best_score{-1e9f};

    for (std::size_t m{0u}; m < members.size(); ++m) {
        const PersonId pid{members[m]};
        const auto idx{people.dense_index(pid)};
        if (!idx.has_value()) {
            continue;
        }
        // Same value as SocialGraph::average_respect_from(pid, members).
        const float respect{members.size() > 1u ? m_scratch_respect[m] / voters : 0.0f};
        const float age_bonus{people.ages()[*idx] >= SocialGraph::MIN_ADULT_AGE_YEARS ? 0.35f
                                                                                       : -0.50f};
        const float incumbency{pid == band->leader_id ? 0.12f : 0.0f};
        const float score{(respect * 0.55f) + (col_amb[*idx] * 0.25f) +
                          (col_bold[*idx] * 0.15f) + (col_soc[*idx] * 0.10f) + age_bonus +
                          incumbency};
        if (score > best_score) {
            best_score = score;
            best_leader = pid;
        }
    }

    band->leader_id = best_leader;
    return best_leader;
}

void BandStorage::accumulate_respect(BandId band_id, std::span<const PersonId> members,
                                     const SocialGraph& social) {
    // For each candidate the voters' links are added in member order, as average_respect_from
    // does, so every sum is bit-identical to the per-candidate version.
    m_scratch_respect.assign(members.size(), 0.0f);
    for (const PersonId voter : members) {
        for (const SocialLink& link : social.links_for(voter)) {
            if (const auto pos{m_member_index.find(band_id, members, link.target)};
                pos.has_value()) {
                m_scratch_respect[*pos] += link.respect;
            }
        }
    }
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
void BandStorage::refresh_metrics(BandId band_id, const PersonStorage& people,
                                  const SocialGraph& social, const WorldGrid& world,
                                  float delta_hours) {
    BandData* band{m_bands.try_get(band_id)};
    if (band == nullptr) {
        return;
    }

    auto& members{band->members};
    m_member_index.erase_if(band_id, members,
                            [&people](PersonId pid) noexcept { return !people.is_alive(pid); });

    if (members.empty()) {
        band->leader_id = PersonId{};
        band->avg_stress = 0.0f;
        band->knowledge_union.clear();
        return;
    }

    // X is summed as the shortest (seam-aware) offset from the first live member, so a band
    // straddling the wrap_x seam centers near its members instead of on the far side.
    std::optional<TileCoord> anchor{};
    std::int64_t sum_dx{0};
    std::int64_t sum_y{0};
    float stress_sum{0.0f};
    float hunger_sum{0.0f};
    std::size_t valid_count{0u};

    band->knowledge_union.clear();
    for (const PersonId pid : members) {
        const auto idx{people.dense_index(pid)};
        if (!idx.has_value()) {
            continue;
        }
        const TileCoord pos{people.positions()[*idx]};
        if (!anchor.has_value()) {
            anchor = pos;
        }
        sum_dx += world.shortest_delta(*anchor, pos).x;
        sum_y += pos.y;
        stress_sum += people.stress()[*idx];
        hunger_sum += people.hunger()[*idx];
        band->knowledge_union.merge_max_from(people.knowledge()[*idx]);
        ++valid_count;
    }

    if (valid_count > 0u && anchor.has_value()) {
        const auto count{static_cast<std::int64_t>(valid_count)};
        const TileCoord centroid{
            static_cast<std::int32_t>(anchor->x + floor_div(sum_dx, count)),
            static_cast<std::int32_t>(sum_y / count)
        };
        band->camp_pos = world.normalize_coord(centroid).value_or(centroid);
        band->avg_stress = stress_sum / static_cast<float>(valid_count);
    }

    if (!people.is_alive(band->leader_id)) {
        (void)elect_leader(band_id, people, social);
    }

    // Update cohesion from overcrowding, average stress/hunger, and leader respect/trust.
    if (delta_hours > 0.0f && valid_count > 0u) {
        const float avg_hunger{hunger_sum / static_cast<float>(valid_count)};
        const float overcrowding{
            valid_count > IDEAL_MAX_SIZE
                ? static_cast<float>(valid_count - IDEAL_MAX_SIZE) * 0.03f
                : 0.0f};
        const float leader_respect{
            band->leader_id.is_valid() ? social.average_respect_from(band->leader_id, members)
                                       : 0.0f};
        const float drift{
            ((0.02f + (leader_respect * 0.03f)) - (band->avg_stress * 0.04f) -
             (avg_hunger * 0.025f) - overcrowding) *
            delta_hours};
        band->cohesion = clamp_unit(band->cohesion + drift);
    }
}

bool BandStorage::should_split(BandId band_id) const noexcept {
    const BandData* band{m_bands.try_get(band_id)};
    if (band == nullptr || band->members.size() < (MIN_BAND_SIZE * 2u)) {
        return false;
    }
    return band->cohesion < SPLIT_COHESION_THRESHOLD || band->members.size() > HARD_SPLIT_SIZE;
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
BandId BandStorage::split_band(EngineKey key, BandId parent_id, std::uint32_t child_name_id,
                               TileCoord new_camp, std::uint64_t tick, std::uint8_t color_index,
                               const PersonStorage& people, const SocialGraph& social,
                               const WorldGrid& world) {
    if (!should_split(parent_id)) {
        return BandId{};
    }

    const BandData* parent_ro{m_bands.try_get(parent_id)};
    if (parent_ro == nullptr) {
        return BandId{};
    }

    const PersonId parent_leader{parent_ro->leader_id};
    const auto col_amb{people.trait_column(TraitId::Ambition)};
    const auto col_def{people.trait_column(TraitId::Deference)};

    // Rank members by schism propensity: low trust in leader + high ambition + low deference.
    struct RankedMember {
        PersonId id{};
        float schism_score{0.0f};
    };
    std::vector<RankedMember> ranked{};
    ranked.reserve(parent_ro->members.size());

    for (const PersonId pid : parent_ro->members) {
        if (pid == parent_leader) {
            continue;
        }
        const auto idx{people.dense_index(pid)};
        if (!idx.has_value()) {
            continue;
        }
        float trust_leader{0.0f};
        if (parent_leader.is_valid()) {
            if (const auto link{social.get_link(pid, parent_leader)}; link.has_value()) {
                trust_leader = link->trust;
            }
        }
        const float schism{(col_amb[*idx] * 0.45f) - (col_def[*idx] * 0.35f) - trust_leader};
        ranked.push_back(RankedMember{pid, schism});
    }

    // Ties break on the handle: std::sort leaves equal elements in an order that differs
    // between standard libraries (audit B14, cross-platform determinism).
    std::sort(ranked.begin(), ranked.end(),
              [](const RankedMember& a, const RankedMember& b) noexcept {
                  if (a.schism_score != b.schism_score) {
                      return a.schism_score > b.schism_score;
                  }
                  return handle_bits(a.id) < handle_bits(b.id);
              });

    const std::size_t max_departing{parent_ro->members.size() - MIN_BAND_SIZE};
    const std::size_t target_departing{
        std::clamp(parent_ro->members.size() / 2u, MIN_BAND_SIZE, max_departing)};

    std::vector<PersonId> departing{};
    departing.reserve(target_departing);
    for (std::size_t i{0u}; i < target_departing && i < ranked.size(); ++i) {
        departing.push_back(ranked[i].id);
    }
    if (departing.size() < MIN_BAND_SIZE) {
        return BandId{};
    }

    const BandId child_id{create_band(child_name_id, new_camp, tick, color_index)};
    BandData* parent{m_bands.try_get(parent_id)};
    BandData* child{m_bands.try_get(child_id)};
    if (parent == nullptr || child == nullptr) {
        return BandId{};
    }

    const float food_share{parent->pooled_food * 0.40f};
    parent->pooled_food -= food_share;
    child->pooled_food = food_share;
    parent->cohesion = 0.70f;
    child->cohesion = 0.75f;

    for (const PersonId mover : departing) {
        (void)remove_member(key, parent_id, mover);
        (void)add_member(key, child_id, mover);
    }

    (void)elect_leader(parent_id, people, social);
    (void)elect_leader(child_id, people, social);
    refresh_metrics(parent_id, people, social, world, 0.0f);
    refresh_metrics(child_id, people, social, world, 0.0f);
    return child_id;
}

} // namespace sim
