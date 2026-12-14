#include "sim_core/sim_engine.hpp"

#include "sim_core/agents/utility_ai_tables.hpp"

#include <cstddef>

namespace sim {

SimEngine::SimEngine(const SimConfig& config)
    : m_rng{config.seed},
      m_chunk_grid{config.world_width_tiles, config.world_height_tiles, config.wrap_x},
      m_world{config.world_width_tiles, config.world_height_tiles, config.wrap_x},
      m_delta_hours{config.delta_hours > 0.0f ? config.delta_hours : 0.25f} {
    m_world.generate_procedural(config.seed);
    m_scratch_neighbors.reserve(64);
}

PersonId SimEngine::spawn_person(const PersonSpawnDesc& desc) {
    const PersonId id{m_people.spawn(desc, m_rng)};
    m_chunk_grid.insert(id, desc.position);
    return id;
}

bool SimEngine::despawn_person(PersonId id) noexcept {
    const auto idx{m_people.dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    const TileCoord pos{m_people.positions()[*idx]};
    m_chunk_grid.remove(id, pos);
    return m_people.despawn(id);
}

bool SimEngine::move_person(PersonId id, TileCoord to) {
    const auto idx{m_people.dense_index(id)};
    const auto norm{m_world.normalize_coord(to)};
    if (!idx.has_value() || !norm.has_value()) {
        return false;
    }
    const TileCoord from{m_people.positions()[*idx]};
    m_chunk_grid.move(id, from, *norm);
    return m_people.set_position(id, *norm);
}

void SimEngine::step(std::uint64_t ticks) {
    for (std::uint64_t t{0}; t < ticks; ++t) {
        m_world.advance_ecology(m_delta_hours);
        m_people.advance_needs_and_emotions(m_delta_hours);

        const std::size_t pop{m_people.size()};
        const auto ids{m_people.ids()};
        const auto positions{m_people.positions()};
        const auto locks{m_people.action_lock_ticks()};

        for (std::size_t i{0}; i < pop; ++i) {
            if (locks[i] > 0u) {
                continue;
            }
            m_chunk_grid.query_chunk_radius(positions[i], 1, m_scratch_neighbors);
            const bool has_company{m_scratch_neighbors.size() > 1u};
            const bool food_nearby{m_world.has_flora_in_chunk_radius(positions[i], 1)};
            const bool water_nearby{m_world.has_water_in_chunk_radius(positions[i], 1)};
            const ActionId chosen{
                m_people.evaluate_utility_action(i, false, food_nearby, water_nearby, has_company)};
            const std::uint16_t lock_duration{ACTION_METADATA[to_index(chosen)].min_lock_ticks};
            m_people.set_action(ids[i], chosen, lock_duration);
        }

        ++m_tick;
    }
}

} // namespace sim
