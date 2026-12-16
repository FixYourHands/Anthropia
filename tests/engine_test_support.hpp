#pragma once

#include "sim_core/sim_engine.hpp"

#include <doctest/doctest.h>

#include <cstdint>

namespace sim_test {

/// Asserts that every SimEngine cross-structure invariant holds, printing the violations if not.
inline void check_invariants(const sim::SimEngine& engine) {
    const sim::InvariantReport report{engine.validate_invariants()};
    CHECK_MESSAGE(report.ok(), sim::describe(report));
}

/// A square, non-wrapping test world with the default 0.25 h tick (audit P4-M: named fields
/// instead of positional booleans).
[[nodiscard]] inline sim::SimConfig
make_config(std::uint64_t seed, std::int32_t size,
            sim::KnowledgePreset preset = sim::KnowledgePreset::BasicInstincts) {
    return sim::SimConfig{
        .seed = seed,
        .world_width_tiles = size,
        .world_height_tiles = size,
        .knowledge_preset = preset,
    };
}

/// `make_flat_world` argument for a world with no river column.
inline constexpr std::int32_t NO_RIVER{-1};

/// Paints every tile `biome`, except column `river_x`, which becomes River. Tiles are painted
/// row by row, the order the hand-written loops used, so the resulting world is the same.
inline void make_flat_world(sim::SimEngine& engine, sim::BiomeType biome,
                            std::int32_t river_x = NO_RIVER) {
    const std::int32_t width{engine.world().width()};
    const std::int32_t height{engine.world().height()};
    for (std::int32_t y{0}; y < height; ++y) {
        for (std::int32_t x{0}; x < width; ++x) {
            (void)engine.world_mut().set_biome(sim::TileCoord{x, y},
                                               x == river_x ? sim::BiomeType::River : biome);
        }
    }
}

} // namespace sim_test
