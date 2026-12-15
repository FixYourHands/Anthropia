#include <doctest/doctest.h>

#include "sim_core/world/chunk_grid.hpp"

#include <vector>

TEST_CASE("ChunkGrid 32x32 coordinate mapping and boundary clamping") {
    const sim::ChunkGrid grid{256, 256, false};
    CHECK(grid.chunks_x() == 8);
    CHECK(grid.chunks_y() == 8);

    CHECK(grid.world_to_chunk(sim::TileCoord{0, 0}) == sim::ChunkCoord{0, 0});
    CHECK(grid.world_to_chunk(sim::TileCoord{31, 31}) == sim::ChunkCoord{0, 0});
    CHECK(grid.world_to_chunk(sim::TileCoord{32, 32}) == sim::ChunkCoord{1, 1});
    CHECK(grid.world_to_chunk(sim::TileCoord{-10, -5}) == sim::ChunkCoord{0, 0});
    CHECK(grid.world_to_chunk(sim::TileCoord{500, 500}) == sim::ChunkCoord{7, 7});
}

TEST_CASE("ChunkGrid insert, move, remove, and radius queries") {
    sim::ChunkGrid grid{256, 256, false};
    const sim::PersonId p1{0u, 1u};
    const sim::PersonId p2{1u, 1u};
    const sim::PersonId p3{2u, 1u};

    grid.insert(p1, sim::TileCoord{5, 5});
    grid.insert(p2, sim::TileCoord{35, 5});
    grid.insert(p3, sim::TileCoord{200, 200});
    CHECK(grid.total_occupants() == 3);

    std::vector<sim::PersonId> scratch{};
    grid.query_chunk_radius(sim::TileCoord{5, 5}, 1, scratch);
    CHECK(scratch.size() == 2);

    // Moving within the same chunk keeps total unchanged and keeps p1 in chunk (0,0).
    CHECK(grid.move(p1, sim::TileCoord{5, 5}, sim::TileCoord{12, 18}));
    CHECK(grid.chunk_occupants(sim::ChunkCoord{0, 0}).size() == 1);

    // Moving across chunk boundary transfers bucket cleanly.
    CHECK(grid.move(p1, sim::TileCoord{12, 18}, sim::TileCoord{100, 100}));
    CHECK(grid.chunk_occupants(sim::ChunkCoord{0, 0}).empty());
    CHECK(grid.chunk_occupants(sim::ChunkCoord{3, 3}).size() == 1);

    // A stale "from" must not add a second entry for p1 (audit P1-D: chunk_grid.cpp ignored the
    // result of remove and duplicated the handle).
    CHECK_FALSE(grid.move(p1, sim::TileCoord{5, 5}, sim::TileCoord{200, 5}));
    CHECK(grid.total_occupants() == 3);
    CHECK(grid.chunk_occupants(sim::ChunkCoord{6, 0}).empty());

    CHECK(grid.remove(p1, sim::TileCoord{100, 100}));
    CHECK_FALSE(grid.remove(p1, sim::TileCoord{100, 100}));
    CHECK(grid.total_occupants() == 2);
}

TEST_CASE("ChunkGrid cylindrical wrap_x wraps east-west queries without duplicates") {
    sim::ChunkGrid wrapped{128, 128, true};
    const sim::PersonId west{0u, 1u};
    const sim::PersonId east{1u, 1u};

    wrapped.insert(west, sim::TileCoord{2, 10});
    wrapped.insert(east, sim::TileCoord{126, 10});

    std::vector<sim::PersonId> scratch{};
    wrapped.query_chunk_radius(sim::TileCoord{2, 10}, 1, scratch);
    CHECK(scratch.size() == 2);

    // Large radius should not duplicate wrapped buckets.
    wrapped.query_chunk_radius(sim::TileCoord{2, 10}, 10, scratch);
    CHECK(scratch.size() == 2);
}
