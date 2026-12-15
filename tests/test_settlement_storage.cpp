#include <doctest/doctest.h>

#include "storage_test_access.hpp"
#include "sim_core/core/rng_stream.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/social/name_table.hpp"
#include "sim_core/social/settlement_storage.hpp"
#include "sim_core/social/social_graph.hpp"
#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <vector>

TEST_CASE("SettlementStorage manages stockpiles, separate stone/flint, structures, and crops") {
    sim::RngStream rng{909u};
    sim::PersonStorage people{};
    sim::SocialGraph social{};
    sim::NameTable names{};
    sim::WorldGrid world{64, 64, false};
    sim::SettlementStorage settlements{};
    const sim::EngineKey key{sim::StorageTestAccess::key()};

    REQUIRE(world.set_biome(sim::TileCoord{20, 21}, sim::BiomeType::Grassland));
    const std::uint32_t name_id{names.intern("Riverford")};
    const sim::SettlementId sid{
        settlements.create_settlement(name_id, sim::TileCoord{20, 20}, 0u, 0u)};
    REQUIRE(settlements.is_alive(sid));

    std::vector<sim::PersonId> residents{};
    for (std::size_t i{0u}; i < 6u; ++i) {
        const sim::PersonId pid{people.spawn(
            {sim::TileCoord{20 + static_cast<std::int32_t>(i % 3u), 20},
             static_cast<sim::CognitiveType>(i % sim::COGNITIVE_TYPE_COUNT),
             (i % 2u == 0u) ? sim::BiologicalSex::Female : sim::BiologicalSex::Male,
             24.0f, 0.0f},
            rng, &names)};
        social.ensure_person(pid);
        residents.push_back(pid);
        CHECK(settlements.add_resident(key, sid, pid));
        CHECK(people.set_settlement(key, pid, sid));
        CHECK_FALSE(people.band_ids()[*people.dense_index(pid)].is_valid());
    }

    // Separate stockpiles: food, timber, stone, flint, clay.
    CHECK(settlements.deposit_resource(sid, sim::SettlementResource::Food, 15.0f));
    CHECK(settlements.deposit_resource(sid, sim::SettlementResource::Timber, 16.0f));
    CHECK(settlements.deposit_resource(sid, sim::SettlementResource::Stone, 7.0f));
    CHECK(settlements.deposit_resource(sid, sim::SettlementResource::Flint, 3.0f));
    CHECK(settlements.deposit_resource(sid, sim::SettlementResource::Clay, 8.0f));

    CHECK(settlements.resource_amount(sid, sim::SettlementResource::Stone) ==
          doctest::Approx(7.0f));
    CHECK(settlements.resource_amount(sid, sim::SettlementResource::Flint) ==
          doctest::Approx(3.0f));

    // Construct a Hut and a Granary; verify housing capacity and expanded stockpile caps.
    REQUIRE(settlements.can_afford(sid, sim::StructureKind::Hut));
    REQUIRE(settlements.consume_structure_cost(sid, sim::StructureKind::Hut));
    REQUIRE(settlements.place_structure(sid, sim::StructureKind::Hut, sim::TileCoord{21, 20}));
    CHECK_FALSE(settlements.has_built_structure(sid, sim::StructureKind::Hut));
    CHECK(settlements.advance_structure_work(sid, sim::TileCoord{21, 20}, 1.0f));
    CHECK(settlements.has_built_structure(sid, sim::StructureKind::Hut));

    const sim::SettlementData* data{settlements.try_get(sid)};
    REQUIRE(data != nullptr);
    CHECK(data->housing_capacity == sim::SettlementStorage::HUT_HOUSING_CAPACITY);

    const float base_food_cap{data->stockpile.food_cap};
    REQUIRE(settlements.can_afford(sid, sim::StructureKind::Granary));
    REQUIRE(settlements.consume_structure_cost(sid, sim::StructureKind::Granary));
    REQUIRE(settlements.place_structure(
        sid, sim::StructureKind::Granary, sim::TileCoord{19, 20}, true));
    CHECK(data->stockpile.food_cap > base_food_cap);

    // Plant CropPlot, advance growth, and harvest yield into food stockpile.
    REQUIRE(settlements.can_afford(sid, sim::StructureKind::CropPlot));
    REQUIRE(settlements.consume_structure_cost(sid, sim::StructureKind::CropPlot));
    REQUIRE(settlements.place_structure(
        sid, sim::StructureKind::CropPlot, sim::TileCoord{20, 21}));

    for (int step{0}; step < 12; ++step) {
        settlements.refresh_metrics(sid, people, social, world, 2.0f);
    }
    const auto ripe{settlements.find_ripe_crop_plot(sid)};
    REQUIRE(ripe.has_value());
    CHECK(*ripe == sim::TileCoord{20, 21});

    const float food_before_harvest{data->stockpile.food};
    const float harvested{settlements.harvest_crop_plot(sid, *ripe, 1.25f)};
    CHECK(harvested > 0.0f);
    CHECK(data->stockpile.food > food_before_harvest);
    CHECK_FALSE(settlements.find_ripe_crop_plot(sid).has_value());

    // Moving back to a Band: the resident leaves residents and the columns stay exclusive.
    // SimEngine::transfer_residency does both steps; here they are done by hand (audit P1-9).
    const sim::BandId dummy_band{1u, 1u};
    CHECK(settlements.remove_resident(key, sid, residents[0]));
    CHECK(people.set_band(key, residents[0], dummy_band));
    const auto idx0{people.dense_index(residents[0])};
    REQUIRE(idx0.has_value());
    CHECK(people.band_ids()[*idx0] == dummy_band);
    CHECK_FALSE(people.settlement_ids()[*idx0].is_valid());
    const auto& left{settlements.try_get(sid)->residents};
    CHECK(std::find(left.begin(), left.end(), residents[0]) == left.end());
    CHECK(left.size() == 5u);
}
