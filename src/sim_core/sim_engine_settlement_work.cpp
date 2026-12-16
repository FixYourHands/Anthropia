// SimEngine settlement work: the Farm, GatherMaterial and Build actions a Settlement resident
// performs (execute_person_action dispatches to them), and the territory tile search they share.

#include "sim_core/sim_engine.hpp"

#include "sim_core/sim_engine_internal.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace sim {

using detail::find_with_fallback;
using detail::LOCAL_SEARCH_RADIUS;

namespace {

constexpr std::int32_t MATERIAL_SEARCH_RADIUS{24};

/// How many CropPlots a settlement works toward: one per two residents, at least two.
[[nodiscard]] std::size_t target_crop_plots(const SettlementData& settlement) noexcept {
    return std::max<std::size_t>(2u, settlement.residents.size() / 2u);
}

/// The building material the stockpile holds least of (ties go to the earlier of Timber, Stone,
/// Flint, Clay).
[[nodiscard]] SettlementResource lowest_material(const StockpileInventory& stock) noexcept {
    SettlementResource target_res{SettlementResource::Timber};
    float lowest{stock.timber};
    if (stock.stone < lowest) {
        lowest = stock.stone;
        target_res = SettlementResource::Stone;
    }
    if (stock.flint < lowest) {
        lowest = stock.flint;
        target_res = SettlementResource::Flint;
    }
    if (stock.clay < lowest) {
        target_res = SettlementResource::Clay;
    }
    return target_res;
}

} // namespace

std::optional<TileCoord> SimEngine::find_settlement_build_tile(
    const SettlementData& settlement, bool prefer_fertile) const noexcept {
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
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    const SettlementData* s{m_settlements.try_get(sid)};
    if (s == nullptr) {
        return;
    }
    if (const auto ripe{m_settlements.find_ripe_crop_plot(sid)}; ripe.has_value()) {
        harvest_crop_plot(dense_idx, *ripe);
        return;
    }
    if (try_plant_crop_plot(dense_idx, *s)) {
        return;
    }
    tend_crop_plot(dense_idx, *s);
}

void SimEngine::harvest_crop_plot(std::size_t dense_idx, TileCoord plot) {
    if (m_world.chebyshev_distance(m_people.positions()[dense_idx], plot) > 1) {
        (void)step_person_toward(dense_idx, plot);
        return;
    }
    const PersonId pid{m_people.ids()[dense_idx]};
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    const std::uint8_t agri_lv{
        m_people.knowledge()[dense_idx].level(KnowledgeDomain::Agriculture)};
    const float mult{1.0f + (0.25f * static_cast<float>(agri_lv))};
    const float yield{m_settlements.harvest_crop_plot(sid, plot, mult)};
    if (yield <= 0.0f) {
        return;
    }
    if (agri_lv < 3u) {
        (void)m_world.degrade_fertility(plot, 0.015f);
    }
    grant_xp_with_memory(pid, KnowledgeDomain::Agriculture, 0.45f, plot);
    if (m_people.hunger()[dense_idx] >= 0.35f) {
        const float meal{m_settlements.withdraw_resource(sid, SettlementResource::Food, 0.40f)};
        (void)m_people.relieve_hunger(pid, meal);
    }
}

bool SimEngine::try_plant_crop_plot(std::size_t dense_idx, const SettlementData& settlement) {
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    if (m_people.knowledge()[dense_idx].level(KnowledgeDomain::Agriculture) < 1u ||
        m_settlements.count_structures(sid, StructureKind::CropPlot) >=
            target_crop_plots(settlement) ||
        !m_settlements.can_afford(sid, StructureKind::CropPlot)) {
        return false;
    }
    const auto plot_tile{find_settlement_build_tile(settlement, true)};
    if (!plot_tile.has_value()) {
        return false;
    }
    if (m_world.chebyshev_distance(m_people.positions()[dense_idx], *plot_tile) > 1) {
        (void)step_person_toward(dense_idx, *plot_tile);
        return true;
    }
    if (m_settlements.consume_structure_cost(sid, StructureKind::CropPlot) &&
        m_settlements.place_structure(sid, StructureKind::CropPlot, *plot_tile)) {
        (void)m_world.set_tile_structure(*plot_tile, StructureKind::CropPlot);
        grant_xp_with_memory(m_people.ids()[dense_idx], KnowledgeDomain::Agriculture,
                             0.35f * m_delta_hours, *plot_tile);
    }
    return true;
}

void SimEngine::tend_crop_plot(std::size_t dense_idx, const SettlementData& settlement) {
    const auto plot{std::find_if(
        settlement.structures.begin(), settlement.structures.end(),
        [](const StructureRecord& rec) { return rec.kind == StructureKind::CropPlot; })};
    if (plot == settlement.structures.end()) {
        return;
    }
    const TileCoord plot_pos{plot->pos};
    if (m_world.chebyshev_distance(m_people.positions()[dense_idx], plot_pos) <= 1) {
        grant_xp_with_memory(m_people.ids()[dense_idx], KnowledgeDomain::Agriculture,
                             0.25f * m_delta_hours, plot_pos);
    } else {
        (void)step_person_toward(dense_idx, plot_pos);
    }
}

std::optional<TileCoord> SimEngine::find_material_source(TileCoord pos,
                                                         SettlementResource material) const {
    const auto find_mineral{[&](ResourceKind kind) {
        return find_with_fallback(
            [&](std::int32_t r) { return m_world.find_nearest_mineral(pos, r, kind); },
            LOCAL_SEARCH_RADIUS, MATERIAL_SEARCH_RADIUS);
    }};
    switch (material) {
    case SettlementResource::Timber: {
        const auto forest{find_with_fallback(
            [&](std::int32_t r) { return m_world.find_nearest_forest_flora(pos, r); },
            LOCAL_SEARCH_RADIUS, MATERIAL_SEARCH_RADIUS)};
        return forest.has_value() ? forest : m_world.find_nearest_flora(pos, LOCAL_SEARCH_RADIUS);
    }
    case SettlementResource::Stone:
        return find_mineral(ResourceKind::Stone);
    case SettlementResource::Flint:
        return find_mineral(ResourceKind::Flint);
    case SettlementResource::Clay:
        return find_with_fallback(
            [&](std::int32_t r) { return m_world.find_nearest_clay_source(pos, r); },
            LOCAL_SEARCH_RADIUS, MATERIAL_SEARCH_RADIUS);
    case SettlementResource::Food:
    case SettlementResource::Count:
        break;
    }
    return std::nullopt;
}

void SimEngine::perform_gather_material(std::size_t dense_idx) {
    const PersonId pid{m_people.ids()[dense_idx]};
    const TileCoord pos{m_people.positions()[dense_idx]};
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    const SettlementData* s{m_settlements.try_get(sid)};
    if (s == nullptr) {
        return;
    }

    const SettlementResource target_res{lowest_material(s->stockpile)};
    const KnowledgeDomain xp_domain{target_res == SettlementResource::Clay
                                        ? KnowledgeDomain::Pottery
                                        : KnowledgeDomain::Toolmaking};
    const std::optional<TileCoord> source{find_material_source(pos, target_res)};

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
        work_pending_structure(dense_idx, *pending, shelter_xp);
        return;
    }

    const StructureKind desired{choose_next_structure(*s, dense_idx)};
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

void SimEngine::work_pending_structure(std::size_t dense_idx, TileCoord pending,
                                       const XpFallback& shelter_xp) {
    if (m_world.chebyshev_distance(m_people.positions()[dense_idx], pending) > 2) {
        (void)step_person_toward(dense_idx, pending);
        return;
    }
    const SettlementId sid{m_people.settlement_ids()[dense_idx]};
    const float lv_bonus{
        1.0f + (0.20f * static_cast<float>(m_people.knowledge()[dense_idx].level(
                            KnowledgeDomain::PrimitiveConstruction)))};
    (void)m_settlements.advance_structure_work(sid, pending, 0.45f * m_delta_hours * lv_bonus);
    grant_xp_with_memory(m_people.ids()[dense_idx], KnowledgeDomain::PrimitiveConstruction,
                         0.45f * m_delta_hours, pending, shelter_xp);
}

StructureKind SimEngine::choose_next_structure(const SettlementData& settlement,
                                               std::size_t dense_idx) const {
    const SettlementId sid{settlement.id};
    if (!m_settlements.has_built_structure(sid, StructureKind::Hearth)) {
        return StructureKind::Hearth;
    }
    if (settlement.housing_capacity < static_cast<std::uint32_t>(settlement.residents.size())) {
        return StructureKind::Hut;
    }
    const bool knows_agriculture{
        settlement.knowledge_union.level(KnowledgeDomain::Agriculture) >= 1u ||
        m_people.knowledge()[dense_idx].level(KnowledgeDomain::Agriculture) >= 1u};
    if (knows_agriculture && m_settlements.count_structures(sid, StructureKind::CropPlot) <
                                 target_crop_plots(settlement)) {
        return StructureKind::CropPlot;
    }
    if (m_settlements.count_structures(sid, StructureKind::Granary) <
        1u + (settlement.residents.size() / 12u)) {
        return StructureKind::Granary;
    }
    if (!m_settlements.has_built_structure(sid, StructureKind::Workshop)) {
        return StructureKind::Workshop;
    }
    return StructureKind::None;
}

} // namespace sim
