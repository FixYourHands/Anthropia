#include <doctest/doctest.h>

#include "sim_core/core/rng_stream.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "engine_test_support.hpp"
#include "storage_test_access.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/social/band_storage.hpp"
#include "sim_core/social/name_table.hpp"
#include "sim_core/social/social_graph.hpp"
#include "sim_core/world/world_grid.hpp"

#include <vector>

TEST_CASE("BandStorage handles membership, pooled food, leadership election, and splitting") {
    sim::RngStream rng{404u};
    sim::PersonStorage people{};
    sim::SocialGraph social{};
    sim::NameTable names{};
    sim::BandStorage bands{};

    const std::uint32_t name_id{names.intern("Flint Band")};
    const sim::BandId band_id{bands.create_band(name_id, sim::TileCoord{10, 10}, 0u, 0u)};
    REQUIRE(bands.is_alive(band_id));

    std::vector<sim::PersonId> members{};
    for (std::size_t i{0u}; i < 8u; ++i) {
        const sim::PersonId pid{people.spawn(
            {sim::TileCoord{10 + static_cast<std::int32_t>(i % 3u), 10},
             static_cast<sim::CognitiveType>(i % sim::COGNITIVE_TYPE_COUNT),
             (i % 2u == 0u) ? sim::BiologicalSex::Female : sim::BiologicalSex::Male,
             25.0f, 0.0f},
            rng, &names)};
        social.ensure_person(pid);
        members.push_back(pid);
        CHECK(bands.add_member(sim::StorageTestAccess::key(), band_id, pid));
    }

    // Member 2 gets high respect + ambition -> should win leadership election.
    REQUIRE(people.set_trait(members[2], sim::TraitId::Ambition, 0.95f));
    REQUIRE(people.set_trait(members[2], sim::TraitId::Boldness, 0.80f));
    for (const sim::PersonId m : members) {
        if (m != members[2]) {
            social.adjust_link(m, members[2], 0.2f, 0.3f, 0.0f, 0.85f, 1u);
        }
    }

    const sim::PersonId elected{bands.elect_leader(band_id, people, social)};
    CHECK(elected == members[2]);

    // Pooled food deposit/withdraw clamping.
    CHECK(bands.deposit_food(band_id, 10.0f));
    CHECK(bands.withdraw_food(band_id, 2.0f) == doctest::Approx(2.0f));
    CHECK(bands.try_get(band_id)->pooled_food == doctest::Approx(8.0f));

    // Low cohesion triggers split into two viable Bands.
    CHECK(bands.adjust_cohesion(band_id, -0.70f));
    CHECK(bands.should_split(band_id));

    const sim::WorldGrid world{64, 64};
    const sim::BandId child_band{bands.split_band(sim::StorageTestAccess::key(), band_id,
                                                  names.intern("Ash Band"),
                                                  sim::TileCoord{32, 32}, 10u, 1u, people,
                                                  social, world)};
    REQUIRE(bands.is_alive(child_band));
    CHECK(bands.size() == 2u);

    const sim::BandData* parent_data{bands.try_get(band_id)};
    const sim::BandData* child_data{bands.try_get(child_band)};
    REQUIRE(parent_data != nullptr);
    REQUIRE(child_data != nullptr);
    CHECK(parent_data->members.size() >= sim::BandStorage::MIN_BAND_SIZE);
    CHECK(child_data->members.size() >= sim::BandStorage::MIN_BAND_SIZE);
    CHECK(parent_data->members.size() + child_data->members.size() == 8u);
    CHECK(child_data->pooled_food == doctest::Approx(3.2f));
    CHECK(parent_data->pooled_food == doctest::Approx(4.8f));
}

TEST_CASE("SimEngine forms Tier 1 Bands automatically from nearby unbanded adults") {
    sim::SimEngine engine{sim::SimConfig{505u, 64, 64, false, 0.25f}};
    for (std::int32_t y{0}; y < 64; ++y) {
        for (std::int32_t x{0}; x < 64; ++x) {
            (void)engine.world_mut().set_biome(
                sim::TileCoord{x, y}, (x == 32) ? sim::BiomeType::River : sim::BiomeType::Forest);
        }
    }

    for (std::size_t i{0u}; i < 6u; ++i) {
        (void)engine.spawn_person(sim::PersonSpawnDesc{
            sim::TileCoord{26 + static_cast<std::int32_t>(i), 26},
            static_cast<sim::CognitiveType>(i % sim::COGNITIVE_TYPE_COUNT),
            (i % 2u == 0u) ? sim::BiologicalSex::Female : sim::BiologicalSex::Male,
            24.0f,
            0.1f
        });
    }

    engine.step(8u);
    sim_test::check_invariants(engine);

    REQUIRE(engine.bands().size() >= 1u);
    std::size_t banded_members{0u};
    for (const sim::BandId bid : engine.people().band_ids()) {
        if (bid.is_valid()) {
            ++banded_members;
        }
    }
    CHECK(banded_members == 6u);
    CHECK(engine.bands().bands()[0].leader_id.is_valid());
}

TEST_CASE("BandStorage camp centroid respects the wrap_x seam (audit P1-C)") {
    sim::RngStream rng{606u};
    sim::PersonStorage people{};
    sim::SocialGraph social{};
    sim::BandStorage bands{};
    const sim::WorldGrid world{256, 256, true};

    const sim::BandId band_id{bands.create_band(0u, sim::TileCoord{1, 100}, 0u, 0u)};
    for (const std::int32_t x : {1, 254}) {
        const sim::PersonId pid{people.spawn({sim::TileCoord{x, 100}}, rng)};
        social.ensure_person(pid);
        REQUIRE(bands.add_member(sim::StorageTestAccess::key(), band_id, pid));
    }

    bands.refresh_metrics(band_id, people, social, world, 0.0f);
    const sim::TileCoord camp{bands.try_get(band_id)->camp_pos};
    CHECK(world.in_bounds(camp));
    CHECK(world.chebyshev_distance(camp, sim::TileCoord{1, 100}) <= 3);
    CHECK(camp.y == 100);
}

TEST_CASE("BandStorage camp centroid is the floored mean on non-wrapping worlds") {
    sim::RngStream rng{607u};
    sim::PersonStorage people{};
    sim::SocialGraph social{};
    sim::BandStorage bands{};
    const sim::WorldGrid world{64, 64};

    const sim::BandId band_id{bands.create_band(0u, sim::TileCoord{0, 0}, 0u, 0u)};
    for (const sim::TileCoord pos : {sim::TileCoord{20, 7}, sim::TileCoord{11, 8}}) {
        const sim::PersonId pid{people.spawn({pos}, rng)};
        social.ensure_person(pid);
        REQUIRE(bands.add_member(sim::StorageTestAccess::key(), band_id, pid));
    }

    bands.refresh_metrics(band_id, people, social, world, 0.0f);
    const sim::TileCoord camp{bands.try_get(band_id)->camp_pos};
    CHECK(camp.x == 15);
    CHECK(camp.y == 7);
}
