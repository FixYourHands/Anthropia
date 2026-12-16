#pragma once

#include "sim_core/core/sim_types.hpp"
#include "sim_core/world/chunk_grid.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace sim {

/// Physical & ecological biome classification per tile.
enum class BiomeType : std::uint8_t {
    Ocean = 0,
    River,
    Grassland,
    Forest,
    Savanna,
    Desert,
    Mountain,
    Tundra,
    Count
};

/// Surface & shallow mineral deposits per tile.
enum class ResourceKind : std::uint8_t {
    None = 0,
    Flint,
    Stone,
    Clay,
    Copper,
    Tin,
    Iron,
    Coal,
    Oil,
    Count
};

/// O(1) aggregate metadata per 32x32 tile chunk for Utility AI, Macro LOD, and rendering.
/// The two revisions only ever increase. A reader (such as a renderer) keeps the last values it
/// saw for each chunk and redraws when they differ, so the sim never needs to know who reads.
struct ChunkSummary {
    float total_flora{0.0f};
    std::uint16_t water_tiles{0u};
    std::uint16_t edible_tiles{0u};
    std::uint16_t settled_tiles{0u};
    std::uint16_t structure_tiles{0u};
    /// Bumped when a biome, mineral, territory owner or structure in or next to the chunk
    /// changes. A biome change at a chunk edge also bumps the neighbouring chunk, whose tiles
    /// draw their skirts and shoreline from it.
    std::uint32_t terrain_revision{0u};
    /// Bumped when a tile's WorldGrid::flora_stage changes, not on every flora change.
    std::uint32_t flora_revision{0u};
};

/// First step of a detour found by WorldGrid::step_toward_with_detour.
struct DetourStep {
    TileCoord next{};
    /// Steps along the found path, the first one included.
    std::int32_t path_length{0};
    /// True if the path ends at the target, false if it ends at the reachable tile nearest it.
    bool reaches_target{false};
};

/// Hybrid Flat-SoA terrain & ecology grid paired with 32x32 ChunkSummary caches.
/// Flat SoA arrays keep tile ecology updates cache-contiguous, while ChunkSummary caches
/// allow Utility AI and Macro LOD to inspect 32x32 regions in O(1) without full tile scans.
class WorldGrid final {
public:
    static constexpr std::int32_t CHUNK_SIZE{ChunkGrid::CHUNK_SIZE};
    static constexpr std::int32_t DEFAULT_WIDTH{256};
    static constexpr std::int32_t DEFAULT_HEIGHT{256};
    static constexpr float FLORA_REGROWTH_PER_HOUR{0.015f};
    static constexpr float MIN_HARVESTABLE_FLORA{0.05f};
    static constexpr float FLORA_STAGE_2_MIN{0.30f};
    static constexpr float FLORA_STAGE_3_MIN{0.65f};
    /// Half-width of the square window step_toward_with_detour searches.
    static constexpr std::int32_t DETOUR_RADIUS{16};

    /// Coarse flora level: 0 (below MIN_HARVESTABLE_FLORA, not edible) to 3 (lush). Crossing a
    /// stage bumps ChunkSummary::flora_revision.
    [[nodiscard]] static constexpr std::uint8_t flora_stage(float flora) noexcept {
        if (flora >= FLORA_STAGE_3_MIN) {
            return 3u;
        }
        if (flora >= FLORA_STAGE_2_MIN) {
            return 2u;
        }
        return flora >= MIN_HARVESTABLE_FLORA ? 1u : 0u;
    }

    explicit WorldGrid(std::int32_t width = DEFAULT_WIDTH,
                       std::int32_t height = DEFAULT_HEIGHT,
                       bool wrap_x = false);

    /// Populates terrain, climate, biomes, flora, and mineral deposits deterministically.
    void generate_procedural(std::uint64_t seed);

    /// Advances logistic flora regrowth across all tiles by delta_hours.
    void advance_ecology(float delta_hours) noexcept;

    /// Normalizes a tile coordinate (wrapping X if wrap_x is enabled), or returns nullopt if
    /// out of bounds on a non-wrapping axis.
    [[nodiscard]] std::optional<TileCoord> normalize_coord(TileCoord pos) const noexcept;

    [[nodiscard]] bool in_bounds(TileCoord pos) const noexcept {
        return normalize_coord(pos).has_value();
    }

    [[nodiscard]] ChunkCoord tile_to_chunk(TileCoord pos) const noexcept;

    // --- Tile Accessors ---
    [[nodiscard]] BiomeType biome(TileCoord pos) const noexcept;
    [[nodiscard]] ResourceKind mineral(TileCoord pos) const noexcept;
    [[nodiscard]] float elevation(TileCoord pos) const noexcept;
    [[nodiscard]] float moisture(TileCoord pos) const noexcept;
    [[nodiscard]] float temperature(TileCoord pos) const noexcept;
    [[nodiscard]] float fertility(TileCoord pos) const noexcept;
    [[nodiscard]] float flora(TileCoord pos) const noexcept;
    [[nodiscard]] float flora_max(TileCoord pos) const noexcept;
    [[nodiscard]] SettlementId settlement_owner(TileCoord pos) const noexcept;
    [[nodiscard]] StructureKind tile_structure(TileCoord pos) const noexcept;

    [[nodiscard]] bool is_water(TileCoord pos) const noexcept;
    [[nodiscard]] bool is_walkable(TileCoord pos) const noexcept;
    [[nodiscard]] bool has_adjacent_water(TileCoord pos) const noexcept;

    /// Returns the shortest signed delta (dx, dy) from -> to, respecting cylindrical wrap_x.
    [[nodiscard]] TileCoord shortest_delta(TileCoord from, TileCoord to) const noexcept;
    [[nodiscard]] std::int32_t chebyshev_distance(TileCoord a, TileCoord b) const noexcept;

    /// Returns a walkable 1-tile step toward target, or nullopt if at target or blocked.
    [[nodiscard]] std::optional<TileCoord> step_toward(TileCoord from, TileCoord to) const noexcept;

    /// Breadth-first search over the walkable tiles within DETOUR_RADIUS of `from` (8-connected,
    /// fixed neighbour order, no heap). Returns the first step of the shortest path to `to`, or,
    /// if `to` is out of the window or unreachable, to the reachable tile nearest `to` (fewest
    /// steps on ties). Returns nullopt if no reachable tile is nearer `to` than `from` is.
    [[nodiscard]] std::optional<DetourStep> step_toward_with_detour(TileCoord from,
                                                                    TileCoord to) const noexcept;

    /// Returns a walkable 1-tile step away from threat: straight away, else 45 then 90 degrees
    /// to either side, never one that brings the threat closer (Chebyshev). The order is the
    /// same relative to every flight direction. Returns nullopt if no such step is open.
    [[nodiscard]] std::optional<TileCoord> step_away(TileCoord from,
                                                       TileCoord threat) const noexcept;

    // --- Tile & Ecology Mutators ---
    bool set_biome(TileCoord pos, BiomeType new_biome) noexcept;
    bool set_mineral(TileCoord pos, ResourceKind new_mineral) noexcept;

    /// Harvests up to requested_amount of wild flora from pos and returns the actual yield.
    [[nodiscard]] float harvest_flora(TileCoord pos, float requested_amount) noexcept;

    /// Sets the Tier 2 settlement owner for a tile and refreshes chunk summary counters and the
    /// owner's tile index. Returns false for an out-of-bounds tile, or for an owner older than
    /// the generation that holds its slot in the index (a stale handle).
    bool set_settlement_owner(TileCoord pos, SettlementId owner);

    /// Sets the structure kind on a tile and refreshes chunk summary counters.
    bool set_tile_structure(TileCoord pos, StructureKind structure) noexcept;

    /// Claims unowned walkable tiles within radius of center for owner. Visits only the disc's
    /// (2r+1)^2 bounding square, never the whole world (audit P2-5).
    void claim_territory_disc(TileCoord center, std::int32_t radius, SettlementId owner);

    /// Releases all territory tiles and clears structures owned by owner. Visits only the tiles
    /// owner holds.
    void clear_settlement_territory(SettlementId owner) noexcept;

    /// Releases owner's tiles farther than radius from center (squared Euclidean distance, the
    /// metric claim_territory_disc uses; seam-aware), so a shrinking settlement gives up its
    /// outer ring. Tiles holding a structure stay owned. Visits only the tiles owner holds.
    void release_territory_beyond(TileCoord center, std::int32_t radius,
                                  SettlementId owner) noexcept;

    /// Flat indices of the tiles owner holds, in no particular order. Empty for an owner that
    /// holds none or is not the generation the index has for its slot.
    [[nodiscard]] std::span<const std::uint32_t> territory_tiles(SettlementId owner) const noexcept;

    /// Tiles visited by territory claims, releases and clears since construction. Lets tests
    /// bound the cost of a territory change; not simulation state.
    [[nodiscard]] std::uint64_t territory_tile_visits() const noexcept {
        return m_territory_tile_visits;
    }

    /// Reduces soil fertility on pos (e.g., intensive farming without crop rotation).
    bool degrade_fertility(TileCoord pos, float amount) noexcept;

    // --- Spatial & Chunk Queries ---
    [[nodiscard]] const ChunkSummary& chunk_summary(ChunkCoord chunk) const noexcept;
    [[nodiscard]] bool has_water_in_chunk_radius(TileCoord center,
                                                 std::int32_t chunk_radius) const noexcept;
    [[nodiscard]] bool has_flora_in_chunk_radius(TileCoord center,
                                                 std::int32_t chunk_radius) const noexcept;

    [[nodiscard]] std::optional<TileCoord> find_nearest_water(
        TileCoord origin, std::int32_t radius) const noexcept;
    [[nodiscard]] std::optional<TileCoord> find_nearest_flora(
        TileCoord origin, std::int32_t radius,
        float min_flora = MIN_HARVESTABLE_FLORA) const noexcept;
    [[nodiscard]] bool is_territory_clear(TileCoord center, std::int32_t radius) const noexcept;
    [[nodiscard]] std::optional<TileCoord> find_nearest_mineral(TileCoord origin,
                                                                std::int32_t radius,
                                                                ResourceKind kind) const noexcept;
    [[nodiscard]] std::optional<TileCoord> find_nearest_forest_flora(
        TileCoord origin, std::int32_t radius,
        float min_flora = MIN_HARVESTABLE_FLORA) const noexcept;
    [[nodiscard]] std::optional<TileCoord> find_nearest_clay_source(
        TileCoord origin, std::int32_t radius) const noexcept;

    /// Returns the tile within Chebyshev `radius` of `origin` that satisfies `pred`, nearest by
    /// squared Euclidean distance; ties go to the smallest dy, then the smallest dx. Searches
    /// ring by ring outward and stops once no farther ring can hold a nearer or tying tile, so
    /// an adjacent hit costs at most 9 predicate calls. `pred` takes a normalized TileCoord.
    template <typename Pred>
    [[nodiscard]] std::optional<TileCoord> find_nearest_tile(TileCoord origin, std::int32_t radius,
                                                             Pred&& pred) const noexcept;

    // --- Dimensions & Contiguous Read-Only Spans ---
    [[nodiscard]] std::int32_t width() const noexcept { return m_width; }
    [[nodiscard]] std::int32_t height() const noexcept { return m_height; }
    [[nodiscard]] std::int32_t chunks_x() const noexcept { return m_chunks_x; }
    [[nodiscard]] std::int32_t chunks_y() const noexcept { return m_chunks_y; }
    [[nodiscard]] bool wrap_x() const noexcept { return m_wrap_x; }
    [[nodiscard]] std::size_t tile_count() const noexcept { return m_biomes.size(); }

    [[nodiscard]] std::span<const BiomeType> biomes() const noexcept { return m_biomes; }
    [[nodiscard]] std::span<const ResourceKind> minerals() const noexcept { return m_minerals; }
    [[nodiscard]] std::span<const float> elevations() const noexcept { return m_elevation; }
    [[nodiscard]] std::span<const float> moistures() const noexcept { return m_moisture; }
    [[nodiscard]] std::span<const float> temperatures() const noexcept { return m_temperature; }
    [[nodiscard]] std::span<const float> fertilities() const noexcept { return m_fertility; }
    [[nodiscard]] std::span<const float> floras() const noexcept { return m_flora; }
    [[nodiscard]] std::span<const SettlementId> settlement_owners() const noexcept {
        return m_settlement_owners;
    }
    [[nodiscard]] std::span<const StructureKind> tile_structures() const noexcept {
        return m_tile_structures;
    }
    [[nodiscard]] std::span<const ChunkSummary> chunk_summaries() const noexcept {
        return m_chunk_summaries;
    }

private:
    template <typename Pred>
    [[nodiscard]] bool any_chunk_in_radius(TileCoord center, std::int32_t chunk_radius,
                                           Pred&& pred) const noexcept;
    /// True if `pred` holds for the summary of any chunk overlapping the tile square of
    /// Chebyshev `radius` around `origin`.
    template <typename Pred>
    [[nodiscard]] bool any_chunk_in_tile_window(TileCoord origin, std::int32_t radius,
                                                Pred&& pred) const noexcept;
    [[nodiscard]] ChunkSummary& summary_of(TileCoord norm) noexcept;
    /// Bumps terrain_revision of the chunk holding `norm`, and of each other chunk holding one of
    /// its four edge neighbours.
    void bump_terrain_revision_with_neighbors(TileCoord norm) noexcept;

    [[nodiscard]] std::size_t flat_tile_index(TileCoord norm) const noexcept;
    [[nodiscard]] std::size_t flat_chunk_index(ChunkCoord chunk) const noexcept;
    [[nodiscard]] bool is_valid_chunk(ChunkCoord chunk) const noexcept;
    void recompute_all_chunk_summaries() noexcept;
    void recompute_chunk_summary(ChunkCoord chunk) noexcept;

    /// The tiles one settlement owns. Kept exactly equal to the tiles whose m_settlement_owners
    /// entry is `owner`, so territory changes never scan the world (audit P2-5).
    struct TerritoryList {
        SettlementId owner{};
        std::vector<std::uint32_t> tiles{};
    };
    /// The list for owner, or nullptr if owner is older than the generation in its slot. A newer
    /// owner takes the slot over, and the dead generation's tiles are released first.
    [[nodiscard]] TerritoryList* territory_list_for(SettlementId owner);
    [[nodiscard]] bool has_territory_list(SettlementId owner) const noexcept;
    [[nodiscard]] const TerritoryList* find_territory_list(SettlementId owner) const noexcept;
    [[nodiscard]] TerritoryList* find_territory_list(SettlementId owner) noexcept;
    /// Releases every tile in list and clears their structures, then empties it.
    void release_all_territory(TerritoryList& list) noexcept;
    /// Unowns one tile and updates its chunk summary. Does not touch any TerritoryList.
    void unown_tile(std::uint32_t tile, bool clear_structure) noexcept;
    [[nodiscard]] TileCoord tile_coord_of(std::uint32_t tile) const noexcept;

    std::int32_t m_width{DEFAULT_WIDTH};
    std::int32_t m_height{DEFAULT_HEIGHT};
    std::int32_t m_chunks_x{DEFAULT_WIDTH / CHUNK_SIZE};
    std::int32_t m_chunks_y{DEFAULT_HEIGHT / CHUNK_SIZE};
    bool m_wrap_x{false};

    // Flat SoA tile columns
    std::vector<BiomeType> m_biomes{};
    std::vector<ResourceKind> m_minerals{};
    std::vector<float> m_elevation{};
    std::vector<float> m_moisture{};
    std::vector<float> m_temperature{};
    std::vector<float> m_fertility{};
    std::vector<float> m_flora{};
    std::vector<float> m_flora_max{};
    std::vector<SettlementId> m_settlement_owners{};
    std::vector<StructureKind> m_tile_structures{};

    // Per-32x32-chunk cached summaries
    std::vector<ChunkSummary> m_chunk_summaries{};

    // Owned tiles per settlement, indexed by SettlementId::index
    std::vector<TerritoryList> m_territories{};
    std::uint64_t m_territory_tile_visits{0u};
};

template <typename Pred>
std::optional<TileCoord> WorldGrid::find_nearest_tile(TileCoord origin, std::int32_t radius,
                                                      Pred&& pred) const noexcept {
    std::optional<TileCoord> best{};
    std::int64_t best_dist_sq{0};
    std::int32_t best_dx{0};
    std::int32_t best_dy{0};
    const auto visit{[&](std::int32_t dx, std::int32_t dy) noexcept {
        const auto norm{normalize_coord(TileCoord{origin.x + dx, origin.y + dy})};
        if (!norm.has_value() || !pred(*norm)) {
            return;
        }
        const std::int64_t dist_sq{(static_cast<std::int64_t>(dx) * dx) +
                                   (static_cast<std::int64_t>(dy) * dy)};
        const bool nearer{!best.has_value() || dist_sq < best_dist_sq ||
                          (dist_sq == best_dist_sq &&
                           (dy < best_dy || (dy == best_dy && dx < best_dx)))};
        if (nearer) {
            best = *norm;
            best_dist_sq = dist_sq;
            best_dx = dx;
            best_dy = dy;
        }
    }};

    for (std::int32_t ring{0}; ring <= radius; ++ring) {
        // Every tile of this ring is at least ring^2 away.
        if (best.has_value() && static_cast<std::int64_t>(ring) * ring > best_dist_sq) {
            break;
        }
        if (ring == 0) {
            visit(0, 0);
            continue;
        }
        for (std::int32_t dx{-ring}; dx <= ring; ++dx) {
            visit(dx, -ring);
            visit(dx, ring);
        }
        for (std::int32_t dy{-ring + 1}; dy < ring; ++dy) {
            visit(-ring, dy);
            visit(ring, dy);
        }
    }
    return best;
}

/// Returns human-readable name for BiomeType.
[[nodiscard]] constexpr std::string_view biome_name(BiomeType biome) noexcept {
    switch (biome) {
    case BiomeType::Ocean:
        return "Ocean";
    case BiomeType::River:
        return "River";
    case BiomeType::Grassland:
        return "Grassland";
    case BiomeType::Forest:
        return "Forest";
    case BiomeType::Savanna:
        return "Savanna";
    case BiomeType::Desert:
        return "Desert";
    case BiomeType::Mountain:
        return "Mountain";
    case BiomeType::Tundra:
        return "Tundra";
    case BiomeType::Count:
        break;
    }
    return "Unknown";
}

} // namespace sim
