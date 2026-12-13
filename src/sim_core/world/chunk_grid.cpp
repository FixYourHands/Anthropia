#include "sim_core/world/chunk_grid.hpp"

#include <algorithm>

namespace sim {

namespace {

[[nodiscard]] std::int32_t positive_mod(std::int32_t value, std::int32_t divisor) noexcept {
    const std::int32_t rem{value % divisor};
    return rem < 0 ? rem + divisor : rem;
}

[[nodiscard]] std::int32_t clamp_int(std::int32_t value, std::int32_t min_val,
                                     std::int32_t max_val) noexcept {
    if (value < min_val) {
        return min_val;
    }
    if (value > max_val) {
        return max_val;
    }
    return value;
}

} // namespace

ChunkGrid::ChunkGrid(std::int32_t width_tiles, std::int32_t height_tiles, bool wrap_x) noexcept
    : m_width_tiles{std::max(CHUNK_SIZE, width_tiles)},
      m_height_tiles{std::max(CHUNK_SIZE, height_tiles)},
      m_chunks_x{(m_width_tiles + CHUNK_SIZE - 1) / CHUNK_SIZE},
      m_chunks_y{(m_height_tiles + CHUNK_SIZE - 1) / CHUNK_SIZE},
      m_wrap_x{wrap_x},
      m_buckets(static_cast<std::size_t>(m_chunks_x) * static_cast<std::size_t>(m_chunks_y)) {}

ChunkCoord ChunkGrid::world_to_chunk(TileCoord pos) const noexcept {
    const std::int32_t tile_x{m_wrap_x ? positive_mod(pos.x, m_width_tiles)
                                       : clamp_int(pos.x, 0, m_width_tiles - 1)};
    const std::int32_t tile_y{clamp_int(pos.y, 0, m_height_tiles - 1)};
    return ChunkCoord{tile_x / CHUNK_SIZE, tile_y / CHUNK_SIZE};
}

void ChunkGrid::insert(PersonId id, TileCoord pos) {
    if (!id.is_valid()) {
        return;
    }
    const ChunkCoord chunk{world_to_chunk(pos)};
    m_buckets[flat_chunk_index(chunk)].push_back(id);
}

bool ChunkGrid::remove(PersonId id, TileCoord pos) noexcept {
    if (!id.is_valid()) {
        return false;
    }
    const ChunkCoord chunk{world_to_chunk(pos)};
    auto& bucket{m_buckets[flat_chunk_index(chunk)]};
    for (std::size_t i{0}; i < bucket.size(); ++i) {
        if (bucket[i] == id) {
            bucket[i] = bucket.back();
            bucket.pop_back();
            return true;
        }
    }
    return false;
}

void ChunkGrid::move(PersonId id, TileCoord from, TileCoord to) {
    if (!id.is_valid()) {
        return;
    }
    const ChunkCoord from_chunk{world_to_chunk(from)};
    const ChunkCoord to_chunk{world_to_chunk(to)};
    if (from_chunk == to_chunk) {
        return;
    }
    remove(id, from);
    m_buckets[flat_chunk_index(to_chunk)].push_back(id);
}

std::span<const PersonId> ChunkGrid::chunk_occupants(ChunkCoord chunk) const noexcept {
    if (!is_valid_chunk(chunk)) {
        return {};
    }
    return m_buckets[flat_chunk_index(chunk)];
}

void ChunkGrid::query_chunk_radius(TileCoord center, std::int32_t chunk_radius,
                                     std::vector<PersonId>& out_ids) const {
    out_ids.clear();
    if (chunk_radius < 0) {
        return;
    }

    const ChunkCoord center_chunk{world_to_chunk(center)};
    const std::int32_t min_y{std::max(0, center_chunk.y - chunk_radius)};
    const std::int32_t max_y{std::min(m_chunks_y - 1, center_chunk.y + chunk_radius)};

    const std::int32_t min_dx{m_wrap_x && ((2 * chunk_radius) + 1 >= m_chunks_x)
                                  ? 0
                                  : -chunk_radius};
    const std::int32_t max_dx{m_wrap_x && ((2 * chunk_radius) + 1 >= m_chunks_x)
                                  ? (m_chunks_x - 1)
                                  : chunk_radius};

    for (std::int32_t cy{min_y}; cy <= max_y; ++cy) {
        for (std::int32_t dx{min_dx}; dx <= max_dx; ++dx) {
            const std::int32_t raw_cx{center_chunk.x + dx};
            if (!m_wrap_x && (raw_cx < 0 || raw_cx >= m_chunks_x)) {
                continue;
            }
            const std::int32_t cx{m_wrap_x ? positive_mod(raw_cx, m_chunks_x) : raw_cx};
            const auto& bucket{m_buckets[flat_chunk_index(ChunkCoord{cx, cy})]};
            out_ids.insert(out_ids.end(), bucket.begin(), bucket.end());
        }
    }
}

void ChunkGrid::clear() noexcept {
    for (auto& bucket : m_buckets) {
        bucket.clear();
    }
}

std::size_t ChunkGrid::total_occupants() const noexcept {
    std::size_t total{0};
    for (const auto& bucket : m_buckets) {
        total += bucket.size();
    }
    return total;
}

std::size_t ChunkGrid::flat_chunk_index(ChunkCoord chunk) const noexcept {
    return (static_cast<std::size_t>(chunk.y) * static_cast<std::size_t>(m_chunks_x)) +
           static_cast<std::size_t>(chunk.x);
}

bool ChunkGrid::is_valid_chunk(ChunkCoord chunk) const noexcept {
    return chunk.x >= 0 && chunk.x < m_chunks_x && chunk.y >= 0 && chunk.y < m_chunks_y;
}

} // namespace sim
