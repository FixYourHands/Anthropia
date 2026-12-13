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
