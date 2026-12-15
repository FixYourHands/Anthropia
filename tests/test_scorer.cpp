// Batch B16a reproducers: the scorer as the single source of truth (audit P2-3, P2-I, P2-R).

#include <doctest/doctest.h>

#include "sim_core/agents/person_storage.hpp"
#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/core/rng_stream.hpp"
#include "sim_core/core/sim_random.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/knowledge/knowledge_registry.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/sim_scenario.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace {

constexpr std::size_t SEEDED_AGENTS{1000u};

[[nodiscard]] sim::LocalContext random_context(sim::RngStream& rng) {
    sim::LocalContext ctx{};
    ctx.threat_nearby = sim::bernoulli(rng, 0.3f);
    ctx.food_nearby = sim::bernoulli(rng, 0.5f);
    ctx.water_nearby = sim::bernoulli(rng, 0.5f);
    ctx.shelter_nearby = sim::bernoulli(rng, 0.5f);
    ctx.can_teach = sim::bernoulli(rng, 0.2f);
    ctx.can_farm = sim::bernoulli(rng, 0.3f);
    ctx.can_gather_material = sim::bernoulli(rng, 0.3f);
    ctx.can_build_now = sim::bernoulli(rng, 0.5f);
    ctx.has_company = sim::bernoulli(rng, 0.5f);
    return ctx;
}

/// Spawns an agent with random needs, emotions, knowledge, current action and memories.
[[nodiscard]] sim::PersonId spawn_random_agent(sim::PersonStorage& people, sim::RngStream& rng,
                                               std::size_t i) {
    const auto type{static_cast<sim::CognitiveType>(i % sim::COGNITIVE_TYPE_COUNT)};
    const sim::PersonId pid{people.spawn({sim::TileCoord{10, 10}, type}, rng)};
    REQUIRE(people.set_hunger(pid, sim::uniform_unit(rng)));
    REQUIRE(people.set_thirst(pid, sim::uniform_unit(rng)));
    REQUIRE(people.set_fatigue(pid, sim::uniform_unit(rng)));
    REQUIRE(people.set_warmth(pid, sim::uniform_unit(rng)));
    REQUIRE(people.set_social_need(pid, sim::uniform_unit(rng)));
    REQUIRE(people.set_fear(pid, sim::uniform_unit(rng)));
    REQUIRE(people.set_anger(pid, sim::uniform_unit(rng)));
    // set_stress re-evaluates Inferior Grip, so some agents score through their inferior lens.
    REQUIRE(people.set_stress(pid, sim::uniform_unit(rng)));
    // add_knowledge_xp reports level-ups, not success, so its result is not checked.
    (void)people.add_knowledge_xp(pid, sim::KnowledgeDomain::Toolmaking,
                                  sim::uniform_range(rng, 0.0f, 60.0f));
    (void)people.add_knowledge_xp(pid, sim::KnowledgeDomain::Agriculture,
                                  sim::uniform_range(rng, 0.0f, 60.0f));
    const auto prev{static_cast<sim::ActionId>(
        sim::uniform_below(rng, static_cast<std::uint32_t>(sim::ACTION_COUNT)))};
    REQUIRE(people.set_action(pid, prev, 0u));
    if (sim::bernoulli(rng, 0.3f)) {
        REQUIRE(people.record_memory(pid, sim::MemoryEntry{1u, sim::PersonId{}, sim::TileCoord{},
                                                           1.0f, sim::MemoryKind::ThreatSeen}));
    }
    if (sim::bernoulli(rng, 0.2f)) {
        REQUIRE(people.record_memory(pid, sim::MemoryEntry{2u, sim::PersonId{}, sim::TileCoord{},
                                                           1.0f, sim::MemoryKind::PathBlocked}));
    }
    return pid;
}

/// The decision's score and the explanation's score must be the same float, bit for bit.
void check_explains_choice(const sim::PersonStorage& people, std::size_t idx,
                           const sim::LocalContext& ctx) {
    const sim::PersonId pid{people.ids()[idx]};
    const sim::ActionChoice choice{people.evaluate_utility_action(idx, ctx)};

    float best{-1.0f};
    for (std::size_t a{0}; a < sim::ACTION_COUNT; ++a) {
        const float total{people.score_action(idx, static_cast<sim::ActionId>(a), ctx).total};
        best = total > best ? total : best;
    }
    CHECK(std::bit_cast<std::uint32_t>(choice.score) == std::bit_cast<std::uint32_t>(best));

    const auto explanation{people.explain_decision(pid, choice.action, ctx)};
    REQUIRE(explanation.has_value());
    CHECK(explanation->action == choice.action);
    CHECK(std::bit_cast<std::uint32_t>(explanation->score.total) ==
          std::bit_cast<std::uint32_t>(choice.score));
}

} // namespace

TEST_CASE("B16a / P2-R: explain_decision gives the decision's score bit for bit (1,000 agents)") {
    sim::RngStream rng{16001u};
    sim::PersonStorage people{};
    for (std::size_t i{0}; i < SEEDED_AGENTS; ++i) {
        (void)spawn_random_agent(people, rng, i);
    }
    for (std::size_t i{0}; i < people.size(); ++i) {
        check_explains_choice(people, i, random_context(rng));
    }
}

TEST_CASE("B16a / P2-R: the engine's local_context feeds the same scorer the inspector shows") {
    sim::SimConfig cfg{};
    cfg.seed = 16002u;
    sim::SimEngine engine{cfg};
    sim::populate_soak_scenario(engine, sim::SoakScenario{200u, 120u, 30u});
    engine.step(120u);

    const sim::PersonStorage& people{engine.people()};
    REQUIRE(people.size() > 0u);
    for (std::size_t i{0}; i < people.size(); ++i) {
        const auto ctx{engine.local_context(people.ids()[i])};
        REQUIRE(ctx.has_value());
        check_explains_choice(people, i, *ctx);
    }
    CHECK_FALSE(engine.local_context(sim::PersonId{}).has_value());
}

TEST_CASE("B16a / P2-R: score_breakdown multiplies its six terms in order") {
    sim::RngStream rng{16003u};
    sim::PersonStorage people{};
    const sim::PersonId pid{spawn_random_agent(people, rng, 3u)};
    REQUIRE(people.set_hunger(pid, 0.9f));
    const sim::LocalContext ctx{.food_nearby = true};
    const sim::ScoreBreakdown s{people.score_action(*people.dense_index(pid),
                                                    sim::ActionId::Forage, ctx)};
    REQUIRE(s.total > 0.0f);
    CHECK(s.total == s.base_urgency * s.trait_multiplier * s.appraisal_lens * s.local_context *
                         s.knowledge_gate * s.momentum);
}

TEST_CASE("B16a / P2-I: a ThreatSeen memory does not raise an Si type's non-threat actions") {
    sim::RngStream rng{16004u};
    sim::PersonStorage people{};
    // ISTJ and ISFJ lead with Si; ESTJ and ESFJ have it as the auxiliary.
    for (const sim::CognitiveType type : {sim::CognitiveType::ISTJ, sim::CognitiveType::ISFJ,
                                          sim::CognitiveType::ESTJ, sim::CognitiveType::ESFJ}) {
        CAPTURE(static_cast<int>(type));
        const sim::PersonId pid{people.spawn({sim::TileCoord{10, 10}, type}, rng)};
        const std::size_t idx{*people.dense_index(pid)};
        REQUIRE(people.set_hunger(pid, 0.6f));
        REQUIRE(people.set_thirst(pid, 0.5f));
        REQUIRE(people.set_fatigue(pid, 0.5f));
        REQUIRE(people.set_fear(pid, 0.6f));
        REQUIRE(people.set_anger(pid, 0.4f));
        const sim::LocalContext ctx{.threat_nearby = true,
                                    .food_nearby = true,
                                    .water_nearby = true,
                                    .shelter_nearby = true};

        std::array<float, sim::ACTION_COUNT> before{};
        for (std::size_t a{0}; a < sim::ACTION_COUNT; ++a) {
            before[a] = people.score_action(idx, static_cast<sim::ActionId>(a), ctx).total;
        }
        REQUIRE(people.record_memory(pid, sim::MemoryEntry{1u, sim::PersonId{}, sim::TileCoord{},
                                                           1.0f, sim::MemoryKind::ThreatSeen}));

        for (std::size_t a{0}; a < sim::ACTION_COUNT; ++a) {
            const auto action{static_cast<sim::ActionId>(a)};
            CAPTURE(a);
            const float after{people.score_action(idx, action, ctx).total};
            if (sim::has_tag(sim::ACTION_METADATA[a].tags, sim::ActionTag::ThreatAction)) {
                CHECK(after >= before[a]);
            } else {
                CHECK(after == before[a]);
            }
        }
        // The memory still primes the remembered response: Flee gets the Si recall boost.
        CHECK(people.score_action(idx, sim::ActionId::Flee, ctx).total >
              before[sim::to_index(sim::ActionId::Flee)]);
    }
}

// Batch B16b reproducers: KnowledgeGate and threat-context semantics (audit P2-G, P2-H).

namespace {

/// A calm, hungry, thirsty agent with every resource and permission in reach, so only the
/// KnowledgeGate can hold an action at 0.
struct GateFixture {
    sim::PersonStorage people{};
    sim::PersonId pid{};
    std::size_t idx{0u};
    sim::LocalContext ctx{.food_nearby = true,
                          .water_nearby = true,
                          .shelter_nearby = true,
                          .can_teach = false,
                          .can_farm = true,
                          .can_gather_material = true,
                          .can_build_now = true,
                          .has_company = true};

    explicit GateFixture(const sim::KnowledgeRegistry* registry, sim::KnowledgePreset preset) {
        sim::RngStream rng{16101u};
        pid = people.spawn({sim::TileCoord{10, 10}, sim::CognitiveType::ISTJ}, rng, nullptr,
                           registry, preset);
        idx = *people.dense_index(pid);
        REQUIRE(people.set_hunger(pid, 0.4f));
        REQUIRE(people.set_thirst(pid, 0.4f));
        REQUIRE(people.set_fear(pid, 0.0f));
    }

    [[nodiscard]] sim::ScoreBreakdown score(sim::ActionId action) const {
        return people.score_action(idx, action, ctx);
    }
};

/// A frightened agent with a predator in range; the caller sets health and the ally count.
struct ThreatFixture {
    sim::PersonStorage people{};
    sim::PersonId pid{};
    std::size_t idx{0u};

    ThreatFixture() {
        sim::RngStream rng{16102u};
        pid = people.spawn({sim::TileCoord{10, 10}, sim::CognitiveType::ESFJ}, rng);
        idx = *people.dense_index(pid);
        REQUIRE(people.set_fear(pid, 0.7f));
    }

    [[nodiscard]] float score(sim::ActionId action, std::uint16_t allies,
                              std::uint16_t threats = 1u) const {
        const sim::LocalContext ctx{.threat_nearby = true,
                                    .has_company = allies > 0u,
                                    .ally_count = allies,
                                    .threat_count = threats};
        return people.score_action(idx, action, ctx).total;
    }
};

} // namespace

TEST_CASE("B16b / P2-G: ZeroKnowledge gates non-survival actions to 0, survival stays open") {
    const GateFixture f{nullptr, sim::KnowledgePreset::ZeroKnowledge};
    for (const sim::ActionId locked :
         {sim::ActionId::Build, sim::ActionId::Craft, sim::ActionId::GatherMaterial}) {
        CAPTURE(static_cast<int>(locked));
        const sim::ScoreBreakdown s{f.score(locked)};
        CHECK(s.knowledge_gate == 0.0f);
        CHECK(s.total == 0.0f);
    }
    for (const sim::ActionId open : {sim::ActionId::Drink, sim::ActionId::Forage,
                                     sim::ActionId::Hunt, sim::ActionId::Rest}) {
        CAPTURE(static_cast<int>(open));
        const sim::ScoreBreakdown s{f.score(open)};
        CHECK(s.knowledge_gate == 1.0f);
        CHECK(s.total > 0.0f);
    }
}

TEST_CASE("B16b / P2-G: meeting the prerequisite opens the gate at exactly 1, never above") {
    GateFixture f{nullptr, sim::KnowledgePreset::ZeroKnowledge};
    (void)f.people.add_knowledge_xp(f.pid, sim::KnowledgeDomain::NaturalShelter,
                                    sim::KNOWLEDGE_LV1_XP);
    (void)f.people.add_knowledge_xp(f.pid, sim::KnowledgeDomain::Toolmaking, 60.0f);
    (void)f.people.add_knowledge_xp(f.pid, sim::KnowledgeDomain::Agriculture, 60.0f);
    (void)f.people.add_knowledge_xp(f.pid, sim::KnowledgeDomain::Foraging, 60.0f);
    for (std::size_t a{0}; a < sim::ACTION_COUNT; ++a) {
        CAPTURE(a);
        const float gate{f.score(static_cast<sim::ActionId>(a)).knowledge_gate};
        CHECK((gate == 0.0f || gate == 1.0f));
    }
    CHECK(f.score(sim::ActionId::Build).total > 0.0f);
    CHECK(f.score(sim::ActionId::Craft).total > 0.0f);
    CHECK(f.score(sim::ActionId::GatherMaterial).total > 0.0f);
}

TEST_CASE("B16b / P2-G: BasicInstincts starts with the non-survival gates open") {
    const sim::KnowledgeRegistry registry{};
    const GateFixture f{&registry, sim::KnowledgePreset::BasicInstincts};
    CHECK(f.score(sim::ActionId::Build).knowledge_gate == 1.0f);
    CHECK(f.score(sim::ActionId::Craft).knowledge_gate == 1.0f);
    CHECK(f.score(sim::ActionId::GatherMaterial).knowledge_gate == 1.0f);
}

TEST_CASE("B16b / P2-H: Rally scores below 0.1 with zero allies") {
    const ThreatFixture f{};
    CHECK(f.score(sim::ActionId::Rally, 0u) < 0.1f);
    CHECK(f.score(sim::ActionId::Rally, 3u) > f.score(sim::ActionId::Rally, 0u));
}

TEST_CASE("B16b / P2-H: Defend scales with nearby allies") {
    const ThreatFixture f{};
    CHECK(f.score(sim::ActionId::Defend, 1u) > f.score(sim::ActionId::Defend, 0u));
    CHECK(f.score(sim::ActionId::Defend, 3u) > f.score(sim::ActionId::Defend, 1u));
}

TEST_CASE("B16b / P2-H: Flee rises as (1 - health) rises and when outnumbered") {
    ThreatFixture f{};
    float prev{-1.0f};
    for (const float health : {1.0f, 0.75f, 0.5f, 0.25f}) {
        CAPTURE(health);
        REQUIRE(f.people.set_health(f.pid, health));
        const float flee{f.score(sim::ActionId::Flee, 2u)};
        CHECK(flee > prev);
        prev = flee;
    }
    REQUIRE(f.people.set_health(f.pid, 1.0f));
    CHECK(f.score(sim::ActionId::Flee, 1u, 3u) > f.score(sim::ActionId::Flee, 3u, 1u));
}

TEST_CASE("B16b / P2-H: the engine counts allies and threats once per decision") {
    sim::SimConfig cfg{};
    cfg.seed = 16103u;
    cfg.world_width_tiles = 64;
    cfg.world_height_tiles = 64;
    sim::SimEngine engine{cfg};
    const sim::PersonId a{engine.spawn_person({sim::TileCoord{20, 20}})};
    const sim::PersonId b{engine.spawn_person({sim::TileCoord{21, 20}})};
    const sim::PersonId c{engine.spawn_person({sim::TileCoord{22, 21}})};
    REQUIRE(a.is_valid());
    REQUIRE(b.is_valid());
    REQUIRE(c.is_valid());
    const auto alone_ctx{engine.local_context(a)};
    REQUIRE(alone_ctx.has_value());
    CHECK(alone_ctx->ally_count == 2u);
    CHECK(alone_ctx->threat_count == 0u);

    for (const sim::TileCoord pos : {sim::TileCoord{24, 20}, sim::TileCoord{20, 24}}) {
        REQUIRE(engine.spawn_wildlife({pos, sim::WildlifeKind::Predator}).is_valid());
    }
    const auto threat_ctx{engine.local_context(a)};
    REQUIRE(threat_ctx.has_value());
    CHECK(threat_ctx->threat_nearby);
    CHECK(threat_ctx->threat_count == 2u);
    CHECK(threat_ctx->ally_count == 2u);
}
