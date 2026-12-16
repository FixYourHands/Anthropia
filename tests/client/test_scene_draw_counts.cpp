// Draw-count characterization for the world renderer (audit B22b). The counts were recorded
// on the renderer before its scene was split into terrain_pass, scene_pass, civic_overlay and
// sprites; the split must reproduce them exactly. Draw order may change, counts may not.

#include "game_client/render/iso_camera.hpp"
#include "game_client/render/visual_tracker.hpp"
#include "game_client/render/world_renderer.hpp"
#include "mock_render_backend.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/world/world_grid.hpp"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <optional>

namespace {

using sim::client::InputState;
using sim::client::IsoCamera;
using sim::client::MapMode;
using sim::client::WorldRenderer;
using sim::client::test::MockRenderBackend;

/// Everything the mock backend counted for one render() call.
struct FrameCounts {
    std::size_t shapes{0u};
    std::size_t texts{0u};
    std::size_t targets{0u};
    std::size_t visits{0u};
    std::size_t chunks{0u};
};

/// A generated 256x256 world with a founded settlement, a band, wildlife and a selection.
class CivicScene {
public:
    CivicScene() {
        paint_homeland();
        spawn_settlers();
        for (std::uint32_t t{0u}; t < 400u && m_engine.settlements().empty(); ++t) {
            m_engine.step(1u);
        }
        REQUIRE(m_engine.settlements().size() >= 1u);
        m_engine.step(600u); // time to lay out structures and plots
        REQUIRE_FALSE(m_engine.settlements().empty());
        spawn_wanderers();
        spawn_wildlife();
        select_leader();
        m_backend.set_screen_size(MockRenderBackend::SCREEN_W, MockRenderBackend::SCREEN_H);
    }

    ~CivicScene() { m_renderer.destroy_resources(m_backend); }
    CivicScene(const CivicScene&) = delete;
    CivicScene& operator=(const CivicScene&) = delete;

    /// Draws two frames (the first settles the bakes) and returns the second frame's counts.
    FrameCounts frame(int zoom_out_notches, MapMode mode) {
        IsoCamera camera{};
        zoom_out(camera, zoom_out_notches);
        camera.center_on_tile(m_center, MockRenderBackend::SCREEN_W, MockRenderBackend::SCREEN_H);
        for (int settle{0}; settle < 8; ++settle) {
            m_renderer.prepare_frame(m_backend, m_engine.world(), camera, mode);
        }
        m_backend.reset_counters();
        draw(camera, mode);
        return FrameCounts{m_backend.shape_draws(), m_backend.text_draws(),
                           m_backend.target_draws(), m_renderer.entity_visits_last_frame(),
                           m_renderer.visible_chunks_last_frame()};
    }

private:
    void paint_homeland() {
        auto& world{m_engine.world_mut()};
        for (std::int32_t y{100}; y < 140; ++y) {
            for (std::int32_t x{100}; x < 140; ++x) {
                const sim::BiomeType biome{x == 120 ? sim::BiomeType::River
                                                    : sim::BiomeType::Grassland};
                (void)world.set_biome(sim::TileCoord{x, y}, biome);
            }
        }
    }

    void spawn_settlers() {
        for (std::size_t i{0u}; i < 10u; ++i) {
            const sim::PersonId pid{m_engine.spawn_person(sim::PersonSpawnDesc{
                sim::TileCoord{116 + static_cast<std::int32_t>(i % 4u),
                               116 + static_cast<std::int32_t>(i / 4u)},
                static_cast<sim::CognitiveType>(i % sim::COGNITIVE_TYPE_COUNT),
                (i % 2u == 0u) ? sim::BiologicalSex::Female : sim::BiologicalSex::Male, 24.0f,
                0.05f, sim::NameTable::RULE_TWO_PART_TOPONYMIC})};
            REQUIRE(pid.is_valid());
            if (i < 4u) {
                (void)m_engine.people_mut().add_knowledge_xp(
                    pid, sim::KnowledgeDomain::Agriculture, 15.0f);
            }
        }
    }

    void spawn_wanderers() {
        for (std::int32_t i{0}; i < 6; ++i) {
            const sim::TileCoord tile{128 + (i % 3), 106 + (i / 3)};
            REQUIRE(m_engine.spawn_person(sim::PersonSpawnDesc{tile}).is_valid());
        }
        m_engine.step(30u); // long enough to meet and form a band
    }

    void spawn_wildlife() {
        for (std::int32_t i{0}; i < 6; ++i) {
            const sim::TileCoord tile{104 + i, 132};
            REQUIRE(m_engine.spawn_wildlife(sim::WildlifeSpawnDesc{tile}).is_valid());
        }
        REQUIRE(m_engine
                    .spawn_wildlife(sim::WildlifeSpawnDesc{sim::TileCoord{136, 134},
                                                           sim::WildlifeKind::Predator})
                    .is_valid());
    }

    void select_leader() {
        const sim::SettlementData& s{m_engine.settlements().settlements()[0]};
        m_center = s.center_pos;
        m_selected_settlement = s.id;
        if (s.leader_id.is_valid()) {
            m_selected_person = s.leader_id;
        } else {
            m_selected_person = s.residents.front();
        }
        const auto idx{m_engine.people().dense_index(*m_selected_person)};
        REQUIRE(idx.has_value());
        m_hovered = m_engine.people().positions()[*idx];
    }

    void zoom_out(IsoCamera& camera, int notches) const {
        InputState input{};
        input.mouse_screen = sim::client::Vec2f{MockRenderBackend::SCREEN_W * 0.5f,
                                                MockRenderBackend::SCREEN_H * 0.5f};
        input.wheel_move = -1.0f;
        for (int i{0}; i < notches; ++i) {
            camera.update(m_backend, input, 0.0f);
        }
    }

    void draw(const IsoCamera& camera, MapMode mode) {
        m_renderer.render(m_backend, m_engine.world(), m_engine.people(), m_engine.chunk_grid(),
                          m_engine.wildlife(), m_engine.wildlife_grid(), m_engine.bands(),
                          m_engine.settlements(), m_engine.name_table(), m_tracker, camera, mode,
                          m_selected_person, m_selected_settlement, m_center, m_hovered, false,
                          sim::client::ColorRgba{}, true, 0.25f);
    }

    sim::SimEngine m_engine{sim::SimConfig{42u, 256, 256, false, 0.25f}};
    sim::client::VisualTracker m_tracker{};
    WorldRenderer m_renderer{};
    MockRenderBackend m_backend{};
    sim::TileCoord m_center{};
    std::optional<sim::PersonId> m_selected_person{};
    std::optional<sim::SettlementId> m_selected_settlement{};
    std::optional<sim::TileCoord> m_hovered{};
};

void check_counts(const FrameCounts& got, const FrameCounts& want) {
    CHECK(got.shapes == want.shapes);
    CHECK(got.texts == want.texts);
    CHECK(got.targets == want.targets);
    CHECK(got.visits == want.visits);
    CHECK(got.chunks == want.chunks);
}

} // namespace

TEST_CASE("Scene draw counts match the pre-split renderer at every tier (audit B22b)") {
    CivicScene scene{};

    // Wheel notches out from 2.35: 0 Micro, 1 Meso sprites (2.04), 8 Meso silhouettes
    // (0.77), 12 Macro (0.44). The frames run in this order: water shimmer depends on the
    // animation clock, which every frame advances.
    // {shapes, texts, render targets, entity visits, visible chunks}
    check_counts(scene.frame(0, MapMode::Terrain), FrameCounts{10654u, 2u, 6u, 22u, 6u});
    check_counts(scene.frame(0, MapMode::PopulationStress),
                 FrameCounts{10657u, 2u, 6u, 44u, 6u});
    check_counts(scene.frame(0, MapMode::Flora), FrameCounts{10654u, 2u, 6u, 22u, 6u});
    check_counts(scene.frame(1, MapMode::Terrain), FrameCounts{494u, 4u, 10u, 22u, 10u});
    check_counts(scene.frame(8, MapMode::Terrain), FrameCounts{785u, 4u, 24u, 22u, 24u});
    check_counts(scene.frame(12, MapMode::Terrain), FrameCounts{172u, 2u, 0u, 22u, 45u});
    check_counts(scene.frame(12, MapMode::PopulationStress),
                 FrameCounts{172u, 2u, 0u, 44u, 45u});
}
