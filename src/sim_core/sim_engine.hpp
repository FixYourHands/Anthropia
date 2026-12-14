#pragma once

#include "sim_core/agents/person_storage.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/world/chunk_grid.hpp"
#include "sim_core/world/wildlife_storage.hpp"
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

    /// Spawns a wildlife entity into WildlifeStorage and registers it in WildlifeChunkGrid.
    [[nodiscard]] WildlifeId spawn_wildlife(const WildlifeSpawnDesc& desc);

    /// Removes a wildlife entity from both WildlifeChunkGrid and WildlifeStorage.
    bool despawn_wildlife(WildlifeId id) noexcept;

    /// Moves a live wildlife entity to a new tile coordinate and updates WildlifeChunkGrid.
    bool move_wildlife(WildlifeId id, TileCoord to);

    /// Deterministically populates walkable tiles with initial prey and predators.
    void populate_wildlife(std::size_t prey_count, std::size_t predator_count);

    /// Advances the simulation by the specified number of fixed-timestep ticks.
    void step(std::uint64_t ticks = 1);

    [[nodiscard]] std::uint64_t tick() const noexcept { return m_tick; }
    [[nodiscard]] float delta_hours() const noexcept { return m_delta_hours; }

    [[nodiscard]] const PersonStorage& people() const noexcept { return m_people; }
    [[nodiscard]] PersonStorage& people_mut() noexcept { return m_people; }

    [[nodiscard]] const WildlifeStorage& wildlife() const noexcept { return m_wildlife; }
    [[nodiscard]] WildlifeStorage& wildlife_mut() noexcept { return m_wildlife; }

    [[nodiscard]] const ChunkGrid& chunk_grid() const noexcept { return m_chunk_grid; }
    [[nodiscard]] const WildlifeChunkGrid& wildlife_grid() const noexcept {
        return m_wildlife_grid;
    }
    [[nodiscard]] const WorldGrid& world() const noexcept { return m_world; }
    [[nodiscard]] WorldGrid& world_mut() noexcept { return m_world; }
    [[nodiscard]] std::mt19937_64& rng() noexcept { return m_rng; }

private:
    struct NearbyWildlife {
        WildlifeId predator_id{};
        TileCoord predator_pos{};
        std::int32_t predator_dist{0};
        WildlifeId prey_id{};
        TileCoord prey_pos{};
        std::int32_t prey_dist{0};
    };

    void step_wildlife();
    void step_people();
    void prune_dead_entities() noexcept;
    [[nodiscard]] NearbyWildlife scan_nearby_wildlife(TileCoord pos,
                                                        std::int32_t max_radius);
    void execute_person_action(std::size_t dense_idx, const NearbyWildlife& nearby);
    [[nodiscard]] std::optional<TileCoord> random_walkable_step(TileCoord from);

    std::mt19937_64 m_rng;
    PersonStorage m_people{};
    WildlifeStorage m_wildlife{};
    ChunkGrid m_chunk_grid;
    WildlifeChunkGrid m_wildlife_grid;
    WorldGrid m_world;
    std::vector<PersonId> m_scratch_neighbors{};
    std::vector<WildlifeId> m_scratch_wildlife{};
    std::vector<PersonId> m_scratch_dead_people{};
    std::vector<WildlifeId> m_scratch_dead_wildlife{};
    std::uint64_t m_tick{0};
    float m_delta_hours{0.25f};
};

} // namespace sim
