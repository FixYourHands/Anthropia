#include "game_client/app/observer_app.hpp"

#include "game_client/render/iso_picking.hpp"
#include "game_client/render/iso_projection.hpp"
#include "game_client/ui/ui_theme.hpp"
#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/world/wildlife_storage.hpp"
#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <variant>

namespace sim::client {

namespace {

[[nodiscard]] ColorRgba brush_preview_color(DirectorBrush brush) noexcept {
    switch (brush) {
    case DirectorBrush::Inspect:
        return ColorRgba{255u, 238u, 152u, 180u};
    case DirectorBrush::SpawnPerson:
        return ColorRgba{96u, 236u, 248u, 220u};
    case DirectorBrush::SpawnPrey:
        return ColorRgba{222u, 188u, 120u, 220u};
    case DirectorBrush::SpawnPredator:
        return ColorRgba{236u, 82u, 74u, 220u};
    case DirectorBrush::PaintRiver:
        return ColorRgba{68u, 166u, 232u, 220u};
    case DirectorBrush::PaintGrassFlora:
        return ColorRgba{96u, 214u, 96u, 220u};
    case DirectorBrush::SpikeStress:
        return ColorRgba{248u, 168u, 48u, 230u};
    case DirectorBrush::TriggerThreat:
        return ColorRgba{242u, 64u, 64u, 230u};
    }
    return ColorRgba{255u, 255u, 255u, 180u};
}

} // namespace

ObserverApp::ObserverApp(std::unique_ptr<IRenderBackend> backend)
    : m_backend{std::move(backend)} {}

int ObserverApp::run() {
    if (!m_backend || !m_backend->initialize(WindowConfig{})) {
        return 1;
    }

    apply_anthropia_theme();
    reset_world(m_director.next_seed);

    while (!m_backend->should_close()) {
        const float dt{std::min(m_backend->frame_delta_seconds(), 0.1f)};
        const InputState input{m_backend->poll_input()};
        const std::optional<TileCoord> hovered_tile{frame_update(input, dt)};
        frame_render(hovered_tile, dt);
    }

    m_world_renderer.destroy_resources(*m_backend);
    m_minimap.destroy_resources(*m_backend);
    m_backend->shutdown();
    return 0;
}

std::optional<TileCoord> ObserverApp::frame_update(const InputState& input, float dt) {
    handle_shortcuts(input);
    m_camera.update(*m_backend, input, dt);

    const Vec2f mouse_world{screen_to_world(input.mouse_screen, m_camera.state())};
    const std::optional<TileCoord> hovered_tile{
        pick_tile(m_engine.world(), m_world_renderer, mouse_world)};

    handle_world_interaction(input, hovered_tile);
    enqueue_requested_people();
    // Commands from this frame's clicks and last frame's Inspector buttons.
    apply_director_commands();
    step_simulation(dt);

    if (m_director.request_reseed) {
        m_director.request_reseed = false;
        reset_world(m_director.next_seed);
    }

    update_visual_tracker(dt);
    (void)drop_dead_selection(m_engine.people(), m_selected_person, m_director);
    update_camera_focus();
    return hovered_tile;
}

void ObserverApp::frame_render(std::optional<TileCoord> hovered_tile, float dt) {
    const bool show_brush_preview{m_director.brush != DirectorBrush::Inspect};

    m_world_renderer.prepare_frame(*m_backend, m_engine.world(), m_camera, m_director.map_mode);

    m_backend->begin_frame(ColorRgba{18u, 24u, 32u, 255u});
    m_backend->begin_world_2d(m_camera.state());
    m_world_renderer.render(*m_backend, m_engine.world(), m_engine.people(),
                            m_engine.chunk_grid(), m_engine.wildlife(), m_engine.wildlife_grid(),
                            m_engine.bands(), m_engine.settlements(), m_engine.name_table(),
                            m_visual_tracker, m_camera, m_director.map_mode, m_selected_person,
                            m_selected_settlement, m_selected_tile, hovered_tile,
                            show_brush_preview, brush_preview_color(m_director.brush),
                            m_director.highlight_group, dt);
    m_backend->end_world_2d();

    m_backend->begin_imgui();
    m_inspector.draw(m_engine, m_director, m_selected_person, m_selected_settlement,
                     m_selected_tile, m_camera.zoom_tier(), m_backend->current_fps(),
                     m_world_renderer.visible_chunks_last_frame());
    m_minimap.draw(*m_backend, m_engine.world(), m_engine.people(), m_engine.wildlife(),
                   m_engine.settlements(), m_camera, m_director.map_mode, m_selected_person,
                   m_engine.tick() + m_engine.command_log().size(), m_director.show_minimap);
    m_backend->end_imgui();

    m_backend->end_frame();
}

void ObserverApp::enqueue_requested_people() {
    if (m_director.request_spawn_people == 0u) {
        return;
    }
    const auto to_spawn{static_cast<std::uint32_t>(std::min<std::size_t>(
        m_director.request_spawn_people, std::numeric_limits<std::uint32_t>::max()))};
    m_director.request_spawn_people = 0u;
    enqueue_command(SpawnBatch{to_spawn, TileCoord{0, 0}, 0u, SpawnLayout::Scatter});
}

void ObserverApp::update_camera_focus() {
    if (m_director.request_focus_tile.has_value()) {
        if (!m_selected_person.has_value()) {
            m_director.follow_selected = false;
        }
        m_camera.center_on_tile(*m_director.request_focus_tile, m_backend->screen_width(),
                                m_backend->screen_height());
        m_director.request_focus_tile.reset();
    }

    if (!m_director.follow_selected || !m_selected_person.has_value()) {
        return;
    }
    if (const auto idx{m_engine.people().dense_index(*m_selected_person)}; idx.has_value()) {
        m_camera.center_on_tile(m_engine.people().positions()[*idx], m_backend->screen_width(),
                                m_backend->screen_height());
    }
}

void ObserverApp::reset_world(std::uint64_t seed) {
    m_engine = SimEngine{SimConfig{seed}};
    // Audit P2-P: the renderer draws one copy of the map and the camera target is unbounded,
    // so picking and follow break at the seam of a wrapping world. Seam duplication comes later.
    assert(!m_engine.world().wrap_x() && "game_client does not support wrap_x worlds yet");
    m_world_renderer.invalidate_cache();
    m_visual_tracker.reset();
    m_tracked_tick.reset();
    m_tracked_commands = 0u;
    m_minimap.invalidate();
    m_selected_person.reset();
    m_director.deceased_selection.reset();
    m_selected_settlement.reset();
    m_selected_tile.reset();
    m_tick_accumulator = 0.0f;
    m_spawn_counter = 0u;

    static constexpr std::uint32_t INITIAL_POP{24u};
    const TileCoord anchor{find_habitable_anchor()};

    enqueue_command(SpawnBatch{INITIAL_POP, anchor, 0u, SpawnLayout::Cluster});
    apply_director_commands();
    m_engine.populate_wildlife(24u, 6u);
    m_camera.center_on_tile(anchor, m_backend->screen_width(), m_backend->screen_height());
}

void ObserverApp::update_visual_tracker(float dt_seconds) {
    m_visual_tracker.advance_clock(dt_seconds);
    const std::size_t commands{m_engine.command_log().size()};
    if (m_tracked_tick == m_engine.tick() && m_tracked_commands == commands) {
        return; // nothing moved: no per-entity work this frame (audit P2-S)
    }
    m_tracked_tick = m_engine.tick();
    m_tracked_commands = commands;
    const float tick_duration{
        1.0f / (BASE_TICKS_PER_SECOND * static_cast<float>(m_director.speed_multiplier))};
    const bool snap_motion{m_director.speed_multiplier >= 50};
    m_visual_tracker.sync(m_engine.world(), m_engine.people(), m_engine.wildlife(), tick_duration,
                          snap_motion);
}

void ObserverApp::enqueue_command(const SimCommand& command) {
    if (const auto* batch{std::get_if<SpawnBatch>(&command)}; batch != nullptr) {
        SpawnBatch numbered{*batch};
        numbered.first_spawn_index = m_spawn_counter;
        m_spawn_counter += batch->count;
        m_engine.enqueue(numbered);
        return;
    }
    if (std::holds_alternative<SpawnPerson>(command)) {
        ++m_spawn_counter;
    }
    m_engine.enqueue(command);
}

void ObserverApp::apply_director_commands() {
    const std::size_t first_new{m_engine.command_log().size()};
    m_engine.apply_pending_commands();
    const auto log{m_engine.command_log()};
    for (std::size_t i{first_new}; i < log.size(); ++i) {
        const CommandRecord& record{log[i]};
        if (!record.first_spawned_person.is_valid()) {
            continue;
        }
        // A brush spawn selects its person; a batch only fills an empty selection.
        if (std::holds_alternative<SpawnPerson>(record.command) || !m_selected_person) {
            m_selected_person = record.first_spawned_person;
        }
    }
}

void ObserverApp::handle_shortcuts(const InputState& input) {
    if (input.imgui_captures_keyboard) {
        return;
    }
    if (m_backend->is_key_pressed(KeyCode::Space)) {
        m_director.paused = !m_director.paused;
    }
    if (m_backend->is_key_pressed(KeyCode::M)) {
        m_director.show_minimap = !m_director.show_minimap;
    }
    if (m_backend->is_key_pressed(KeyCode::F1)) {
        m_director.map_mode = MapMode::Terrain;
    } else if (m_backend->is_key_pressed(KeyCode::F2)) {
        m_director.map_mode = MapMode::Flora;
    } else if (m_backend->is_key_pressed(KeyCode::F3)) {
        m_director.map_mode = MapMode::Moisture;
    } else if (m_backend->is_key_pressed(KeyCode::F4)) {
        m_director.map_mode = MapMode::PopulationStress;
    }

    if (m_backend->is_key_pressed(KeyCode::One)) {
        m_director.speed_multiplier = 1;
        m_director.paused = false;
    } else if (m_backend->is_key_pressed(KeyCode::Two)) {
        m_director.speed_multiplier = 2;
        m_director.paused = false;
    } else if (m_backend->is_key_pressed(KeyCode::Three)) {
        m_director.speed_multiplier = 5;
        m_director.paused = false;
    } else if (m_backend->is_key_pressed(KeyCode::Four)) {
        m_director.speed_multiplier = 10;
        m_director.paused = false;
    } else if (m_backend->is_key_pressed(KeyCode::Five)) {
        m_director.speed_multiplier = 50;
        m_director.paused = false;
    } else if (m_backend->is_key_pressed(KeyCode::Escape)) {
        m_director.brush = DirectorBrush::Inspect;
    }
}

void ObserverApp::handle_world_interaction(const InputState& input,
                                           std::optional<TileCoord> hovered_tile) {
    if (input.imgui_captures_mouse || !m_backend->is_mouse_pressed(MouseButtonCode::Left)) {
        return;
    }

    const Vec2f mouse_world{screen_to_world(input.mouse_screen, m_camera.state())};

    switch (m_director.brush) {
    case DirectorBrush::Inspect:
        inspect_at(mouse_world, hovered_tile);
        break;
    case DirectorBrush::SpawnPerson:
        spawn_person_at(hovered_tile);
        break;
    case DirectorBrush::SpawnPrey:
        spawn_wildlife_at(hovered_tile, WildlifeKind::Prey, 0.1f);
        break;
    case DirectorBrush::SpawnPredator:
        spawn_wildlife_at(hovered_tile, WildlifeKind::Predator, 0.8f);
        break;
    case DirectorBrush::PaintRiver:
        paint_biome_at(hovered_tile, BiomeType::River);
        break;
    case DirectorBrush::PaintGrassFlora:
        paint_biome_at(hovered_tile, BiomeType::Grassland);
        break;
    case DirectorBrush::SpikeStress:
    case DirectorBrush::TriggerThreat:
        apply_person_brush(mouse_world, hovered_tile);
        break;
    }
}

void ObserverApp::inspect_at(Vec2f mouse_world, std::optional<TileCoord> hovered_tile) {
    if (const auto picked{pick_person_at(mouse_world, hovered_tile)}; picked.has_value()) {
        m_selected_person = picked;
        m_selected_settlement.reset();
        if (const auto idx{m_engine.people().dense_index(*picked)}; idx.has_value()) {
            m_selected_tile = m_engine.people().positions()[*idx];
        }
        return;
    }

    m_selected_person.reset();
    m_selected_settlement.reset();
    m_selected_tile = hovered_tile;
    if (!hovered_tile.has_value()) {
        return;
    }
    const SettlementId owner{m_engine.world().settlement_owner(*hovered_tile)};
    if (m_engine.settlements().is_alive(owner)) {
        m_selected_settlement = owner;
    }
}

void ObserverApp::spawn_person_at(std::optional<TileCoord> tile) {
    if (!tile.has_value() || !m_engine.world().is_walkable(*tile)) {
        return;
    }
    std::optional<CognitiveType> forced_type{};
    if (m_director.spawn_cognitive_type_idx >= 0) {
        forced_type = static_cast<CognitiveType>(m_director.spawn_cognitive_type_idx);
    }
    const SpawnIdentity identity{director_spawn_identity(m_spawn_counter, forced_type)};
    enqueue_command(SpawnPerson{PersonSpawnDesc{*tile, identity.cognitive_type, identity.sex,
                                                20.0f, PersonStorage::DEFAULT_TRAIT_JITTER}});
    m_selected_tile = tile;
}

void ObserverApp::spawn_wildlife_at(std::optional<TileCoord> tile, WildlifeKind kind,
                                    float aggression) {
    if (tile.has_value() && m_engine.world().is_walkable(*tile)) {
        enqueue_command(SpawnWildlife{WildlifeSpawnDesc{*tile, kind, 1.0f, aggression}});
    }
}

void ObserverApp::paint_biome_at(std::optional<TileCoord> tile, BiomeType biome) {
    if (tile.has_value()) {
        enqueue_command(PaintBiome{*tile, biome});
        m_minimap.invalidate();
    }
}

void ObserverApp::apply_person_brush(Vec2f mouse_world, std::optional<TileCoord> hovered_tile) {
    const auto picked{pick_person_at(mouse_world, hovered_tile)};
    if (!picked.has_value()) {
        return;
    }
    m_selected_person = picked;
    if (m_director.brush == DirectorBrush::SpikeStress) {
        enqueue_command(AdjustStress{*picked, DIRECTOR_STRESS_SPIKE});
    } else {
        enqueue_command(Threaten{*picked, hovered_tile.value_or(TileCoord{0, 0})});
    }
}

void ObserverApp::step_simulation(float dt_seconds) {
    if (m_director.request_step_once) {
        m_director.request_step_once = false;
        m_engine.step(1u);
        return;
    }
    if (m_director.paused) {
        return;
    }

    const float tps{BASE_TICKS_PER_SECOND * static_cast<float>(m_director.speed_multiplier)};
    m_tick_accumulator += dt_seconds * tps;
    const std::uint64_t ticks_to_run{
        std::min(static_cast<std::uint64_t>(m_tick_accumulator), MAX_TICKS_PER_FRAME)};
    if (ticks_to_run > 0u) {
        m_tick_accumulator -= static_cast<float>(ticks_to_run);
        m_engine.step(ticks_to_run);
    }
}

std::optional<PersonId> ObserverApp::pick_person_at(Vec2f world_pos,
                                                    std::optional<TileCoord> tile) const {
    const PersonStorage& people{m_engine.people()};
    const auto ids{people.ids()};
    const auto positions{people.positions()};

    std::optional<PersonId> best_id{};
    float best_dist_sq{22.0f * 22.0f};

    for (std::size_t i{0}; i < people.size(); ++i) {
        const EntityVisualPose pose{m_visual_tracker.person_pose(ids[i], positions[i])};
        const float dx{pose.world_pos.x - world_pos.x};
        const float dy{(pose.world_pos.y - pose.elevation_px - 6.0f) - world_pos.y};
        const float d2{(dx * dx) + (dy * dy)};
        if (d2 < best_dist_sq) {
            best_dist_sq = d2;
            best_id = ids[i];
        } else if (tile.has_value() && positions[i] == *tile && !best_id.has_value()) {
            best_id = ids[i];
        }
    }
    return best_id;
}

TileCoord ObserverApp::find_habitable_anchor() const noexcept {
    const WorldGrid& world{m_engine.world()};
    const TileCoord center{world.width() / 2, world.height() / 2};

    if (const auto near_flora{world.find_nearest_flora(center, 64)}; near_flora.has_value()) {
        return *near_flora;
    }

    // Rings of growing radius; each square is scanned row by row (dy, then dx).
    for (std::int32_t r{0}; r < 128; ++r) {
        const std::int32_t side{(2 * r) + 1};
        for (std::int32_t k{0}; k < side * side; ++k) {
            const TileCoord candidate{center.x + (k % side) - r, center.y + (k / side) - r};
            if (world.in_bounds(candidate) && world.is_walkable(candidate)) {
                return candidate;
            }
        }
    }
    return center;
}

} // namespace sim::client
