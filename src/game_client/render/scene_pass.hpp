#pragma once

#include "game_client/render/lod_policy.hpp"
#include "game_client/render/render_backend.hpp"
#include "game_client/render/sprites.hpp"
#include "game_client/render/visible_chunks.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/world/chunk_grid.hpp"

#include <optional>
#include <string>
#include <vector>

namespace sim {
class BandStorage;
class NameTable;
class PersonStorage;
class SettlementStorage;
class WildlifeStorage;
} // namespace sim

namespace sim::client {

class VisualTracker;

/// The sim state a scene draws from. Non-owning: valid for one render() call only.
struct SceneSources {
    const PersonStorage& people;
    const ChunkGrid& people_grid;
    const WildlifeStorage& wildlife;
    const WildlifeChunkGrid& wildlife_grid;
    const BandStorage& bands;
    const SettlementStorage& settlements;
    const NameTable& name_table;
    const VisualTracker& tracker;
};

/// Who the scene marks as selected, hovered or part of the highlighted group.
struct SceneSelection {
    std::optional<PersonId> person{};
    std::optional<TileCoord> hovered_tile{};
    bool highlight_group{false};
};

/// The scene queue's order: back to front by depth, ties broken by kind, then entity index,
/// then tile index. It is a strict total order over distinct items, so the unstable std::sort
/// draws equal-depth items the same way whatever order they were collected in (audit B25).
[[nodiscard]] bool draws_before(const RenderItem& a, const RenderItem& b) noexcept;

/// Draws props, structures, wildlife and people. Meso and Micro share one depth-sorted
/// RenderQueue (audit B22b) and differ only in which props they collect and the detail each
/// sprite is drawn at; Macro draws flat markers instead.
class ScenePass final {
public:
    void draw(IRenderBackend& backend, const FrameView& view, const SceneSources& sources,
              const SceneSelection& selection, EntityDetail entity_detail,
              VisibleChunks& chunks);

private:
    void sort_and_draw(IRenderBackend& backend, const FrameView& view,
                       const SceneSources& sources, SemanticZoomTier entity_tier);

    std::vector<RenderItem> m_queue{}; // reused every frame, keeps its capacity
    std::string m_name_scratch{};
};

} // namespace sim::client
