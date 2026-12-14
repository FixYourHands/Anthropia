#include "game_client/render/world_renderer.hpp"

#include "game_client/render/iso_projection.hpp"
#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/world/wildlife_storage.hpp"
#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace sim::client {

namespace {

[[nodiscard]] std::uint8_t clamp_channel(int val) noexcept {
    if (val < 0) {
        return 0u;
    }
    if (val > 255) {
        return 255u;
    }
    return static_cast<std::uint8_t>(val);
}

[[nodiscard]] ColorRgba shade_color(ColorRgba base, int delta) noexcept {
    return ColorRgba{
        clamp_channel(static_cast<int>(base.r) + delta),
        clamp_channel(static_cast<int>(base.g) + delta),
        clamp_channel(static_cast<int>(base.b) + delta),
        base.a
    };
}

[[nodiscard]] ColorRgba base_biome_color(BiomeType biome) noexcept {
    switch (biome) {
    case BiomeType::Ocean:
        return ColorRgba{42u, 92u, 148u, 255u};
    case BiomeType::River:
        return ColorRgba{68u, 148u, 204u, 255u};
    case BiomeType::Grassland:
        return ColorRgba{106u, 166u, 82u, 255u};
    case BiomeType::Forest:
        return ColorRgba{64u, 122u, 68u, 255u};
    case BiomeType::Savanna:
        return ColorRgba{168u, 164u, 84u, 255u};
    case BiomeType::Desert:
        return ColorRgba{210u, 184u, 120u, 255u};
    case BiomeType::Mountain:
        return ColorRgba{126u, 122u, 128u, 255u};
    case BiomeType::Tundra:
        return ColorRgba{194u, 208u, 214u, 255u};
    case BiomeType::Count:
        break;
    }
    return ColorRgba{120u, 120u, 120u, 255u};
}

[[nodiscard]] ColorRgba tunic_color_for_type(CognitiveType type) noexcept {
    switch (type) {
    case CognitiveType::INTJ:
    case CognitiveType::INTP:
    case CognitiveType::ENTJ:
    case CognitiveType::ENTP:
        return ColorRgba{84u, 108u, 186u, 255u}; // Analysts: slate indigo
    case CognitiveType::INFJ:
    case CognitiveType::INFP:
    case CognitiveType::ENFJ:
    case CognitiveType::ENFP:
        return ColorRgba{76u, 164u, 114u, 255u}; // Diplomats: sage emerald
    case CognitiveType::ISTJ:
    case CognitiveType::ISFJ:
    case CognitiveType::ESTJ:
    case CognitiveType::ESFJ:
        return ColorRgba{178u, 134u, 74u, 255u}; // Sentinels: warm ochre
    case CognitiveType::ISTP:
    case CognitiveType::ISFP:
    case CognitiveType::ESTP:
    case CognitiveType::ESFP:
        return ColorRgba{196u, 94u, 72u, 255u}; // Explorers: terracotta
    case CognitiveType::Count:
        break;
    }
    return ColorRgba{150u, 150u, 150u, 255u};
}

[[nodiscard]] ColorRgba badge_color_for_action(ActionId action) noexcept {
    switch (action) {
    case ActionId::Drink:
        return ColorRgba{76u, 196u, 255u, 255u};
    case ActionId::Forage:
        return ColorRgba{110u, 224u, 96u, 255u};
    case ActionId::Hunt:
        return ColorRgba{236u, 156u, 64u, 255u};
    case ActionId::Flee:
        return ColorRgba{250u, 220u, 72u, 255u};
    case ActionId::Defend:
    case ActionId::Attack:
    case ActionId::ProtectDependant:
        return ColorRgba{235u, 78u, 78u, 255u};
    case ActionId::Rally:
    case ActionId::Socialize:
    case ActionId::ShareFood:
    case ActionId::Teach:
        return ColorRgba{196u, 128u, 240u, 255u};
    case ActionId::Rest:
    case ActionId::SeekShelter:
        return ColorRgba{160u, 176u, 210u, 255u};
    case ActionId::Experiment:
    case ActionId::Build:
    case ActionId::Craft:
    case ActionId::Migrate:
        return ColorRgba{220u, 200u, 140u, 255u};
    case ActionId::Count:
        break;
    }
    return ColorRgba{200u, 200u, 200u, 255u};
}

[[nodiscard]] ColorRgba color_for_mineral(ResourceKind mineral) noexcept {
    switch (mineral) {
    case ResourceKind::Flint:
        return ColorRgba{76u, 72u, 76u, 255u};
    case ResourceKind::Stone:
        return ColorRgba{156u, 156u, 162u, 255u};
    case ResourceKind::Clay:
        return ColorRgba{178u, 108u, 74u, 255u};
    case ResourceKind::Copper:
        return ColorRgba{206u, 120u, 64u, 255u};
    case ResourceKind::Tin:
        return ColorRgba{188u, 196u, 206u, 255u};
    case ResourceKind::Iron:
        return ColorRgba{112u, 122u, 138u, 255u};
    case ResourceKind::Coal:
        return ColorRgba{40u, 42u, 46u, 255u};
    case ResourceKind::Oil:
        return ColorRgba{28u, 24u, 32u, 255u};
    case ResourceKind::None:
    case ResourceKind::Count:
        break;
    }
    return ColorRgba{0u, 0u, 0u, 0u};
}

[[nodiscard]] Rectf compute_world_view_bounds(const IRenderBackend& backend,
                                              const Camera2DState& camera) noexcept {
    const float sw{static_cast<float>(backend.screen_width())};
    const float sh{static_cast<float>(backend.screen_height())};
    const Vec2f tl{backend.screen_to_world(Vec2f{0.0f, 0.0f}, camera)};
    const Vec2f br{backend.screen_to_world(Vec2f{sw, sh}, camera)};
    const float pad{ISO_TILE_WIDTH * 2.0f};
    return Rectf{
        tl.x - pad,
        tl.y - pad,
        (br.x - tl.x) + (2.0f * pad),
        (br.y - tl.y) + (2.0f * pad)
    };
}

[[nodiscard]] bool rect_intersects(const Rectf& a, const Rectf& b) noexcept {
    return (a.x <= b.x + b.w) && (a.x + a.w >= b.x) && (a.y <= b.y + b.h) && (a.y + a.h >= b.y);
}

[[nodiscard]] bool point_in_rect(Vec2f p, const Rectf& r) noexcept {
    return (p.x >= r.x) && (p.x <= r.x + r.w) && (p.y >= r.y) && (p.y <= r.y + r.h);
}

} // namespace

void WorldRenderer::invalidate_cache() noexcept {
    m_cached_width = 0;
    m_cached_height = 0;
    m_tile_cache.clear();
    m_chunk_macro_colors.clear();
}

void WorldRenderer::ensure_cache_size(const WorldGrid& world) {
    if (m_cached_width == world.width() && m_cached_height == world.height() &&
        m_tile_cache.size() == world.tile_count()) {
        return;
    }
    m_cached_width = world.width();
    m_cached_height = world.height();
    m_tile_cache.assign(world.tile_count(), CachedTileVisual{});
    const std::size_t chunk_total{
        static_cast<std::size_t>(world.chunks_x()) * static_cast<std::size_t>(world.chunks_y())};
    m_chunk_macro_colors.assign(chunk_total, ColorRgba{});
}

void WorldRenderer::sync_dirty_chunks(WorldGrid& world) {
    ensure_cache_size(world);

    const std::int32_t chunks_x{world.chunks_x()};
    const std::int32_t chunks_y{world.chunks_y()};
    const std::int32_t chunk_sz{WorldGrid::CHUNK_SIZE};
    const auto biomes{world.biomes()};
    const auto minerals{world.minerals()};
    const auto elevations{world.elevations()};
    const auto floras{world.floras()};
    const auto summaries{world.chunk_summaries()};

    for (std::int32_t cy{0}; cy < chunks_y; ++cy) {
        for (std::int32_t cx{0}; cx < chunks_x; ++cx) {
            const std::size_t c_idx{
                static_cast<std::size_t>(cy) * static_cast<std::size_t>(chunks_x) +
                static_cast<std::size_t>(cx)};
            if (!summaries[c_idx].dirty_render) {
                continue;
            }

            const std::int32_t start_x{cx * chunk_sz};
            const std::int32_t start_y{cy * chunk_sz};
            const std::int32_t end_x{std::min(start_x + chunk_sz, world.width())};
            const std::int32_t end_y{std::min(start_y + chunk_sz, world.height())};

            std::uint64_t r_sum{0u};
            std::uint64_t g_sum{0u};
            std::uint64_t b_sum{0u};
            std::uint64_t tile_total{0u};

            for (std::int32_t y{start_y}; y < end_y; ++y) {
                for (std::int32_t x{start_x}; x < end_x; ++x) {
                    const std::size_t t_idx{
                        static_cast<std::size_t>(y) * static_cast<std::size_t>(world.width()) +
                        static_cast<std::size_t>(x)};
                    const BiomeType biome{biomes[t_idx]};
                    const float elev{elevations[t_idx]};
                    const int checker{((x + y) & 1) == 0 ? 3 : -3};
                    const int elev_delta{static_cast<int>((elev - 0.5f) * 28.0f)};
                    const ColorRgba fill{shade_color(base_biome_color(biome), checker + elev_delta)};

                    std::uint8_t flora_stage{0u};
                    const float f{floras[t_idx]};
                    if (f >= 0.65f) {
                        flora_stage = 3u;
                    } else if (f >= 0.30f) {
                        flora_stage = 2u;
                    } else if (f >= WorldGrid::MIN_HARVESTABLE_FLORA) {
                        flora_stage = 1u;
                    }

                    m_tile_cache[t_idx] = CachedTileVisual{
                        fill,
                        flora_stage,
                        static_cast<std::uint8_t>(minerals[t_idx]),
                        biome == BiomeType::Ocean || biome == BiomeType::River
                    };

                    r_sum += fill.r;
                    g_sum += fill.g;
                    b_sum += fill.b;
                    ++tile_total;
                }
            }

            if (tile_total > 0u) {
                m_chunk_macro_colors[c_idx] = ColorRgba{
                    static_cast<std::uint8_t>(r_sum / tile_total),
                    static_cast<std::uint8_t>(g_sum / tile_total),
                    static_cast<std::uint8_t>(b_sum / tile_total),
                    255u
                };
            }
            world.clear_dirty_flag(ChunkCoord{cx, cy});
        }
    }
}

void WorldRenderer::render(IRenderBackend& backend, WorldGrid& world, const PersonStorage& people,
                           const WildlifeStorage& wildlife, const IsoCamera& camera,
                           std::optional<PersonId> selected_person,
                           std::optional<TileCoord> selected_tile,
                           std::optional<TileCoord> hovered_tile) {
    sync_dirty_chunks(world);

    const Rectf world_bounds{compute_world_view_bounds(backend, camera.state())};
    const SemanticZoomTier zoom_tier{camera.zoom_tier()};

    render_terrain(backend, world, camera, world_bounds);
    render_tile_highlights(backend, selected_tile, hovered_tile);
    render_wildlife(backend, wildlife, zoom_tier, world_bounds);
    render_people(backend, people, zoom_tier, world_bounds, selected_person);
}

void WorldRenderer::render_terrain(IRenderBackend& backend, const WorldGrid& world,
                                   const IsoCamera& camera, const Rectf& world_bounds) {
    const std::int32_t chunks_x{world.chunks_x()};
    const std::int32_t chunks_y{world.chunks_y()};
    const std::int32_t chunk_sz{WorldGrid::CHUNK_SIZE};
    const SemanticZoomTier zoom_tier{camera.zoom_tier()};
    const bool show_grid_lines{zoom_tier == SemanticZoomTier::Micro};
    const bool show_details{zoom_tier != SemanticZoomTier::Macro};

    m_visible_chunks_last_frame = 0u;

    // Iterate chunk diagonals (cx + cy) for clean back-to-front isometric draw order.
    const std::int32_t max_diag{(chunks_x - 1) + (chunks_y - 1)};
    for (std::int32_t diag{0}; diag <= max_diag; ++diag) {
        const std::int32_t cx_min{std::max(0, diag - (chunks_y - 1))};
        const std::int32_t cx_max{std::min(chunks_x - 1, diag)};
        for (std::int32_t cx{cx_min}; cx <= cx_max; ++cx) {
            const std::int32_t cy{diag - cx};
            const std::int32_t start_x{cx * chunk_sz};
            const std::int32_t start_y{cy * chunk_sz};
            const std::int32_t end_x{std::min(start_x + chunk_sz, world.width())};
            const std::int32_t end_y{std::min(start_y + chunk_sz, world.height())};

            const Vec2f top_w{tile_to_world(TileCoord{start_x, start_y})};
            const Vec2f bot_w{tile_to_world(TileCoord{end_x - 1, end_y - 1})};
            const Vec2f left_w{tile_to_world(TileCoord{start_x, end_y - 1})};
            const Vec2f right_w{tile_to_world(TileCoord{end_x - 1, start_y})};

            const Rectf chunk_aabb{
                left_w.x - ISO_HALF_WIDTH,
                top_w.y - ISO_HALF_HEIGHT,
                (right_w.x - left_w.x) + ISO_TILE_WIDTH,
                (bot_w.y - top_w.y) + ISO_TILE_HEIGHT
            };
            if (!rect_intersects(chunk_aabb, world_bounds)) {
                continue;
            }
            ++m_visible_chunks_last_frame;

            if (zoom_tier == SemanticZoomTier::Macro) {
                const std::size_t c_idx{
                    static_cast<std::size_t>(cy) * static_cast<std::size_t>(chunks_x) +
                    static_cast<std::size_t>(cx)};
                const Vec2f center{
                    (left_w.x + right_w.x) * 0.5f,
                    (top_w.y + bot_w.y) * 0.5f
                };
                const float half_w{static_cast<float>(end_x - start_x) * ISO_HALF_WIDTH};
                const float half_h{static_cast<float>(end_y - start_y) * ISO_HALF_HEIGHT};
                backend.draw_filled_diamond(center, half_w, half_h, m_chunk_macro_colors[c_idx]);
                backend.draw_diamond_outline(center, half_w, half_h, 1.5f,
                                             ColorRgba{255u, 255u, 255u, 36u});
                continue;
            }

            for (std::int32_t y{start_y}; y < end_y; ++y) {
                for (std::int32_t x{start_x}; x < end_x; ++x) {
                    const Vec2f center{tile_to_world(TileCoord{x, y})};
                    if (center.x + ISO_HALF_WIDTH < world_bounds.x ||
                        center.x - ISO_HALF_WIDTH > world_bounds.x + world_bounds.w ||
                        center.y + ISO_HALF_HEIGHT < world_bounds.y ||
                        center.y - ISO_HALF_HEIGHT > world_bounds.y + world_bounds.h) {
                        continue;
                    }

                    const std::size_t t_idx{
                        static_cast<std::size_t>(y) * static_cast<std::size_t>(world.width()) +
                        static_cast<std::size_t>(x)};
                    const CachedTileVisual& vis{m_tile_cache[t_idx]};

                    backend.draw_filled_diamond(center, ISO_HALF_WIDTH + 0.35f,
                                                ISO_HALF_HEIGHT + 0.35f, vis.fill);

                    if (show_grid_lines && !vis.is_water) {
                        backend.draw_diamond_outline(center, ISO_HALF_WIDTH, ISO_HALF_HEIGHT, 0.75f,
                                                     ColorRgba{24u, 32u, 24u, 45u});
                    }

                    if (show_details && vis.flora_stage > 0u && !vis.is_water) {
                        const float radius{1.6f + static_cast<float>(vis.flora_stage) * 0.7f};
                        backend.draw_filled_circle(Vec2f{center.x - 2.0f, center.y - 1.0f}, radius,
                                                   ColorRgba{44u, 114u, 46u, 230u});
                        if (vis.flora_stage >= 2u) {
                            backend.draw_filled_circle(Vec2f{center.x + 2.5f, center.y - 2.5f},
                                                       1.3f, ColorRgba{216u, 76u, 76u, 235u});
                        }
                    }

                    if (show_grid_lines && vis.mineral_kind != 0u) {
                        const ColorRgba m_col{
                            color_for_mineral(static_cast<ResourceKind>(vis.mineral_kind))};
                        backend.draw_filled_rect(Rectf{center.x + 3.0f, center.y + 1.0f, 3.0f, 3.0f},
                                                 m_col);
                    }
                }
            }
        }
    }
}

void WorldRenderer::render_tile_highlights(IRenderBackend& backend,
                                           std::optional<TileCoord> selected_tile,
                                           std::optional<TileCoord> hovered_tile) const {
    if (hovered_tile.has_value()) {
        const Vec2f center{tile_to_world(*hovered_tile)};
        backend.draw_diamond_outline(center, ISO_HALF_WIDTH, ISO_HALF_HEIGHT, 1.5f,
                                     ColorRgba{255u, 240u, 160u, 180u});
    }
    if (selected_tile.has_value()) {
        const Vec2f center{tile_to_world(*selected_tile)};
        backend.draw_diamond_outline(center, ISO_HALF_WIDTH, ISO_HALF_HEIGHT, 2.0f,
                                     ColorRgba{96u, 236u, 248u, 230u});
    }
}

void WorldRenderer::render_wildlife(IRenderBackend& backend, const WildlifeStorage& wildlife,
                                    SemanticZoomTier zoom_tier,
                                    const Rectf& world_bounds) const {
    const std::size_t count{wildlife.size()};
    const auto positions{wildlife.positions()};
    const auto kinds{wildlife.kinds()};

    for (std::size_t i{0}; i < count; ++i) {
        const Vec2f center{tile_to_world(positions[i])};
        if (!point_in_rect(center, world_bounds)) {
            continue;
        }

        const bool is_predator{kinds[i] == WildlifeKind::Predator};
        if (zoom_tier == SemanticZoomTier::Macro) {
            const ColorRgba dot{
                is_predator ? ColorRgba{224u, 72u, 64u, 220u} : ColorRgba{228u, 198u, 134u, 200u}};
            backend.draw_filled_circle(center, 8.0f, dot);
            continue;
        }

        if (is_predator) {
            backend.draw_filled_circle(Vec2f{center.x, center.y + 1.5f}, 4.5f,
                                       ColorRgba{0u, 0u, 0u, 75u});
            backend.draw_filled_rect(Rectf{center.x - 4.5f, center.y - 4.0f, 9.0f, 5.5f},
                                     ColorRgba{96u, 98u, 108u, 255u});
            backend.draw_filled_triangle(Vec2f{center.x + 2.0f, center.y - 4.0f},
                                         Vec2f{center.x + 3.5f, center.y - 7.5f},
                                         Vec2f{center.x + 5.5f, center.y - 3.5f},
                                         ColorRgba{76u, 78u, 88u, 255u});
            backend.draw_filled_circle(Vec2f{center.x + 4.5f, center.y - 2.5f}, 1.2f,
                                       ColorRgba{248u, 174u, 52u, 255u});
        } else {
            backend.draw_filled_circle(Vec2f{center.x, center.y + 1.5f}, 4.0f,
                                       ColorRgba{0u, 0u, 0u, 70u});
            backend.draw_filled_rect(Rectf{center.x - 4.0f, center.y - 3.5f, 8.0f, 5.0f},
                                     ColorRgba{198u, 162u, 114u, 255u});
            backend.draw_filled_circle(Vec2f{center.x + 4.0f, center.y - 4.0f}, 2.2f,
                                       ColorRgba{210u, 176u, 128u, 255u});
        }
    }
}

void WorldRenderer::render_people(IRenderBackend& backend, const PersonStorage& people,
                                  SemanticZoomTier zoom_tier, const Rectf& world_bounds,
                                  std::optional<PersonId> selected_person) const {
    const std::size_t count{people.size()};
    const auto ids{people.ids()};
    const auto positions{people.positions()};
    const auto types{people.cognitive_types()};
    const auto actions{people.current_actions()};
    const auto healths{people.health()};
    const auto flags{people.flags()};

    for (std::size_t i{0}; i < count; ++i) {
        const Vec2f center{tile_to_world(positions[i])};
        if (!point_in_rect(center, world_bounds)) {
            continue;
        }

        const bool is_selected{selected_person.has_value() && ids[i] == *selected_person};
        const ColorRgba tunic{tunic_color_for_type(types[i])};

        if (is_selected) {
            backend.draw_diamond_outline(center, ISO_HALF_WIDTH + 1.5f, ISO_HALF_HEIGHT + 1.0f,
                                         2.2f, ColorRgba{84u, 242u, 255u, 255u});
        }

        if (zoom_tier == SemanticZoomTier::Macro) {
            backend.draw_filled_circle(center, 11.0f, tunic);
            backend.draw_circle_outline(center, 11.0f, 2.0f, ColorRgba{245u, 245u, 245u, 220u});
            continue;
        }

        // Ground shadow
        backend.draw_filled_circle(Vec2f{center.x, center.y + 1.5f}, 4.5f,
                                   ColorRgba{0u, 0u, 0u, 90u});

        // GBA/DS-inspired miniature character silhouette
        const Rectf body{center.x - 3.5f, center.y - 7.5f, 7.0f, 8.0f};
        backend.draw_filled_rect(body, tunic);
        backend.draw_rect_outline(body, 1.0f, ColorRgba{26u, 24u, 28u, 230u});

        // Head + hair cap
        const Vec2f head_pos{center.x, center.y - 10.5f};
        backend.draw_filled_circle(head_pos, 3.2f, ColorRgba{236u, 198u, 164u, 255u});
        backend.draw_circle_outline(head_pos, 3.2f, 0.9f, ColorRgba{32u, 28u, 28u, 230u});

        // Action status indicator pip above head
        const ColorRgba badge{badge_color_for_action(actions[i])};
        backend.draw_filled_circle(Vec2f{center.x + 5.0f, center.y - 12.5f}, 2.2f, badge);

        // Inferior Grip / Threat warning highlight
        if (has_flag(flags[i], PersonFlag::InInferiorGrip)) {
            backend.draw_filled_triangle(Vec2f{center.x - 5.5f, center.y - 11.0f},
                                         Vec2f{center.x - 7.5f, center.y - 15.0f},
                                         Vec2f{center.x - 3.5f, center.y - 15.0f},
                                         ColorRgba{248u, 168u, 48u, 255u});
        }

        // Compact overhead health bar when wounded
        if (healths[i] < 0.95f) {
            const float bar_w{12.0f};
            const float bar_x{center.x - bar_w * 0.5f};
            const float bar_y{center.y - 17.5f};
            backend.draw_filled_rect(Rectf{bar_x, bar_y, bar_w, 2.5f}, ColorRgba{24u, 24u, 28u, 210u});
            backend.draw_filled_rect(Rectf{bar_x, bar_y, bar_w * clamp_unit(healths[i]), 2.5f},
                                     ColorRgba{76u, 214u, 92u, 240u});
        }
    }
}

} // namespace sim::client
