// Batch B15 reproducers: storage correctness sweep (audit P2-A, P2-B, P2-C, P2-D, P2-N).

#include <doctest/doctest.h>

#include "engine_test_support.hpp"
#include "storage_test_access.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/core/rng_stream.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/social/band_storage.hpp"
#include "sim_core/social/name_table.hpp"
#include "sim_core/social/settlement_storage.hpp"
#include "sim_core/social/social_graph.hpp"
#include "sim_core/world/wildlife_storage.hpp"
#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace {

using Access = sim::StorageTestAccess;

constexpr float NAN_F{std::numeric_limits<float>::quiet_NaN()};

[[nodiscard]] sim::PersonId spawn_adult(sim::PersonStorage& people, sim::SocialGraph& social,
                                        sim::NameTable& names, sim::RngStream& rng,
                                        sim::TileCoord pos, std::size_t i) {
    const sim::PersonId pid{people.spawn(
        {pos, static_cast<sim::CognitiveType>(i % sim::COGNITIVE_TYPE_COUNT),
         (i % 2u == 0u) ? sim::BiologicalSex::Female : sim::BiologicalSex::Male, 25.0f, 0.0f},
        rng, &names)};
    social.ensure_person(pid);
    return pid;
}

/// Makes `favorite` the obvious election winner: ambitious, bold and respected by the others.
void make_favorite(sim::PersonStorage& people, sim::SocialGraph& social,
                   const std::vector<sim::PersonId>& group, sim::PersonId favorite) {
    REQUIRE(people.set_trait(favorite, sim::TraitId::Ambition, 0.95f));
    REQUIRE(people.set_trait(favorite, sim::TraitId::Boldness, 0.80f));
    for (const sim::PersonId m : group) {
        if (m != favorite) {
            social.adjust_link(m, favorite, 0.2f, 0.3f, 0.0f, 0.85f, 1u);
        }
    }
}

[[nodiscard]] bool contains(const std::vector<sim::PersonId>& ids, sim::PersonId pid) {
    return std::find(ids.begin(), ids.end(), pid) != ids.end();
}

} // namespace

// --- P2-A: NaN must not slip through the clamps ---

TEST_CASE("clamp_range maps NaN to the lower bound (audit P2-A)") {
    CHECK(sim::clamp_range(NAN_F, -3.0f, 4.0f) == -3.0f);
    CHECK(sim::clamp_unit(NAN_F) == 0.0f);
    CHECK(sim::clamp_trait(NAN_F) == -1.0f);
    // Ordinary values are unchanged.
    CHECK(sim::clamp_unit(0.25f) == 0.25f);
    CHECK(sim::clamp_unit(-0.5f) == 0.0f);
    CHECK(sim::clamp_unit(1.5f) == 1.0f);
    static_assert(sim::clamp_range(std::numeric_limits<float>::quiet_NaN(), 2.0f, 5.0f) == 2.0f);
}

TEST_CASE("apply_damage(NaN) kills the person, who is then pruned (audit P2-A)") {
    sim::SimEngine engine{sim::SimConfig{77u, 64, 64, false, 0.25f}};
    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{
        sim::TileCoord{10, 10}, sim::CognitiveType::ISTJ, sim::BiologicalSex::Male, 30.0f, 0.0f})};
    REQUIRE(Access::people(engine).apply_damage(pid, NAN_F));
    const auto idx{engine.people().dense_index(pid)};
    REQUIRE(idx.has_value());
    CHECK_FALSE(std::isnan(engine.people().health()[*idx]));
    CHECK(engine.people().health()[*idx] == 0.0f);

    engine.step(1u);
    CHECK_FALSE(engine.people().is_alive(pid));
    sim_test::check_invariants(engine);
}

TEST_CASE("Wildlife apply_damage(NaN) zeroes health (audit P2-A)") {
    sim::WildlifeStorage wildlife{};
    const sim::WildlifeId wid{wildlife.spawn(sim::WildlifeSpawnDesc{sim::TileCoord{3, 3}})};
    REQUIRE(wildlife.apply_damage(wid, NAN_F));
    const auto idx{wildlife.dense_index(wid)};
    REQUIRE(idx.has_value());
    CHECK(wildlife.health()[*idx] == 0.0f);

    const sim::WildlifeId nan_spawn{
        wildlife.spawn(sim::WildlifeSpawnDesc{sim::TileCoord{4, 4}, sim::WildlifeKind::Prey,
                                              NAN_F, NAN_F})};
    const auto nan_idx{wildlife.dense_index(nan_spawn)};
    REQUIRE(nan_idx.has_value());
    CHECK(wildlife.health()[*nan_idx] == 0.0f);
}

TEST_CASE("Spawn ages are clamped to [0, MAX_NATURAL_LIFESPAN_YEARS] (audit P2-A)") {
    sim::RngStream rng{12u};
    sim::PersonStorage people{};
    sim::NameTable names{};

    auto spawn_aged{[&](float age) {
        const sim::PersonId pid{people.spawn(
            {sim::TileCoord{1, 1}, sim::CognitiveType::INTP, sim::BiologicalSex::Female, age,
             0.0f},
            rng, &names)};
        return people.ages()[*people.dense_index(pid)];
    }};

    CHECK(spawn_aged(NAN_F) == 0.0f);
    CHECK(spawn_aged(-5.0f) == 0.0f);
    CHECK(spawn_aged(30.0f) == 30.0f);
    CHECK(spawn_aged(500.0f) == sim::PersonStorage::MAX_NATURAL_LIFESPAN_YEARS);
}

// --- P2-B: a removed leader is re-elected, not replaced by members.front() ---

TEST_CASE("Removing a Band leader leaves the seat empty until the next election (audit P2-B)") {
    sim::RngStream rng{404u};
    sim::PersonStorage people{};
    sim::SocialGraph social{};
    sim::NameTable names{};
    sim::WorldGrid world{64, 64, false};
    sim::BandStorage bands{};
    const sim::BandId band_id{bands.create_band(0u, sim::TileCoord{10, 10}, 0u, 0u)};

    std::vector<sim::PersonId> members{};
    for (std::size_t i{0u}; i < 4u; ++i) {
        members.push_back(spawn_adult(people, social, names, rng,
                                      sim::TileCoord{10 + static_cast<std::int32_t>(i), 10}, i));
        REQUIRE(bands.add_member(Access::key(), band_id, members.back()));
    }
    REQUIRE(bands.try_get(band_id)->leader_id == members[0]);
    make_favorite(people, social, members, members[2]);

    REQUIRE(bands.remove_member(Access::key(), band_id, members[0]));
    CHECK_FALSE(bands.try_get(band_id)->leader_id.is_valid());

    // A newcomer does not take the empty seat by default.
    const sim::PersonId newcomer{
        spawn_adult(people, social, names, rng, sim::TileCoord{12, 11}, 4u)};
    REQUIRE(bands.add_member(Access::key(), band_id, newcomer));
    CHECK_FALSE(bands.try_get(band_id)->leader_id.is_valid());

    bands.refresh_metrics(band_id, people, social, world, 1.0f);
    CHECK(bands.try_get(band_id)->leader_id == members[2]);
}

TEST_CASE("Removing a Settlement leader leaves the seat empty until the next election "
          "(audit P2-B)") {
    sim::RngStream rng{505u};
    sim::PersonStorage people{};
    sim::SocialGraph social{};
    sim::NameTable names{};
    sim::WorldGrid world{64, 64, false};
    sim::SettlementStorage settlements{};
    const sim::SettlementId sid{settlements.create_settlement(0u, sim::TileCoord{20, 20}, 0u, 0u)};

    std::vector<sim::PersonId> residents{};
    for (std::size_t i{0u}; i < 4u; ++i) {
        residents.push_back(spawn_adult(
            people, social, names, rng, sim::TileCoord{20 + static_cast<std::int32_t>(i), 20}, i));
        REQUIRE(settlements.add_resident(Access::key(), sid, residents.back()));
    }
    REQUIRE(settlements.try_get(sid)->leader_id == residents[0]);
    make_favorite(people, social, residents, residents[2]);

    REQUIRE(settlements.remove_resident(Access::key(), sid, residents[0]));
    CHECK_FALSE(settlements.try_get(sid)->leader_id.is_valid());

    settlements.refresh_metrics(sid, people, social, world, 1.0f);
    CHECK(settlements.try_get(sid)->leader_id == residents[2]);
}

// --- P2-C: create_settlement keeps the radius it was given ---

TEST_CASE("create_settlement keeps its territory radius through refreshes (audit P2-C)") {
    sim::PersonStorage people{};
    sim::SocialGraph social{};
    sim::WorldGrid world{64, 64, false};
    sim::SettlementStorage settlements{};

    const sim::SettlementId wide{
        settlements.create_settlement(0u, sim::TileCoord{20, 20}, 0u, 0u, 12)};
    CHECK(settlements.try_get(wide)->territory_radius == 12);
    CHECK(settlements.try_get(wide)->base_radius == 12);
    settlements.refresh_metrics(wide, people, social, world, 1.0f);
    CHECK(settlements.try_get(wide)->territory_radius == 12);

    const sim::SettlementId standard{
        settlements.create_settlement(0u, sim::TileCoord{40, 40}, 0u, 0u)};
    CHECK(settlements.try_get(standard)->territory_radius ==
          sim::SettlementStorage::BASE_TERRITORY_RADIUS);

    const sim::SettlementId tiny{
        settlements.create_settlement(0u, sim::TileCoord{50, 10}, 0u, 0u, 0)};
    CHECK(settlements.try_get(tiny)->territory_radius ==
          sim::SettlementStorage::MIN_TERRITORY_RADIUS);

    const sim::SettlementId huge{
        settlements.create_settlement(0u, sim::TileCoord{10, 50}, 0u, 0u, 99)};
    CHECK(settlements.try_get(huge)->territory_radius ==
          sim::SettlementStorage::MAX_TERRITORY_RADIUS);
}

// --- P2-D: a stale band id does not block joining a settlement ---

TEST_CASE("A person holding a stale band id still joins a nearby settlement (audit P2-D)") {
    sim::SimEngine engine{sim::SimConfig{31u, 64, 64, false, 0.25f}};
    for (std::int32_t y{0}; y < 64; ++y) {
        for (std::int32_t x{0}; x < 64; ++x) {
            (void)engine.world_mut().set_biome(sim::TileCoord{x, y}, sim::BiomeType::Forest);
        }
    }
    // A lone adult, far from anyone who could re-band them.
    const sim::PersonId loner{engine.spawn_person(sim::PersonSpawnDesc{
        sim::TileCoord{5, 5}, sim::CognitiveType::ESTJ, sim::BiologicalSex::Female, 24.0f, 0.0f})};
    const sim::SettlementId sid{Access::settlements(engine).create_settlement(0u, {5, 5}, 0u, 0u)};

    // Leave the loner pointing at a band that no longer exists.
    const sim::BandId gone{Access::bands(engine).create_band(0u, {5, 5}, 0u, 0u)};
    REQUIRE(Access::people(engine).set_band(Access::key(), loner, gone));
    REQUIRE(Access::bands(engine).erase_band(gone));

    engine.step(8u);
    const auto idx{engine.people().dense_index(loner)};
    REQUIRE(idx.has_value());
    CHECK(engine.people().settlement_ids()[*idx] == sid);
    // Left empty, the settlement would have been erased on the first refresh.
    const sim::SettlementData* s{engine.settlements().try_get(sid)};
    REQUIRE(s != nullptr);
    CHECK(contains(s->residents, loner));
    CHECK_FALSE(engine.people().band_ids()[*idx].is_valid());
    sim_test::check_invariants(engine);
}

// --- P2-N: a settlement founded this pass is refreshed once ---

TEST_CASE("A settlement founded this tick is refreshed exactly once (audit P2-N)") {
    sim::SimEngine engine{sim::SimConfig{3030u, 64, 64, false, 0.25f}};
    for (std::int32_t y{0}; y < 64; ++y) {
        for (std::int32_t x{0}; x < 64; ++x) {
            const sim::TileCoord tile{x, y};
            if (x == 32) {
                (void)engine.world_mut().set_biome(tile, sim::BiomeType::River);
            } else {
                (void)engine.world_mut().set_biome(tile, sim::BiomeType::Grassland);
            }
        }
    }
    for (std::size_t i{0u}; i < 8u; ++i) {
        const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{
            sim::TileCoord{28 + static_cast<std::int32_t>(i % 3u),
                           28 + static_cast<std::int32_t>(i / 3u)},
            static_cast<sim::CognitiveType>(i % sim::COGNITIVE_TYPE_COUNT),
            (i % 2u == 0u) ? sim::BiologicalSex::Female : sim::BiologicalSex::Male, 24.0f, 0.05f,
            sim::NameTable::RULE_TWO_PART_TOPONYMIC})};
        if (i < 3u) {
            (void)engine.people_mut().add_knowledge_xp(pid, sim::KnowledgeDomain::Agriculture,
                                                       15.0f);
        }
    }

    for (std::uint32_t t{0u}; t < 40u && engine.settlements().empty(); ++t) {
        engine.step(1u);
    }
    REQUIRE(engine.settlements().size() == 1u);
    const sim::SettlementData& s{engine.settlements().settlements()[0]};
    REQUIRE(s.founded_tick + 1u == engine.tick());

    // Founding refreshes with dt 0. A second refresh with dt > 0 in the same pass would move
    // stability off its starting value (no huts yet, so housing pulls it down).
    CHECK(s.stability == 0.85f);

    // The founding claim covers the radius the founding refresh settled on.
    CHECK(s.territory_radius > sim::SettlementStorage::BASE_TERRITORY_RADIUS);
    std::size_t unclaimed{0u};
    const std::int32_t r{s.territory_radius};
    for (std::int32_t dy{-r}; dy <= r; ++dy) {
        for (std::int32_t dx{-r}; dx <= r; ++dx) {
            const sim::TileCoord tile{s.center_pos.x + dx, s.center_pos.y + dy};
            if ((dx * dx) + (dy * dy) > r * r || !engine.world().in_bounds(tile) ||
                !engine.world().is_walkable(tile)) {
                continue;
            }
            if (engine.world().settlement_owner(tile) != s.id) {
                ++unclaimed;
            }
        }
    }
    CHECK(unclaimed == 0u);
    sim_test::check_invariants(engine);
}
