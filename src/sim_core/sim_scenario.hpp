#pragma once

#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/sim_engine.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace sim {

/// Population counts for the reproducible soak scenario shared by sim_cli and the regression
/// tests. Both must build the identical world so a single golden state_hash covers both.
struct SoakScenario {
    std::size_t population{0u};
    std::size_t prey{0u};
    std::size_t predators{0u};
};

/// Chebyshev radius populate_soak_scenario searches around a lattice point for a walkable tile.
inline constexpr std::int32_t SOAK_SPAWN_SEARCH_RADIUS{8};

/// The walkable tile nearest `origin` within SOAK_SPAWN_SEARCH_RADIUS, scanning Chebyshev rings
/// outward, each ring row by row (y, then x). Returns nullopt if every tile in range is water.
// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
[[nodiscard]] inline std::optional<TileCoord> nearest_walkable_spawn(const WorldGrid& world,
                                                                     TileCoord origin) {
    for (std::int32_t r{0}; r <= SOAK_SPAWN_SEARCH_RADIUS; ++r) {
        for (std::int32_t dy{-r}; dy <= r; ++dy) {
            const bool edge_row{dy == -r || dy == r};
            for (std::int32_t dx{-r}; dx <= r; dx += (edge_row || r == 0) ? 1 : 2 * r) {
                const auto tile{world.normalize_coord(TileCoord{origin.x + dx, origin.y + dy})};
                if (tile.has_value() && world.is_walkable(*tile)) {
                    return tile;
                }
            }
        }
    }
    return std::nullopt;
}

/// Populates engine with wildlife, then people on a fixed coordinate lattice wrapped to the
/// world's size. A lattice point on water moves to the nearest walkable tile; a point with no
/// land within SOAK_SPAWN_SEARCH_RADIUS spawns no one (audit P4-I, batch B19).
/// Changing this function changes every soak golden hash.
inline void populate_soak_scenario(SimEngine& engine, const SoakScenario& scenario) {
    if (scenario.prey > 0u || scenario.predators > 0u) {
        engine.populate_wildlife(scenario.prey, scenario.predators);
    }
    const WorldGrid& world{engine.world()};
    const auto width{static_cast<std::size_t>(world.width())};
    const auto height{static_cast<std::size_t>(world.height())};
    for (std::size_t p{0}; p < scenario.population; ++p) {
        const TileCoord lattice{static_cast<std::int32_t>((p * 17u) % width),
                                static_cast<std::int32_t>((p * 31u) % height)};
        const auto tile{nearest_walkable_spawn(world, lattice)};
        if (!tile.has_value()) {
            continue;
        }
        const CognitiveType cog_type{static_cast<CognitiveType>(p % COGNITIVE_TYPE_COUNT)};
        (void)engine.spawn_person(PersonSpawnDesc{
            *tile,
            cog_type,
            (p % 2u == 0u) ? BiologicalSex::Female : BiologicalSex::Male,
            20.0f,
            PersonStorage::DEFAULT_TRAIT_JITTER
        });
    }
}

} // namespace sim
