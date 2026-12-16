#include <doctest/doctest.h>

#include "engine_test_support.hpp"
#include "storage_test_access.hpp"
#include "sim_core/sim_command.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/sim_scenario.hpp"

#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

namespace {

// Regression gate (audit batch B0). Every later batch must either leave these values unchanged
// or re-baseline them in the same PR with the reason in the PR body.
//
// The soak scenario matches `sim_cli --seed 99 --pop 400 --prey 300 --predators 60
// --ticks 2000`, so GOLDEN_SOAK_BASIC is also the value given to sim_cli_soak in CMakeLists.txt.
//
// Since B14 every draw is keyed and uses sim_random.hpp, and sim_core builds without FP
// contraction, so the goldens are the same for every compiler and standard library.
// B17 re-baselined BASIC: shrinking settlements now release their outer ring.
// B19 re-baselined both: the soak lattice now moves the 28 people it put on water to the
// nearest walkable tile (audit P4-I).
// B24 re-baselined both: step_away takes the same turns for every flight direction and no
// longer steps toward the threat when cornered.
constexpr std::uint64_t GOLDEN_SOAK_BASIC{5648673060361427332ull};
constexpr std::uint64_t GOLDEN_SOAK_ZERO_KNOWLEDGE{16908077896149496269ull};

constexpr std::uint64_t SOAK_SEED{99u};
constexpr std::uint64_t SOAK_TICKS{2000u};
constexpr std::uint64_t CHECKPOINT_TICKS{50u};
constexpr sim::SoakScenario SOAK_SCENARIO{400u, 300u, 60u};

[[nodiscard]] sim::SimConfig soak_config(sim::KnowledgePreset preset) {
    sim::SimConfig cfg{};
    cfg.seed = SOAK_SEED;
    cfg.knowledge_preset = preset;
    return cfg;
}

void check_golden(std::uint64_t actual, std::uint64_t golden) {
    CHECK_MESSAGE(actual == golden, "state_hash=" << actual << " golden=" << golden);
}

} // namespace

TEST_CASE("state_hash matches across engines and step granularity (BasicInstincts soak)") {
    const sim::SimConfig cfg{soak_config(sim::KnowledgePreset::BasicInstincts)};
    sim::SimEngine single_steps{cfg};
    sim::SimEngine batched_steps{cfg};
    sim::populate_soak_scenario(single_steps, SOAK_SCENARIO);
    sim::populate_soak_scenario(batched_steps, SOAK_SCENARIO);
    REQUIRE(single_steps.state_hash() == batched_steps.state_hash());
    sim_test::check_invariants(single_steps);

    std::uint64_t mismatches{0u};
    while (single_steps.tick() < SOAK_TICKS) {
        for (std::uint64_t t{0u}; t < CHECKPOINT_TICKS; ++t) {
            single_steps.step(1u);
        }
        batched_steps.step(CHECKPOINT_TICKS);
        REQUIRE(single_steps.tick() == batched_steps.tick());
        if (single_steps.state_hash() != batched_steps.state_hash()) {
            ++mismatches;
            MESSAGE("state_hash diverged at tick " << single_steps.tick());
        }
        sim_test::check_invariants(single_steps);
    }

    CHECK(mismatches == 0u);
    // End counts re-baselined in B19 (walkable-only spawns) and B24 (symmetric step_away).
    CHECK(single_steps.people().size() == 512u);
    CHECK(single_steps.wildlife().size() == 132u);
    CHECK(single_steps.bands().size() == 67u);
    CHECK(single_steps.settlements().size() == 26u);
    check_golden(single_steps.state_hash(), GOLDEN_SOAK_BASIC);
}

TEST_CASE("state_hash golden for the ZeroKnowledge soak") {
    sim::SimEngine engine{soak_config(sim::KnowledgePreset::ZeroKnowledge)};
    sim::populate_soak_scenario(engine, SOAK_SCENARIO);
    while (engine.tick() < SOAK_TICKS) {
        engine.step(CHECKPOINT_TICKS * 4u);
        sim_test::check_invariants(engine);
    }
    // End counts re-baselined in B19 (walkable-only spawns) and B24 (symmetric step_away).
    CHECK(engine.people().size() == 587u);
    CHECK(engine.wildlife().size() == 244u);
    CHECK(engine.bands().size() == 76u);
    CHECK(engine.settlements().size() == 17u);
    check_golden(engine.state_hash(), GOLDEN_SOAK_ZERO_KNOWLEDGE);
}

TEST_CASE("state_hash is read-only and sensitive to single-field changes") {
    sim::SimConfig cfg{};
    cfg.seed = 7u;
    cfg.world_width_tiles = 64;
    cfg.world_height_tiles = 64;
    sim::SimEngine hashed{cfg};
    sim::SimEngine unhashed{cfg};
    sim::populate_soak_scenario(hashed, sim::SoakScenario{12u, 6u, 1u});
    sim::populate_soak_scenario(unhashed, sim::SoakScenario{12u, 6u, 1u});

    // Hashing every tick must not perturb the trajectory (e.g. by advancing the PRNG).
    for (std::uint64_t t{0u}; t < 40u; ++t) {
        const std::uint64_t first{hashed.state_hash()};
        CHECK(first == hashed.state_hash());
        hashed.step(1u);
    }
    unhashed.step(40u);
    CHECK(hashed.state_hash() == unhashed.state_hash());

    REQUIRE_FALSE(hashed.people().empty());
    const sim::PersonId pid{hashed.people().ids()[0]};
    const float hunger{hashed.people().hunger()[0]};
    REQUIRE(hashed.people_mut().set_hunger(pid, hunger < 0.5f ? hunger + 0.01f : hunger - 0.01f));
    CHECK(hashed.state_hash() != unhashed.state_hash());
    REQUIRE(hashed.people_mut().set_hunger(pid, hunger));
    CHECK(hashed.state_hash() == unhashed.state_hash());

    unhashed.step(1u);
    CHECK(hashed.state_hash() != unhashed.state_hash());
}

TEST_CASE("validate_invariants detects grid, civic and bounds corruption") {
    // Since B3 these corruptions are only reachable through the test-only StorageTestAccess.
    using Access = sim::StorageTestAccess;
    const sim::EngineKey key{Access::key()};
    sim::SimConfig cfg{};
    cfg.seed = 11u;
    cfg.world_width_tiles = 64;
    cfg.world_height_tiles = 64;

    SUBCASE("a clean world passes") {
        sim::SimEngine engine{cfg};
        (void)engine.spawn_person(sim::PersonSpawnDesc{{10, 10}});
        (void)engine.spawn_wildlife(sim::WildlifeSpawnDesc{{12, 12}});
        CHECK(engine.validate_invariants().ok());
    }

    SUBCASE("position written behind ChunkGrid's back (audit P1-D)") {
        sim::SimEngine engine{cfg};
        const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{{5, 5}})};
        REQUIRE(Access::people(engine).set_position(key, pid, sim::TileCoord{50, 50}));
        const sim::InvariantReport report{engine.validate_invariants()};
        CHECK_FALSE(report.ok());
        CHECK(report.has(sim::InvariantKind::PersonGridMismatch));
    }

    SUBCASE("wildlife position written behind WildlifeChunkGrid's back") {
        sim::SimEngine engine{cfg};
        const sim::WildlifeId wid{engine.spawn_wildlife(sim::WildlifeSpawnDesc{{5, 5}})};
        REQUIRE(Access::wildlife(engine).set_position(key, wid, sim::TileCoord{50, 50}));
        CHECK(engine.validate_invariants().has(sim::InvariantKind::WildlifeGridMismatch));
    }

    SUBCASE("band_ids set without BandData::members") {
        sim::SimEngine engine{cfg};
        const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{{5, 5}})};
        const sim::BandId band{Access::bands(engine).create_band(0u, {5, 5}, 0u, 0u)};
        REQUIRE(Access::people(engine).set_band(key, pid, band));
        CHECK(engine.validate_invariants().has(sim::InvariantKind::BandMembershipMismatch));
    }

    SUBCASE("members entry without band_ids") {
        sim::SimEngine engine{cfg};
        const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{{5, 5}})};
        const sim::BandId band{Access::bands(engine).create_band(0u, {5, 5}, 0u, 0u)};
        REQUIRE(Access::bands(engine).add_member(key, band, pid));
        CHECK(engine.validate_invariants().has(sim::InvariantKind::BandMembershipMismatch));
    }

    SUBCASE("resident left behind after set_band (audit P1-9)") {
        sim::SimEngine engine{cfg};
        const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{{5, 5}})};
        const sim::SettlementId sid{
            Access::settlements(engine).create_settlement(0u, {5, 5}, 0u, 0u)};
        REQUIRE(Access::settlements(engine).add_resident(key, sid, pid));
        REQUIRE(Access::people(engine).set_settlement(key, pid, sid));
        REQUIRE(engine.validate_invariants().ok());

        const sim::BandId band{Access::bands(engine).create_band(0u, {5, 5}, 0u, 0u)};
        REQUIRE(Access::bands(engine).add_member(key, band, pid));
        REQUIRE(Access::people(engine).set_band(key, pid, band));
        CHECK(engine.validate_invariants().has(sim::InvariantKind::SettlementResidencyMismatch));
    }

    SUBCASE("band member moved into a settlement without leaving BandData::members") {
        // PersonStorage clears band_ids when settlement_id is set, so the columns themselves
        // stay exclusive (CivicExclusivity guards future affiliation columns). The stale
        // members entry in the band is what breaks, and the validator must catch it.
        sim::SimEngine engine{cfg};
        const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{{5, 5}})};
        const sim::BandId band{Access::bands(engine).create_band(0u, {5, 5}, 0u, 0u)};
        const sim::SettlementId sid{
            Access::settlements(engine).create_settlement(0u, {5, 5}, 0u, 0u)};
        REQUIRE(Access::bands(engine).add_member(key, band, pid));
        REQUIRE(Access::people(engine).set_band(key, pid, band));
        REQUIRE(engine.validate_invariants().ok());

        REQUIRE(Access::settlements(engine).add_resident(key, sid, pid));
        REQUIRE(Access::people(engine).set_settlement(key, pid, sid));
        CHECK_FALSE(engine.people().band_ids()[0].is_valid());
        const sim::InvariantReport report{engine.validate_invariants()};
        CHECK(report.has(sim::InvariantKind::BandMembershipMismatch));
        CHECK_FALSE(report.has(sim::InvariantKind::CivicExclusivity));
    }

    SUBCASE("stored position outside the world (audit P1-11)") {
        // spawn_person now rejects {5, -3}, so write the bad position directly.
        sim::SimEngine engine{cfg};
        const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{{5, 0}})};
        REQUIRE(Access::people(engine).set_position(key, pid, sim::TileCoord{5, -3}));
        CHECK(engine.validate_invariants().has(sim::InvariantKind::PersonPositionOutOfBounds));
    }
}

TEST_CASE("B4 / P1-I: no fear spike over 0.40 on an already-interrupted agent (soak)") {
    // Attack hits are excluded: a predator bite lowers health and legitimately spikes fear.
    constexpr float MAX_UNPROVOKED_SPIKE{0.40f};
    sim::SimEngine engine{soak_config(sim::KnowledgePreset::BasicInstincts)};
    sim::populate_soak_scenario(engine, SOAK_SCENARIO);

    std::vector<sim::PersonId> ids{};
    std::vector<float> fear{};
    std::vector<float> health{};
    std::vector<bool> interrupted{};
    std::uint64_t violations{0u};
    while (engine.tick() < SOAK_TICKS) {
        const sim::PersonStorage& people{engine.people()};
        ids.assign(people.ids().begin(), people.ids().end());
        fear.assign(people.fear().begin(), people.fear().end());
        health.assign(people.health().begin(), people.health().end());
        interrupted.clear();
        for (const std::uint8_t flags : people.flags()) {
            interrupted.push_back(sim::has_flag(flags, sim::PersonFlag::ThreatInterrupted));
        }

        engine.step(1u);

        for (std::size_t k{0u}; k < ids.size(); ++k) {
            const auto idx{engine.people().dense_index(ids[k])};
            if (!interrupted[k] || !idx.has_value() ||
                engine.people().health()[*idx] < health[k]) {
                continue;
            }
            if (engine.people().fear()[*idx] - fear[k] > MAX_UNPROVOKED_SPIKE) {
                ++violations;
            }
        }
    }
    CHECK(violations == 0u);
}

namespace {

[[nodiscard]] sim::SimConfig command_config() {
    sim::SimConfig cfg{};
    cfg.seed = 21u;
    cfg.world_width_tiles = 96;
    cfg.world_height_tiles = 96;
    return cfg;
}

/// One of every Director command, aimed at people and tiles that exist at tick 10.
void enqueue_director_commands(sim::SimEngine& engine) {
    REQUIRE(engine.people().size() >= 2u);
    const sim::PersonId first{engine.people().ids()[0]};
    const sim::PersonId second{engine.people().ids()[1]};
    const sim::TileCoord pos{engine.people().positions()[0]};
    engine.enqueue(sim::SpawnPerson{sim::PersonSpawnDesc{pos}});
    engine.enqueue(sim::SpawnBatch{40u, pos, 0u, sim::SpawnLayout::Cluster});
    engine.enqueue(sim::SpawnBatch{60u, pos, 40u, sim::SpawnLayout::Scatter});
    engine.enqueue(sim::SpawnWildlife{sim::WildlifeSpawnDesc{pos, sim::WildlifeKind::Predator}});
    engine.enqueue(sim::PaintBiome{sim::TileCoord{pos.x + 1, pos.y}, sim::BiomeType::River});
    engine.enqueue(sim::AdjustStress{first, sim::DIRECTOR_STRESS_SPIKE});
    engine.enqueue(sim::Threaten{second, pos});
}

} // namespace

TEST_CASE("B11 / P1-O: a command's effect depends on its tick, not on when it was enqueued") {
    const sim::SimConfig cfg{command_config()};
    sim::SimEngine early{cfg};
    sim::SimEngine late{cfg};
    sim::populate_soak_scenario(early, sim::SoakScenario{30u, 20u, 4u});
    sim::populate_soak_scenario(late, sim::SoakScenario{30u, 20u, 4u});

    // Both enqueue at tick 10 and end at tick 50, stepping in different chunks: the client
    // steps however many ticks each frame's wall-clock dt allows.
    early.step(10u);
    enqueue_director_commands(early);
    early.step(40u);

    late.step(3u);
    late.step(7u);
    enqueue_director_commands(late);
    late.step(1u);
    late.step(39u);

    CHECK(early.state_hash() == late.state_hash());
    sim_test::check_invariants(early);
    REQUIRE(early.command_log().size() == 7u);
    for (const sim::CommandRecord& record : early.command_log()) {
        CHECK(record.tick == 10u);
    }
    CHECK(early.command_log()[0].spawned_people == 1u);
    CHECK(early.command_log()[1].spawned_people > 0u);
    CHECK(early.command_log()[1].spawned_people <= 40u);
    CHECK(early.command_log()[2].spawned_people == 60u);
}

TEST_CASE("B11: enqueued commands apply at the next tick boundary, flushed or stepped") {
    const sim::SimConfig cfg{command_config()};
    sim::SimEngine stepped{cfg};
    sim::SimEngine flushed{cfg};
    sim::populate_soak_scenario(stepped, sim::SoakScenario{30u, 20u, 4u});
    sim::populate_soak_scenario(flushed, sim::SoakScenario{30u, 20u, 4u});
    stepped.step(10u);
    flushed.step(10u);

    const std::uint64_t before{stepped.state_hash()};
    enqueue_director_commands(stepped);
    CHECK(stepped.state_hash() == before);
    CHECK(stepped.command_log().empty());

    // A paused client flushes between ticks; that is the same boundary step() applies at.
    enqueue_director_commands(flushed);
    flushed.apply_pending_commands();
    CHECK(flushed.state_hash() != before);
    stepped.step(5u);
    flushed.step(5u);
    CHECK(stepped.state_hash() == flushed.state_hash());
}

TEST_CASE("B11: stale and out-of-world commands are recorded and change nothing") {
    sim::SimEngine engine{command_config()};
    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{{5, 5}})};
    REQUIRE(engine.despawn_person(pid));
    const std::uint64_t before{engine.state_hash()};
    engine.enqueue(sim::AdjustStress{pid, 0.5f});
    engine.enqueue(sim::Threaten{pid, sim::TileCoord{5, 5}});
    engine.enqueue(sim::PaintBiome{sim::TileCoord{-4, 5}, sim::BiomeType::River});
    engine.enqueue(sim::SpawnPerson{sim::PersonSpawnDesc{{5, 500}}});
    engine.apply_pending_commands();
    CHECK(engine.state_hash() == before);
    REQUIRE(engine.command_log().size() == 4u);
    CHECK_FALSE(engine.command_log()[3].first_spawned_person.is_valid());
}

TEST_CASE("B11: a 100k SpawnBatch never draws from spawn_person's stream") {
    sim::SimEngine engine{sim::SimConfig{}};
    const std::uint64_t serial_before{sim::StorageTestAccess::spawn_serial(engine)};
    engine.enqueue(sim::SpawnBatch{100'000u, sim::TileCoord{0, 0}, 0u, sim::SpawnLayout::Scatter});
    engine.enqueue(sim::SpawnPerson{sim::PersonSpawnDesc{{10, 10}}});
    engine.apply_pending_commands();
    CHECK(engine.people().size() == 100'001u);
    CHECK(engine.command_log()[0].spawned_people == 100'000u);
    CHECK(sim::StorageTestAccess::spawn_serial(engine) == serial_before);
    sim_test::check_invariants(engine);
}

namespace {

// Audit B14 / P2-J: per-id outcomes must not depend on dense array order. Both engines spawn
// the same 2N entities; then A despawns the first N in ascending order and B in descending
// order. Swap-and-pop leaves the same N survivors, with the same handles, in a different dense
// order. The survivors are far apart, so nothing they do can affect each other.
constexpr std::uint32_t ISOLATED_COUNT{9u};
constexpr std::int32_t ISOLATED_SPACING{80};

[[nodiscard]] sim::TileCoord isolated_tile(std::uint32_t i, std::int32_t offset) {
    return sim::TileCoord{offset + (static_cast<std::int32_t>(i % 3u) * ISOLATED_SPACING),
                          offset + (static_cast<std::int32_t>(i / 3u) * ISOLATED_SPACING)};
}

template <typename Id, typename Spawn, typename Despawn>
[[nodiscard]] std::vector<Id> spawn_then_thin(Spawn&& spawn, Despawn&& despawn, bool ascending) {
    std::vector<Id> doomed{};
    for (std::uint32_t i{0u}; i < ISOLATED_COUNT; ++i) {
        doomed.push_back(spawn(sim::TileCoord{3 + static_cast<std::int32_t>(i), 3}));
    }
    std::vector<Id> kept{};
    for (std::uint32_t i{0u}; i < ISOLATED_COUNT; ++i) {
        kept.push_back(spawn(isolated_tile(i, 20)));
    }
    for (std::uint32_t k{0u}; k < ISOLATED_COUNT; ++k) {
        REQUIRE(despawn(doomed[ascending ? k : ISOLATED_COUNT - 1u - k]));
    }
    return kept;
}

} // namespace

TEST_CASE("B14: people's outcomes are keyed on their id, not their dense slot") {
    sim::SimConfig cfg{};
    cfg.seed = 1414u;
    sim::SimEngine ascending{cfg};
    sim::SimEngine descending{cfg};

    auto spawn_into{[](sim::SimEngine& engine) {
        return [&engine](sim::TileCoord tile) {
            return engine.spawn_person(sim::PersonSpawnDesc{
                tile, sim::CognitiveType::ENFP, sim::BiologicalSex::Female, 30.0f, 0.0f});
        };
    }};
    auto despawn_from{[](sim::SimEngine& engine) {
        return [&engine](sim::PersonId pid) { return engine.despawn_person(pid); };
    }};
    const std::vector<sim::PersonId> ids_a{spawn_then_thin<sim::PersonId>(
        spawn_into(ascending), despawn_from(ascending), true)};
    const std::vector<sim::PersonId> ids_b{spawn_then_thin<sim::PersonId>(
        spawn_into(descending), despawn_from(descending), false)};
    REQUIRE(ids_a == ids_b);

    bool order_differs{false};
    for (std::size_t i{0u}; i < ids_a.size(); ++i) {
        order_differs = order_differs || ascending.people().ids()[i] != descending.people().ids()[i];
    }
    REQUIRE(order_differs);

    for (std::uint32_t t{0u}; t < 30u; ++t) {
        ascending.step(1u);
        descending.step(1u);
        for (const sim::PersonId pid : ids_a) {
            const auto ia{ascending.people().dense_index(pid)};
            const auto ib{descending.people().dense_index(pid)};
            REQUIRE(ia.has_value() == ib.has_value());
            if (!ia.has_value()) {
                continue;
            }
            CHECK(ascending.people().positions()[*ia] == descending.people().positions()[*ib]);
            CHECK(ascending.people().current_actions()[*ia] ==
                  descending.people().current_actions()[*ib]);
            CHECK(ascending.people().health()[*ia] == descending.people().health()[*ib]);
            // Experiment picks a domain; on the parent commit the pick rotated by dense index.
            const sim::KnowledgeMap& ka{ascending.people().knowledge()[*ia]};
            const sim::KnowledgeMap& kb{descending.people().knowledge()[*ib]};
            for (std::size_t d{0u}; d < sim::KNOWLEDGE_DOMAIN_COUNT; ++d) {
                const auto domain{static_cast<sim::KnowledgeDomain>(d)};
                CHECK(ka.xp(domain) == kb.xp(domain));
            }
        }
    }
}

TEST_CASE("B14: animals' wander is keyed on their id, not their dense slot") {
    sim::SimConfig cfg{};
    cfg.seed = 1415u;
    sim::SimEngine ascending{cfg};
    sim::SimEngine descending{cfg};

    auto spawn_into{[](sim::SimEngine& engine) {
        return [&engine](sim::TileCoord tile) {
            return engine.spawn_wildlife(
                sim::WildlifeSpawnDesc{tile, sim::WildlifeKind::Prey, 1.0f, 0.1f});
        };
    }};
    auto despawn_from{[](sim::SimEngine& engine) {
        return [&engine](sim::WildlifeId wid) { return engine.despawn_wildlife(wid); };
    }};
    const std::vector<sim::WildlifeId> ids_a{spawn_then_thin<sim::WildlifeId>(
        spawn_into(ascending), despawn_from(ascending), true)};
    const std::vector<sim::WildlifeId> ids_b{spawn_then_thin<sim::WildlifeId>(
        spawn_into(descending), despawn_from(descending), false)};
    REQUIRE(ids_a == ids_b);

    bool order_differs{false};
    for (std::size_t i{0u}; i < ids_a.size(); ++i) {
        order_differs =
            order_differs || ascending.wildlife().ids()[i] != descending.wildlife().ids()[i];
    }
    REQUIRE(order_differs);

    std::uint32_t moves{0u};
    for (std::uint32_t t{0u}; t < 30u; ++t) {
        ascending.step(1u);
        descending.step(1u);
        for (std::uint32_t k{0u}; k < ISOLATED_COUNT; ++k) {
            const sim::WildlifeId wid{ids_a[k]};
            const auto ia{ascending.wildlife().dense_index(wid)};
            const auto ib{descending.wildlife().dense_index(wid)};
            REQUIRE(ia.has_value() == ib.has_value());
            if (!ia.has_value()) {
                continue;
            }
            const sim::TileCoord pos{ascending.wildlife().positions()[*ia]};
            CHECK(pos == descending.wildlife().positions()[*ib]);
            moves += pos == isolated_tile(k, 20) ? 0u : 1u;
        }
    }
    CHECK(moves > 0u); // the animals did wander, so the check above compared something
}
