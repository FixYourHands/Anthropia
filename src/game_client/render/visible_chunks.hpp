#pragma once

#include "game_client/render/chunk_baker.hpp"
#include "game_client/render/iso_projection.hpp"
#include "game_client/render/lod_policy.hpp"
#include "game_client/render/render_backend.hpp"
#include "game_client/render/terrain_cache.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace sim::client {

[[nodiscard]] constexpr bool point_in_rect(Vec2f p, const Rectf& r) noexcept {
    return (p.x >= r.x) && (p.x <= r.x + r.w) && (p.y >= r.y) && (p.y <= r.y + r.h);
}

/// The half-open tile box [x0, x1) x [y0, y1) a chunk covers, clipped to the map.
struct ChunkTileRange {
    std::int32_t x0{0};
    std::int32_t y0{0};
    std::int32_t x1{0};
    std::int32_t y1{0};
};

[[nodiscard]] inline ChunkTileRange chunk_tile_range(const WorldGrid& world,
                                                     ChunkCoord cc) noexcept {
    const std::int32_t x0{cc.x * WorldGrid::CHUNK_SIZE};
    const std::int32_t y0{cc.y * WorldGrid::CHUNK_SIZE};
    return ChunkTileRange{x0, y0, std::min(x0 + WorldGrid::CHUNK_SIZE, world.width()),
                          std::min(y0 + WorldGrid::CHUNK_SIZE, world.height())};
}

/// Row-major index of a chunk.
[[nodiscard]] inline std::size_t chunk_index(const WorldGrid& world, ChunkCoord cc) noexcept {
    return (static_cast<std::size_t>(cc.y) * static_cast<std::size_t>(world.chunks_x())) +
           static_cast<std::size_t>(cc.x);
}

/// Calls fn(tile, tile_index) for every tile of a chunk, row by row.
template <typename Fn>
void for_each_chunk_tile(const WorldGrid& world, ChunkCoord cc, Fn&& fn) {
    const ChunkTileRange r{chunk_tile_range(world, cc)};
    const std::size_t width{static_cast<std::size_t>(world.width())};
    for (std::int32_t y{r.y0}; y < r.y1; ++y) {
        for (std::int32_t x{r.x0}; x < r.x1; ++x) {
            const std::size_t t_idx{(static_cast<std::size_t>(y) * width) +
                                    static_cast<std::size_t>(x)};
            fn(TileCoord{x, y}, t_idx);
        }
    }
}

/// What every pass of one frame reads. Non-owning: valid for one render() call only.
struct FrameView {
    const WorldGrid& world;
    const TerrainCache& terrain;
    Rectf bounds{};          // padded world-space view box
    SemanticZoomTier tier{}; // the frame's LodState tier
    float anim_time{0.0f};   // seconds of animation clock

    /// A tile's diamond center, lifted by its visual elevation.
    [[nodiscard]] Vec2f elevated_center(TileCoord tile) const noexcept {
        const Vec2f base{tile_to_world(tile)};
        return Vec2f{base.x, base.y - terrain.elevation_px(world, tile)};
    }
};

/// The chunks a frame draws, in back-to-front order (by cx + cy diagonal), and a walk over
/// their occupants that counts each visit (audit P2-S).
class VisibleChunks final {
public:
    /// Replaces the list with the chunks whose world box meets `bounds`.
    void collect(const WorldGrid& world, const Rectf& bounds) {
        m_chunks.clear();
        m_visits = 0u;
        const std::int32_t chunks_x{world.chunks_x()};
        const std::int32_t chunks_y{world.chunks_y()};
        const std::int32_t max_diag{(chunks_x - 1) + (chunks_y - 1)};
        for (std::int32_t diag{0}; diag <= max_diag; ++diag) {
            const std::int32_t cx_min{std::max(0, diag - (chunks_y - 1))};
            const std::int32_t cx_max{std::min(chunks_x - 1, diag)};
            for (std::int32_t cx{cx_min}; cx <= cx_max; ++cx) {
                const std::int32_t cy{diag - cx};
                if (rect_intersects(compute_chunk_world_aabb(world, cx, cy), bounds)) {
                    m_chunks.push_back(ChunkCoord{cx, cy});
                }
            }
        }
    }

    [[nodiscard]] std::span<const ChunkCoord> chunks() const noexcept { return m_chunks; }
    [[nodiscard]] std::size_t size() const noexcept { return m_chunks.size(); }

    /// Occupants visited since the last collect().
    [[nodiscard]] std::size_t visits() const noexcept { return m_visits; }

    /// Calls fn(dense_index) for each live occupant of the visible chunks, counting each visit.
    template <typename Storage, typename Grid, typename Fn>
    void for_each_occupant(const Storage& storage, const Grid& grid, Fn&& fn) {
        for (const ChunkCoord cc : m_chunks) {
            for (const auto id : grid.chunk_occupants(cc)) {
                ++m_visits;
                if (const auto idx{storage.dense_index(id)}; idx.has_value()) {
                    fn(*idx);
                }
            }
        }
    }

    /// How many occupants the visible chunks of `grid` hold, from bucket sizes alone.
    template <typename Grid>
    [[nodiscard]] std::size_t occupant_count(const Grid& grid) const noexcept {
        std::size_t total{0u};
        for (const ChunkCoord cc : m_chunks) {
            total += grid.chunk_occupants(cc).size();
        }
        return total;
    }

private:
    std::vector<ChunkCoord> m_chunks{};
    std::size_t m_visits{0u};
};

} // namespace sim::client
