#include <doctest/doctest.h>

#include "sim_core/agents/person_storage.hpp"

#include <array>
#include <random>

TEST_CASE("PersonStorage spawn is deterministic and keeps traits in [-1, 1]") {
    std::mt19937_64 rng_a{12345u};
    std::mt19937_64 rng_b{12345u};

    sim::PersonStorage store_a{};
    sim::PersonStorage store_b{};

    const sim::PersonSpawnDesc desc{
        sim::TileCoord{10, 20},
        sim::CognitiveType::ENTJ,
        sim::BiologicalSex::Female,
        24.0f,
        0.15f
    };

    const sim::PersonId id_a{store_a.spawn(desc, rng_a)};
    const sim::PersonId id_b{store_b.spawn(desc, rng_b)};

    REQUIRE(store_a.size() == 1);
    CHECK(id_a == id_b);
    for (std::size_t t{0}; t < sim::TRAIT_COUNT; ++t) {
        const auto trait{static_cast<sim::TraitId>(t)};
        const float va{store_a.trait_column(trait)[0]};
        const float vb{store_b.trait_column(trait)[0]};
        CHECK(va == doctest::Approx(vb));
        CHECK(va >= -1.0f);
        CHECK(va <= 1.0f);
    }
}

TEST_CASE("PersonStorage swap-and-pop despawn preserves dense column alignment") {
    std::mt19937_64 rng{99u};
    sim::PersonStorage store{};

    const sim::PersonId p1{store.spawn({sim::TileCoord{1, 1}, sim::CognitiveType::INTP}, rng)};
    const sim::PersonId p2{store.spawn({sim::TileCoord{2, 2}, sim::CognitiveType::ESFP}, rng)};
    const sim::PersonId p3{store.spawn({sim::TileCoord{3, 3}, sim::CognitiveType::INFJ}, rng)};

    REQUIRE(store.set_hunger(p1, 0.10f));
    REQUIRE(store.set_hunger(p2, 0.50f));
    REQUIRE(store.set_hunger(p3, 0.90f));

    CHECK(store.despawn(p2));
    CHECK(store.size() == 2);
    CHECK_FALSE(store.is_alive(p2));
    CHECK_FALSE(store.set_hunger(p2, 0.2f));

    const auto idx_p3{store.dense_index(p3)};
    REQUIRE(idx_p3.has_value());
    CHECK(store.positions()[*idx_p3] == sim::TileCoord{3, 3});
    CHECK(store.cognitive_types()[*idx_p3] == sim::CognitiveType::INFJ);
    CHECK(store.hunger()[*idx_p3] == doctest::Approx(0.90f));
    CHECK(store.ids()[*idx_p3] == p3);

    const auto idx_p1{store.dense_index(p1)};
    REQUIRE(idx_p1.has_value());
    CHECK(store.hunger()[*idx_p1] == doctest::Approx(0.10f));
}

TEST_CASE("Inferior Grip hysteresis enters > 0.85 and exits < 0.65") {
    std::mt19937_64 rng{7u};
    sim::PersonStorage store{};
    const sim::PersonId id{store.spawn({sim::TileCoord{0, 0}, sim::CognitiveType::INTP}, rng)};
    const std::size_t idx{*store.dense_index(id)};

    // At 0.85 exactly, should NOT enter (> 0.85 required).
    CHECK(store.set_stress(id, 0.85f));
    CHECK_FALSE(sim::has_flag(store.flags()[idx], sim::PersonFlag::InInferiorGrip));

    // Above 0.85 enters Inferior Grip.
    CHECK(store.set_stress(id, 0.86f));
    CHECK(sim::has_flag(store.flags()[idx], sim::PersonFlag::InInferiorGrip));

    // Between 0.65 and 0.85 remains latched inside Inferior Grip.
    CHECK(store.set_stress(id, 0.70f));
    CHECK(sim::has_flag(store.flags()[idx], sim::PersonFlag::InInferiorGrip));
    CHECK(store.set_stress(id, 0.65f));
    CHECK(sim::has_flag(store.flags()[idx], sim::PersonFlag::InInferiorGrip));

    // Below 0.65 exits Inferior Grip.
    CHECK(store.set_stress(id, 0.64f));
    CHECK_FALSE(sim::has_flag(store.flags()[idx], sim::PersonFlag::InInferiorGrip));
}

TEST_CASE("Threat interrupt breaks action lock, spikes fear separately from stress, and logs memory") {
    std::mt19937_64 rng{11u};
    sim::PersonStorage store{};
    const sim::PersonId id{store.spawn({sim::TileCoord{5, 5}, sim::CognitiveType::ISFJ}, rng)};

    REQUIRE(store.set_action(id, sim::ActionId::Build, 24u));
    REQUIRE(store.set_stress(id, 0.20f));
    REQUIRE(store.set_fear(id, 0.05f));

    CHECK(store.apply_threat_interrupt(id, 0.75f, 0.15f, sim::TileCoord{8, 5}, 42u));

    const std::size_t idx{*store.dense_index(id)};
    CHECK(store.action_lock_ticks()[idx] == 0u);
    CHECK(sim::has_flag(store.flags()[idx], sim::PersonFlag::ThreatInterrupted));
    CHECK(store.fear()[idx] == doctest::Approx(0.80f));
    CHECK(store.stress()[idx] == doctest::Approx(0.35f));

    const auto* mem{store.memories()[idx].recent(0)};
    REQUIRE(mem != nullptr);
    CHECK(mem->kind == sim::MemoryKind::ThreatSeen);
    CHECK(mem->tick == 42u);
    CHECK(mem->location == sim::TileCoord{8, 5});
}

TEST_CASE("MemoryRingBuffer wraps at 8 entries with newest first") {
    sim::MemoryRingBuffer ring{};
    for (std::uint64_t tick{1}; tick <= 10; ++tick) {
        ring.push(sim::MemoryEntry{tick, sim::PersonId{}, sim::TileCoord{0, 0}, 0.5f,
                                   sim::MemoryKind::FoodFound});
    }

    CHECK(ring.count == sim::MemoryRingBuffer::CAPACITY);
    CHECK(ring.recent(0)->tick == 10u);
    CHECK(ring.recent(7)->tick == 3u);
    CHECK(ring.recent(8) == nullptr);
}

TEST_CASE("Crisis reactions diverge by personality traits and explain_decision reports drivers") {
    std::mt19937_64 rng{55u};
    sim::PersonStorage store{};

    const sim::PersonId brave_defender{
        store.spawn({sim::TileCoord{10, 10}, sim::CognitiveType::ESTJ}, rng)};
    const sim::PersonId fearful_survivor{
        store.spawn({sim::TileCoord{10, 10}, sim::CognitiveType::ISFJ}, rng)};

    // Tune traits explicitly to verify Utility AI matrix divergence.
    REQUIRE(store.set_trait(brave_defender, sim::TraitId::Boldness, 0.9f));
    REQUIRE(store.set_trait(brave_defender, sim::TraitId::Aggression, 0.7f));
    REQUIRE(store.set_trait(brave_defender, sim::TraitId::Altruism, 0.6f));
    REQUIRE(store.set_fear(brave_defender, 0.25f));

    REQUIRE(store.set_trait(fearful_survivor, sim::TraitId::Boldness, -0.9f));
    REQUIRE(store.set_trait(fearful_survivor, sim::TraitId::Paranoia, 0.8f));
    REQUIRE(store.set_fear(fearful_survivor, 0.85f));

    const sim::ActionId defender_choice{store.evaluate_utility_action(
        *store.dense_index(brave_defender), true, false, false, true)};
    const sim::ActionId fearful_choice{store.evaluate_utility_action(
        *store.dense_index(fearful_survivor), true, false, false, true)};

    CHECK(defender_choice != sim::ActionId::Flee);
    CHECK(fearful_choice == sim::ActionId::Flee);

    const auto explanation{store.explain_decision(fearful_survivor, sim::ActionId::Flee, 0.7225f)};
    REQUIRE(explanation.has_value());
    CHECK(explanation->action == sim::ActionId::Flee);
    CHECK(explanation->trait_multiplier > 1.0f);
    CHECK(explanation->top_trait_1 == sim::TraitId::Boldness);
}

TEST_CASE("spawn_offspring blends parents cleanly and falls back safely if parent is stale") {
    std::mt19937_64 rng{77u};
    sim::PersonStorage store{};
    const sim::PersonId mom{store.spawn({sim::TileCoord{2, 2}, sim::CognitiveType::INFJ}, rng)};
    const sim::PersonId dad{store.spawn({sim::TileCoord{2, 3}, sim::CognitiveType::ESTP}, rng)};

    const sim::PersonId child{store.spawn_offspring(mom, dad, sim::TileCoord{2, 2}, rng)};
    CHECK(store.is_alive(child));
    CHECK(store.ages()[*store.dense_index(child)] == doctest::Approx(0.0f));

    CHECK(store.despawn(dad));
    const sim::PersonId orphan{store.spawn_offspring(mom, dad, sim::TileCoord{2, 2}, rng)};
    CHECK(store.is_alive(orphan));
}
