#pragma once

#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/world/wildlife_storage.hpp"
#include "sim_core/world/world_grid.hpp"

#include <cstdint>
#include <optional>
#include <variant>

namespace sim {

// Director commands (audit P1-O, batch B11). Code outside sim_core never mutates the engine
// directly: it builds a SimCommand, SimEngine::enqueue stores it, and the engine applies it
// between ticks and records it with its tick, so a session can be replayed from its log.

/// Stress added by the Director's "Spike Stress" brush and Inspector button.
inline constexpr float DIRECTOR_STRESS_SPIKE{0.35f};
/// Fear spike and stress delta of the Director's "Threaten" brush and Inspector button.
inline constexpr float DIRECTOR_THREAT_FEAR{0.75f};
inline constexpr float DIRECTOR_THREAT_STRESS{0.25f};

/// Spawns one person. Trait and name draws come from a keyed stream, never the engine's PRNG.
struct SpawnPerson {
    PersonSpawnDesc desc{};
};

enum class SpawnLayout : std::uint8_t { Cluster, Scatter };

/// Spawns up to `count` people. Cluster: every other tile of the 17x17 block around `anchor`
/// (at most 81 people). Scatter: random walkable tiles anywhere in the world (`anchor` unused).
/// Person i gets director_spawn_identity(first_spawn_index + i). Every draw comes from a stream
/// keyed on (seed, tick, command sequence), so the batch never touches the engine's PRNG.
struct SpawnBatch {
    std::uint32_t count{0u};
    TileCoord anchor{0, 0};
    std::uint64_t first_spawn_index{0u};
    SpawnLayout layout{SpawnLayout::Scatter};
};

struct SpawnWildlife {
    WildlifeSpawnDesc desc{};
};

/// Sets a tile's biome. Ignored if the tile is outside the world.
struct PaintBiome {
    TileCoord tile{0, 0};
    BiomeType biome{BiomeType::Grassland};
};

/// Adds `delta` to a person's stress and refreshes their Inferior Grip. Ignored if stale.
struct AdjustStress {
    PersonId person{};
    float delta{DIRECTOR_STRESS_SPIKE};
};

/// Applies a threat interrupt from `source` to a person. Ignored if stale.
struct Threaten {
    PersonId person{};
    TileCoord source{0, 0};
};

using SimCommand =
    std::variant<SpawnPerson, SpawnBatch, SpawnWildlife, PaintBiome, AdjustStress, Threaten>;

/// One applied command. `sequence` counts every command the engine has applied, so it is unique
/// and also keys the command's random stream.
struct CommandRecord {
    std::uint64_t tick{0u};
    std::uint64_t sequence{0u};
    SimCommand command{};
    /// The first person a SpawnPerson or SpawnBatch created (invalid if none).
    PersonId first_spawned_person{};
    std::uint32_t spawned_people{0u};
};

/// Cognitive type and sex of the Director's n-th spawned person: types cycle through all 16 and
/// sexes alternate, starting Female. The one definition of the Director's spawn cycling.
struct SpawnIdentity {
    CognitiveType cognitive_type{CognitiveType::INTP};
    BiologicalSex sex{BiologicalSex::Female};
};

[[nodiscard]] constexpr SpawnIdentity director_spawn_identity(
    std::uint64_t spawn_index, std::optional<CognitiveType> forced_type = std::nullopt) noexcept {
    const CognitiveType cycled{static_cast<CognitiveType>(spawn_index % COGNITIVE_TYPE_COUNT)};
    return SpawnIdentity{forced_type.value_or(cycled),
                         (spawn_index % 2u == 0u) ? BiologicalSex::Female : BiologicalSex::Male};
}

} // namespace sim
