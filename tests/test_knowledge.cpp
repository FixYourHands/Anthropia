#include <doctest/doctest.h>

#include "sim_core/knowledge/knowledge_registry.hpp"
#include "engine_test_support.hpp"
#include "sim_core/sim_engine.hpp"

TEST_CASE("KnowledgeRegistry validates acyclic DAG and detects cycles") {
    sim::KnowledgeRegistry reg{};
    CHECK(reg.validate_dag());

    // Introduce a cycle: Foraging -> Botany -> Foraging.
    sim::KnowledgeNodeDesc cyclic{reg.node(sim::KnowledgeDomain::Foraging)};
    cyclic.prereqs[0] = sim::KnowledgePrerequisite{sim::KnowledgeDomain::Botany, 10.0f};
    cyclic.prereq_count = 1u;
    reg.set_node(cyclic);

    CHECK_FALSE(reg.validate_dag());
}

TEST_CASE("KnowledgeMap supports BasicInstincts vs ZeroKnowledge, level thresholds, and mentor bypass") {
    sim::KnowledgeRegistry reg{};
    sim::KnowledgeMap zero_map{};
    reg.apply_preset(zero_map, sim::KnowledgePreset::ZeroKnowledge);
    CHECK(zero_map.empty());
    CHECK(zero_map.xp(sim::KnowledgeDomain::Firecraft) == 0.0f);

    sim::KnowledgeMap basic_map{};
    reg.apply_preset(basic_map, sim::KnowledgePreset::BasicInstincts);
    CHECK(basic_map.level(sim::KnowledgeDomain::Firecraft) == 1u);
    CHECK(basic_map.level(sim::KnowledgeDomain::Toolmaking) == 1u);
    CHECK(basic_map.level(sim::KnowledgeDomain::Foraging) == 1u);
    CHECK(basic_map.xp(sim::KnowledgeDomain::Agriculture) == 0.0f);

    // Agriculture requires Botany >= 15 XP; Botany requires Foraging >= 18 XP.
    CHECK_FALSE(reg.can_learn(basic_map, sim::KnowledgeDomain::Botany));
    CHECK_FALSE(reg.can_learn(basic_map, sim::KnowledgeDomain::Agriculture));

    // Crossing Lv 2 threshold (35.0 XP) returns true from add_xp.
    CHECK(basic_map.add_xp(sim::KnowledgeDomain::Foraging, 25.0f));
    CHECK(basic_map.level(sim::KnowledgeDomain::Foraging) == 2u);
    CHECK(reg.can_learn(basic_map, sim::KnowledgeDomain::Botany));

    // A mentor with Botany >= 15 XP enables a student to learn Agriculture face-to-face.
    sim::KnowledgeMap mentor_map{};
    mentor_map.set_xp(sim::KnowledgeDomain::Botany, 20.0f);
    CHECK_FALSE(reg.can_learn(basic_map, sim::KnowledgeDomain::Agriculture));
    CHECK(reg.can_learn(basic_map, sim::KnowledgeDomain::Agriculture, &mentor_map));

    // Lv 3 mastery at >= 75 XP.
    CHECK(basic_map.add_xp(sim::KnowledgeDomain::Foraging, 45.0f));
    CHECK(basic_map.level(sim::KnowledgeDomain::Foraging) == 3u);
}

TEST_CASE("SimEngine drips XP from Forage/Experiment and transfers knowledge via face-to-face Teach") {
    sim::SimEngine engine{sim::SimConfig{606u, 64, 64, false, 0.25f}};
    for (std::int32_t y{0}; y < 64; ++y) {
        for (std::int32_t x{0}; x < 64; ++x) {
            (void)engine.world_mut().set_biome(
                sim::TileCoord{x, y}, (x == 32) ? sim::BiomeType::River : sim::BiomeType::Forest);
        }
    }

    const sim::PersonId mentor{engine.spawn_person(sim::PersonSpawnDesc{
        sim::TileCoord{24, 24}, sim::CognitiveType::INFJ, sim::BiologicalSex::Female, 30.0f, 0.0f})};
    const sim::PersonId pupil{engine.spawn_person(sim::PersonSpawnDesc{
        sim::TileCoord{25, 24}, sim::CognitiveType::INTP, sim::BiologicalSex::Male, 20.0f, 0.0f})};

    // Give mentor mastery in SpokenLanguage, Botany, and Agriculture Lv 1.
    REQUIRE(engine.people_mut().add_knowledge_xp(mentor, sim::KnowledgeDomain::Foraging, 25.0f));
    REQUIRE(engine.people_mut().add_knowledge_xp(mentor, sim::KnowledgeDomain::Botany, 20.0f));
    REQUIRE(engine.people_mut().add_knowledge_xp(mentor, sim::KnowledgeDomain::Agriculture, 25.0f));
    REQUIRE(engine.people_mut().add_knowledge_xp(mentor, sim::KnowledgeDomain::SpokenLanguage, 20.0f));

    // Lock mentor into Teach and pupil into Experiment/Rest adjacent to mentor.
    REQUIRE(engine.people_mut().set_action(mentor, sim::ActionId::Teach, 12u));
    REQUIRE(engine.people_mut().set_action(pupil, sim::ActionId::Experiment, 12u));

    const float pupil_forage_before{
        engine.people().knowledge()[*engine.people().dense_index(pupil)].xp(
            sim::KnowledgeDomain::Foraging)};

    engine.step(12u);
    sim_test::check_invariants(engine);

    const std::size_t pupil_idx{*engine.people().dense_index(pupil)};
    const sim::KnowledgeMap& pupil_k{engine.people().knowledge()[pupil_idx]};
    const float pupil_agri_after{pupil_k.xp(sim::KnowledgeDomain::Agriculture)};
    const float pupil_lang_after{pupil_k.xp(sim::KnowledgeDomain::SpokenLanguage)};
    const float pupil_forage_after{pupil_k.xp(sim::KnowledgeDomain::Foraging)};

    // Either Agriculture or SpokenLanguage or Foraging XP increased via Teach + Experiment.
    CHECK((pupil_agri_after > 0.0f || pupil_lang_after > 0.0f ||
           pupil_forage_after > pupil_forage_before));

    const auto teach_link{engine.social_graph().get_link(pupil, mentor)};
    REQUIRE(teach_link.has_value());
    CHECK(teach_link->respect > 0.0f);
}
