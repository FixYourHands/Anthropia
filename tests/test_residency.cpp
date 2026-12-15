#include <doctest/doctest.h>

#include "engine_test_support.hpp"
#include "storage_test_access.hpp"
#include "sim_core/core/engine_key.hpp"
#include "sim_core/sim_engine.hpp"

#include <algorithm>
#include <cstdint>
#include <type_traits>
#include <vector>

namespace {

// --- Compile-time checks: structural mutators need an EngineKey (audit P1-D, batch B3) ---
// These stand in for negative-compile tests: each would be true before B3.

template <typename Storage, typename Id>
constexpr bool CAN_SET_POSITION_WITHOUT_KEY{
    requires(Storage& s) { s.set_position(Id{}, sim::TileCoord{}); }};

template <typename Storage, typename Id>
constexpr bool CAN_SET_POSITION_WITH_BRACED_KEY{
    requires(Storage& s) { s.set_position({}, Id{}, sim::TileCoord{}); }};

template <typename Storage>
constexpr bool CAN_SET_CIVIC_WITHOUT_KEY{
    requires(Storage& s) { s.set_band(sim::PersonId{}, sim::BandId{}); } ||
    requires(Storage& s) { s.set_settlement(sim::PersonId{}, sim::SettlementId{}); }};

template <typename Bands>
constexpr bool CAN_CHANGE_MEMBERS_WITHOUT_KEY{
    requires(Bands& b) { b.add_member(sim::BandId{}, sim::PersonId{}); } ||
    requires(Bands& b) { b.remove_member(sim::BandId{}, sim::PersonId{}); }};

template <typename Settlements>
constexpr bool CAN_CHANGE_RESIDENTS_WITHOUT_KEY{
    requires(Settlements& s) { s.add_resident(sim::SettlementId{}, sim::PersonId{}); } ||
    requires(Settlements& s) { s.remove_resident(sim::SettlementId{}, sim::PersonId{}); }};

template <typename Engine>
constexpr bool ENGINE_EXPOSES_MUTABLE_CONTAINERS{
    requires(Engine& e) { e.bands_mut(); } || requires(Engine& e) { e.settlements_mut(); } ||
    requires(Engine& e) { e.wildlife_mut(); }};

static_assert(!std::is_default_constructible_v<sim::EngineKey>);
static_assert(std::is_trivially_copyable_v<sim::EngineKey>);
static_assert(!CAN_SET_POSITION_WITHOUT_KEY<sim::PersonStorage, sim::PersonId>);
static_assert(!CAN_SET_POSITION_WITHOUT_KEY<sim::WildlifeStorage, sim::WildlifeId>);
static_assert(!CAN_SET_POSITION_WITH_BRACED_KEY<sim::PersonStorage, sim::PersonId>);
static_assert(!CAN_SET_CIVIC_WITHOUT_KEY<sim::PersonStorage>);
static_assert(!CAN_CHANGE_MEMBERS_WITHOUT_KEY<sim::BandStorage>);
static_assert(!CAN_CHANGE_RESIDENTS_WITHOUT_KEY<sim::SettlementStorage>);
static_assert(!ENGINE_EXPOSES_MUTABLE_CONTAINERS<sim::SimEngine>);

using Access = sim::StorageTestAccess;

[[nodiscard]] sim::SimConfig small_config(bool wrap_x = false) {
    sim::SimConfig cfg{};
    cfg.seed = 31u;
    cfg.world_width_tiles = 64;
    cfg.world_height_tiles = 64;
    cfg.wrap_x = wrap_x;
    return cfg;
}

void paint_forest(sim::SimEngine& engine) {
    for (std::int32_t y{0}; y < 64; ++y) {
        for (std::int32_t x{0}; x < 64; ++x) {
            (void)engine.world_mut().set_biome(sim::TileCoord{x, y}, sim::BiomeType::Forest);
        }
    }
}

[[nodiscard]] bool contains(const std::vector<sim::PersonId>& ids, sim::PersonId pid) {
    return std::find(ids.begin(), ids.end(), pid) != ids.end();
}

[[nodiscard]] sim::PersonId spawn_adult(sim::SimEngine& engine, sim::TileCoord pos) {
    return engine.spawn_person(sim::PersonSpawnDesc{
        pos, sim::CognitiveType::ESTJ, sim::BiologicalSex::Female, 24.0f, 0.0f});
}

} // namespace

TEST_CASE("transfer_residency keeps both civic containers in sync (audit P1-9)") {
    sim::SimEngine engine{small_config()};
    const sim::PersonId pid{spawn_adult(engine, {5, 5})};
    const sim::PersonId other{spawn_adult(engine, {6, 5})};
    const sim::SettlementId sid{Access::settlements(engine).create_settlement(0u, {5, 5}, 0u, 0u)};
    const sim::BandId band{Access::bands(engine).create_band(0u, {5, 5}, 0u, 0u)};

    REQUIRE(engine.transfer_residency(pid, sid));
    REQUIRE(engine.transfer_residency(other, sid));
    CHECK(engine.people().settlement_ids()[0] == sid);
    CHECK(contains(engine.settlements().try_get(sid)->residents, pid));
    sim_test::check_invariants(engine);

    SUBCASE("settlement resident moves to a band") {
        REQUIRE(engine.transfer_residency(pid, band));
        CHECK_FALSE(contains(engine.settlements().try_get(sid)->residents, pid));
        CHECK(contains(engine.bands().try_get(band)->members, pid));
        CHECK(engine.people().band_ids()[0] == band);
        CHECK_FALSE(engine.people().settlement_ids()[0].is_valid());
        sim_test::check_invariants(engine);
    }

    SUBCASE("leaving every container clears both columns") {
        REQUIRE(engine.transfer_residency(pid, sim::Residency{}));
        CHECK_FALSE(contains(engine.settlements().try_get(sid)->residents, pid));
        CHECK_FALSE(engine.people().band_ids()[0].is_valid());
        CHECK_FALSE(engine.people().settlement_ids()[0].is_valid());
        sim_test::check_invariants(engine);
    }

    SUBCASE("moving to the current container is a no-op") {
        REQUIRE(engine.transfer_residency(pid, sid));
        CHECK(engine.settlements().try_get(sid)->residents.size() == 2u);
        sim_test::check_invariants(engine);
    }

    SUBCASE("a dead target or a dead person changes nothing") {
        const sim::BandId dead_band{band.index, band.generation + 1u};
        CHECK_FALSE(engine.transfer_residency(pid, dead_band));
        CHECK(engine.people().settlement_ids()[0] == sid);
        CHECK(contains(engine.settlements().try_get(sid)->residents, pid));

        const sim::PersonId stale{pid.index, pid.generation + 1u};
        CHECK_FALSE(engine.transfer_residency(stale, band));
        CHECK(engine.bands().try_get(band)->members.empty());
        sim_test::check_invariants(engine);
    }

    SUBCASE("the last resident leaving erases the settlement, as despawn does") {
        REQUIRE(engine.transfer_residency(pid, band));
        REQUIRE(engine.transfer_residency(other, band));
        CHECK_FALSE(engine.settlements().is_alive(sid));
        CHECK(engine.bands().try_get(band)->members.size() == 2u);
        sim_test::check_invariants(engine);
    }
}

TEST_CASE("A settlement resident recruited into a new band leaves its residents (audit P1-9)") {
    // Band formation only checked the peer's band id, so a Settlement resident could be pulled
    // into a new Band while staying in SettlementData::residents.
    sim::SimEngine engine{small_config()};
    paint_forest(engine);
    const sim::PersonId loner{spawn_adult(engine, {50, 50})};
    const sim::PersonId resident{spawn_adult(engine, {51, 50})};
    // Far from the pair, so the loner does not immigrate into it instead.
    const sim::SettlementId sid{Access::settlements(engine).create_settlement(0u, {5, 5}, 0u, 0u)};
    REQUIRE(engine.transfer_residency(resident, sid));

    engine.step(4u);

    const auto r_idx{engine.people().dense_index(resident)};
    const auto l_idx{engine.people().dense_index(loner)};
    REQUIRE(r_idx.has_value());
    REQUIRE(l_idx.has_value());
    REQUIRE(engine.people().band_ids()[*l_idx].is_valid());
    CHECK(engine.people().band_ids()[*r_idx] == engine.people().band_ids()[*l_idx]);
    if (const sim::SettlementData* s{engine.settlements().try_get(sid)}; s != nullptr) {
        CHECK_FALSE(contains(s->residents, resident));
    }
    sim_test::check_invariants(engine);
}

TEST_CASE("Spawns outside the world are rejected without drawing from the PRNG (audit P1-11)") {
    sim::SimEngine engine{small_config()};
    sim::SimEngine reference{small_config()};

    CHECK_FALSE(engine.spawn_person(sim::PersonSpawnDesc{{5, -3}}).is_valid());
    CHECK_FALSE(engine.spawn_person(sim::PersonSpawnDesc{{64, 5}}).is_valid());
    CHECK_FALSE(engine.spawn_wildlife(sim::WildlifeSpawnDesc{{-1, 5}}).is_valid());
    CHECK(engine.people().empty());
    CHECK(engine.wildlife().empty());
    CHECK(engine.chunk_grid().total_occupants() == 0u);
    CHECK(engine.state_hash() == reference.state_hash());

    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{{5, 5}})};
    const sim::PersonId ref_pid{reference.spawn_person(sim::PersonSpawnDesc{{5, 5}})};
    REQUIRE(pid.is_valid());
    REQUIRE(ref_pid.is_valid());
    CHECK(engine.state_hash() == reference.state_hash());
    sim_test::check_invariants(engine);
}

TEST_CASE("Spawns on a wrap_x world store the wrapped position") {
    sim::SimEngine engine{small_config(true)};
    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{{-1, 5}})};
    REQUIRE(pid.is_valid());
    CHECK(engine.people().positions()[0] == sim::TileCoord{63, 5});
    const sim::WildlifeId wid{engine.spawn_wildlife(sim::WildlifeSpawnDesc{{65, 7}})};
    REQUIRE(wid.is_valid());
    CHECK(engine.wildlife().positions()[0] == sim::TileCoord{1, 7});
    CHECK_FALSE(engine.spawn_person(sim::PersonSpawnDesc{{5, 64}}).is_valid());
    sim_test::check_invariants(engine);
}

TEST_CASE("move_person refuses a move whose stored position is out of sync with ChunkGrid") {
    // Audit P1-D: ChunkGrid::move ignored a failed remove and added a second bucket entry.
    sim::SimEngine engine{small_config()};
    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{{5, 5}})};
    REQUIRE(Access::people(engine).set_position(Access::key(), pid, sim::TileCoord{40, 40}));

    CHECK_FALSE(engine.move_person(pid, sim::TileCoord{10, 10}));
    CHECK(engine.chunk_grid().total_occupants() == 1u);
    CHECK(engine.people().positions()[0] == sim::TileCoord{40, 40});
}
