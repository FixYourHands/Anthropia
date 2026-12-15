#pragma once

#include "game_client/render/iso_camera.hpp"
#include "game_client/render/render_backend.hpp"
#include "game_client/render/visual_tracker.hpp"
#include "game_client/render/world_renderer.hpp"
#include "game_client/ui/inspector_panel.hpp"
#include "game_client/ui/minimap_panel.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/sim_engine.hpp"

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
    void spawn_population_batch(std::size_t count, TileCoord anchor, bool cluster_around_anchor);
    void handle_shortcuts(const InputState& input);
    void handle_world_interaction(const InputState& input, std::optional<TileCoord> hovered_tile);
    void step_simulation(float dt_seconds);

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
    std::uint64_t m_spawn_counter{0u};
    std::uint64_t m_world_seed{0u};
    std::uint64_t m_spawn_batch_counter{0u};
};

} // namespace sim::client
