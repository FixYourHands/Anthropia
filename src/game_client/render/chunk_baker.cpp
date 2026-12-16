#include "game_client/render/chunk_baker.hpp"

#include "game_client/render/iso_picking.hpp"
#include "game_client/render/iso_projection.hpp"
#include "game_client/render/terrain_cache.hpp"
#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <cmath>

namespace sim::client {

namespace {

constexpr float CHUNK_TOP_PAD_PX{36.0f};
constexpr float CHUNK_BOTTOM_PAD_PX{24.0f};
constexpr float CHUNK_SIDE_PAD_PX{2.0f};
constexpr float CHUNK_SPAN{static_cast<float>(WorldGrid::CHUNK_SIZE)};
/// World-space box of a full chunk (compute_chunk_world_aabb for a 32x32 chunk).
constexpr float FULL_CHUNK_W{(CHUNK_SPAN * ISO_TILE_WIDTH) + (2.0f * CHUNK_SIDE_PAD_PX)};
constexpr float FULL_CHUNK_H{(CHUNK_SPAN * ISO_TILE_HEIGHT) + CHUNK_TOP_PAD_PX +
                             CHUNK_BOTTOM_PAD_PX};
/// Chunk box centres sit on the lattice (a * STEP_X, b * STEP_Y) with a and b of equal parity.
constexpr float CHUNK_STEP_X{CHUNK_SPAN * ISO_HALF_WIDTH};
constexpr float CHUNK_STEP_Y{CHUNK_SPAN * ISO_HALF_HEIGHT};

constexpr ColorRgba SAND_EDGE{204u, 186u, 134u, 225u};
constexpr ColorRgba TILE_OUTLINE{18u, 24u, 20u, 28u};

[[nodiscard]] std::size_t texel_count(std::int32_t w, std::int32_t h) noexcept {
    return static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
}

[[nodiscard]] std::int32_t scaled_size(float world_size, std::int32_t scale) noexcept {
    return static_cast<std::int32_t>(std::ceil(world_size * static_cast<float>(scale)));
}

/// The corners of a tile's top diamond around `center`.
struct TileDiamond {
    Vec2f top{};
    Vec2f right{};
    Vec2f bottom{};
    Vec2f left{};
};

[[nodiscard]] TileDiamond tile_diamond(Vec2f center) noexcept {
    return TileDiamond{
        Vec2f{center.x, center.y - ISO_HALF_HEIGHT},
        Vec2f{center.x + ISO_HALF_WIDTH, center.y},
        Vec2f{center.x, center.y + ISO_HALF_HEIGHT},
        Vec2f{center.x - ISO_HALF_WIDTH, center.y}
    };
}

void draw_tile_skirts(IRenderBackend& backend, const CachedTileVisual& vis,
                      const TileDiamond& d) {
    if (vis.skirt_sw_px > SKIRT_MIN_PX) {
        const float drop{vis.skirt_sw_px + SKIRT_PAD_PX};
        const Vec2f b_left{d.left.x, d.left.y + drop};
        const Vec2f b_bot{d.bottom.x, d.bottom.y + drop};
        backend.draw_filled_quad(d.left, d.bottom, b_bot, b_left, vis.skirt_sw_color);
    }
    if (vis.skirt_se_px > SKIRT_MIN_PX) {
        const float drop{vis.skirt_se_px + SKIRT_PAD_PX};
        const Vec2f b_bot{d.bottom.x, d.bottom.y + drop};
        const Vec2f b_right{d.right.x, d.right.y + drop};
        backend.draw_filled_quad(d.bottom, d.right, b_right, b_bot, vis.skirt_se_color);
    }
}

void draw_shoreline(IRenderBackend& backend, std::uint8_t mask, const TileDiamond& d) {
    if ((mask & EDGE_SW) != 0u) {
        backend.draw_line(d.left, d.bottom, 1.8f, SAND_EDGE);
    }
    if ((mask & EDGE_SE) != 0u) {
        backend.draw_line(d.bottom, d.right, 1.8f, SAND_EDGE);
    }
    if ((mask & EDGE_NW) != 0u) {
        backend.draw_line(d.top, d.left, 1.4f, SAND_EDGE);
    }
    if ((mask & EDGE_NE) != 0u) {
        backend.draw_line(d.top, d.right, 1.4f, SAND_EDGE);
    }
}

/// Draws one tile into the bound chunk target: skirts, top face, shoreline and outline.
void bake_tile(IRenderBackend& backend, const CachedTileVisual& vis, Vec2f center,
               ColorRgba top_fill, MapMode mode) {
    const TileDiamond d{tile_diamond(center)};
    draw_tile_skirts(backend, vis, d);
    backend.draw_filled_diamond(center, ISO_HALF_WIDTH + 0.45f, ISO_HALF_HEIGHT + 0.45f,
                                top_fill);
    if (mode == MapMode::Terrain && !vis.is_water && vis.water_edge_mask != 0u) {
        draw_shoreline(backend, vis.water_edge_mask, d);
    }
    if (!vis.is_water) {
        backend.draw_diamond_outline(center, ISO_HALF_WIDTH, ISO_HALF_HEIGHT, 0.7f, TILE_OUTLINE);
    }
}

} // namespace

Rectf compute_chunk_world_aabb(const WorldGrid& world, std::int32_t cx, std::int32_t cy) noexcept {
    const std::int32_t chunk_sz{WorldGrid::CHUNK_SIZE};
    const std::int32_t start_x{cx * chunk_sz};
    const std::int32_t start_y{cy * chunk_sz};
    const std::int32_t end_x{std::min(start_x + chunk_sz, world.width())};
    const std::int32_t end_y{std::min(start_y + chunk_sz, world.height())};

    const Vec2f top_w{tile_to_world(TileCoord{start_x, start_y})};
    const Vec2f bot_w{tile_to_world(TileCoord{end_x - 1, end_y - 1})};
    const Vec2f left_w{tile_to_world(TileCoord{start_x, end_y - 1})};
    const Vec2f right_w{tile_to_world(TileCoord{end_x - 1, start_y})};

    return Rectf{
        left_w.x - ISO_HALF_WIDTH - CHUNK_SIDE_PAD_PX,
        top_w.y - ISO_HALF_HEIGHT - CHUNK_TOP_PAD_PX,
        (right_w.x - left_w.x) + ISO_TILE_WIDTH + (2.0f * CHUNK_SIDE_PAD_PX),
        (bot_w.y - top_w.y) + ISO_TILE_HEIGHT + CHUNK_TOP_PAD_PX + CHUNK_BOTTOM_PAD_PX
    };
}

std::size_t ChunkBaker::max_chunks_in_view(Vec2f view_world_size) noexcept {
    // A chunk box touches the view only if its centre lies in the view grown by one box. The
    // centres form a lattice of STEP_X x STEP_Y cells with alternate cells empty, so each row
    // of the grown view holds at most half its columns (rounded up).
    const float span_x{std::max(view_world_size.x, 0.0f) + FULL_CHUNK_W};
    const float span_y{std::max(view_world_size.y, 0.0f) + FULL_CHUNK_H};
    const std::size_t cols{static_cast<std::size_t>(span_x / CHUNK_STEP_X) + 1u};
    const std::size_t rows{static_cast<std::size_t>(span_y / CHUNK_STEP_Y) + 1u};
    return rows * ((cols + 1u) / 2u);
}

std::size_t ChunkBaker::full_chunk_texels(std::int32_t scale) noexcept {
    return texel_count(scaled_size(FULL_CHUNK_W, scale), scaled_size(FULL_CHUNK_H, scale));
}

std::int32_t ChunkBaker::bake_scale_for(SemanticZoomTier tier, float zoom,
                                        Vec2f view_world_size) noexcept {
    if (tier != SemanticZoomTier::Micro || !(zoom > 1.0f)) {
        return 1;
    }
    const float capped_zoom{std::min(zoom, static_cast<float>(MAX_BAKE_SCALE))};
    std::int32_t scale{static_cast<std::int32_t>(std::ceil(capped_zoom))};
    const std::size_t chunks{max_chunks_in_view(view_world_size)};
    while (scale > 1 && chunks * full_chunk_texels(scale) > MAX_LIVE_TARGET_TEXELS) {
        --scale;
    }
    return scale;
}

void ChunkBaker::resize(IRenderBackend& backend, std::size_t chunk_total) {
    if (m_chunks.size() != chunk_total) {
        destroy_all_targets(backend);
        m_chunks.assign(chunk_total, ChunkTexture{});
    } else {
        mark_all_dirty();
    }
}

void ChunkBaker::set_mode(MapMode mode) noexcept {
    if (mode != m_mode) {
        m_mode = mode;
        mark_all_dirty();
    }
}

void ChunkBaker::mark_all_dirty() noexcept {
    for (ChunkTexture& c : m_chunks) {
        c.dirty = true;
    }
}

void ChunkBaker::idle(IRenderBackend& backend) {
    m_bake_scale = 1;
    release_idle_targets(backend);
}

void ChunkBaker::destroy_all(IRenderBackend& backend) {
    destroy_all_targets(backend);
    m_chunks.clear();
}

void ChunkBaker::mark_visible_chunks(const WorldGrid& world, const Rectf& world_bounds) {
    const std::int32_t chunks_x{world.chunks_x()};
    for (std::int32_t cy{0}; cy < world.chunks_y(); ++cy) {
        for (std::int32_t cx{0}; cx < chunks_x; ++cx) {
            if (rect_intersects(compute_chunk_world_aabb(world, cx, cy), world_bounds)) {
                const std::size_t c_idx{
                    static_cast<std::size_t>(cy) * static_cast<std::size_t>(chunks_x) +
                    static_cast<std::size_t>(cx)};
                m_chunks[c_idx].last_visible_frame = m_frame;
            }
        }
    }
}

void ChunkBaker::bake_visible(IRenderBackend& backend, const WorldGrid& world,
                              const TerrainCache& terrain, const Rectf& world_bounds,
                              std::int32_t scale) {
    m_bake_scale = scale;
    mark_visible_chunks(world, world_bounds);
    release_idle_targets(backend);

    const std::int32_t chunks_x{world.chunks_x()};
    std::size_t bakes{0u};
    for (std::int32_t cy{0}; cy < world.chunks_y() && bakes < MAX_CHUNK_BAKES_PER_FRAME; ++cy) {
        for (std::int32_t cx{0}; cx < chunks_x && bakes < MAX_CHUNK_BAKES_PER_FRAME; ++cx) {
            // A chunk baked at another scale keeps drawing (stretched over its world box) until
            // its turn to rebake comes, so a zoom step never flashes flat fallbacks.
            const ChunkTexture& cache{m_chunks[static_cast<std::size_t>(cy) *
                                                   static_cast<std::size_t>(chunks_x) +
                                               static_cast<std::size_t>(cx)]};
            const bool stale{cache.dirty || cache.bake_scale != m_bake_scale};
            if (!stale || cache.last_visible_frame != m_frame) {
                continue;
            }
            bake_chunk(backend, world, terrain, cx, cy);
            ++bakes;
        }
    }
}

void ChunkBaker::bake_chunk(IRenderBackend& backend, const WorldGrid& world,
                            const TerrainCache& terrain, std::int32_t cx, std::int32_t cy) {
    const std::size_t c_idx{static_cast<std::size_t>(cy) *
                                static_cast<std::size_t>(world.chunks_x()) +
                            static_cast<std::size_t>(cx)};
    ChunkTexture& cache{m_chunks[c_idx]};
    const Rectf aabb{compute_chunk_world_aabb(world, cx, cy)};
    cache.world_origin = Vec2f{aabb.x, aabb.y};
    if (!acquire_target(backend, c_idx, scaled_size(aabb.w, m_bake_scale),
                        scaled_size(aabb.h, m_bake_scale))) {
        return; // over budget with every target in view: the chunk keeps its flat fallback
    }
    cache.bake_scale = m_bake_scale;

    const std::int32_t start_x{cx * WorldGrid::CHUNK_SIZE};
    const std::int32_t start_y{cy * WorldGrid::CHUNK_SIZE};
    const std::int32_t span_x{std::min(start_x + WorldGrid::CHUNK_SIZE, world.width()) - start_x};
    const std::int32_t span_y{std::min(start_y + WorldGrid::CHUNK_SIZE, world.height()) - start_y};

    backend.begin_render_target(cache.rt, cache.world_origin, m_bake_scale,
                                ColorRgba{0u, 0u, 0u, 0u});
    // Back to front: one local diagonal at a time, so nearer skirts overdraw farther tiles.
    for (std::int32_t ld{0}; ld <= (span_x - 1) + (span_y - 1); ++ld) {
        const std::int32_t lx_max{std::min(span_x - 1, ld)};
        for (std::int32_t lx{std::max(0, ld - (span_y - 1))}; lx <= lx_max; ++lx) {
            const TileCoord tile{start_x + lx, start_y + (ld - lx)};
            const std::size_t t_idx{
                static_cast<std::size_t>(tile.y) * static_cast<std::size_t>(world.width()) +
                static_cast<std::size_t>(tile.x)};
            const CachedTileVisual& vis{terrain.tile(t_idx)};
            const Vec2f base{tile_to_world(tile)};
            bake_tile(backend, vis, Vec2f{base.x, base.y - vis.elev_px},
                      terrain.fill_for_mode(world, t_idx, m_mode), m_mode);
        }
    }
    backend.end_render_target();
    cache.dirty = false;
}

void ChunkBaker::destroy_all_targets(IRenderBackend& backend) {
    for (const std::size_t c_idx : m_resident_chunks) {
        ChunkTexture& cache{m_chunks[c_idx]};
        backend.destroy_render_target(cache.rt);
        cache.rt = RenderTargetHandle{};
        cache.dirty = true;
    }
    for (const PooledTarget& pooled : m_target_pool) {
        backend.destroy_render_target(pooled.rt);
    }
    m_resident_chunks.clear();
    m_target_pool.clear();
    m_live_targets = 0u;
    m_live_texels = 0u;
}

void ChunkBaker::release_chunk_target(std::size_t resident_pos) {
    const std::size_t c_idx{m_resident_chunks[resident_pos]};
    ChunkTexture& cache{m_chunks[c_idx]};
    m_target_pool.push_back(PooledTarget{cache.rt, cache.tex_width, cache.tex_height});
    cache.rt = RenderTargetHandle{};
    cache.dirty = true;
    m_resident_chunks[resident_pos] = m_resident_chunks.back();
    m_resident_chunks.pop_back();
}

void ChunkBaker::destroy_pooled_back(IRenderBackend& backend) {
    const PooledTarget& spare{m_target_pool.back()};
    backend.destroy_render_target(spare.rt);
    m_live_texels -= texel_count(spare.tex_width, spare.tex_height);
    --m_live_targets;
    m_target_pool.pop_back();
}

void ChunkBaker::take_pooled_target(std::size_t pool_pos, std::size_t c_idx) {
    ChunkTexture& cache{m_chunks[c_idx]};
    const PooledTarget spare{m_target_pool[pool_pos]};
    m_target_pool[pool_pos] = m_target_pool.back();
    m_target_pool.pop_back();
    cache.rt = spare.rt;
    cache.tex_width = spare.tex_width;
    cache.tex_height = spare.tex_height;
    m_resident_chunks.push_back(c_idx);
}

void ChunkBaker::release_idle_targets(IRenderBackend& backend) {
    std::size_t pos{0u};
    while (pos < m_resident_chunks.size()) {
        const ChunkTexture& cache{m_chunks[m_resident_chunks[pos]]};
        if (m_frame - cache.last_visible_frame > IDLE_RELEASE_FRAMES) {
            release_chunk_target(pos); // swap-and-pop: re-check the same position
        } else {
            ++pos;
        }
    }
    while (m_target_pool.size() > MAX_POOLED_TARGETS) {
        destroy_pooled_back(backend);
    }
}

bool ChunkBaker::release_lru_target() {
    // Least recently visible resident that is out of view this frame; ties go to the lowest
    // resident position, so the choice is stable for a given camera path.
    std::size_t victim_pos{m_resident_chunks.size()};
    std::uint64_t oldest{m_frame};
    for (std::size_t pos{0u}; pos < m_resident_chunks.size(); ++pos) {
        const std::uint64_t seen{m_chunks[m_resident_chunks[pos]].last_visible_frame};
        if (seen < oldest) {
            oldest = seen;
            victim_pos = pos;
        }
    }
    if (victim_pos == m_resident_chunks.size()) {
        return false;
    }
    release_chunk_target(victim_pos);
    return true;
}

bool ChunkBaker::acquire_target(IRenderBackend& backend, std::size_t c_idx, std::int32_t tex_w,
                                std::int32_t tex_h) {
    ChunkTexture& cache{m_chunks[c_idx]};
    if (cache.rt.is_valid()) {
        if (cache.tex_width == tex_w && cache.tex_height == tex_h) {
            return true;
        }
        const auto it{std::find(m_resident_chunks.begin(), m_resident_chunks.end(), c_idx)};
        release_chunk_target(static_cast<std::size_t>(it - m_resident_chunks.begin()));
    }

    for (std::size_t i{0u}; i < m_target_pool.size(); ++i) {
        if (m_target_pool[i].tex_width == tex_w && m_target_pool[i].tex_height == tex_h) {
            take_pooled_target(i, c_idx);
            return true;
        }
    }

    // No spare fits. Make room under both budgets: wrong-sized spares go first, then the least
    // recently visible chunk out of view, whose target is reused if it has the size needed.
    const std::size_t texels{texel_count(tex_w, tex_h)};
    while (m_live_targets >= MAX_LIVE_CHUNK_TARGETS ||
           m_live_texels + texels > MAX_LIVE_TARGET_TEXELS) {
        if (m_target_pool.empty()) {
            if (!release_lru_target()) {
                return false;
            }
            const PooledTarget& victim{m_target_pool.back()};
            if (victim.tex_width == tex_w && victim.tex_height == tex_h) {
                take_pooled_target(m_target_pool.size() - 1u, c_idx);
                return true;
            }
        }
        destroy_pooled_back(backend);
    }

    cache.rt = backend.create_render_target(tex_w, tex_h);
    if (!cache.rt.is_valid()) {
        return false;
    }
    cache.tex_width = tex_w;
    cache.tex_height = tex_h;
    ++m_live_targets;
    m_live_texels += texels;
    m_resident_chunks.push_back(c_idx);
    return true;
}

} // namespace sim::client
