// Client P3 sweep (audit B25): scene sort order, minimap canvas shape, and what happens to the
// selection when the selected person dies.

#include "game_client/render/scene_pass.hpp"
#include "game_client/render/sprites.hpp"
#include "game_client/ui/director_toolbar.hpp"
#include "game_client/ui/minimap_panel.hpp"
#include "sim_core/sim_engine.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>

namespace {

using sim::TileCoord;
using sim::client::draws_before;
using sim::client::MinimapPanel;
using sim::client::RenderItem;
using sim::client::RenderItemKind;
using sim::client::Vec2f;

[[nodiscard]] RenderItem item_at(float sort_y, RenderItemKind kind, std::uint32_t entity,
                                 std::size_t tile) {
    RenderItem item{};
    item.sort_y = sort_y;
    item.kind = kind;
    item.entity_index = entity;
    item.tile_index = tile;
    return item;
}

} // namespace

TEST_CASE("The scene queue sorts equal-depth items the same way from any collection order") {
    // Two people on one tile, an animal and a prop at the same depth, and one item in front.
    std::array<RenderItem, 5> items{{
        item_at(40.0f, RenderItemKind::Person, 7u, 0u),
        item_at(40.0f, RenderItemKind::Person, 3u, 0u),
        item_at(40.0f, RenderItemKind::Wildlife, 3u, 0u),
        item_at(40.0f, RenderItemKind::Bush, 0u, 12u),
        item_at(10.0f, RenderItemKind::Person, 9u, 0u),
    }};
    std::sort(items.begin(), items.end(), draws_before);
    const std::array<RenderItem, 5> expected{items};
    CHECK(expected[0].sort_y == 10.0f);
    CHECK(expected[3].entity_index == 3u);
    CHECK(expected[4].entity_index == 7u);

    // Every input order gives the same sorted sequence.
    std::array<std::size_t, 5> order{{0u, 1u, 2u, 3u, 4u}};
    int permutations{0};
    do {
        std::array<RenderItem, 5> shuffled{};
        for (std::size_t i{0u}; i < order.size(); ++i) {
            shuffled[i] = expected[order[i]];
        }
        std::sort(shuffled.begin(), shuffled.end(), draws_before);
        for (std::size_t i{0u}; i < shuffled.size(); ++i) {
            CHECK(shuffled[i].kind == expected[i].kind);
            CHECK(shuffled[i].entity_index == expected[i].entity_index);
        }
        ++permutations;
    } while (std::next_permutation(order.begin(), order.end()));
    CHECK(permutations == 120);
}

TEST_CASE("The minimap canvas keeps the world's shape") {
    const Vec2f wide{MinimapPanel::fit_canvas_size(Vec2f{300.0f, 300.0f}, 256, 128)};
    CHECK(wide.x == doctest::Approx(300.0f));
    CHECK(wide.y == doctest::Approx(150.0f));

    const Vec2f tall{MinimapPanel::fit_canvas_size(Vec2f{400.0f, 200.0f}, 128, 512)};
    CHECK(tall.y == doctest::Approx(200.0f));
    CHECK(tall.x == doctest::Approx(50.0f));

    const Vec2f square{MinimapPanel::fit_canvas_size(Vec2f{240.0f, 180.0f}, 256, 256)};
    CHECK(square.x == doctest::Approx(180.0f));
    CHECK(square.y == doctest::Approx(180.0f));

    // A cramped window still gets the minimum size along the longer side, same shape.
    const Vec2f tiny{MinimapPanel::fit_canvas_size(Vec2f{20.0f, 20.0f}, 1024, 512)};
    CHECK(tiny.x == doctest::Approx(MinimapPanel::MIN_CANVAS_PX));
    CHECK(tiny.y == doctest::Approx(MinimapPanel::MIN_CANVAS_PX * 0.5f));
}

TEST_CASE("When the selected person dies, the selection drops, Follow turns off, and a notice "
          "names them") {
    sim::SimEngine engine{sim::SimConfig{7u, 64, 64, false, 0.25f}};
    const sim::PersonId alive{engine.spawn_person(sim::PersonSpawnDesc{TileCoord{10, 10}})};
    const sim::PersonId doomed{engine.spawn_person(sim::PersonSpawnDesc{TileCoord{12, 10}})};
    REQUIRE(alive.is_valid());
    REQUIRE(doomed.is_valid());

    sim::client::DirectorState director{};
    director.follow_selected = true;
    std::optional<sim::PersonId> selected{doomed};
    CHECK_FALSE(sim::client::drop_dead_selection(engine.people(), selected, director));
    CHECK(selected == doomed);

    REQUIRE(engine.despawn_person(doomed));
    CHECK(sim::client::drop_dead_selection(engine.people(), selected, director));
    CHECK_FALSE(selected.has_value());
    CHECK_FALSE(director.follow_selected);
    CHECK(director.deceased_selection == doomed);

    // With nothing selected the notice stays; selecting a live person clears it.
    CHECK_FALSE(sim::client::drop_dead_selection(engine.people(), selected, director));
    CHECK(director.deceased_selection == doomed);
    selected = alive;
    CHECK_FALSE(sim::client::drop_dead_selection(engine.people(), selected, director));
    CHECK_FALSE(director.deceased_selection.has_value());
    CHECK(selected == alive);
}
