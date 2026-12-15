#pragma once

#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/sim_engine.hpp"

#include <cstddef>
#include <cstdint>

namespace sim {

/// Population counts for the reproducible soak scenario shared by sim_cli and the regression
/// tests. Both must build the identical world so a single golden state_hash covers both.
struct SoakScenario {
    std::size_t population{0u};
    std::size_t prey{0u};
    std::size_t predators{0u};
};

/// Populates engine with wildlife, then people on a fixed coordinate lattice.
/// NOTE: the lattice ignores walkability and assumes a 256-wide world (audit P4-I, batch B19).
/// Changing this function changes every soak golden hash.
inline void populate_soak_scenario(SimEngine& engine, const SoakScenario& scenario) {
    if (scenario.prey > 0u || scenario.predators > 0u) {
        engine.populate_wildlife(scenario.prey, scenario.predators);
    }
    for (std::size_t p{0}; p < scenario.population; ++p) {
        const std::int32_t coord_x{static_cast<std::int32_t>((p * 17u) % 256u)};
        const std::int32_t coord_y{static_cast<std::int32_t>((p * 31u) % 256u)};
        const CognitiveType cog_type{static_cast<CognitiveType>(p % COGNITIVE_TYPE_COUNT)};
        (void)engine.spawn_person(PersonSpawnDesc{
            TileCoord{coord_x, coord_y},
            cog_type,
            (p % 2u == 0u) ? BiologicalSex::Female : BiologicalSex::Male,
            20.0f,
            PersonStorage::DEFAULT_TRAIT_JITTER
        });
    }
}

} // namespace sim
