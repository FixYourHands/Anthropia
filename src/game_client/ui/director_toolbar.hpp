#pragma once

#include "game_client/render/lod_policy.hpp"
#include "game_client/render/map_mode.hpp"
#include "game_client/ui/ui_theme.hpp"
#include "sim_core/core/sim_types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace sim {
class PersonStorage;
class SimEngine;
} // namespace sim

namespace sim::client {

/// Active mouse click tool in Observer / Director mode.
enum class DirectorBrush : std::uint8_t {
    Inspect = 0,
    SpawnPerson,
    SpawnPrey,
    SpawnPredator,
    PaintRiver,
    PaintGrassFlora,
    SpikeStress,
    TriggerThreat
};

/// Mutable UI state shared between ObserverApp and the Dear ImGui panels.
struct DirectorState {
    bool paused{false};
    int speed_multiplier{1};
    bool request_step_once{false};
    bool request_reseed{false};
    std::uint64_t next_seed{42u};
    std::size_t request_spawn_people{0u};
    bool pop_locked{false};
    DirectorBrush brush{DirectorBrush::Inspect};
    MapMode map_mode{MapMode::Terrain};
    int spawn_cognitive_type_idx{-1};
    bool follow_selected{false};
    bool highlight_group{false};
    bool show_effective_traits{true};
    bool show_minimap{true};
    std::optional<TileCoord> request_focus_tile{};
    /// The selected person who died, for the Inspector's notice; cleared by a new selection.
    std::optional<PersonId> deceased_selection{};
};

/// Clears a selection whose person has died, turns Follow off and records the person for the
/// Inspector's notice, so the camera never just stops without a word (audit B25). A live
/// selection clears an old notice. Returns true when it dropped the selection.
bool drop_dead_selection(const PersonStorage& people, std::optional<PersonId>& selected,
                         DirectorState& director) noexcept;

/// The Observer & Director window: status line, time controls, map mode and brush, seed and
/// population controls. It writes only DirectorState; ObserverApp turns requests into commands.
class DirectorToolbar final {
public:
    void draw(const SimEngine& engine, DirectorState& director, SemanticZoomTier zoom_tier,
              std::int32_t fps, std::size_t visible_chunks);

private:
    static void draw_status_line(const SimEngine& engine, SemanticZoomTier zoom_tier,
                                 std::int32_t fps, std::size_t visible_chunks);
    static void draw_time_controls(DirectorState& director);
    static void draw_map_and_brush(DirectorState& director, float combo_w, float toolbar_w);
    static void draw_seed_controls(DirectorState& director, float toolbar_w);
    void draw_population_controls(DirectorState& director);

    ViewportLayoutState m_layout{};
    int m_add_pop_amount{500};
};

} // namespace sim::client
