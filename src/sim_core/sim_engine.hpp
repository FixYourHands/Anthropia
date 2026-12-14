#pragma once

#include "sim_core/agents/person_storage.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/world/chunk_grid.hpp"
#include "sim_core/world/world_grid.hpp"

#include <cstdint>
#include <random>
#include <vector>

namespace sim {

/// Immutable configuration used to construct a deterministic SimEngine world.
struct SimConfig {
    std::uint64_t seed{42u};
    std::int32_t world_width_tiles{ChunkGrid::DEFAULT_WORLD_TILES};
    std::int32_t world_height_tiles{ChunkGrid::DEFAULT_WORLD_TILES};
    bool wrap_x{false};
    float delta_hours{0.25f};
};

/// Top-level headless simulation engine owning all world state and deterministic PRNG.
class SimEngine final {
public:
    explicit SimEngine(const SimConfig& config = {});

    /// Spawns a person into PersonStorage and registers them in ChunkGrid.
    [[nodiscard]] PersonId spawn_person(const PersonSpawnDesc& desc);

    /// Removes a person from both ChunkGrid and PersonStorage.
    bool despawn_person(PersonId id) noexcept;

    /// Moves a live person to a new tile coordinate and updates ChunkGrid buckets.
    bool move_person(PersonId id, TileCoord to);

    /// Advances the simulation by the specified number of fixed-timestep ticks.
    void step(std::uint64_t ticks = 1);

    [[nodiscard]] std::uint64_t tick() const noexcept { return m_tick; }
    [[nodiscard]] float delta_hours() const noexcept { return m_delta_hours; }

    [[nodiscard]] const PersonStorage& people() const noexcept { return m_people; }
    [[nodiscard]] PersonStorage& people_mut() noexcept { return m_people; }

    [[nodiscard]] const ChunkGrid& chunk_grid() const noexcept { return m_chunk_grid; }
    [[nodiscard]] const WorldGrid& world() const noexcept { return m_world; }
    [[nodiscard]] WorldGrid& world_mut() noexcept { return m_world; }
    [[nodiscard]] std::mt19937_64& rng() noexcept { return m_rng; }

private:
    std::mt19937_64 m_rng;
    PersonStorage m_people{};
    ChunkGrid m_chunk_grid;
    WorldGrid m_world;
    std::vector<PersonId> m_scratch_neighbors{};
    std::uint64_t m_tick{0};
    float m_delta_hours{0.25f};
};

} // namespace sim
