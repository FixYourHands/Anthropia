#include "game_client/app/observer_app.hpp"

#include "game_client/render/iso_projection.hpp"
#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/world/wildlife_storage.hpp"
#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace sim::client {

ObserverApp::ObserverApp(std::unique_ptr<IRenderBackend> backend)
    : m_backend{std::move(backend)} {}

int ObserverApp::run() {
    if (!m_backend || !m_backend->initialize(WindowConfig{})) {
        return 1;
    }

    reset_world(m_director.next_seed);

    while (!m_backend->should_close()) {
        const float dt{std::min(m_backend->frame_delta_seconds(), 0.1f)};
        const InputState input{m_backend->poll_input()};

        handle_shortcuts(input);
        m_camera.update(*m_backend, input, dt);

        const Vec2f mouse_world{m_backend->screen_to_world(input.mouse_screen, m_camera.state())};
        const std::optional<TileCoord> hovered_tile{
            m_engine.world().normalize_coord(world_to_tile(mouse_world))};

        handle_world_interaction(input, hovered_tile);
        step_simulation(dt);

        if (m_director.request_reseed) {
            m_director.request_reseed = false;
            reset_world(m_director.next_seed);
        }

        if (m_director.follow_selected && m_selected_person.has_value()) {
            if (const auto idx{m_engine.people().dense_index(*m_selected_person)};
                idx.has_value()) {
                m_camera.center_on_tile(m_engine.people().positions()[*idx],
                                        m_backend->screen_width(), m_backend->screen_height());
            }
        }

        m_backend->begin_frame(ColorRgba{18u, 24u, 32u, 255u});
        m_backend->begin_world_2d(m_camera.state());
        m_world_renderer.render(*m_backend, m_engine.world_mut(), m_engine.people(),
                                m_engine.wildlife(), m_camera, m_selected_person, m_selected_tile,
                                hovered_tile);
        m_backend->end_world_2d();

        m_backend->begin_imgui();
        m_inspector.draw(m_engine, m_director, m_selected_person, m_selected_tile,
                         m_camera.zoom_tier(), m_backend->current_fps(),
                         m_world_renderer.visible_chunks_last_frame());
        m_backend->end_imgui();

        m_backend->end_frame();
    }

    m_backend->shutdown();
    return 0;
}

void ObserverApp::reset_world(std::uint64_t seed) {
    m_engine = SimEngine{SimConfig{seed}};
    m_world_renderer.invalidate_cache();
    m_selected_person.reset();
    m_selected_tile.reset();
    m_tick_accumulator = 0.0f;
    m_spawn_counter = 0u;

    const TileCoord anchor{find_habitable_anchor()};
    const WorldGrid& world{m_engine.world()};

    static constexpr std::size_t INITIAL_POP{24u};
    std::size_t spawned{0u};
    for (std::int32_t dy{-8}; dy <= 8 && spawned < INITIAL_POP; dy += 2) {
        for (std::int32_t dx{-8}; dx <= 8 && spawned < INITIAL_POP; dx += 2) {
            const TileCoord candidate{anchor.x + dx, anchor.y + dy};
            const auto norm{world.normalize_coord(candidate)};
            if (!norm.has_value() || !world.is_walkable(*norm)) {
                continue;
            }
            const CognitiveType cog_type{
                static_cast<CognitiveType>(spawned % COGNITIVE_TYPE_COUNT)};
            const BiologicalSex sex{
                (spawned % 2u == 0u) ? BiologicalSex::Female : BiologicalSex::Male};
            const PersonId pid{m_engine.spawn_person(PersonSpawnDesc{
                *norm, cog_type, sex, 18.0f + static_cast<float>(spawned % 12u),
                PersonStorage::DEFAULT_TRAIT_JITTER
            })};
            if (!m_selected_person.has_value()) {
                m_selected_person = pid;
            }
            ++spawned;
        }
    }

    m_engine.populate_wildlife(24u, 6u);
    m_camera.center_on_tile(anchor, m_backend->screen_width(), m_backend->screen_height());
}

void ObserverApp::handle_shortcuts(const InputState& input) {
    if (input.imgui_captures_keyboard) {
        return;
    }
    if (m_backend->is_key_pressed(KeyCode::Space)) {
        m_director.paused = !m_director.paused;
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

    const Vec2f mouse_world{m_backend->screen_to_world(input.mouse_screen, m_camera.state())};

    switch (m_director.brush) {
    case DirectorBrush::Inspect: {
        const auto picked{pick_person_at(mouse_world, hovered_tile)};
        if (picked.has_value()) {
            m_selected_person = picked;
            if (const auto idx{m_engine.people().dense_index(*picked)}; idx.has_value()) {
                m_selected_tile = m_engine.people().positions()[*idx];
            }
        } else {
            m_selected_person.reset();
            m_selected_tile = hovered_tile;
        }
        break;
    }
    case DirectorBrush::SpawnPerson:
        if (hovered_tile.has_value() && m_engine.world().is_walkable(*hovered_tile)) {
            const std::size_t type_idx{
                m_director.spawn_cognitive_type_idx >= 0
                    ? static_cast<std::size_t>(m_director.spawn_cognitive_type_idx)
                    : (m_spawn_counter % COGNITIVE_TYPE_COUNT)};
            const BiologicalSex sex{
                (m_spawn_counter % 2u == 0u) ? BiologicalSex::Female : BiologicalSex::Male};
            ++m_spawn_counter;
            m_selected_person = m_engine.spawn_person(PersonSpawnDesc{
                *hovered_tile,
                static_cast<CognitiveType>(type_idx),
                sex,
                20.0f,
                PersonStorage::DEFAULT_TRAIT_JITTER
            });
            m_selected_tile = hovered_tile;
        }
        break;
    case DirectorBrush::SpawnPrey:
        if (hovered_tile.has_value() && m_engine.world().is_walkable(*hovered_tile)) {
            (void)m_engine.spawn_wildlife(
                WildlifeSpawnDesc{*hovered_tile, WildlifeKind::Prey, 1.0f, 0.1f});
        }
        break;
    case DirectorBrush::SpawnPredator:
        if (hovered_tile.has_value() && m_engine.world().is_walkable(*hovered_tile)) {
            (void)m_engine.spawn_wildlife(
                WildlifeSpawnDesc{*hovered_tile, WildlifeKind::Predator, 1.0f, 0.8f});
        }
        break;
    case DirectorBrush::PaintRiver:
        if (hovered_tile.has_value()) {
            (void)m_engine.world_mut().set_biome(*hovered_tile, BiomeType::River);
        }
        break;
    case DirectorBrush::PaintGrassFlora:
        if (hovered_tile.has_value()) {
            (void)m_engine.world_mut().set_biome(*hovered_tile, BiomeType::Grassland);
        }
        break;
    case DirectorBrush::SpikeStress:
        if (const auto picked{pick_person_at(mouse_world, hovered_tile)}; picked.has_value()) {
            m_selected_person = picked;
            if (const auto idx{m_engine.people().dense_index(*picked)}; idx.has_value()) {
                const float next_stress{m_engine.people().stress()[*idx] + 0.35f};
                m_engine.people_mut().set_stress(*picked, next_stress);
                m_engine.people_mut().update_inferior_grip(*idx);
            }
        }
        break;
    case DirectorBrush::TriggerThreat:
        if (const auto picked{pick_person_at(mouse_world, hovered_tile)}; picked.has_value()) {
            m_selected_person = picked;
            const TileCoord pos{hovered_tile.value_or(TileCoord{0, 0})};
            m_engine.people_mut().apply_threat_interrupt(*picked, 0.75f, 0.25f, pos,
                                                         m_engine.tick());
        }
        break;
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
        const Vec2f p_world{tile_to_world(positions[i])};
        const float dx{p_world.x - world_pos.x};
        const float dy{(p_world.y - 5.0f) - world_pos.y};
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

    for (std::int32_t r{0}; r < 128; ++r) {
        for (std::int32_t dy{-r}; dy <= r; ++dy) {
            for (std::int32_t dx{-r}; dx <= r; ++dx) {
                const TileCoord candidate{center.x + dx, center.y + dy};
                if (world.in_bounds(candidate) && world.is_walkable(candidate)) {
                    return candidate;
                }
            }
        }
    }
    return center;
}

} // namespace sim::client
