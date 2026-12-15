#include <doctest/doctest.h>

#include "sim_core/agents/person_storage.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/social/social_graph.hpp"

#include <random>

TEST_CASE("SocialGraph clamps weights and caps sparse edges while protecting kin") {
    std::mt19937_64 rng{101u};
    sim::PersonStorage people{};
    sim::SocialGraph graph{};

    const sim::PersonId ego{people.spawn({sim::TileCoord{0, 0}, sim::CognitiveType::INTP}, rng)};
    const sim::PersonId mom{people.spawn({sim::TileCoord{0, 0}, sim::CognitiveType::ISFJ}, rng)};
    graph.ensure_person(ego);
    graph.ensure_person(mom);
    graph.register_birth(ego, mom, sim::PersonId{}, 1u);

    // Add more than MAX_EDGES_PER_PERSON non-kin contacts.
    for (std::size_t i{0u}; i < sim::SocialGraph::MAX_EDGES_PER_PERSON + 10u; ++i) {
        const sim::PersonId stranger{
            people.spawn({sim::TileCoord{1, 1}, sim::CognitiveType::ESTP}, rng)};
        graph.ensure_person(stranger);
        graph.adjust_link(ego, stranger, 0.05f, 0.02f, 0.0f, 0.01f, i + 2u);
    }

    CHECK(graph.links_for(ego).size() == sim::SocialGraph::MAX_EDGES_PER_PERSON);
    CHECK(graph.get_link(ego, mom).has_value());

    graph.adjust_link(ego, mom, 5.0f, -5.0f, 5.0f, 5.0f, 99u);
    const auto link{graph.get_link(ego, mom)};
    REQUIRE(link.has_value());
    CHECK(link->affection == doctest::Approx(1.0f));
    CHECK(link->trust == doctest::Approx(-1.0f));
    CHECK(link->fear == doctest::Approx(1.0f));
    CHECK(link->respect == doctest::Approx(1.0f));
}

TEST_CASE("SocialGraph enforces kinship taboos, pairing compatibility, and reproduction gates") {
    std::mt19937_64 rng{202u};
    sim::PersonStorage people{};
    sim::SocialGraph graph{};

    const sim::PersonId alice{people.spawn(
        {sim::TileCoord{2, 2}, sim::CognitiveType::ENFJ, sim::BiologicalSex::Female, 24.0f}, rng)};
    const sim::PersonId bob{people.spawn(
        {sim::TileCoord{2, 2}, sim::CognitiveType::ISTJ, sim::BiologicalSex::Male, 26.0f}, rng)};
    const sim::PersonId carol{people.spawn(
        {sim::TileCoord{2, 2}, sim::CognitiveType::INFP, sim::BiologicalSex::Female, 23.0f}, rng)};

    // Insufficient bond initially.
    CHECK_FALSE(graph.can_pair(people, alice, bob));
    // Same-sex pairing disallowed for biological reproduction gate.
    graph.adjust_mutual(alice, carol, 0.8f, 0.8f, 0.0f, 0.5f, 1u);
    CHECK_FALSE(graph.can_pair(people, alice, carol));

    // Bond alice and bob mutually.
    graph.adjust_mutual(alice, bob, 0.50f, 0.30f, 0.0f, 0.20f, 2u);
    CHECK(graph.can_pair(people, alice, bob));
    // A corpse awaiting the end-of-tick prune is never a partner (audit P1-H).
    REQUIRE(people.set_health(bob, 0.0f));
    CHECK_FALSE(graph.can_pair(people, alice, bob));
    REQUIRE(people.set_health(bob, 1.0f));
    CHECK(graph.form_partnership(alice, bob, 10u));
    CHECK_FALSE(graph.can_pair(people, alice, bob)); // Already partnered.

    // Gestation/cooldown gate blocks immediate birth before tick 10 + 480.
    CHECK_FALSE(graph.can_reproduce(people, alice, bob, 100u));
    CHECK(graph.can_reproduce(people, alice, bob, 10u + sim::SocialGraph::REPRODUCTION_COOLDOWN_TICKS));

    // Sibling kinship blocks pairing.
    const sim::PersonId son{people.spawn(
        {sim::TileCoord{2, 2}, sim::CognitiveType::INTJ, sim::BiologicalSex::Male, 20.0f}, rng)};
    const sim::PersonId daughter{people.spawn(
        {sim::TileCoord{2, 2}, sim::CognitiveType::ENFP, sim::BiologicalSex::Female, 19.0f}, rng)};
    graph.register_birth(son, alice, bob, 10u);
    graph.register_birth(daughter, alice, bob, 10u);
    graph.adjust_mutual(son, daughter, 0.9f, 0.9f, 0.0f, 0.9f, 20u);
    CHECK(graph.are_close_kin(son, daughter));
    CHECK_FALSE(graph.can_pair(people, son, daughter));
}

TEST_CASE("Aging advances lifespan, triggers natural mortality, and applies partner grief") {
    sim::SimEngine engine{sim::SimConfig{303u, 64, 64, false, 0.25f}};
    for (std::int32_t y{0}; y < 64; ++y) {
        for (std::int32_t x{0}; x < 64; ++x) {
            (void)engine.world_mut().set_biome(sim::TileCoord{x, y}, sim::BiomeType::Forest);
        }
    }

    const sim::PersonId elder{engine.spawn_person(sim::PersonSpawnDesc{
        sim::TileCoord{30, 30}, sim::CognitiveType::ISTJ, sim::BiologicalSex::Male, 94.99f, 0.0f})};
    const sim::PersonId spouse{engine.spawn_person(sim::PersonSpawnDesc{
        sim::TileCoord{31, 30}, sim::CognitiveType::ISFJ, sim::BiologicalSex::Female, 30.0f, 0.0f})};

    engine.social_graph_mut().adjust_mutual(elder, spouse, 0.6f, 0.6f, 0.0f, 0.4f, 0u);
    REQUIRE(engine.social_graph_mut().form_partnership(elder, spouse, 0u));

    // Step 1 year of hours or enough aging to cross MAX_NATURAL_LIFESPAN_YEARS (95.0).
    // Local generator: tests must not draw from the engine's private stream (audit P0-1, B1).
    std::mt19937_64 aging_rng{303u};
    engine.people_mut().advance_aging(200.0f, aging_rng);
    CHECK(engine.people().health()[*engine.people().dense_index(elder)] == 0.0f);

    // Explicitly despawning elder inflicts grief on surviving spouse and clears partner link.
    CHECK(engine.despawn_person(elder));
    CHECK_FALSE(engine.people().is_alive(elder));
    REQUIRE(engine.people().is_alive(spouse));
    CHECK(engine.people().grief()[*engine.people().dense_index(spouse)] > 0.2f);
    const auto* spouse_kin{engine.social_graph().kinship(spouse)};
    REQUIRE(spouse_kin != nullptr);
    CHECK_FALSE(spouse_kin->partner.is_valid());
}

namespace {

[[nodiscard]] bool links_contain(const sim::SocialGraph& graph, sim::PersonId from,
                                 sim::PersonId to) {
    for (const sim::SocialLink& link : graph.links_for(from)) {
        if (link.target == to) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("SocialGraph removes one-way inbound links when a person is removed (audit P1-A)") {
    std::mt19937_64 rng{202u};
    sim::PersonStorage people{};
    sim::SocialGraph graph{};

    const sim::PersonId a{people.spawn({sim::TileCoord{0, 0}, sim::CognitiveType::ENFP}, rng)};
    const sim::PersonId b{people.spawn({sim::TileCoord{1, 0}, sim::CognitiveType::ISTJ}, rng)};
    const sim::PersonId c{people.spawn({sim::TileCoord{2, 0}, sim::CognitiveType::INFJ}, rng)};
    graph.ensure_person(a);
    graph.ensure_person(b);
    graph.ensure_person(c);

    graph.adjust_link(a, b, 0.5f, 0.5f, 0.0f, 0.5f, 0u);  // A -> B only, no return link.
    graph.adjust_mutual(b, c, 0.4f, 0.4f, 0.0f, 0.2f, 0u);
    graph.adjust_link(a, c, 0.3f, 0.3f, 0.0f, 0.1f, 0u);
    REQUIRE(links_contain(graph, a, b));

    graph.remove_person(b);
    (void)people.despawn(b);

    CHECK_FALSE(links_contain(graph, a, b));
    CHECK_FALSE(links_contain(graph, c, b));
    CHECK(links_contain(graph, a, c));
    CHECK(graph.links_for(a).size() == 1u);
    CHECK(graph.links_for(c).empty());

    // A stale handle to the removed person must not re-create links to it.
    graph.adjust_link(a, b, 0.5f, 0.5f, 0.0f, 0.5f, 1u);
    graph.adjust_link(b, a, 0.5f, 0.5f, 0.0f, 0.5f, 1u);
    CHECK_FALSE(links_contain(graph, a, b));
    CHECK(graph.links_for(b).empty());
    CHECK(graph.kinship(b) == nullptr);
}

TEST_CASE("SocialGraph ignores stale handles instead of wiping the slot's owner (audit P1-B)") {
    std::mt19937_64 rng{303u};
    sim::PersonStorage people{};
    sim::SocialGraph graph{};

    const sim::PersonId old_id{
        people.spawn({sim::TileCoord{0, 0}, sim::CognitiveType::ESTJ}, rng)};
    const sim::PersonId other{people.spawn({sim::TileCoord{1, 0}, sim::CognitiveType::ISFP}, rng)};
    const sim::PersonId mom{people.spawn({sim::TileCoord{2, 0}, sim::CognitiveType::ENFJ}, rng)};
    graph.ensure_person(old_id);
    graph.ensure_person(other);
    graph.ensure_person(mom);

    graph.remove_person(old_id);
    REQUIRE(people.despawn(old_id));
    const sim::PersonId fresh{
        people.spawn({sim::TileCoord{0, 0}, sim::CognitiveType::INTJ}, rng)};
    REQUIRE(fresh.index == old_id.index);
    REQUIRE(fresh.generation == old_id.generation + 1u);

    graph.register_birth(fresh, mom, sim::PersonId{}, 5u);
    graph.adjust_mutual(fresh, other, 0.4f, 0.3f, 0.0f, 0.1f, 5u);
    REQUIRE(links_contain(graph, fresh, other));

    graph.adjust_link(other, old_id, 0.1f, 0.0f, 0.0f, 0.0f, 6u);
    graph.ensure_person(old_id);
    CHECK_FALSE(graph.form_partnership(old_id, other, 6u));

    CHECK(links_contain(graph, fresh, other));
    CHECK(links_contain(graph, fresh, mom));
    CHECK(links_contain(graph, other, fresh));
    CHECK_FALSE(links_contain(graph, other, old_id));
    const sim::KinshipRecord* kin{graph.kinship(fresh)};
    REQUIRE(kin != nullptr);
    CHECK(kin->parent_a == mom);
    CHECK(graph.kinship(old_id) == nullptr);
    CHECK_FALSE(graph.kinship(other)->partner.is_valid());
}
