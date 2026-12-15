// Batch B16a reproducers: the scorer as the single source of truth (audit P2-3, P2-I, P2-R).

#include <doctest/doctest.h>

#include "sim_core/agents/person_storage.hpp"
#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/core/rng_stream.hpp"
#include "sim_core/core/sim_random.hpp"
#include "sim_core/core/sim_types.hpp"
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
