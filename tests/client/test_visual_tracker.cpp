#include "game_client/render/iso_projection.hpp"
#include "game_client/render/terrain_cache.hpp"
#include "game_client/render/visual_tracker.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/world/world_grid.hpp"

#include <doctest/doctest.h>

namespace {

using sim::TileCoord;
using sim::client::tile_to_world;
using sim::client::VisualTracker;

constexpr float EPS{1.0e-3f};

[[nodiscard]] float lift_of(const sim::SimEngine& engine, TileCoord tile) {
    return sim::client::compute_visual_elev_px(engine.world().biome(tile),
                                               engine.world().elevation(tile));
}

} // namespace

TEST_CASE("VisualTracker glides from one sync to the next on its clock alone") {
    sim::SimEngine engine{sim::SimConfig{7u, 64, 64, false, 0.25f}};
    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{TileCoord{10, 10}})};
    REQUIRE(pid.is_valid());

    VisualTracker tracker{};
    tracker.sync(engine.world(), engine.people(), engine.wildlife(), 1.0f, false);
    REQUIRE(engine.move_person(pid, TileCoord{11, 10}));
    // One sync per sim tick.
    tracker.sync(engine.world(), engine.people(), engine.wildlife(), 1.0f, false);

    const sim::client::Vec2f from{tile_to_world(TileCoord{10, 10})};
    const sim::client::Vec2f to{tile_to_world(TileCoord{11, 10})};
    const TileCoord now{11, 10};

    // No further sync: frames only advance the clock, and the pose follows it.
    sim::client::EntityVisualPose pose{tracker.person_pose(pid, now)};
    CHECK(pose.world_pos.x == doctest::Approx(from.x).epsilon(EPS));
    CHECK(pose.is_moving);

    tracker.advance_clock(0.5f);
    pose = tracker.person_pose(pid, now);
    CHECK(pose.world_pos.x > from.x);
    CHECK(pose.world_pos.x < to.x);
    CHECK(pose.facing_right);

    tracker.advance_clock(0.6f);
    pose = tracker.person_pose(pid, now);
    CHECK(pose.world_pos.x == doctest::Approx(to.x).epsilon(EPS));
    CHECK(pose.world_pos.y == doctest::Approx(to.y).epsilon(EPS));
    CHECK_FALSE(pose.is_moving);
}

TEST_CASE("VisualTracker snaps instead of gliding when asked or after a long jump") {
    sim::SimEngine engine{sim::SimConfig{7u, 64, 64, false, 0.25f}};
    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{TileCoord{10, 10}})};
    REQUIRE(pid.is_valid());
    VisualTracker tracker{};
    tracker.sync(engine.world(), engine.people(), engine.wildlife(), 1.0f, false);

    REQUIRE(engine.move_person(pid, TileCoord{11, 10}));
    tracker.sync(engine.world(), engine.people(), engine.wildlife(), 1.0f, true);
    CHECK_FALSE(tracker.person_pose(pid, TileCoord{11, 10}).is_moving);

    REQUIRE(engine.move_person(pid, TileCoord{30, 30}));
    tracker.sync(engine.world(), engine.people(), engine.wildlife(), 1.0f, false);
    const sim::client::EntityVisualPose pose{tracker.person_pose(pid, TileCoord{30, 30})};
    CHECK_FALSE(pose.is_moving);
    CHECK(pose.world_pos.x == doctest::Approx(tile_to_world(TileCoord{30, 30}).x).epsilon(EPS));
}

TEST_CASE("VisualTracker interpolates the terrain lift with the glide (audit B25)") {
    sim::SimEngine engine{sim::SimConfig{7u, 64, 64, false, 0.25f}};
    const TileCoord low{10, 10};
    const TileCoord high{11, 10};
    REQUIRE(engine.world_mut().set_biome(low, sim::BiomeType::River));
    REQUIRE(engine.world_mut().set_biome(high, sim::BiomeType::Mountain));
    const float low_px{lift_of(engine, low)};
    const float high_px{lift_of(engine, high)};
    REQUIRE(high_px - low_px >= 10.0f); // River -2 px, Mountain >= 8 px

    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{low})};
    REQUIRE(pid.is_valid());
    VisualTracker tracker{};
    tracker.sync(engine.world(), engine.people(), engine.wildlife(), 1.0f, false);
    CHECK(tracker.person_pose(pid, low).elevation_px == doctest::Approx(low_px));

    REQUIRE(engine.move_person(pid, high));
    tracker.sync(engine.world(), engine.people(), engine.wildlife(), 1.0f, false);

    // The step starts at the old tile's lift instead of jumping to the mountain's.
    CHECK(tracker.person_pose(pid, high).elevation_px == doctest::Approx(low_px));

    tracker.advance_clock(0.5f);
    const float mid{tracker.person_pose(pid, high).elevation_px};
    CHECK(mid > low_px + 1.0f);
    CHECK(mid < high_px - 1.0f);

    tracker.advance_clock(0.6f);
    CHECK(tracker.person_pose(pid, high).elevation_px == doctest::Approx(high_px));
}

TEST_CASE("VisualTracker lifts a still entity when its tile is repainted") {
    sim::SimEngine engine{sim::SimConfig{7u, 64, 64, false, 0.25f}};
    const TileCoord tile{12, 12};
    REQUIRE(engine.world_mut().set_biome(tile, sim::BiomeType::River));
    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{tile})};
    REQUIRE(pid.is_valid());
    VisualTracker tracker{};
    tracker.sync(engine.world(), engine.people(), engine.wildlife(), 1.0f, false);

    REQUIRE(engine.world_mut().set_biome(tile, sim::BiomeType::Mountain));
    tracker.sync(engine.world(), engine.people(), engine.wildlife(), 1.0f, false);
    const sim::client::EntityVisualPose pose{tracker.person_pose(pid, tile)};
    CHECK(pose.elevation_px == doctest::Approx(lift_of(engine, tile)));
    CHECK_FALSE(pose.is_moving);
}
