#include "game_client/render/iso_projection.hpp"
#include "game_client/render/visual_tracker.hpp"
#include "sim_core/sim_engine.hpp"

#include <doctest/doctest.h>

namespace {

using sim::TileCoord;
using sim::client::tile_to_world;
using sim::client::VisualTracker;

constexpr float EPS{1.0e-3f};

} // namespace

TEST_CASE("VisualTracker glides from one sync to the next on its clock alone") {
    sim::SimEngine engine{sim::SimConfig{7u, 64, 64, false, 0.25f}};
    const sim::PersonId pid{engine.spawn_person(sim::PersonSpawnDesc{TileCoord{10, 10}})};
    REQUIRE(pid.is_valid());

    VisualTracker tracker{};
    tracker.sync(engine.people(), engine.wildlife(), 1.0f, false);
    REQUIRE(engine.move_person(pid, TileCoord{11, 10}));
    tracker.sync(engine.people(), engine.wildlife(), 1.0f, false); // one sync per sim tick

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
    tracker.sync(engine.people(), engine.wildlife(), 1.0f, false);

    REQUIRE(engine.move_person(pid, TileCoord{11, 10}));
    tracker.sync(engine.people(), engine.wildlife(), 1.0f, true);
    CHECK_FALSE(tracker.person_pose(pid, TileCoord{11, 10}).is_moving);

    REQUIRE(engine.move_person(pid, TileCoord{30, 30}));
    tracker.sync(engine.people(), engine.wildlife(), 1.0f, false);
    const sim::client::EntityVisualPose pose{tracker.person_pose(pid, TileCoord{30, 30})};
    CHECK_FALSE(pose.is_moving);
    CHECK(pose.world_pos.x == doctest::Approx(tile_to_world(TileCoord{30, 30}).x).epsilon(EPS));
}
