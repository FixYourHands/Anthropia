#include "sim_core/social/settlement_storage.hpp"

#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/social/social_graph.hpp"
#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <cstdint>

namespace sim {

namespace {

[[nodiscard]] float* resource_slot(StockpileInventory& inv, SettlementResource kind) noexcept {
    switch (kind) {
    case SettlementResource::Food:
        return &inv.food;
    case SettlementResource::Timber:
        return &inv.timber;
    case SettlementResource::Stone:
        return &inv.stone;
    case SettlementResource::Flint:
        return &inv.flint;
    case SettlementResource::Clay:
        return &inv.clay;
    case SettlementResource::Count:
        break;
    }
    return nullptr;
}

[[nodiscard]] const float* resource_slot_const(const StockpileInventory& inv,
                                               SettlementResource kind) noexcept {
    switch (kind) {
    case SettlementResource::Food:
        return &inv.food;
    case SettlementResource::Timber:
        return &inv.timber;
    case SettlementResource::Stone:
        return &inv.stone;
    case SettlementResource::Flint:
        return &inv.flint;
    case SettlementResource::Clay:
        return &inv.clay;
    case SettlementResource::Count:
        break;
    }
    return nullptr;
}

} // namespace

SettlementId SettlementStorage::create_settlement(std::uint32_t name_id, TileCoord center_pos,
                                                  std::uint64_t founded_tick,
                                                  std::uint8_t color_index,
                                                  std::int32_t territory_radius) {
    const SettlementId id{m_settlements.emplace()};
    if (SettlementData* s{m_settlements.try_get(id)}; s != nullptr) {
        s->id = id;
        s->name_id = name_id;
        s->center_pos = center_pos;
        // Growth adds to base_radius, so the radius asked for here survives refreshes
        // (audit P2-C).
        s->base_radius = std::clamp(territory_radius, MIN_TERRITORY_RADIUS, MAX_TERRITORY_RADIUS);
        s->territory_radius = s->base_radius;
        s->founded_tick = founded_tick;
        s->color_index = color_index;
        s->stability = 0.85f;
        s->unrest = 0.0f;
        recompute_derived_caps(*s);
    }
    return id;
}

bool SettlementStorage::erase_settlement(SettlementId id) noexcept {
    return m_settlements.erase(id);
}

bool SettlementStorage::add_resident(EngineKey /*key*/, SettlementId settlement_id,
                                     PersonId person_id) {
    if (!person_id.is_valid()) {
        return false;
    }
    SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return false;
    }
    // A person lives in at most one Settlement, so a live record anywhere refuses the add (covers
    // the duplicate case without scanning residents).
    if (const SettlementId held{m_resident_index.recorded_owner(person_id)}; held.is_valid()) {
        if (const SettlementData* other{m_settlements.try_get(held)};
            other != nullptr && m_resident_index.find(held, other->residents, person_id)) {
            return false;
        }
    }
    m_resident_index.append(settlement_id, s->residents, person_id);
    // Only a founder takes the seat by default; an empty seat otherwise waits for
    // refresh_metrics to elect (audit P2-B).
    if (s->residents.size() == 1u) {
        s->leader_id = person_id;
    }
    return true;
}

bool SettlementStorage::remove_resident(EngineKey /*key*/, SettlementId settlement_id,
                                        PersonId person_id) noexcept {
    SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return false;
    }
    auto& residents{s->residents};
    const auto pos{m_resident_index.find_or_scan(settlement_id, residents, person_id)};
    if (!pos.has_value()) {
        return false;
    }
    m_resident_index.erase_at(settlement_id, residents, *pos);
    // Leave the seat empty so the next refresh_metrics elects a successor (audit P2-B).
    if (s->leader_id == person_id) {
        s->leader_id = PersonId{};
    }
    return true;
}

std::optional<std::size_t> SettlementStorage::resident_position(
    SettlementId settlement_id, PersonId person_id) const noexcept {
    const SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return std::nullopt;
    }
    return m_resident_index.find(settlement_id, s->residents, person_id);
}

bool SettlementStorage::deposit_resource(SettlementId settlement_id, SettlementResource kind,
                                         float amount) noexcept {
    if (amount <= 0.0f) {
        return false;
    }
    SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return false;
    }
    float* slot{resource_slot(s->stockpile, kind)};
    if (slot == nullptr) {
        return false;
    }
    const float cap{kind == SettlementResource::Food ? s->stockpile.food_cap
                                                     : s->stockpile.material_cap};
    *slot = clamp_range(*slot + amount, 0.0f, cap);
    return true;
}

float SettlementStorage::withdraw_resource(SettlementId settlement_id, SettlementResource kind,
                                           float requested) noexcept {
    if (requested <= 0.0f) {
        return 0.0f;
    }
    SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return 0.0f;
    }
    float* slot{resource_slot(s->stockpile, kind)};
    if (slot == nullptr || *slot <= 0.0f) {
        return 0.0f;
    }
    const float taken{std::min(requested, *slot)};
    *slot -= taken;
    return taken;
}

float SettlementStorage::resource_amount(SettlementId settlement_id,
                                         SettlementResource kind) const noexcept {
    const SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return 0.0f;
    }
    const float* slot{resource_slot_const(s->stockpile, kind)};
    return slot != nullptr ? *slot : 0.0f;
}

bool SettlementStorage::can_afford(SettlementId settlement_id, StructureKind kind) const noexcept {
    if (kind == StructureKind::None || kind == StructureKind::Count) {
        return false;
    }
    const SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return false;
    }
    const StructureCost cost{structure_cost(kind)};
    return s->stockpile.timber >= cost.timber && s->stockpile.stone >= cost.stone &&
           s->stockpile.flint >= cost.flint && s->stockpile.clay >= cost.clay;
}

bool SettlementStorage::consume_structure_cost(SettlementId settlement_id,
                                               StructureKind kind) noexcept {
    if (!can_afford(settlement_id, kind)) {
        return false;
    }
    SettlementData* s{m_settlements.try_get(settlement_id)};
    const StructureCost cost{structure_cost(kind)};
    s->stockpile.timber -= cost.timber;
    s->stockpile.stone -= cost.stone;
    s->stockpile.flint -= cost.flint;
    s->stockpile.clay -= cost.clay;
    return true;
}

bool SettlementStorage::place_structure(SettlementId settlement_id, StructureKind kind,
                                        TileCoord pos, bool start_built) {
    if (kind == StructureKind::None || kind == StructureKind::Count) {
        return false;
    }
    SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return false;
    }
    for (const StructureRecord& rec : s->structures) {
        if (rec.pos == pos) {
            return false;
        }
    }
    // CropPlots start planted (built = true, progress = 0.0f growth); buildings start under
    // construction unless start_built is true.
    const bool is_crop{kind == StructureKind::CropPlot};
    const float initial_progress{is_crop ? 0.0f : (start_built ? 1.0f : 0.0f)};
    const bool initial_built{is_crop || start_built};
    s->structures.push_back(
        StructureRecord{kind, pos, 1.0f, initial_progress, 1u, initial_built});
    recompute_derived_caps(*s);
    return true;
}

bool SettlementStorage::advance_structure_work(SettlementId settlement_id, TileCoord pos,
                                               float progress_delta) noexcept {
    if (progress_delta <= 0.0f) {
        return false;
    }
    SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return false;
    }
    for (StructureRecord& rec : s->structures) {
        if (rec.pos == pos && !rec.built) {
            rec.progress = clamp_unit(rec.progress + progress_delta);
            if (rec.progress >= 1.0f) {
                rec.built = true;
                recompute_derived_caps(*s);
                return true;
            }
            return false;
        }
    }
    return false;
}

float SettlementStorage::harvest_crop_plot(SettlementId settlement_id, TileCoord pos,
                                           float yield_multiplier) noexcept {
    SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return 0.0f;
    }
    for (StructureRecord& rec : s->structures) {
        if (rec.kind == StructureKind::CropPlot && rec.pos == pos && rec.built &&
            rec.progress >= 1.0f) {
            rec.progress = 0.0f;
            const float yield{BASE_CROP_HARVEST_YIELD * std::max(0.25f, yield_multiplier)};
            s->stockpile.food = clamp_range(s->stockpile.food + yield, 0.0f, s->stockpile.food_cap);
            return yield;
        }
    }
    return 0.0f;
}

std::optional<TileCoord> SettlementStorage::find_pending_structure(
    SettlementId settlement_id) const noexcept {
    const SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return std::nullopt;
    }
    for (const StructureRecord& rec : s->structures) {
        if (!rec.built) {
            return rec.pos;
        }
    }
    return std::nullopt;
}

std::optional<TileCoord> SettlementStorage::find_ripe_crop_plot(
    SettlementId settlement_id) const noexcept {
    const SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return std::nullopt;
    }
    for (const StructureRecord& rec : s->structures) {
        if (rec.kind == StructureKind::CropPlot && rec.built && rec.progress >= 1.0f) {
            return rec.pos;
        }
    }
    return std::nullopt;
}

bool SettlementStorage::has_built_structure(SettlementId settlement_id,
                                            StructureKind kind) const noexcept {
    return count_structures(settlement_id, kind, true) > 0u;
}

std::size_t SettlementStorage::count_structures(SettlementId settlement_id, StructureKind kind,
                                                bool built_only) const noexcept {
    const SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return 0u;
    }
    std::size_t count{0u};
    for (const StructureRecord& rec : s->structures) {
        if (rec.kind == kind && (!built_only || rec.built)) {
            ++count;
        }
    }
    return count;
}

PersonId SettlementStorage::elect_leader(SettlementId settlement_id, const PersonStorage& people,
                                         const SocialGraph& social) {
    SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr || s->residents.empty()) {
        return PersonId{};
    }

    const auto col_amb{people.trait_column(TraitId::Ambition)};
    const auto col_bold{people.trait_column(TraitId::Boldness)};
    const auto col_pat{people.trait_column(TraitId::Patience)};

    const auto& residents{s->residents};
    accumulate_respect(settlement_id, residents, social);
    const float voters{static_cast<float>(residents.size() - 1u)};

    PersonId best_leader{};
    float best_score{-1e9f};

    for (std::size_t r{0u}; r < residents.size(); ++r) {
        const PersonId pid{residents[r]};
        const auto idx{people.dense_index(pid)};
        if (!idx.has_value()) {
            continue;
        }
        // Same value as SocialGraph::average_respect_from(pid, residents).
        const float respect{residents.size() > 1u ? m_scratch_respect[r] / voters : 0.0f};
        const float age_bonus{people.ages()[*idx] >= SocialGraph::MIN_ADULT_AGE_YEARS ? 0.35f
                                                                                       : -0.50f};
        const float incumbency{pid == s->leader_id ? 0.15f : 0.0f};
        const float score{(respect * 0.50f) + (col_amb[*idx] * 0.20f) +
                          (col_bold[*idx] * 0.10f) + (col_pat[*idx] * 0.15f) + age_bonus +
                          incumbency};
        if (score > best_score) {
            best_score = score;
            best_leader = pid;
        }
    }

    s->leader_id = best_leader;
    return best_leader;
}

void SettlementStorage::accumulate_respect(SettlementId settlement_id,
                                           std::span<const PersonId> residents,
                                           const SocialGraph& social) {
    // For each candidate the voters' links are added in resident order, as
    // average_respect_from does, so every sum is bit-identical to the per-candidate version.
    m_scratch_respect.assign(residents.size(), 0.0f);
    for (const PersonId voter : residents) {
        for (const SocialLink& link : social.links_for(voter)) {
            if (const auto pos{m_resident_index.find(settlement_id, residents, link.target)};
                pos.has_value()) {
                m_scratch_respect[*pos] += link.respect;
            }
        }
    }
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
void SettlementStorage::refresh_metrics(SettlementId settlement_id, const PersonStorage& people,
                                        const SocialGraph& social, const WorldGrid& world,
                                        float delta_hours) {
    SettlementData* s{m_settlements.try_get(settlement_id)};
    if (s == nullptr) {
        return;
    }

    auto& residents{s->residents};
    m_resident_index.erase_if(settlement_id, residents,
                              [&people](PersonId pid) noexcept { return !people.is_alive(pid); });

    if (residents.empty()) {
        s->leader_id = PersonId{};
        s->avg_stress = 0.0f;
        s->knowledge_union.clear();
        recompute_derived_caps(*s);
        return;
    }

    float stress_sum{0.0f};
    float hunger_sum{0.0f};
    std::size_t valid_count{0u};

    s->knowledge_union.clear();
    for (const PersonId pid : residents) {
        const auto idx{people.dense_index(pid)};
        if (!idx.has_value()) {
            continue;
        }
        stress_sum += people.stress()[*idx];
        hunger_sum += people.hunger()[*idx];
        s->knowledge_union.merge_max_from(people.knowledge()[*idx]);
        ++valid_count;
    }

    if (valid_count > 0u) {
        s->avg_stress = stress_sum / static_cast<float>(valid_count);
    }

    if (!people.is_alive(s->leader_id)) {
        (void)elect_leader(settlement_id, people, social);
    }

    if (delta_hours > 0.0f) {
        const float agri_bonus{
            1.0f + (0.20f * static_cast<float>(
                                s->knowledge_union.level(KnowledgeDomain::Agriculture)))};
        for (StructureRecord& rec : s->structures) {
            if (rec.kind == StructureKind::CropPlot && rec.built && rec.progress < 1.0f) {
                const float fert{world.fertility(rec.pos)};
                const float growth{CROP_GROWTH_PER_HOUR * delta_hours * (0.4f + (0.8f * fert)) *
                                   agri_bonus};
                rec.progress = clamp_unit(rec.progress + growth);
            }
        }

        const std::size_t granaries{count_structures(settlement_id, StructureKind::Granary, true)};
        const float spoilage_mult{std::max(0.20f, 1.0f - (0.35f * static_cast<float>(granaries)))};
        if (s->stockpile.food > 0.0f) {
            const float loss{s->stockpile.food * FOOD_SPOILAGE_PER_HOUR * spoilage_mult *
                             delta_hours};
            s->stockpile.food = std::max(0.0f, s->stockpile.food - loss);
        }

        if (valid_count > 0u) {
            const float avg_hunger{hunger_sum / static_cast<float>(valid_count)};
            const float housing_ok{
                s->housing_capacity >= static_cast<std::uint32_t>(valid_count) ? 0.015f : -0.01f};
            const float stab_delta{
                (housing_ok - (s->avg_stress * 0.03f) - (avg_hunger * 0.025f)) * delta_hours};
            s->stability = clamp_unit(s->stability + stab_delta);
            s->unrest = clamp_unit(1.0f - s->stability);
        }
    }

    recompute_derived_caps(*s);
}

void SettlementStorage::recompute_derived_caps(SettlementData& settlement) noexcept {
    std::uint32_t huts{0u};
    std::uint32_t granaries{0u};
    std::uint32_t built_structures{0u};

    for (const StructureRecord& rec : settlement.structures) {
        if (!rec.built) {
            continue;
        }
        ++built_structures;
        if (rec.kind == StructureKind::Hut) {
            ++huts;
        } else if (rec.kind == StructureKind::Granary) {
            ++granaries;
        }
    }

    settlement.housing_capacity = huts * HUT_HOUSING_CAPACITY;
    settlement.stockpile.food_cap =
        StockpileInventory::BASE_FOOD_CAP +
        (static_cast<float>(granaries) * StockpileInventory::GRANARY_FOOD_BONUS);
    settlement.stockpile.material_cap =
        StockpileInventory::BASE_MATERIAL_CAP +
        (static_cast<float>(granaries) * StockpileInventory::GRANARY_MATERIAL_BONUS);

    const std::int32_t pop_bonus{static_cast<std::int32_t>(settlement.residents.size() / 8u)};
    const std::int32_t struct_bonus{static_cast<std::int32_t>(built_structures / 3u)};
    settlement.territory_radius =
        std::clamp(settlement.base_radius + pop_bonus + struct_bonus, settlement.base_radius,
                   MAX_TERRITORY_RADIUS);
}

} // namespace sim
