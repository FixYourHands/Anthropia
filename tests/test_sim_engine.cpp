#include <doctest/doctest.h>

#include "engine_test_support.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/sim_scenario.hpp"

#include <cstddef>
#include <cstdint>

TEST_CASE("SimEngine completes 1000 empty ticks with zero crashes") {
    sim::SimEngine engine{sim::SimConfig{42u, 256, 256, false, 0.25f}};
    engine.step(1000u);
    sim_test::check_invariants(engine);

    CHECK(engine.tick() == 1000u);
    CHECK(engine.people().empty());
    CHECK(engine.chunk_grid().total_occupants() == 0u);
}

TEST_CASE("SimEngine is deterministic across identical seeds and keeps ChunkGrid synchronized") {
    const sim::SimConfig cfg{2026u, 256, 256, false, 0.25f};
    sim::SimEngine engine_a{cfg};
    sim::SimEngine engine_b{cfg};

    for (std::size_t i{0}; i < 30; ++i) {
        const sim::PersonSpawnDesc desc{
            sim::TileCoord{static_cast<std::int32_t>(i * 7), static_cast<std::int32_t>(i * 5)},
            static_cast<sim::CognitiveType>(i % sim::COGNITIVE_TYPE_COUNT),
            (i % 2u == 0u) ? sim::BiologicalSex::Female : sim::BiologicalSex::Male,
            20.0f,
            sim::PersonStorage::DEFAULT_TRAIT_JITTER
        };
        const sim::PersonId a_id{engine_a.spawn_person(desc)};
        const sim::PersonId b_id{engine_b.spawn_person(desc)};
        CHECK(a_id == b_id);
    }

    engine_a.step(200u);
    sim_test::check_invariants(engine_a);
    engine_b.step(200u);
    sim_test::check_invariants(engine_b);
    CHECK(engine_a.state_hash() == engine_b.state_hash());

    CHECK(engine_a.people().size() == 30u);
    CHECK(engine_a.chunk_grid().total_occupants() == 30u);

    // Bitwise, not approximate: the same seed must give the same floats (audit P4-F).
    for (std::size_t i{0}; i < 30u; ++i) {
        CHECK(engine_a.people().current_actions()[i] == engine_b.people().current_actions()[i]);
        CHECK(engine_a.people().hunger()[i] == engine_b.people().hunger()[i]);
        CHECK(engine_a.people().thirst()[i] == engine_b.people().thirst()[i]);
    }

    const sim::PersonId first{engine_a.people().ids()[0]};
    CHECK(engine_a.move_person(first, sim::TileCoord{200, 200}));
    CHECK(engine_a.people().positions()[*engine_a.people().dense_index(first)] ==
          sim::TileCoord{200, 200});
    CHECK(engine_a.despawn_person(first));
    CHECK(engine_a.people().size() == 29u);
    CHECK(engine_a.chunk_grid().total_occupants() == 29u);
    sim_test::check_invariants(engine_a);
}

TEST_CASE("Phase 1 living loop: 30 humans forage, drink, move, and survive 400 ticks") {
    sim::SimEngine engine{sim::SimConfig{777u, 64, 64, false, 0.25f}};
    for (std::int32_t y{0}; y < 64; ++y) {
        for (std::int32_t x{0}; x < 64; ++x) {
            (void)engine.world_mut().set_biome(
                sim::TileCoord{x, y}, (x == 32) ? sim::BiomeType::River : sim::BiomeType::Forest);
        }
    }

    std::vector<sim::TileCoord> initial_positions{};
    initial_positions.reserve(30u);
    for (std::size_t i{0}; i < 30u; ++i) {
        const sim::TileCoord start{
            static_cast<std::int32_t>(18 + (i % 6u) * 4u),
            static_cast<std::int32_t>(18 + (i / 6u) * 5u)
        };
        initial_positions.push_back(start);
        (void)engine.spawn_person(sim::PersonSpawnDesc{
            start,
            static_cast<sim::CognitiveType>(i % sim::COGNITIVE_TYPE_COUNT),
            (i % 2u == 0u) ? sim::BiologicalSex::Female : sim::BiologicalSex::Male,
            22.0f,
            sim::PersonStorage::DEFAULT_TRAIT_JITTER
        });
    }

    engine.step(400u);
    sim_test::check_invariants(engine);

    REQUIRE(engine.people().size() == 30u);
    CHECK(engine.chunk_grid().total_occupants() == 30u);

    std::size_t moved_count{0u};
    for (std::size_t i{0}; i < 30u; ++i) {
        CHECK(engine.people().health()[i] > 0.5f);
        CHECK(engine.people().hunger()[i] < 0.99f);
        CHECK(engine.people().thirst()[i] < 0.99f);
        if (engine.people().positions()[i] != initial_positions[i]) {
            ++moved_count;
        }
    }
    CHECK(moved_count > 10u);
}

TEST_CASE("Phase 1 mortality: starved and dehydrated agents die and despawn cleanly") {
    sim::SimEngine barren{sim::SimConfig{888u, 32, 32, false, 0.25f}};
    for (std::int32_t y{0}; y < 32; ++y) {
        for (std::int32_t x{0}; x < 32; ++x) {
            (void)barren.world_mut().set_biome(sim::TileCoord{x, y}, sim::BiomeType::Desert);
        }
    }

    for (std::size_t i{0}; i < 5u; ++i) {
        (void)barren.spawn_person(sim::PersonSpawnDesc{
            sim::TileCoord{10 + static_cast<std::int32_t>(i), 16},
            sim::CognitiveType::ISTJ,
            sim::BiologicalSex::Male,
            25.0f,
            0.0f
        });
    }

    barren.step(600u);
    sim_test::check_invariants(barren);

    CHECK(barren.people().empty());
    CHECK(barren.chunk_grid().total_occupants() == 0u);
}

TEST_CASE("Phase 1 predator threat interrupts action lock and drives divergent responses") {
    sim::SimEngine engine{sim::SimConfig{999u, 64, 64, false, 0.25f}};
    for (std::int32_t y{0}; y < 64; ++y) {
        for (std::int32_t x{0}; x < 64; ++x) {
            (void)engine.world_mut().set_biome(sim::TileCoord{x, y}, sim::BiomeType::Grassland);
        }
    }

    const sim::PersonId brave{engine.spawn_person(sim::PersonSpawnDesc{
        sim::TileCoord{30, 30}, sim::CognitiveType::ESTJ, sim::BiologicalSex::Male, 25.0f, 0.0f})};
    const sim::PersonId fearful{engine.spawn_person(sim::PersonSpawnDesc{
        sim::TileCoord{31, 30}, sim::CognitiveType::ISFJ, sim::BiologicalSex::Female, 25.0f, 0.0f})};

    REQUIRE(engine.people_mut().set_trait(brave, sim::TraitId::Boldness, 0.9f));
    REQUIRE(engine.people_mut().set_trait(brave, sim::TraitId::Aggression, 0.8f));
    REQUIRE(engine.people_mut().set_trait(brave, sim::TraitId::Altruism, 0.6f));
    REQUIRE(engine.people_mut().set_action(brave, sim::ActionId::Build, 24u));

    REQUIRE(engine.people_mut().set_trait(fearful, sim::TraitId::Boldness, -0.9f));
    REQUIRE(engine.people_mut().set_trait(fearful, sim::TraitId::Paranoia, 0.85f));
    REQUIRE(engine.people_mut().set_fear(fearful, 0.40f));
    REQUIRE(engine.people_mut().set_action(fearful, sim::ActionId::Build, 24u));

    const sim::WildlifeId wolf{engine.spawn_wildlife(sim::WildlifeSpawnDesc{
        sim::TileCoord{34, 30}, sim::WildlifeKind::Predator, 0.5f, 0.9f})};
    REQUIRE(engine.wildlife().size() == 1u);
    REQUIRE(engine.wildlife_grid().total_occupants() == 1u);

    engine.step(1u);
    sim_test::check_invariants(engine);

    const std::size_t brave_idx{*engine.people().dense_index(brave)};
    const std::size_t fearful_idx{*engine.people().dense_index(fearful)};

    CHECK(sim::has_flag(engine.people().flags()[brave_idx], sim::PersonFlag::ThreatInterrupted));
    CHECK(sim::has_flag(engine.people().flags()[fearful_idx], sim::PersonFlag::ThreatInterrupted));
    CHECK(engine.people().memories()[fearful_idx].has_kind(sim::MemoryKind::ThreatSeen));
    CHECK(engine.people().fear()[fearful_idx] > engine.people().stress()[fearful_idx]);

    CHECK(engine.people().current_actions()[fearful_idx] == sim::ActionId::Flee);
    CHECK(engine.people().current_actions()[brave_idx] != sim::ActionId::Flee);
    CHECK(engine.people().positions()[fearful_idx].x < 31);

    // On this seed the brave man kills the wounded wolf within 3 ticks. The outcome is fixed, so
    // the leak check always runs instead of only when the wolf happens to die (audit P4-F).
    engine.step(20u);
    sim_test::check_invariants(engine);
    CHECK_FALSE(engine.wildlife().is_alive(wolf));
    CHECK(engine.wildlife().empty());
    CHECK(engine.wildlife_grid().total_occupants() == 0u);
    CHECK(engine.people().size() == 2u);
}

TEST_CASE("Phase 2 multi-tick loop: Bands form, couples pair & reproduce deterministically") {
    const sim::SimConfig cfg{1234u, 64, 64, false, 0.25f};
    sim::SimEngine engine_a{cfg};
    sim::SimEngine engine_b{cfg};

    auto paint_habitable{[](sim::SimEngine& eng) {
        for (std::int32_t y{0}; y < 64; ++y) {
            for (std::int32_t x{0}; x < 64; ++x) {
                (void)eng.world_mut().set_biome(
                    sim::TileCoord{x, y},
                    (x == 32) ? sim::BiomeType::River : sim::BiomeType::Forest);
            }
        }
    }};
    paint_habitable(engine_a);
    paint_habitable(engine_b);

    for (std::size_t i{0u}; i < 16u; ++i) {
        const sim::PersonSpawnDesc desc{
            sim::TileCoord{26 + static_cast<std::int32_t>(i % 4u),
                           26 + static_cast<std::int32_t>(i / 4u)},
            static_cast<sim::CognitiveType>(i % sim::COGNITIVE_TYPE_COUNT),
            (i % 2u == 0u) ? sim::BiologicalSex::Female : sim::BiologicalSex::Male,
            22.0f,
            sim::PersonStorage::DEFAULT_TRAIT_JITTER
        };
        const sim::PersonId a{engine_a.spawn_person(desc)};
        const sim::PersonId b{engine_b.spawn_person(desc)};
        CHECK(a == b);
    }

    // Pre-seed friendly social familiarity so some adults pair early and reproduce. B16b's
    // ungated Forage leaves less time to socialize: the first birth on this seed is at tick 973.
    for (std::size_t i{0u}; i + 1u < 16u; i += 2u) {
        engine_a.social_graph_mut().adjust_mutual(engine_a.people().ids()[i],
                                                  engine_a.people().ids()[i + 1u], 0.45f, 0.30f,
                                                  0.0f, 0.20f, 0u);
        engine_b.social_graph_mut().adjust_mutual(engine_b.people().ids()[i],
                                                  engine_b.people().ids()[i + 1u], 0.45f, 0.30f,
                                                  0.0f, 0.20f, 0u);
    }

    engine_a.step(1000u);
    sim_test::check_invariants(engine_a);
    engine_b.step(1000u);
    sim_test::check_invariants(engine_b);
    CHECK(engine_a.state_hash() == engine_b.state_hash());

    CHECK(engine_a.people().size() == engine_b.people().size());
    CHECK(engine_a.people().size() > 16u);
    CHECK((engine_a.bands().size() + engine_a.settlements().size()) >= 1u);
    CHECK(engine_a.bands().size() == engine_b.bands().size());
    CHECK(engine_a.settlements().size() == engine_b.settlements().size());
    CHECK(engine_a.chunk_grid().total_occupants() == engine_a.people().size());
}

TEST_CASE("Phase 3A: Band founds Tier 2 Settlement, migrates residency, builds, farms, and cleans up") {
    const sim::SimConfig cfg{3030u, 64, 64, false, 0.25f};
    sim::SimEngine engine_a{cfg};
    sim::SimEngine engine_b{cfg};

    auto setup_valley{[](sim::SimEngine& eng) {
        for (std::int32_t y{0}; y < 64; ++y) {
            for (std::int32_t x{0}; x < 64; ++x) {
                const sim::TileCoord tile{x, y};
                if (x == 32) {
                    (void)eng.world_mut().set_biome(tile, sim::BiomeType::River);
                    (void)eng.world_mut().set_mineral(tile, sim::ResourceKind::Clay);
                } else if (x < 24) {
                    (void)eng.world_mut().set_biome(tile, sim::BiomeType::Forest);
                } else {
                    (void)eng.world_mut().set_biome(tile, sim::BiomeType::Grassland);
                }
            }
        }
        (void)eng.world_mut().set_mineral(sim::TileCoord{27, 29}, sim::ResourceKind::Stone);
        (void)eng.world_mut().set_mineral(sim::TileCoord{28, 29}, sim::ResourceKind::Flint);

        for (std::size_t i{0u}; i < 8u; ++i) {
            const sim::PersonId pid{eng.spawn_person(sim::PersonSpawnDesc{
                sim::TileCoord{28 + static_cast<std::int32_t>(i % 3u),
                               28 + static_cast<std::int32_t>(i / 3u)},
                static_cast<sim::CognitiveType>(i % sim::COGNITIVE_TYPE_COUNT),
                (i % 2u == 0u) ? sim::BiologicalSex::Female : sim::BiologicalSex::Male,
                24.0f,
                0.05f,
                sim::NameTable::RULE_TWO_PART_TOPONYMIC
            })};
            if (i < 3u) {
                (void)eng.people_mut().add_knowledge_xp(pid, sim::KnowledgeDomain::Agriculture, 15.0f);
                (void)eng.people_mut().add_knowledge_xp(
                    pid, sim::KnowledgeDomain::PrimitiveConstruction, 15.0f);
            }
        }
    }};

    setup_valley(engine_a);
    setup_valley(engine_b);

    // Step 12 ticks: Band forms on tick 4 and founds a Tier 2 Settlement cleanly.
    engine_a.step(12u);
    sim_test::check_invariants(engine_a);
    engine_b.step(12u);
    sim_test::check_invariants(engine_b);
    CHECK(engine_a.state_hash() == engine_b.state_hash());

    REQUIRE(engine_a.settlements().size() == 1u);
    REQUIRE(engine_b.settlements().size() == 1u);
    CHECK(engine_a.bands().empty());

    const sim::SettlementData& s_a{engine_a.settlements().settlements()[0]};
    const sim::SettlementData& s_b{engine_b.settlements().settlements()[0]};
    CHECK(engine_a.name_table().resolve(s_a.name_id) ==
          engine_b.name_table().resolve(s_b.name_id));
    CHECK_FALSE(engine_a.name_table().resolve(s_a.name_id).empty());
    CHECK(s_a.residents.size() == 8u);
    CHECK(s_a.leader_id.is_valid());
    CHECK(engine_a.world().settlement_owner(s_a.center_pos) == s_a.id);
    CHECK(engine_a.world().tile_structure(s_a.center_pos) == sim::StructureKind::Hearth);

    for (std::size_t i{0u}; i < engine_a.people().size(); ++i) {
        CHECK_FALSE(engine_a.people().band_ids()[i].is_valid());
        CHECK(engine_a.people().settlement_ids()[i] == s_a.id);
    }

    // Step further so residents gather materials, construct buildings/crops, and farm.
    engine_a.step(240u);
    sim_test::check_invariants(engine_a);
    const sim::SettlementData* s_after{engine_a.settlements().try_get(s_a.id)};
    REQUIRE(s_after != nullptr);
    const float total_materials{s_after->stockpile.timber + s_after->stockpile.stone +
                                s_after->stockpile.flint + s_after->stockpile.clay};
    CHECK((total_materials > 0.0f || s_after->structures.size() > 1u));

    // Despawning all residents cleans up SettlementStorage and WorldGrid territory.
    std::vector<sim::PersonId> all_ids{engine_a.people().ids().begin(), engine_a.people().ids().end()};
    for (const sim::PersonId pid : all_ids) {
        CHECK(engine_a.despawn_person(pid));
    }
    CHECK(engine_a.settlements().empty());
    CHECK(engine_a.world().is_territory_clear(s_a.center_pos, 6));
    sim_test::check_invariants(engine_a);
}

namespace {

[[nodiscard]] sim::SimEngine make_grassland_engine(std::uint64_t seed) {
    sim::SimEngine engine{sim::SimConfig{seed, 64, 64, false, 0.25f}};
    for (std::int32_t y{0}; y < 64; ++y) {
        for (std::int32_t x{0}; x < 64; ++x) {
            (void)engine.world_mut().set_biome(sim::TileCoord{x, y}, sim::BiomeType::Grassland);
        }
    }
    return engine;
}

} // namespace

TEST_CASE("B4 / P1-H: a person who died earlier in the tick is not a live neighbor") {
    sim::SimEngine engine{make_grassland_engine(4101u)};
    const sim::PersonId a{engine.spawn_person(sim::PersonSpawnDesc{
        {30, 30}, sim::CognitiveType::ENFJ, sim::BiologicalSex::Female, 25.0f, 0.0f})};
    const sim::PersonId b{engine.spawn_person(sim::PersonSpawnDesc{
        {31, 30}, sim::CognitiveType::ISTJ, sim::BiologicalSex::Male, 25.0f, 0.0f})};
    engine.social_graph_mut().adjust_mutual(a, b, 0.9f, 0.9f, 0.0f, 0.5f, 0u);
    REQUIRE(engine.people_mut().set_social_need(a, 1.0f));
    REQUIRE(engine.people_mut().set_health(b, 0.0f));

    engine.step(1u);
    sim_test::check_invariants(engine);

    CHECK_FALSE(engine.people().is_alive(b));
    const auto a_idx{engine.people().dense_index(a)};
    REQUIRE(a_idx.has_value());
    CHECK(engine.people().grief()[*a_idx] == 0.0f);
    const sim::KinshipRecord* kin{engine.social_graph().kinship(a)};
    CHECK((kin == nullptr || kin->partner != b));
}

TEST_CASE("B4 / P1-I: an interrupted agent re-locked into a non-threat action is not re-spiked") {
    sim::SimEngine engine{make_grassland_engine(4102u)};
    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{
        {30, 30}, sim::CognitiveType::ISTJ, sim::BiologicalSex::Male, 25.0f, 0.0f})};
    (void)engine.spawn_wildlife(
        sim::WildlifeSpawnDesc{{35, 30}, sim::WildlifeKind::Predator, 0.5f, 0.9f});

    REQUIRE(engine.people_mut().apply_threat_interrupt(pid, 0.0f, 0.0f, {35, 30}, 0u));
    REQUIRE(engine.people_mut().set_action(pid, sim::ActionId::Drink, 10u));
    const std::size_t idx{*engine.people().dense_index(pid)};
    const float fear_before{engine.people().fear()[idx]};
    const float stress_before{engine.people().stress()[idx]};

    engine.step(1u);
    sim_test::check_invariants(engine);

    const std::size_t after{*engine.people().dense_index(pid)};
    CHECK(engine.people().fear()[after] - fear_before < 0.1f);
    CHECK(engine.people().stress()[after] - stress_before < 0.05f);
    CHECK(sim::has_flag(engine.people().flags()[after], sim::PersonFlag::ThreatInterrupted));
    // The lock is still broken so the agent re-plans under threat instead of drinking on.
    CHECK(engine.people().current_actions()[after] != sim::ActionId::Drink);
}

TEST_CASE("B4 / P1-I: threat sensing has hysteresis (set at <= 8, clear at > 10)") {
    SUBCASE("a predator at distance 9 keeps an existing interrupt") {
        sim::SimEngine engine{make_grassland_engine(4103u)};
        const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{
            {30, 30}, sim::CognitiveType::ISTJ, sim::BiologicalSex::Male, 25.0f, 0.0f})};
        // The predator chases one tile (10 -> 9) before people sense it.
        const sim::WildlifeId wolf{engine.spawn_wildlife(
            sim::WildlifeSpawnDesc{{40, 30}, sim::WildlifeKind::Predator, 0.5f, 0.9f})};
        REQUIRE(engine.people_mut().apply_threat_interrupt(pid, 0.0f, 0.0f, {40, 30}, 0u));
        REQUIRE(engine.people_mut().set_action(pid, sim::ActionId::Rest, 10u));

        engine.step(1u);

        const auto w_idx{engine.wildlife().dense_index(wolf)};
        REQUIRE(w_idx.has_value());
        REQUIRE(engine.world().chebyshev_distance(engine.wildlife().positions()[*w_idx],
                                                  sim::TileCoord{30, 30}) == 9);
        const std::size_t idx{*engine.people().dense_index(pid)};
        CHECK(sim::has_flag(engine.people().flags()[idx], sim::PersonFlag::ThreatInterrupted));
    }

    SUBCASE("a predator at distance 9 does not start a new interrupt") {
        sim::SimEngine engine{make_grassland_engine(4104u)};
        const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{
            {30, 30}, sim::CognitiveType::ISTJ, sim::BiologicalSex::Male, 25.0f, 0.0f})};
        (void)engine.spawn_wildlife(
            sim::WildlifeSpawnDesc{{40, 30}, sim::WildlifeKind::Predator, 0.5f, 0.9f});

        engine.step(1u);

        const std::size_t idx{*engine.people().dense_index(pid)};
        CHECK_FALSE(
            sim::has_flag(engine.people().flags()[idx], sim::PersonFlag::ThreatInterrupted));
    }

    SUBCASE("a predator beyond distance 10 clears the interrupt") {
        sim::SimEngine engine{make_grassland_engine(4105u)};
        const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{
            {30, 30}, sim::CognitiveType::ISTJ, sim::BiologicalSex::Male, 25.0f, 0.0f})};
        (void)engine.spawn_wildlife(
            sim::WildlifeSpawnDesc{{43, 30}, sim::WildlifeKind::Predator, 0.5f, 0.9f});
        REQUIRE(engine.people_mut().apply_threat_interrupt(pid, 0.0f, 0.0f, {43, 30}, 0u));

        engine.step(1u);

        const std::size_t idx{*engine.people().dense_index(pid)};
        CHECK_FALSE(
            sim::has_flag(engine.people().flags()[idx], sim::PersonFlag::ThreatInterrupted));
    }
}

TEST_CASE("B4 / P1-I: SeekShelter counts as a threat response") {
    sim::SimEngine engine{make_grassland_engine(4106u)};
    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{
        {30, 30}, sim::CognitiveType::ISFJ, sim::BiologicalSex::Female, 25.0f, 0.0f})};
    (void)engine.spawn_wildlife(
        sim::WildlifeSpawnDesc{{35, 30}, sim::WildlifeKind::Predator, 0.5f, 0.9f});
    REQUIRE(engine.people_mut().apply_threat_interrupt(pid, 0.0f, 0.0f, {35, 30}, 0u));
    REQUIRE(engine.people_mut().set_action(pid, sim::ActionId::SeekShelter, 12u));

    engine.step(1u);

    const std::size_t idx{*engine.people().dense_index(pid)};
    CHECK(engine.people().current_actions()[idx] == sim::ActionId::SeekShelter);
    CHECK(engine.people().action_lock_ticks()[idx] == 11u);
}

namespace {

struct TileRect {
    sim::TileCoord lo{};
    sim::TileCoord hi{};

    [[nodiscard]] bool contains(sim::TileCoord t) const noexcept {
        return t.x >= lo.x && t.x <= hi.x && t.y >= lo.y && t.y <= hi.y;
    }
};

/// Paints the whole map River (water everywhere, no flora) except `forest`, which becomes
/// Forest. Painting River first would zero the generated flora, so the patch is skipped.
[[nodiscard]] sim::SimEngine make_river_engine(std::uint64_t seed, std::int32_t size,
                                               TileRect forest = {{-1, -1}, {-1, -1}}) {
    sim::SimEngine engine{sim::SimConfig{seed, size, size, false, 0.25f}};
    for (std::int32_t y{0}; y < size; ++y) {
        for (std::int32_t x{0}; x < size; ++x) {
            const sim::TileCoord t{x, y};
            (void)engine.world_mut().set_biome(
                t, forest.contains(t) ? sim::BiomeType::Forest : sim::BiomeType::River);
        }
    }
    return engine;
}

/// Counts the tiles in a rectangle that carry harvestable flora.
[[nodiscard]] std::size_t edible_tiles(const sim::SimEngine& engine, TileRect rect) {
    std::size_t edible{0u};
    for (std::int32_t y{rect.lo.y}; y <= rect.hi.y; ++y) {
        for (std::int32_t x{rect.lo.x}; x <= rect.hi.x; ++x) {
            if (engine.world().flora(sim::TileCoord{x, y}) >=
                sim::WorldGrid::MIN_HARVESTABLE_FLORA) {
                ++edible;
            }
        }
    }
    return edible;
}

void paint_ocean_rect(sim::SimEngine& engine, sim::TileCoord lo, sim::TileCoord hi) {
    for (std::int32_t y{lo.y}; y <= hi.y; ++y) {
        for (std::int32_t x{lo.x}; x <= hi.x; ++x) {
            (void)engine.world_mut().set_biome(sim::TileCoord{x, y}, sim::BiomeType::Ocean);
        }
    }
}

} // namespace

TEST_CASE("B5 / P1-J: a hungry agent next to water but far from food does not starve in place") {
    // All River: water everywhere, no flora anywhere. The old scorer gave Migrate 0.02 because
    // water was nearby, so a lonely agent "socialized" on the spot until it starved.
    sim::SimEngine engine{make_river_engine(5101u, 64)};
    const sim::TileCoord start{30, 32};
    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{
        start, sim::CognitiveType::ENFJ, sim::BiologicalSex::Female, 25.0f, 0.0f})};
    REQUIRE(engine.people_mut().set_hunger(pid, 0.8f));
    REQUIRE(engine.people_mut().set_social_need(pid, 0.9f));

    bool moved{false};
    bool socialized_alone{false};
    for (std::uint32_t t{0}; t < 300u && engine.people().is_alive(pid); ++t) {
        engine.step(1u);
        if (const auto idx{engine.people().dense_index(pid)}; idx.has_value()) {
            moved = moved || engine.people().positions()[*idx] != start;
            socialized_alone = socialized_alone ||
                               engine.people().current_actions()[*idx] == sim::ActionId::Socialize;
        }
    }
    sim_test::check_invariants(engine);
    CHECK(moved);
    CHECK_FALSE(socialized_alone);
}

TEST_CASE("B5 / P1-K: an agent walks around a U-shaped Ocean wall to reach food") {
    // The wall opens west; the agent starts inside the U and the only food is east of it.
    const TileRect food{{39, 31}, {41, 33}};
    sim::SimEngine engine{make_river_engine(5102u, 64, food)};
    REQUIRE(edible_tiles(engine, food) > 0u);
    paint_ocean_rect(engine, {34, 26}, {34, 38}); // base
    paint_ocean_rect(engine, {24, 26}, {34, 26}); // north arm
    paint_ocean_rect(engine, {24, 38}, {34, 38}); // south arm

    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{
        {30, 32}, sim::CognitiveType::ISTJ, sim::BiologicalSex::Male, 25.0f, 0.0f})};
    REQUIRE(engine.people_mut().set_hunger(pid, 0.55f));

    bool ate{false};
    float last_hunger{0.55f};
    for (std::uint32_t t{0}; t < 200u && engine.people().is_alive(pid); ++t) {
        engine.step(1u);
        if (const auto idx{engine.people().dense_index(pid)}; idx.has_value()) {
            const float hunger{engine.people().hunger()[*idx]};
            ate = ate || hunger < last_hunger;
            last_hunger = hunger;
        }
    }
    sim_test::check_invariants(engine);
    CHECK(engine.people().is_alive(pid));
    CHECK(ate);
}

TEST_CASE("B5 / Hunt with no prey retries the flora search at the wide radius") {
    const TileRect food{{98, 28}, {102, 32}};
    sim::SimEngine engine{make_river_engine(5103u, 128, food)};
    REQUIRE(edible_tiles(engine, food) > 0u);
    const sim::TileCoord start{60, 30};
    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{
        start, sim::CognitiveType::ISTP, sim::BiologicalSex::Male, 25.0f, 0.0f})};
    REQUIRE(engine.people_mut().set_action(pid, sim::ActionId::Hunt, 10u));

    engine.step(1u);

    const std::size_t idx{*engine.people().dense_index(pid)};
    CHECK(engine.people().positions()[idx].x == start.x + 1);
}

TEST_CASE("B5 / P1-K: an unreachable target drops the lock and records PathBlocked") {
    // Food on an island ringed by Ocean two tiles thick; water everywhere else.
    const TileRect island{{39, 31}, {41, 33}};
    sim::SimEngine engine{make_river_engine(5104u, 64, island)};
    REQUIRE(edible_tiles(engine, island) > 0u);
    for (std::int32_t y{29}; y <= 35; ++y) {
        for (std::int32_t x{37}; x <= 43; ++x) {
            if (!island.contains({x, y})) {
                (void)engine.world_mut().set_biome({x, y}, sim::BiomeType::Ocean);
            }
        }
    }
    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{
        {30, 32}, sim::CognitiveType::ISTJ, sim::BiologicalSex::Male, 25.0f, 0.0f})};
    REQUIRE(engine.people_mut().set_hunger(pid, 0.6f));
    REQUIRE(engine.people_mut().set_action(pid, sim::ActionId::Forage, 40u));

    bool blocked{false};
    for (std::uint32_t t{0}; t < 30u && !blocked; ++t) {
        engine.step(1u);
        const std::size_t idx{*engine.people().dense_index(pid)};
        const sim::MemoryEntry* newest{engine.people().memories()[idx].recent(0)};
        blocked = newest != nullptr && newest->kind == sim::MemoryKind::PathBlocked;
        if (blocked) {
            CHECK(island.contains(newest->location));
            // The 40-tick lock was dropped long before it ran out.
            CHECK(engine.people().action_lock_ticks()[idx] == 0u);
            CHECK(engine.people().detour_ticks()[idx] == 0u);
        }
    }
    CHECK(blocked);
    sim_test::check_invariants(engine);
}

TEST_CASE("B7b / P1-G: 1,000 people in one chunk cost at most K visits per neighbor scan") {
    sim::SimEngine engine{sim::SimConfig{7201u, 256, 256, false, 0.25f}};
    // Every tile of chunk (3, 3): one person each, mixed types so Socialize, Rally, ShareFood
    // and Teach all get chosen; unattached adults also run the band-join scan.
    std::size_t spawned{0u};
    for (std::int32_t y{96}; y < 128 && spawned < 1000u; ++y) {
        for (std::int32_t x{96}; x < 128 && spawned < 1000u; ++x) {
            const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{
                {x, y}, static_cast<sim::CognitiveType>(spawned % sim::COGNITIVE_TYPE_COUNT),
                (spawned % 2u == 0u) ? sim::BiologicalSex::Female : sim::BiologicalSex::Male,
                25.0f, sim::PersonStorage::DEFAULT_TRAIT_JITTER})};
            REQUIRE(pid.is_valid());
            ++spawned;
        }
    }
    REQUIRE(engine.chunk_grid().chunk_occupants(sim::ChunkCoord{3, 3}).size() == 1000u);
    engine.populate_wildlife(0u, 20u);

    engine.step(40u);
    sim_test::check_invariants(engine);

    const sim::NeighborScanStats& stats{engine.neighbor_scan_stats()};
    CHECK(stats.scans > 0u);
    CHECK(stats.max_visits_per_scan <= sim::SimEngine::NEIGHBOR_SCAN_CAP);
    CHECK(stats.visits <= stats.scans * sim::SimEngine::NEIGHBOR_SCAN_CAP);
    // Before B7b every scan copied and walked all ~1,000 ids in the block.
    MESSAGE("scans=" << stats.scans << " visits=" << stats.visits
                     << " max_per_scan=" << stats.max_visits_per_scan);
}

TEST_CASE("B18b / P2-S: WildlifeStorage keeps prey and predator counts without a scan") {
    sim::SimEngine engine{sim::SimConfig{99u, 128, 128, false, 0.25f}};
    engine.populate_wildlife(60u, 12u);
    const auto scan{[&engine](sim::WildlifeKind kind) {
        std::size_t n{0u};
        for (const sim::WildlifeKind k : engine.wildlife().kinds()) {
            n += k == kind ? 1u : 0u;
        }
        return n;
    }};
    REQUIRE(engine.wildlife().size() > 0u);
    CHECK(engine.wildlife().count(sim::WildlifeKind::Prey) == scan(sim::WildlifeKind::Prey));
    CHECK(engine.wildlife().count(sim::WildlifeKind::Predator) ==
          scan(sim::WildlifeKind::Predator));

    // Predation and starvation despawn animals; the counts follow every swap-and-pop.
    engine.step(600u);
    CHECK(engine.wildlife().count(sim::WildlifeKind::Prey) == scan(sim::WildlifeKind::Prey));
    CHECK(engine.wildlife().count(sim::WildlifeKind::Predator) ==
          scan(sim::WildlifeKind::Predator));
    CHECK(engine.wildlife().count(sim::WildlifeKind::Prey) +
              engine.wildlife().count(sim::WildlifeKind::Predator) ==
          engine.wildlife().size());
}

// --- Engine smoke tests for the configurations no other engine test covers (audit P4-E) ---

namespace {

constexpr std::uint64_t SMOKE_TICKS{300u};

/// Populates two engines built from cfg, steps both SMOKE_TICKS checking invariants along the
/// way, and checks that they end bitwise identical with people still alive.
void run_smoke(const sim::SimConfig& cfg, const sim::SoakScenario& scenario) {
    sim::SimEngine engine{cfg};
    sim::SimEngine twin{cfg};
    sim::populate_soak_scenario(engine, scenario);
    sim::populate_soak_scenario(twin, scenario);
    REQUIRE(engine.people().size() == scenario.population);
    for (const sim::TileCoord pos : engine.people().positions()) {
        CHECK(engine.world().is_walkable(pos));
    }
    sim_test::check_invariants(engine);

    for (std::uint64_t t{0u}; t < SMOKE_TICKS; t += 50u) {
        engine.step(50u);
        sim_test::check_invariants(engine);
    }
    twin.step(SMOKE_TICKS);
    CHECK(engine.state_hash() == twin.state_hash());
    CHECK_FALSE(engine.people().empty());
    CHECK(engine.chunk_grid().total_occupants() == engine.people().size());
    CHECK(engine.wildlife_grid().total_occupants() == engine.wildlife().size());
}

} // namespace

TEST_CASE("Smoke: a wrap_x world keeps every invariant across the seam") {
    sim::SimConfig cfg{};
    cfg.seed = 19101u;
    cfg.world_width_tiles = 96;
    cfg.world_height_tiles = 64;
    cfg.wrap_x = true;

    // Agents on both sides of the seam see each other as neighbors.
    sim::SimEngine engine{cfg};
    const sim::PersonId west{engine.spawn_person(sim::PersonSpawnDesc{sim::TileCoord{0, 10}})};
    const sim::PersonId east{engine.spawn_person(sim::PersonSpawnDesc{sim::TileCoord{-1, 10}})};
    REQUIRE(engine.people().is_alive(west));
    REQUIRE(engine.people().is_alive(east));
    CHECK(engine.people().positions()[*engine.people().dense_index(east)] ==
          sim::TileCoord{95, 10});
    CHECK(engine.world().chebyshev_distance(sim::TileCoord{0, 10}, sim::TileCoord{95, 10}) == 1);
    sim_test::check_invariants(engine);

    run_smoke(cfg, sim::SoakScenario{80u, 40u, 6u});
}

TEST_CASE("Smoke: the ZeroKnowledge preset runs clean and never grants a gated domain") {
    sim::SimConfig cfg{};
    cfg.seed = 19102u;
    cfg.world_width_tiles = 128;
    cfg.world_height_tiles = 128;
    cfg.knowledge_preset = sim::KnowledgePreset::ZeroKnowledge;
    run_smoke(cfg, sim::SoakScenario{80u, 40u, 6u});

    sim::SimEngine engine{cfg};
    sim::populate_soak_scenario(engine, sim::SoakScenario{80u, 40u, 6u});
    engine.step(SMOKE_TICKS);
    // Agriculture needs Botany >= 15 XP, which nobody reaches from zero in 300 ticks, so
    // under the binary KnowledgeGate (B6, B16b) no one may hold any Agriculture XP.
    for (const sim::KnowledgeMap& knowledge : engine.people().knowledge()) {
        CHECK(knowledge.xp(sim::KnowledgeDomain::Agriculture) == 0.0f);
    }
}

TEST_CASE("Smoke: a procedural world has land and water and runs clean") {
    sim::SimConfig cfg{};
    cfg.seed = 19103u;
    sim::SimEngine probe{cfg};
    std::size_t water{0u};
    std::size_t land{0u};
    for (std::int32_t y{0}; y < probe.world().height(); ++y) {
        for (std::int32_t x{0}; x < probe.world().width(); ++x) {
            if (probe.world().is_walkable(sim::TileCoord{x, y})) {
                ++land;
            } else {
                ++water;
            }
        }
    }
    CHECK(land > 0u);
    CHECK(water > 0u);

    run_smoke(cfg, sim::SoakScenario{120u, 60u, 10u});
}
