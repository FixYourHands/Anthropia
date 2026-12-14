#pragma once

#include "game_client/render/iso_camera.hpp"
#include "game_client/render/render_backend.hpp"
#include "sim_core/core/sim_types.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace sim {
class PersonStorage;
class WildlifeStorage;
class WorldGrid;
} // namespace sim

namespace sim::client {

/// Renders the isometric terrain (via WorldGrid dirty-chunk cache), wildlife, and people
/// through IRenderBackend without exposing Raylib or ImGui.
class WorldRenderer final {
public:
    /// Rebuilds any dirty chunk caches and draws the visible world, wildlife, and people.
    void render(IRenderBackend& backend, WorldGrid& world, const PersonStorage& people,
                const WildlifeStorage& wildlife, const IsoCamera& camera,
                std::optional<PersonId> selected_person, std::optional<TileCoord> selected_tile,
                std::optional<TileCoord> hovered_tile);

    /// Invalidates all cached chunk visuals (e.g., after re-seeding the world).
    void invalidate_cache() noexcept;

    [[nodiscard]] std::size_t visible_chunks_last_frame() const noexcept {
        return m_visible_chunks_last_frame;
    }

private:
    struct CachedTileVisual {
        ColorRgba fill{};
        std::uint8_t flora_stage{0u};
        std::uint8_t mineral_kind{0u};
        bool is_water{false};
    };

    void ensure_cache_size(const WorldGrid& world);
    void sync_dirty_chunks(WorldGrid& world);
    void render_terrain(IRenderBackend& backend, const WorldGrid& world, const IsoCamera& camera,
                        const Rectf& world_bounds);
    void render_tile_highlights(IRenderBackend& backend, std::optional<TileCoord> selected_tile,
                                std::optional<TileCoord> hovered_tile) const;
    void render_wildlife(IRenderBackend& backend, const WildlifeStorage& wildlife,
                         SemanticZoomTier zoom_tier, const Rectf& world_bounds) const;
    void render_people(IRenderBackend& backend, const PersonStorage& people,
                       SemanticZoomTier zoom_tier, const Rectf& world_bounds,
                       std::optional<PersonId> selected_person) const;

    std::int32_t m_cached_width{0};
    std::int32_t m_cached_height{0};
    std::vector<CachedTileVisual> m_tile_cache{};
    std::vector<ColorRgba> m_chunk_macro_colors{};
    std::size_t m_visible_chunks_last_frame{0u};
};

} // namespace sim::client
