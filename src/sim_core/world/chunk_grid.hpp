#pragma once

#include "sim_core/core/sim_types.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace sim {

inline constexpr std::int32_t GRID_CHUNK_SIZE{32};

/// The width in tiles that every grid of a world uses for a requested width: at least one chunk,
/// and on a wrap_x world a whole number of chunks, so that no narrow chunk sits on the seam
/// (audit Pass 1 P3). WorldGrid, ChunkGrid and WildlifeChunkGrid all size themselves with it.
[[nodiscard]] constexpr std::int32_t grid_width_tiles(std::int32_t requested,
                                                      bool wrap_x) noexcept {
    const std::int32_t width{std::max(GRID_CHUNK_SIZE, requested)};
    return wrap_x ? ((width + GRID_CHUNK_SIZE - 1) / GRID_CHUNK_SIZE) * GRID_CHUNK_SIZE : width;
}

/// Fixed-size 32x32 tile spatial hash grid storing live entity handles per chunk.
/// Eliminates O(N^2) all-agent scans during local Utility AI and threat queries.
template <typename IdType>
class SpatialChunkGrid final {
public:
    static constexpr std::int32_t CHUNK_SIZE{GRID_CHUNK_SIZE};
    static constexpr std::int32_t DEFAULT_WORLD_TILES{256};

    explicit SpatialChunkGrid(std::int32_t width_tiles = DEFAULT_WORLD_TILES,
                              std::int32_t height_tiles = DEFAULT_WORLD_TILES,
                              bool wrap_x = false) noexcept;

    /// Maps a tile coordinate into its owning chunk coordinate.
    [[nodiscard]] ChunkCoord world_to_chunk(TileCoord pos) const noexcept;

    /// Inserts an entity handle into the chunk corresponding to pos.
    void insert(IdType id, TileCoord pos);

    /// Removes an entity handle from the chunk corresponding to pos using swap-and-pop.
    bool remove(IdType id, TileCoord pos) noexcept;

    /// Updates an entity handle's spatial bucket when moving from one tile to another. Returns
    /// false, and leaves every bucket unchanged, if id is invalid or if a move across chunks
    /// does not find id in from's bucket (the caller's stored position was out of sync).
    [[nodiscard]] bool move(IdType id, TileCoord from, TileCoord to);

    /// Returns a read-only view of all occupants inside the given chunk.
    [[nodiscard]] std::span<const IdType> chunk_occupants(ChunkCoord chunk) const noexcept;

    /// Appends all occupants within +/- chunk_radius chunks around center into out_ids.
    /// Clears out_ids first while preserving its capacity to avoid hot-loop allocations.
    void query_chunk_radius(TileCoord center, std::int32_t chunk_radius,
                            std::vector<IdType>& out_ids) const;

    /// Number of occupants within +/- chunk_radius chunks around center: the size of what
    /// query_chunk_radius would return, read from bucket sizes without copying any ids.
    [[nodiscard]] std::size_t count_chunk_radius(TileCoord center,
                                                 std::int32_t chunk_radius) const noexcept;

    /// Visits at most max_visits occupants within +/- chunk_radius chunks around center: the
    /// center's own chunk first, then the others in query_chunk_radius order. Each bucket is
    /// entered at index start % size and walked cyclically, so a different start samples a
    /// different subset of a crowded chunk. visitor(id) returns true to stop early. The visitor
    /// must not insert, move or remove occupants. Returns the number of occupants visited.
    template <typename Visitor>
    std::size_t visit_chunk_radius(TileCoord center, std::int32_t chunk_radius,
                                   std::uint64_t start, std::size_t max_visits,
                                   Visitor&& visitor) const;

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

    /// Calls fn(flat_chunk_index) once for every chunk within +/- chunk_radius of center's
    /// chunk, rows top to bottom and columns west to east, wrapping east-west if wrap_x is set.
    template <typename Fn>
    void for_each_chunk_in_radius(TileCoord center, std::int32_t chunk_radius, Fn&& fn) const;

    std::int32_t m_width_tiles{DEFAULT_WORLD_TILES};
    std::int32_t m_height_tiles{DEFAULT_WORLD_TILES};
    std::int32_t m_chunks_x{DEFAULT_WORLD_TILES / CHUNK_SIZE};
    std::int32_t m_chunks_y{DEFAULT_WORLD_TILES / CHUNK_SIZE};
    bool m_wrap_x{false};
    std::vector<std::vector<IdType>> m_buckets{};
};

// NOLINTBEGIN(readability-function-size): pre-B23 size debt, split when next touched
template <typename IdType>
template <typename Fn>
void SpatialChunkGrid<IdType>::for_each_chunk_in_radius(TileCoord center,
                                                        std::int32_t chunk_radius,
                                                        Fn&& fn) const {
    if (chunk_radius < 0) {
        return;
    }
    const ChunkCoord center_chunk{world_to_chunk(center)};
    const std::int32_t min_y{std::max(0, center_chunk.y - chunk_radius)};
    const std::int32_t max_y{std::min(m_chunks_y - 1, center_chunk.y + chunk_radius)};

    // A radius that spans the whole wrapped width visits each column once, not twice.
    const bool full_width{m_wrap_x && ((2 * chunk_radius) + 1 >= m_chunks_x)};
    const std::int32_t min_dx{full_width ? 0 : -chunk_radius};
    const std::int32_t max_dx{full_width ? (m_chunks_x - 1) : chunk_radius};

    for (std::int32_t cy{min_y}; cy <= max_y; ++cy) {
        for (std::int32_t dx{min_dx}; dx <= max_dx; ++dx) {
            std::int32_t cx{center_chunk.x + dx};
            if (cx < 0 || cx >= m_chunks_x) {
                if (!m_wrap_x) {
                    continue;
                }
                cx = ((cx % m_chunks_x) + m_chunks_x) % m_chunks_x;
            }
            fn(flat_chunk_index(ChunkCoord{cx, cy}));
        }
    }
}
// NOLINTEND(readability-function-size)

template <typename IdType>
template <typename Visitor>
std::size_t SpatialChunkGrid<IdType>::visit_chunk_radius(TileCoord center,
                                                         std::int32_t chunk_radius,
                                                         std::uint64_t start,
                                                         std::size_t max_visits,
                                                         Visitor&& visitor) const {
    std::size_t visited{0u};
    bool stopped{chunk_radius < 0 || max_visits == 0u};

    const auto visit_bucket{[&](std::size_t flat_idx) {
        const std::vector<IdType>& bucket{m_buckets[flat_idx]};
        const std::size_t count{bucket.size()};
        if (stopped || count == 0u) {
            return;
        }
        std::size_t idx{static_cast<std::size_t>(start % count)};
        for (std::size_t k{0u}; k < count; ++k) {
            ++visited;
            if (visitor(bucket[idx]) || visited >= max_visits) {
                stopped = true;
                return;
            }
            idx = (idx + 1u == count) ? 0u : idx + 1u;
        }
    }};

    const std::size_t own_idx{flat_chunk_index(world_to_chunk(center))};
    visit_bucket(own_idx);
    for_each_chunk_in_radius(center, chunk_radius, [&](std::size_t flat_idx) {
        if (flat_idx != own_idx) {
            visit_bucket(flat_idx);
        }
    });
    return visited;
}

using ChunkGrid = SpatialChunkGrid<PersonId>;
using WildlifeChunkGrid = SpatialChunkGrid<WildlifeId>;

} // namespace sim
