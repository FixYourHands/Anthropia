#include <doctest/doctest.h>

#include "sim_core/knowledge/knowledge_registry.hpp"
#include "engine_test_support.hpp"
#include "storage_test_access.hpp"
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

    // Each domain checked on its own (audit P4-F): Teach transfers Agriculture (unlocked by the
    // mentor's Botany) and SpokenLanguage; the pupil's own Experiment drips Foraging.
    CHECK(pupil_agri_after > 0.0f);
    CHECK(pupil_lang_after > 0.0f);
    CHECK(pupil_forage_after > pupil_forage_before);

    const auto teach_link{engine.social_graph().get_link(pupil, mentor)};
    REQUIRE(teach_link.has_value());
    CHECK(teach_link->respect > 0.0f);
}

namespace {

using Access = sim::StorageTestAccess;

/// A 64x64 grassland with a clay river at x = 32 and one person who lives alone in a
/// settlement at (30, 30) with timber, stone and flint stocked, so clay is the scarcest material.
struct LoneResident {
    sim::SimEngine engine;
    sim::PersonId pid{};
    sim::SettlementId sid{};

    explicit LoneResident(sim::KnowledgePreset preset)
        : engine{sim::SimConfig{6060u, 64, 64, false, 0.25f, preset}} {
        for (std::int32_t y{0}; y < 64; ++y) {
            for (std::int32_t x{0}; x < 64; ++x) {
                const sim::TileCoord tile{x, y};
                if (x == 32) {
                    (void)engine.world_mut().set_biome(tile, sim::BiomeType::River);
                    (void)engine.world_mut().set_mineral(tile, sim::ResourceKind::Clay);
                } else {
                    (void)engine.world_mut().set_biome(tile, sim::BiomeType::Grassland);
                }
            }
        }
        pid = engine.spawn_person(sim::PersonSpawnDesc{
            sim::TileCoord{30, 30}, sim::CognitiveType::ISTJ, sim::BiologicalSex::Female, 25.0f,
            0.0f});
        sid = Access::settlements(engine).create_settlement(0u, {30, 30}, 0u, 0u);
        REQUIRE(engine.transfer_residency(pid, sid));
        for (const sim::SettlementResource res :
             {sim::SettlementResource::Timber, sim::SettlementResource::Stone,
              sim::SettlementResource::Flint}) {
            REQUIRE(Access::settlements(engine).deposit_resource(sid, res, 5.0f));
        }
    }

    /// Keeps the person locked into action for ticks ticks.
    void run_locked(sim::ActionId action, std::uint32_t ticks) {
        for (std::uint32_t t{0u}; t < ticks; ++t) {
            REQUIRE(engine.people_mut().set_action(pid, action, 20u));
            engine.step(1u);
        }
        sim_test::check_invariants(engine);
    }

    [[nodiscard]] float xp(sim::KnowledgeDomain domain) const {
        const auto idx{engine.people().dense_index(pid)};
        REQUIRE(idx.has_value());
        return engine.people().knowledge()[*idx].xp(domain);
    }
};

} // namespace

TEST_CASE("B6 / P1-L: GatherMaterial for clay grants no Pottery XP without Firecraft 18") {
    LoneResident s{sim::KnowledgePreset::ZeroKnowledge};
    REQUIRE_FALSE(s.engine.knowledge_registry().can_learn(
        s.engine.people().knowledge()[*s.engine.people().dense_index(s.pid)],
        sim::KnowledgeDomain::Pottery));

    s.run_locked(sim::ActionId::GatherMaterial, 20u);

    CHECK(s.xp(sim::KnowledgeDomain::Pottery) == 0.0f);
    CHECK(s.xp(sim::KnowledgeDomain::Toolmaking) > 0.0f); // The fallback still trains.
    REQUIRE(s.engine.settlements().try_get(s.sid) != nullptr);
    CHECK(s.engine.settlements().try_get(s.sid)->stockpile.clay > 0.0f);
}

TEST_CASE("B6 / P1-L: GatherMaterial for clay grants Pottery XP once Firecraft is 18") {
    LoneResident s{sim::KnowledgePreset::ZeroKnowledge};
    (void)s.engine.people_mut().add_knowledge_xp(s.pid, sim::KnowledgeDomain::Firecraft, 18.0f);
    REQUIRE(s.xp(sim::KnowledgeDomain::Firecraft) >= 18.0f);

    s.run_locked(sim::ActionId::GatherMaterial, 20u);

    CHECK(s.xp(sim::KnowledgeDomain::Pottery) > 0.0f);
}

TEST_CASE("B6 / P1-L: Farm without Botany 15 grants no Agriculture XP") {
    LoneResident s{sim::KnowledgePreset::ZeroKnowledge};
    const sim::TileCoord plot{31, 31};
    REQUIRE(Access::settlements(s.engine).place_structure(s.sid, sim::StructureKind::CropPlot,
                                                          plot, true));
    (void)s.engine.world_mut().set_tile_structure(plot, sim::StructureKind::CropPlot);

    s.run_locked(sim::ActionId::Farm, 20u);

    CHECK(s.xp(sim::KnowledgeDomain::Agriculture) == 0.0f);
}

TEST_CASE("B6 / P1-L: Build without the prerequisites grants no PrimitiveConstruction XP") {
    LoneResident s{sim::KnowledgePreset::ZeroKnowledge};
    const sim::TileCoord site{31, 30};
    REQUIRE(Access::settlements(s.engine).place_structure(s.sid, sim::StructureKind::Hut, site));
    (void)s.engine.world_mut().set_tile_structure(site, sim::StructureKind::Hut);

    s.run_locked(sim::ActionId::Build, 20u);

    CHECK(s.xp(sim::KnowledgeDomain::PrimitiveConstruction) == 0.0f);
    CHECK(s.xp(sim::KnowledgeDomain::NaturalShelter) > 0.0f); // The fallback still trains.
}
