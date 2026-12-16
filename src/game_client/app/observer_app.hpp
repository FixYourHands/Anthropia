#pragma once

#include "game_client/render/iso_camera.hpp"
#include "game_client/render/render_backend.hpp"
#include "game_client/render/visual_tracker.hpp"
#include "game_client/render/world_renderer.hpp"
#include "game_client/ui/inspector_panel.hpp"
#include "game_client/ui/minimap_panel.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/sim_command.hpp"
#include "sim_core/sim_engine.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

namespace sim::client {

/// Top-level Phase 0 Observer / Director application owning the render backend,
/// deterministic SimEngine, isometric camera, world renderer, and Dear ImGui panels.
class ObserverApp final {
public:
    static constexpr float BASE_TICKS_PER_SECOND{4.0f};
    static constexpr std::uint64_t MAX_TICKS_PER_FRAME{64u};

    explicit ObserverApp(std::unique_ptr<IRenderBackend> backend);

    /// Initializes the window/backend, seeds an initial living world, and runs the loop.
    [[nodiscard]] int run();

private:
    void reset_world(std::uint64_t seed);
    /// Every change the client makes to the sim is a SimCommand (audit P1-O): never a direct
    /// write. enqueue_command reserves the Director spawn identities a command uses.
    void enqueue_command(const SimCommand& command);
    /// Applies queued commands at the current tick boundary (the same boundary the next step()
    /// would use), then selects the person a spawn command created.
    void apply_director_commands();
    /// Input, Director commands, sim steps and camera focus. Returns the hovered tile.
    [[nodiscard]] std::optional<TileCoord> frame_update(const InputState& input, float dt);
    void frame_render(std::optional<TileCoord> hovered_tile, float dt);
    void enqueue_requested_people();
    void update_camera_focus();
    void handle_shortcuts(const InputState& input);
    void handle_world_interaction(const InputState& input, std::optional<TileCoord> hovered_tile);
    // Brush helpers: each turns one click into SimCommands (audit P1-O) and updates selection.
    void inspect_at(Vec2f mouse_world, std::optional<TileCoord> hovered_tile);
    void spawn_person_at(std::optional<TileCoord> tile);
    void spawn_wildlife_at(std::optional<TileCoord> tile, WildlifeKind kind, float aggression);
    void paint_biome_at(std::optional<TileCoord> tile, BiomeType biome);
    /// SpikeStress or TriggerThreat on the person under the cursor.
    void apply_person_brush(Vec2f mouse_world, std::optional<TileCoord> hovered_tile);
    void step_simulation(float dt_seconds);
    /// Advances the tracker's clock, and re-reads positions only if the sim changed this frame.
    void update_visual_tracker(float dt_seconds);

    [[nodiscard]] std::optional<PersonId> pick_person_at(Vec2f world_pos,
                                                         std::optional<TileCoord> tile) const;
    [[nodiscard]] TileCoord find_habitable_anchor() const noexcept;

    std::unique_ptr<IRenderBackend> m_backend;
    SimEngine m_engine{};
    IsoCamera m_camera{};
    VisualTracker m_visual_tracker{};
    WorldRenderer m_world_renderer{};
    InspectorPanel m_inspector{};
    MinimapPanel m_minimap{};
    DirectorState m_director{};
    std::optional<PersonId> m_selected_person{};
    std::optional<SettlementId> m_selected_settlement{};
    std::optional<TileCoord> m_selected_tile{};
    float m_tick_accumulator{0.0f};
    /// The tick and command-log length the visual tracker last synced at.
    std::optional<std::uint64_t> m_tracked_tick{};
    std::size_t m_tracked_commands{0u};
    /// Index of the next Director-spawned person, for director_spawn_identity.
    std::uint64_t m_spawn_counter{0u};
};

} // namespace sim::client
