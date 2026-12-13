#pragma once

#include "sim_core/core/sim_types.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace sim {

/// Fixed-size 32x32 tile spatial hash grid storing live PersonIds per chunk.
/// Eliminates O(N^2) all-agent scans during local Utility AI and threat queries.
class ChunkGrid final {
public:
    static constexpr std::int32_t CHUNK_SIZE{32};
    static constexpr std::int32_t DEFAULT_WORLD_TILES{256};

    explicit ChunkGrid(std::int32_t width_tiles = DEFAULT_WORLD_TILES,
                       std::int32_t height_tiles = DEFAULT_WORLD_TILES,
                       bool wrap_x = false) noexcept;

    /// Maps a tile coordinate into its owning chunk coordinate.
    [[nodiscard]] ChunkCoord world_to_chunk(TileCoord pos) const noexcept;

    /// Inserts a PersonId into the chunk corresponding to pos.
    void insert(PersonId id, TileCoord pos);

    /// Removes a PersonId from the chunk corresponding to pos using swap-and-pop.
    bool remove(PersonId id, TileCoord pos) noexcept;

    /// Updates a PersonId's spatial bucket when moving from one tile to another.
    void move(PersonId id, TileCoord from, TileCoord to);

    /// Returns a read-only view of all occupants inside the given chunk.
    [[nodiscard]] std::span<const PersonId> chunk_occupants(ChunkCoord chunk) const noexcept;

    /// Appends all occupants within +/- chunk_radius chunks around center into out_ids.
    /// Clears out_ids first while preserving its capacity to avoid hot-loop allocations.
    void query_chunk_radius(TileCoord center, std::int32_t chunk_radius,
                            std::vector<PersonId>& out_ids) const;

    /// Clears all occupant buckets without releasing bucket vector allocations.
    void clear() noexcept;

    [[nodiscard]] std::int32_t width_tiles() const noexcept { return m_width_tiles; }
    [[nodiscard]] std::int32_t height_tiles() const noexcept { return m_height_tiles; }
    [[nodiscard]] std::int32_t chunks_x() const noexcept { return m_chunks_x; }
    [[nodiscard]] std::int32_t chunks_y() const noexcept { return m_chunks_y; }
    [[nodiscard]] bool wrap_x() const noexcept { return m_wrap_x; }
    [[nodiscard]] std::size_t total_occupants() const noexcept;

private:
    [[nodiscard]] std::size_t flat_chunk_index(ChunkCoord chunk) const noexcept;
    [[nodiscard]] bool is_valid_chunk(ChunkCoord chunk) const noexcept;

    std::int32_t m_width_tiles{DEFAULT_WORLD_TILES};
    std::int32_t m_height_tiles{DEFAULT_WORLD_TILES};
    std::int32_t m_chunks_x{DEFAULT_WORLD_TILES / CHUNK_SIZE};
    std::int32_t m_chunks_y{DEFAULT_WORLD_TILES / CHUNK_SIZE};
    bool m_wrap_x{false};
    std::vector<std::vector<PersonId>> m_buckets{};
};

} // namespace sim
