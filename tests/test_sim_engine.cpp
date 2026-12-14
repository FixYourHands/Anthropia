#include <doctest/doctest.h>

#include "sim_core/sim_engine.hpp"

#include <cstddef>

TEST_CASE("SimEngine completes 1000 empty ticks with zero crashes") {
    sim::SimEngine engine{sim::SimConfig{42u, 256, 256, false, 0.25f}};
    engine.step(1000u);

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
    engine_b.step(200u);

    CHECK(engine_a.people().size() == 30u);
    CHECK(engine_a.chunk_grid().total_occupants() == 30u);

    for (std::size_t i{0}; i < 30u; ++i) {
        CHECK(engine_a.people().current_actions()[i] == engine_b.people().current_actions()[i]);
        CHECK(engine_a.people().hunger()[i] ==
              doctest::Approx(engine_b.people().hunger()[i]));
        CHECK(engine_a.people().thirst()[i] ==
              doctest::Approx(engine_b.people().thirst()[i]));
    }

    const sim::PersonId first{engine_a.people().ids()[0]};
    CHECK(engine_a.move_person(first, sim::TileCoord{200, 200}));
    CHECK(engine_a.people().positions()[*engine_a.people().dense_index(first)] ==
          sim::TileCoord{200, 200});
    CHECK(engine_a.despawn_person(first));
    CHECK(engine_a.people().size() == 29u);
    CHECK(engine_a.chunk_grid().total_occupants() == 29u);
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

    const std::size_t brave_idx{*engine.people().dense_index(brave)};
    const std::size_t fearful_idx{*engine.people().dense_index(fearful)};

    CHECK(sim::has_flag(engine.people().flags()[brave_idx], sim::PersonFlag::ThreatInterrupted));
    CHECK(sim::has_flag(engine.people().flags()[fearful_idx], sim::PersonFlag::ThreatInterrupted));
    CHECK(engine.people().memories()[fearful_idx].has_kind(sim::MemoryKind::ThreatSeen));
    CHECK(engine.people().fear()[fearful_idx] > engine.people().stress()[fearful_idx]);

    CHECK(engine.people().current_actions()[fearful_idx] == sim::ActionId::Flee);
    CHECK(engine.people().current_actions()[brave_idx] != sim::ActionId::Flee);
    CHECK(engine.people().positions()[fearful_idx].x < 31);

    // Run additional ticks so brave combat/predator interaction resolves cleanly without leaks.
    engine.step(20u);
    if (!engine.wildlife().is_alive(wolf)) {
        CHECK(engine.wildlife_grid().total_occupants() == 0u);
    }
}
