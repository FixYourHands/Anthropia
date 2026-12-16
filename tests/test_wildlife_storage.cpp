#include <doctest/doctest.h>

#include "engine_test_support.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/world/chunk_grid.hpp"
#include "sim_core/world/wildlife_storage.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

// Paired unit tests for WildlifeStorage, WildlifeChunkGrid and SimEngine::populate_wildlife
// (audit P4-D, batch B19).

namespace {

constexpr float NAN_F{std::numeric_limits<float>::quiet_NaN()};

/// Spawns four animals whose columns are all distinct, so a misaligned swap-and-pop shows up.
std::array<sim::WildlifeId, 4> spawn_four(sim::WildlifeStorage& wildlife) {
    std::array<sim::WildlifeId, 4> ids{};
    for (std::size_t i{0u}; i < ids.size(); ++i) {
        const float f{static_cast<float>(i)};
        ids[i] = wildlife.spawn(sim::WildlifeSpawnDesc{
            sim::TileCoord{static_cast<std::int32_t>(i), static_cast<std::int32_t>(i * 2u)},
            (i % 2u == 0u) ? sim::WildlifeKind::Prey : sim::WildlifeKind::Predator,
            0.9f - (0.1f * f),
            0.2f + (0.1f * f)});
        REQUIRE(wildlife.set_attack_cooldown(ids[i], static_cast<std::uint16_t>(10u + i)));
    }
    return ids;
}

/// Checks that the animal spawned i-th by spawn_four still has its own values in every column.
void check_spawned_columns(const sim::WildlifeStorage& wildlife, sim::WildlifeId id,
                           std::size_t i) {
    const auto idx{wildlife.dense_index(id)};
    REQUIRE(idx.has_value());
    const float f{static_cast<float>(i)};
    CHECK(wildlife.ids()[*idx] == id);
    CHECK(wildlife.positions()[*idx] ==
          sim::TileCoord{static_cast<std::int32_t>(i), static_cast<std::int32_t>(i * 2u)});
    CHECK(wildlife.kinds()[*idx] ==
          ((i % 2u == 0u) ? sim::WildlifeKind::Prey : sim::WildlifeKind::Predator));
    CHECK(wildlife.health()[*idx] == 0.9f - (0.1f * f));
    CHECK(wildlife.aggression()[*idx] == 0.2f + (0.1f * f));
    CHECK(wildlife.attack_cooldowns()[*idx] == static_cast<std::uint16_t>(10u + i));
}

} // namespace

TEST_CASE("WildlifeStorage spawn clamps its inputs and counts each kind") {
    sim::WildlifeStorage wildlife{};
    const sim::WildlifeId wolf{wildlife.spawn(
        sim::WildlifeSpawnDesc{sim::TileCoord{3, 4}, sim::WildlifeKind::Predator, 1.5f, -0.2f})};
    const sim::WildlifeId deer{wildlife.spawn(
        sim::WildlifeSpawnDesc{sim::TileCoord{5, 6}, sim::WildlifeKind::Prey, NAN_F, NAN_F})};

    CHECK(wolf != deer);
    CHECK(wildlife.size() == 2u);
    CHECK(wildlife.count(sim::WildlifeKind::Predator) == 1u);
    CHECK(wildlife.count(sim::WildlifeKind::Prey) == 1u);

    const std::size_t w{*wildlife.dense_index(wolf)};
    CHECK(wildlife.health()[w] == 1.0f);
    CHECK(wildlife.aggression()[w] == 0.0f);
    CHECK(wildlife.hunger()[w] == 0.0f);
    CHECK(wildlife.attack_cooldowns()[w] == 0u);

    // NaN input maps to the clamp's lower bound (audit P2-A), never into a column.
    const std::size_t d{*wildlife.dense_index(deer)};
    CHECK(wildlife.health()[d] == 0.0f);
    CHECK(wildlife.aggression()[d] == 0.0f);
}

TEST_CASE("WildlifeStorage despawn keeps every SoA column aligned after swap-and-pop") {
    sim::WildlifeStorage wildlife{};
    const auto ids{spawn_four(wildlife)};

    // Removing a middle animal moves the last one into its dense slot.
    REQUIRE(wildlife.despawn(ids[1]));
    CHECK(wildlife.size() == 3u);
    CHECK_FALSE(wildlife.is_alive(ids[1]));
    CHECK(wildlife.count(sim::WildlifeKind::Predator) == 1u);
    CHECK(wildlife.count(sim::WildlifeKind::Prey) == 2u);
    CHECK(*wildlife.dense_index(ids[3]) == 1u);
    check_spawned_columns(wildlife, ids[0], 0u);
    check_spawned_columns(wildlife, ids[2], 2u);
    check_spawned_columns(wildlife, ids[3], 3u);

    // Removing the last animal needs no swap.
    REQUIRE(wildlife.despawn(ids[2]));
    check_spawned_columns(wildlife, ids[0], 0u);
    check_spawned_columns(wildlife, ids[3], 3u);

    // A stale handle is refused and changes nothing, even once its slot is reused.
    CHECK_FALSE(wildlife.despawn(ids[1]));
    const sim::WildlifeId reused{wildlife.spawn(sim::WildlifeSpawnDesc{})};
    CHECK_FALSE(wildlife.is_alive(ids[1]));
    CHECK_FALSE(wildlife.despawn(ids[1]));
    CHECK_FALSE(wildlife.set_attack_cooldown(ids[1], 99u));
    CHECK_FALSE(wildlife.apply_damage(ids[1], 0.5f));
    CHECK(wildlife.is_alive(reused));
    CHECK(wildlife.size() == 3u);
    check_spawned_columns(wildlife, ids[0], 0u);
    check_spawned_columns(wildlife, ids[3], 3u);

    wildlife.clear();
    CHECK(wildlife.empty());
    CHECK(wildlife.count(sim::WildlifeKind::Prey) == 0u);
    CHECK(wildlife.count(sim::WildlifeKind::Predator) == 0u);
    CHECK_FALSE(wildlife.is_alive(ids[0]));
    CHECK_FALSE(wildlife.is_alive(reused));
}

TEST_CASE("WildlifeStorage advance_state accrues hunger and counts cooldowns down to zero") {
    sim::WildlifeStorage wildlife{};
    const sim::WildlifeId wolf{wildlife.spawn(
        sim::WildlifeSpawnDesc{sim::TileCoord{0, 0}, sim::WildlifeKind::Predator, 1.0f, 0.8f})};
    REQUIRE(wildlife.set_attack_cooldown(wolf, 2u));

    wildlife.advance_state(4.0f);
    CHECK(wildlife.hunger()[0] == doctest::Approx(4.0f * sim::WildlifeStorage::HUNGER_PER_HOUR));
    CHECK(wildlife.attack_cooldowns()[0] == 1u);

    wildlife.advance_state(4.0f);
    wildlife.advance_state(4.0f);
    CHECK(wildlife.attack_cooldowns()[0] == 0u); // stops at zero, never wraps

    wildlife.advance_state(1000.0f);
    CHECK(wildlife.hunger()[0] == 1.0f); // saturates
}

TEST_CASE("WildlifeStorage advance_state ignores a zero, negative or NaN delta") {
    sim::WildlifeStorage wildlife{};
    const sim::WildlifeId wolf{wildlife.spawn(
        sim::WildlifeSpawnDesc{sim::TileCoord{0, 0}, sim::WildlifeKind::Predator, 1.0f, 0.8f})};
    wildlife.advance_state(8.0f);
    REQUIRE(wildlife.set_attack_cooldown(wolf, 5u));
    const float hunger{wildlife.hunger()[0]};
    REQUIRE(hunger > 0.0f);

    for (const float bad_dt : {0.0f, -1.0f, NAN_F}) {
        CAPTURE(bad_dt);
        wildlife.advance_state(bad_dt);
        CHECK(wildlife.hunger()[0] == hunger);
        CHECK(wildlife.attack_cooldowns()[0] == 5u);
    }
}

TEST_CASE("WildlifeChunkGrid follows engine spawn, move and despawn, including across the seam") {
    sim::SimConfig cfg{};
    cfg.seed = 19001u;
    cfg.world_width_tiles = 64;
    cfg.world_height_tiles = 64;
    cfg.wrap_x = true;
    sim::SimEngine engine{cfg};
    const sim::WildlifeChunkGrid& grid{engine.wildlife_grid()};

    const sim::WildlifeId deer{engine.spawn_wildlife(
        sim::WildlifeSpawnDesc{sim::TileCoord{1, 1}, sim::WildlifeKind::Prey, 1.0f, 0.1f})};
    REQUIRE(engine.wildlife().is_alive(deer));
    const auto in_chunk{[&grid](sim::ChunkCoord chunk, sim::WildlifeId id) {
        for (const sim::WildlifeId occupant : grid.chunk_occupants(chunk)) {
            if (occupant == id) {
                return true;
            }
        }
        return false;
    }};
    CHECK(in_chunk(sim::ChunkCoord{0, 0}, deer));

    // x = -1 wraps to the last column, which is in chunk 1 of a 64-wide world.
    REQUIRE(engine.move_wildlife(deer, sim::TileCoord{-1, 40}));
    CHECK(engine.wildlife().positions()[*engine.wildlife().dense_index(deer)] ==
          sim::TileCoord{63, 40});
    CHECK_FALSE(in_chunk(sim::ChunkCoord{0, 0}, deer));
    CHECK(in_chunk(sim::ChunkCoord{1, 1}, deer));
    CHECK(grid.total_occupants() == 1u);
    sim_test::check_invariants(engine);

    // Off the non-wrapping axis: refused, and the grid does not move.
    CHECK_FALSE(engine.move_wildlife(deer, sim::TileCoord{5, 64}));
    CHECK(in_chunk(sim::ChunkCoord{1, 1}, deer));

    REQUIRE(engine.despawn_wildlife(deer));
    CHECK_FALSE(engine.despawn_wildlife(deer));
    CHECK(grid.total_occupants() == 0u);
    CHECK(engine.wildlife().empty());
    sim_test::check_invariants(engine);
}

TEST_CASE("populate_wildlife places every animal on a walkable tile, the grid in step") {
    sim::SimConfig cfg{};
    cfg.seed = 19002u;
    sim::SimEngine engine{cfg};
    engine.populate_wildlife(200u, 40u);

    CHECK(engine.wildlife().count(sim::WildlifeKind::Prey) == 200u);
    CHECK(engine.wildlife().count(sim::WildlifeKind::Predator) == 40u);
    CHECK(engine.wildlife_grid().total_occupants() == 240u);
    for (const sim::TileCoord pos : engine.wildlife().positions()) {
        CHECK(engine.world().is_walkable(pos));
    }
    sim_test::check_invariants(engine);

    // Same seed, same animals in the same places.
    sim::SimEngine twin{cfg};
    twin.populate_wildlife(200u, 40u);
    CHECK(twin.state_hash() == engine.state_hash());
}

TEST_CASE("populate_wildlife spawns nothing, and does not loop forever, on an all-water world") {
    sim::SimConfig cfg{};
    cfg.seed = 19003u;
    cfg.world_width_tiles = 32;
    cfg.world_height_tiles = 32;
    sim::SimEngine engine{cfg};
    for (std::int32_t y{0}; y < 32; ++y) {
        for (std::int32_t x{0}; x < 32; ++x) {
            (void)engine.world_mut().set_biome(sim::TileCoord{x, y}, sim::BiomeType::Ocean);
        }
    }
    engine.populate_wildlife(50u, 5u);
    CHECK(engine.wildlife().empty());
    CHECK(engine.wildlife_grid().total_occupants() == 0u);
}
