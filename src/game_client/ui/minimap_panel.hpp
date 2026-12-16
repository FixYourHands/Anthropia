#pragma once

#include "game_client/render/render_backend.hpp"
#include "game_client/render/world_renderer.hpp"
#include "game_client/ui/ui_theme.hpp"
#include "sim_core/core/sim_types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace sim {
class PersonStorage;
class SettlementStorage;
class WildlifeStorage;
class WorldGrid;
} // namespace sim

namespace sim::client {

class IsoCamera;

/// Compact interactive bottom-left Dear ImGui minimap backed by a single cached GPU texture.
class MinimapPanel final {
public:
    static constexpr std::int32_t GRID_RES{64};
    static constexpr float CANVAS_SIZE_PX{192.0f};
    static constexpr std::uint64_t TERRAIN_REFRESH_FRAMES{90u};
    static constexpr std::uint64_t ENTITY_REFRESH_FRAMES{6u};

    /// Marks the downsampled terrain cache dirty (e.g., on world reseed).
    void invalidate() noexcept;

    /// Releases the GPU minimap texture owned by this panel.
    void destroy_resources(IRenderBackend& backend);

    /// Renders the minimap window when visible is true and handles click-to-pan interaction.
    /// sim_revision must change whenever people, wildlife or settlements may have changed
    /// (ObserverApp uses tick + applied commands). Entities are re-stamped at most every
    /// ENTITY_REFRESH_FRAMES, and only after the revision moved, so a paused or idle sim costs
    /// no per-entity work (audit P2-S).
    void draw(IRenderBackend& backend, const WorldGrid& world, const PersonStorage& people,
              const WildlifeStorage& wildlife, const SettlementStorage& settlements,
              IsoCamera& camera, MapMode map_mode, std::optional<PersonId> selected_person,
              std::uint64_t sim_revision, bool& visible);

private:
    /// Rebuilds the terrain layer and re-stamps entities when they are stale.
    void refresh_texture(IRenderBackend& backend, const WorldGrid& world,
                         const PersonStorage& people, const WildlifeStorage& wildlife,
                         const SettlementStorage& settlements, MapMode map_mode,
                         std::uint64_t sim_revision);
    void rebuild_terrain_cache(const WorldGrid& world, MapMode map_mode);
    void upload_composite_texture(IRenderBackend& backend, const WorldGrid& world,
                                  const PersonStorage& people, const WildlifeStorage& wildlife,
                                  const SettlementStorage& settlements);
    /// Blends settlement-owned cells of the composite toward the territory gold.
    void tint_territories(const WorldGrid& world);
    void stamp_entities(const WorldGrid& world, const PersonStorage& people,
                        const WildlifeStorage& wildlife, const SettlementStorage& settlements);

    std::vector<std::uint8_t> m_terrain_pixels_rgba{};
    std::vector<std::uint8_t> m_composite_pixels_rgba{};
    TextureHandle m_texture{};
    std::int32_t m_cached_world_w{0};
    std::int32_t m_cached_world_h{0};
    MapMode m_cached_mode{MapMode::Terrain};
    std::uint64_t m_stamped_revision{0u};
    std::uint64_t m_last_refresh_frame{0u};
    std::uint64_t m_last_stamp_frame{0u};
    ViewportLayoutState m_layout{};
    bool m_dirty{true};
};

} // namespace sim::client
