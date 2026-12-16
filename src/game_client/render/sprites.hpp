#pragma once

#include "game_client/render/lod_policy.hpp"
#include "game_client/render/render_backend.hpp"
#include "sim_core/core/sim_types.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace sim {
class NameTable;
class PersonStorage;
struct StructureRecord;
} // namespace sim

namespace sim::client {

struct CachedTileVisual;

enum class RenderItemKind : std::uint8_t {
    Tree = 0,
    Rock,
    Bush,
    Structure,
    Wildlife,
    Person
};

/// One entry of the depth-sorted scene queue.
struct RenderItem {
    float sort_y{0.0f};
    RenderItemKind kind{RenderItemKind::Tree};
    std::uint32_t entity_index{0u}; // dense index; settlement index for structures
    std::size_t tile_index{0u};     // tile for props; structure index for structures
    Vec2f world_pos{0.0f, 0.0f};    // ground point, already lifted by elevation
    float bob_px{0.0f};
    bool facing_right{true};
    bool is_moving{false};
    bool is_selected{false};
    bool is_hovered{false};
    bool is_group_highlighted{false};
};

// Every sprite draws at `tier` detail: Micro is the full sprite, Meso a light silhouette.

/// A forest prop: one triangle at Meso, a layered conifer at Micro.
void draw_tree(IRenderBackend& backend, Vec2f pos, const CachedTileVisual& vis,
               SemanticZoomTier tier);

/// A mountain or ore prop: one triangle at Meso, a boulder with ore flecks at Micro.
void draw_rock(IRenderBackend& backend, Vec2f pos, const CachedTileVisual& vis,
               SemanticZoomTier tier);

/// A berry bush by flora stage (Micro only).
void draw_bush(IRenderBackend& backend, Vec2f pos, const CachedTileVisual& vis);

void draw_structure(IRenderBackend& backend, const StructureRecord& rec, ColorRgba accent,
                    Vec2f pos, SemanticZoomTier tier, float anim_time);

void draw_wildlife(IRenderBackend& backend, bool is_predator, const RenderItem& item,
                   SemanticZoomTier tier);

void draw_person(IRenderBackend& backend, const PersonStorage& people, const RenderItem& item,
                 SemanticZoomTier tier, float anim_time);

/// The name pill above a hovered or selected person. `scratch` keeps its capacity.
void draw_person_nameplate(IRenderBackend& backend, const PersonStorage& people,
                           const NameTable& name_table, const RenderItem& item,
                           std::string& scratch);

} // namespace sim::client
