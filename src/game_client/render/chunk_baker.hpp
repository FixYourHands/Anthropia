#pragma once

#include "game_client/render/lod_policy.hpp"
#include "game_client/render/map_mode.hpp"
#include "game_client/render/render_backend.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace sim {
class WorldGrid;
} // namespace sim

namespace sim::client {

class TerrainCache;

/// World-space box of chunk (cx, cy) with its tiles' elevation and skirt padding.
[[nodiscard]] Rectf compute_chunk_world_aabb(const WorldGrid& world, std::int32_t cx,
                                             std::int32_t cy) noexcept;

[[nodiscard]] constexpr bool rect_intersects(const Rectf& a, const Rectf& b) noexcept {
    return (a.x <= b.x + b.w) && (a.x + a.w >= b.x) && (a.y <= b.y + b.h) && (a.y + a.h >= b.y);
}

/// One chunk's baked terrain texture.
struct ChunkTexture {
    RenderTargetHandle rt{};
    Vec2f world_origin{0.0f, 0.0f};
    std::int32_t tex_width{0};
    std::int32_t tex_height{0};
    std::int32_t bake_scale{1}; // texels per world unit the texture was baked at
    std::uint64_t last_visible_frame{0u};
    bool dirty{true};

    /// True when the texture can be drawn as is.
    [[nodiscard]] bool drawable() const noexcept { return rt.is_valid() && !dirty; }
};

/// Bakes visible chunks into offscreen render targets under a per-frame bake budget and a
/// live-target budget, evicting the least recently visible chunks (audit P1-M, P2-T).
class ChunkBaker final {
public:
    static constexpr std::size_t MAX_CHUNK_BAKES_PER_FRAME{16u};
    /// Hard cap on chunk render targets alive at once, pooled ones included (~2.35 MB each at
    /// 1x, up to 16x that at Micro's bake scale; see MAX_LIVE_TARGET_TEXELS).
    static constexpr std::size_t MAX_LIVE_CHUNK_TARGETS{48u};
    /// A chunk out of view for more than this many frames returns its target to the pool.
    static constexpr std::uint32_t IDLE_RELEASE_FRAMES{180u};
    /// Spare targets kept for reuse; any beyond this are destroyed.
    static constexpr std::size_t MAX_POOLED_TARGETS{8u};
    /// Cap on texels across all chunk targets, pooled ones included (384 MB as RGBA8). At 1x
    /// the target count binds first (48 x 0.59M); at Micro's 3-4x bake scale this one does.
    /// Sized so 1440x900 and 2560x1600 views reach 4x at zoom 3.11+ (10 chunks x 9.4M).
    static constexpr std::size_t MAX_LIVE_TARGET_TEXELS{std::size_t{96u} * 1024u * 1024u};
    /// Highest bake scale; matches IsoCamera::MAX_ZOOM.
    static constexpr std::int32_t MAX_BAKE_SCALE{4};

    /// Texels per world unit for chunk bakes (audit P2-T). Micro bakes at ceil(zoom), so the
    /// texture is never stretched on screen; other tiers bake at 1. The scale steps down while
    /// the most chunks a view of `view_world_size` can touch would not fit the texel budget,
    /// so a huge view never trades texture for flat fallbacks. Pan position plays no part.
    [[nodiscard]] static std::int32_t bake_scale_for(SemanticZoomTier tier, float zoom,
                                                     Vec2f view_world_size) noexcept;

    /// Upper bound on how many chunk boxes a padded view of `view_world_size` can intersect.
    [[nodiscard]] static std::size_t max_chunks_in_view(Vec2f view_world_size) noexcept;

    /// Texture size of a full 32x32 chunk baked at `scale` texels per world unit.
    [[nodiscard]] static std::size_t full_chunk_texels(std::int32_t scale) noexcept;

    [[nodiscard]] std::size_t chunk_count() const noexcept { return m_chunks.size(); }

    /// Sizes for `chunk_total` chunks. A new count destroys every target; the same count only
    /// marks every chunk for rebaking.
    void resize(IRenderBackend& backend, std::size_t chunk_total);

    /// Sets the mode bakes use; a change marks every chunk for rebaking.
    void set_mode(MapMode mode) noexcept;
    [[nodiscard]] MapMode mode() const noexcept { return m_mode; }

    void mark_dirty(std::size_t chunk_idx) noexcept { m_chunks[chunk_idx].dirty = true; }
    void mark_all_dirty() noexcept;

    /// Starts a frame; idle and LRU ages count these.
    void advance_frame() noexcept { ++m_frame; }

    /// Macro frame: nothing is baked and resident textures age out.
    void idle(IRenderBackend& backend);

    /// Marks the chunks in `world_bounds` visible, releases idle targets, then bakes visible
    /// chunks that are dirty or at another scale, at most MAX_CHUNK_BAKES_PER_FRAME of them.
    void bake_visible(IRenderBackend& backend, const WorldGrid& world,
                      const TerrainCache& terrain, const Rectf& world_bounds, std::int32_t scale);

    /// Destroys every target, resident and pooled, and forgets all chunks.
    void destroy_all(IRenderBackend& backend);

    [[nodiscard]] const ChunkTexture& chunk(std::size_t chunk_idx) const noexcept {
        return m_chunks[chunk_idx];
    }

    [[nodiscard]] std::int32_t bake_scale() const noexcept { return m_bake_scale; }
    [[nodiscard]] std::size_t live_target_texels() const noexcept { return m_live_texels; }

private:
    /// A spare render target waiting to be reused by a chunk of the same texture size.
    struct PooledTarget {
        RenderTargetHandle rt{};
        std::int32_t tex_width{0};
        std::int32_t tex_height{0};
    };

    void mark_visible_chunks(const WorldGrid& world, const Rectf& world_bounds);
    void bake_chunk(IRenderBackend& backend, const WorldGrid& world, const TerrainCache& terrain,
                    std::int32_t cx, std::int32_t cy);
    [[nodiscard]] bool acquire_target(IRenderBackend& backend, std::size_t c_idx,
                                      std::int32_t tex_w, std::int32_t tex_h);
    /// Moves the least recently visible out-of-view chunk's target to the pool.
    [[nodiscard]] bool release_lru_target();
    void take_pooled_target(std::size_t pool_pos, std::size_t c_idx);
    void destroy_pooled_back(IRenderBackend& backend);
    void release_chunk_target(std::size_t resident_pos);
    void release_idle_targets(IRenderBackend& backend);
    void destroy_all_targets(IRenderBackend& backend);

    MapMode m_mode{MapMode::Terrain};
    std::vector<ChunkTexture> m_chunks{};
    std::vector<std::size_t> m_resident_chunks{}; // chunks holding a target, at most the budget
    std::vector<PooledTarget> m_target_pool{};
    std::size_t m_live_targets{0u}; // resident + pooled
    std::size_t m_live_texels{0u};  // resident + pooled
    std::int32_t m_bake_scale{1};
    std::uint64_t m_frame{0u};
};

} // namespace sim::client
