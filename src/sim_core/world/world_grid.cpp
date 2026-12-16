#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>

namespace sim {

namespace {

[[nodiscard]] std::int32_t positive_mod(std::int32_t value, std::int32_t divisor) noexcept {
    const std::int32_t rem{value % divisor};
    return rem < 0 ? rem + divisor : rem;
}

[[nodiscard]] std::uint64_t hash_2d(std::int32_t x, std::int32_t y, std::uint64_t seed) noexcept {
    std::uint64_t h{seed ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) *
                            0x9E3779B185EBCA87ull)};
    h ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(y)) * 0xC2B2AE3D27D4EB4Full;
    h ^= h >> 33u;
    h *= 0xFF51AFD7ED558CCDull;
    h ^= h >> 33u;
    h *= 0xC4CEB9FE1A85EC53ull;
    h ^= h >> 33u;
    return h;
}

[[nodiscard]] float hash_unit(std::int32_t x, std::int32_t y, std::uint64_t seed) noexcept {
    const std::uint64_t bits{hash_2d(x, y, seed) >> 40u};
    return static_cast<float>(bits) / static_cast<float>(1ull << 24u);
}

[[nodiscard]] float smoothstep(float t) noexcept {
    return t * t * (3.0f - (2.0f * t));
}

[[nodiscard]] float lerp(float a, float b, float t) noexcept {
    return a + (t * (b - a));
}

[[nodiscard]] float value_noise_2d(float fx, float fy, std::uint64_t seed,
                                   std::int32_t period_x) noexcept {
    const std::int32_t ix{static_cast<std::int32_t>(std::floor(fx))};
    const std::int32_t iy{static_cast<std::int32_t>(std::floor(fy))};
    const float tx{smoothstep(fx - static_cast<float>(ix))};
    const float ty{smoothstep(fy - static_cast<float>(iy))};

    const std::int32_t x0{period_x > 0 ? positive_mod(ix, period_x) : ix};
    const std::int32_t x1{period_x > 0 ? positive_mod(ix + 1, period_x) : (ix + 1)};

    const float c00{hash_unit(x0, iy, seed)};
    const float c10{hash_unit(x1, iy, seed)};
    const float c01{hash_unit(x0, iy + 1, seed)};
    const float c11{hash_unit(x1, iy + 1, seed)};

    return lerp(lerp(c00, c10, tx), lerp(c01, c11, tx), ty);
}

[[nodiscard]] float fbm_2d(float x, float y, std::uint64_t seed, std::int32_t base_period_x) {
    float sum{0.0f};
    float amp{0.55f};
    float freq{1.0f};
    float norm{0.0f};
    for (int oct{0}; oct < 4; ++oct) {
        const std::int32_t period{base_period_x > 0
                                      ? (base_period_x * static_cast<std::int32_t>(freq))
                                      : 0};
        sum += amp * value_noise_2d(x * freq, y * freq, seed + static_cast<std::uint64_t>(oct),
                                    period);
        norm += amp;
        amp *= 0.5f;
        freq *= 2.0f;
    }
    return clamp_unit(sum / norm);
}

[[nodiscard]] BiomeType classify_biome(float elev, float moist, float temp) noexcept {
    if (elev < 0.28f) {
        return BiomeType::Ocean;
    }
    if (elev > 0.78f) {
        return BiomeType::Mountain;
    }
    if (temp < 0.25f) {
        return BiomeType::Tundra;
    }
    if (moist < 0.28f) {
        return BiomeType::Desert;
    }
    if (moist > 0.62f && temp > 0.35f) {
        return BiomeType::Forest;
    }
    if (temp > 0.68f && moist < 0.48f) {
        return BiomeType::Savanna;
    }
    return BiomeType::Grassland;
}

[[nodiscard]] float biome_base_fertility(BiomeType biome) noexcept {
    switch (biome) {
    case BiomeType::Grassland:
        return 0.75f;
    case BiomeType::Forest:
        return 0.85f;
    case BiomeType::Savanna:
        return 0.55f;
    case BiomeType::River:
        return 0.95f;
    case BiomeType::Tundra:
        return 0.25f;
    case BiomeType::Desert:
        return 0.12f;
    case BiomeType::Mountain:
        return 0.15f;
    case BiomeType::Ocean:
    case BiomeType::Count:
        return 0.0f;
    }
    return 0.0f;
}

[[nodiscard]] ResourceKind roll_mineral(BiomeType biome, std::uint64_t h) noexcept {
    const std::uint64_t roll{h % 1000u};
    if (biome == BiomeType::Mountain) {
        if (roll < 25u) {
            return ResourceKind::Iron;
        }
        if (roll < 45u) {
            return ResourceKind::Copper;
        }
        if (roll < 60u) {
            return ResourceKind::Tin;
        }
        if (roll < 90u) {
            return ResourceKind::Stone;
        }
        if (roll < 110u) {
            return ResourceKind::Coal;
        }
    } else if (biome == BiomeType::River && roll < 30u) {
        return ResourceKind::Clay;
    } else if (biome != BiomeType::Ocean && roll < 12u) {
        return ResourceKind::Flint;
    }
    return ResourceKind::None;
}

} // namespace

WorldGrid::WorldGrid(std::int32_t width, std::int32_t height, bool wrap_x)
    : m_width{grid_width_tiles(width, wrap_x)},
      m_height{std::max(CHUNK_SIZE, height)},
      m_chunks_x{(m_width + CHUNK_SIZE - 1) / CHUNK_SIZE},
      m_chunks_y{(m_height + CHUNK_SIZE - 1) / CHUNK_SIZE},
      m_wrap_x{wrap_x} {
    const std::size_t total_tiles{static_cast<std::size_t>(m_width) *
                                  static_cast<std::size_t>(m_height)};
    const std::size_t total_chunks{static_cast<std::size_t>(m_chunks_x) *
                                   static_cast<std::size_t>(m_chunks_y)};

    m_biomes.assign(total_tiles, BiomeType::Grassland);
    m_minerals.assign(total_tiles, ResourceKind::None);
    m_elevation.assign(total_tiles, 0.5f);
    m_moisture.assign(total_tiles, 0.5f);
    m_temperature.assign(total_tiles, 0.5f);
    m_fertility.assign(total_tiles, 0.5f);
    m_flora.assign(total_tiles, 0.4f);
    m_flora_max.assign(total_tiles, 0.4f);
    m_settlement_owners.assign(total_tiles, SettlementId{});
    m_tile_structures.assign(total_tiles, StructureKind::None);
    m_chunk_summaries.assign(total_chunks, ChunkSummary{});
    recompute_all_chunk_summaries();
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
void WorldGrid::generate_procedural(std::uint64_t seed) {
    std::mt19937_64 rng{seed};
    const std::uint64_t elev_seed{rng()};
    const std::uint64_t moist_seed{rng()};
    const std::uint64_t temp_seed{rng()};
    const std::uint64_t min_seed{rng()};

    constexpr float NOISE_SCALE{0.025f};
    const std::int32_t period_x{
        m_wrap_x ? std::max(1, static_cast<std::int32_t>(std::round(
                                   static_cast<float>(m_width) * NOISE_SCALE)))
                 : 0};
    // The noise period is a whole number of lattice cells, so on a wrapping world x is sampled
    // at period_x / width per tile: x == width lands exactly on period_x and the seam matches.
    // Sampling at NOISE_SCALE left a cliff where x wrapped (audit P2-1).
    const float scale_x{m_wrap_x ? static_cast<float>(period_x) / static_cast<float>(m_width)
                                 : NOISE_SCALE};

    for (std::int32_t y{0}; y < m_height; ++y) {
        const float lat_norm{static_cast<float>(y) / static_cast<float>(std::max(1, m_height - 1))};
        // Equator warmest at mid-map, cooler toward north/south edges.
        const float lat_temp{1.0f - std::abs((lat_norm * 2.0f) - 1.0f)};

        for (std::int32_t x{0}; x < m_width; ++x) {
            const float nx{static_cast<float>(x) * scale_x};
            const float ny{static_cast<float>(y) * NOISE_SCALE};
            const float elev{fbm_2d(nx, ny, elev_seed, period_x)};
            const float moist{fbm_2d(nx, ny, moist_seed, period_x)};
            const float temp_noise{fbm_2d(nx, ny, temp_seed, period_x)};
            const float temp{clamp_unit((0.65f * lat_temp) + (0.35f * temp_noise) -
                                        (0.25f * std::max(0.0f, elev - 0.5f)))};

            BiomeType b{classify_biome(elev, moist, temp)};
            // Carve freshwater rivers along moist mid-elevation channels.
            if (b != BiomeType::Ocean && b != BiomeType::Mountain && moist > 0.72f &&
                elev >= 0.28f && elev < 0.42f) {
                b = BiomeType::River;
            }

            const float fert{biome_base_fertility(b)};
            const float max_flora{b == BiomeType::Ocean || b == BiomeType::River ? 0.0f : fert};

            const std::size_t idx{flat_tile_index(TileCoord{x, y})};
            m_elevation[idx] = elev;
            m_moisture[idx] = moist;
            m_temperature[idx] = temp;
            m_biomes[idx] = b;
            m_fertility[idx] = fert;
            m_flora_max[idx] = max_flora;
            m_flora[idx] = max_flora * 0.85f;
            m_minerals[idx] = roll_mineral(b, hash_2d(x, y, min_seed));
            m_settlement_owners[idx] = SettlementId{};
            m_tile_structures[idx] = StructureKind::None;
        }
    }

    // Every owner was reset above, so no settlement holds any tile.
    m_territories.clear();
    recompute_all_chunk_summaries();
    for (ChunkSummary& summary : m_chunk_summaries) {
        ++summary.terrain_revision;
        ++summary.flora_revision;
    }
}

void WorldGrid::advance_ecology(float delta_hours) noexcept {
    if (delta_hours <= 0.0f) {
        return;
    }

    for (std::int32_t y{0}; y < m_height; ++y) {
        const std::size_t row{static_cast<std::size_t>(y) * static_cast<std::size_t>(m_width)};
        for (std::int32_t x{0}; x < m_width; ++x) {
            const std::size_t i{row + static_cast<std::size_t>(x)};
            const float cap{m_flora_max[i]};
            const float cur{m_flora[i]};
            if (cap <= 0.0f || cur >= cap) {
                continue;
            }
            // Logistic-style regrowth: recovers slower when nearly stripped bare.
            const float base{std::max(0.05f, cur / cap)};
            const float growth{FLORA_REGROWTH_PER_HOUR * delta_hours * m_fertility[i] * base *
                               (1.0f - (cur / cap))};
            const float next{std::min(cap, cur + growth)};
            m_flora[i] = next;
            if (flora_stage(next) != flora_stage(cur)) {
                ++summary_of(TileCoord{x, y}).flora_revision;
            }
        }
    }

    recompute_all_chunk_summaries();
}

std::optional<TileCoord> WorldGrid::normalize_coord(TileCoord pos) const noexcept {
    if (pos.y < 0 || pos.y >= m_height) {
        return std::nullopt;
    }
    if (m_wrap_x) {
        return TileCoord{positive_mod(pos.x, m_width), pos.y};
    }
    if (pos.x < 0 || pos.x >= m_width) {
        return std::nullopt;
    }
    return pos;
}

ChunkCoord WorldGrid::tile_to_chunk(TileCoord pos) const noexcept {
    const std::int32_t tx{m_wrap_x ? positive_mod(pos.x, m_width)
                                   : std::clamp(pos.x, 0, m_width - 1)};
    const std::int32_t ty{std::clamp(pos.y, 0, m_height - 1)};
    return ChunkCoord{tx / CHUNK_SIZE, ty / CHUNK_SIZE};
}

BiomeType WorldGrid::biome(TileCoord pos) const noexcept {
    const auto norm{normalize_coord(pos)};
    return norm.has_value() ? m_biomes[flat_tile_index(*norm)] : BiomeType::Ocean;
}

ResourceKind WorldGrid::mineral(TileCoord pos) const noexcept {
    const auto norm{normalize_coord(pos)};
    return norm.has_value() ? m_minerals[flat_tile_index(*norm)] : ResourceKind::None;
}

float WorldGrid::elevation(TileCoord pos) const noexcept {
    const auto norm{normalize_coord(pos)};
    return norm.has_value() ? m_elevation[flat_tile_index(*norm)] : 0.0f;
}

float WorldGrid::moisture(TileCoord pos) const noexcept {
    const auto norm{normalize_coord(pos)};
    return norm.has_value() ? m_moisture[flat_tile_index(*norm)] : 0.0f;
}

float WorldGrid::temperature(TileCoord pos) const noexcept {
    const auto norm{normalize_coord(pos)};
    return norm.has_value() ? m_temperature[flat_tile_index(*norm)] : 0.0f;
}

float WorldGrid::fertility(TileCoord pos) const noexcept {
    const auto norm{normalize_coord(pos)};
    return norm.has_value() ? m_fertility[flat_tile_index(*norm)] : 0.0f;
}

float WorldGrid::flora(TileCoord pos) const noexcept {
    const auto norm{normalize_coord(pos)};
    return norm.has_value() ? m_flora[flat_tile_index(*norm)] : 0.0f;
}

float WorldGrid::flora_max(TileCoord pos) const noexcept {
    const auto norm{normalize_coord(pos)};
    return norm.has_value() ? m_flora_max[flat_tile_index(*norm)] : 0.0f;
}

SettlementId WorldGrid::settlement_owner(TileCoord pos) const noexcept {
    const auto norm{normalize_coord(pos)};
    return norm.has_value() ? m_settlement_owners[flat_tile_index(*norm)] : SettlementId{};
}

StructureKind WorldGrid::tile_structure(TileCoord pos) const noexcept {
    const auto norm{normalize_coord(pos)};
    return norm.has_value() ? m_tile_structures[flat_tile_index(*norm)] : StructureKind::None;
}

bool WorldGrid::is_water(TileCoord pos) const noexcept {
    const BiomeType b{biome(pos)};
    return b == BiomeType::Ocean || b == BiomeType::River;
}

bool WorldGrid::is_walkable(TileCoord pos) const noexcept {
    const auto norm{normalize_coord(pos)};
    if (!norm.has_value()) {
        return false;
    }
    return m_biomes[flat_tile_index(*norm)] != BiomeType::Ocean;
}

bool WorldGrid::has_adjacent_water(TileCoord pos) const noexcept {
    for (std::int32_t dy{-1}; dy <= 1; ++dy) {
        for (std::int32_t dx{-1}; dx <= 1; ++dx) {
            if (is_water(TileCoord{pos.x + dx, pos.y + dy})) {
                return true;
            }
        }
    }
    return false;
}

TileCoord WorldGrid::shortest_delta(TileCoord from, TileCoord to) const noexcept {
    std::int32_t dx{to.x - from.x};
    if (m_wrap_x && m_width > 0) {
        dx = positive_mod(to.x, m_width) - positive_mod(from.x, m_width);
        const std::int32_t half{m_width / 2};
        if (dx > half) {
            dx -= m_width;
        } else if (dx < -half) {
            dx += m_width;
        }
    }
    return TileCoord{dx, to.y - from.y};
}

std::int32_t WorldGrid::chebyshev_distance(TileCoord a, TileCoord b) const noexcept {
    const TileCoord d{shortest_delta(a, b)};
    return std::max(std::abs(d.x), std::abs(d.y));
}

std::optional<TileCoord> WorldGrid::step_toward(TileCoord from, TileCoord to) const noexcept {
    const TileCoord d{shortest_delta(from, to)};
    if (d.x == 0 && d.y == 0) {
        return std::nullopt;
    }

    const std::int32_t sx{d.x > 0 ? 1 : (d.x < 0 ? -1 : 0)};
    const std::int32_t sy{d.y > 0 ? 1 : (d.y < 0 ? -1 : 0)};
    const bool x_dominant{std::abs(d.x) >= std::abs(d.y)};
    const std::array<TileCoord, 3> candidates{
        TileCoord{sx, sy},
        x_dominant ? TileCoord{sx, 0} : TileCoord{0, sy},
        x_dominant ? TileCoord{0, sy} : TileCoord{sx, 0},
    };

    for (const TileCoord step : candidates) {
        if (step.x == 0 && step.y == 0) {
            continue;
        }
        const auto norm{normalize_coord(TileCoord{from.x + step.x, from.y + step.y})};
        if (norm.has_value() && is_walkable(*norm)) {
            return norm;
        }
    }
    return std::nullopt;
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
std::optional<DetourStep> WorldGrid::step_toward_with_detour(TileCoord from,
                                                             TileCoord to) const noexcept {
    constexpr std::int32_t R{DETOUR_RADIUS};
    constexpr std::int32_t SIDE{(2 * R) + 1};
    constexpr std::size_t CELLS{static_cast<std::size_t>(SIDE * SIDE)};
    constexpr std::uint16_t UNSEEN{0xFFFFu};
    constexpr std::uint16_t BLOCKED{0xFFFEu};
    constexpr std::array<TileCoord, 8> NEIGHBOURS{
        TileCoord{1, 0}, TileCoord{-1, 0}, TileCoord{0, 1},  TileCoord{0, -1},
        TileCoord{1, 1}, TileCoord{-1, 1}, TileCoord{1, -1}, TileCoord{-1, -1},
    };
    static_assert(CELLS < BLOCKED, "detour window must fit 16-bit cell indices");

    const auto origin{normalize_coord(from)};
    if (!origin.has_value()) {
        return std::nullopt;
    }
    const TileCoord goal{shortest_delta(*origin, to)};
    const auto goal_dist{[goal](std::int32_t x, std::int32_t y) {
        return std::max(std::abs(goal.x - x), std::abs(goal.y - y));
    }};
    const auto cell_of{[](std::int32_t x, std::int32_t y) {
        return static_cast<std::uint16_t>(((y + R) * SIDE) + (x + R));
    }};

    std::array<std::uint16_t, CELLS> parent{};
    std::array<std::uint16_t, CELLS> queue{};
    parent.fill(UNSEEN);
    const std::uint16_t start{cell_of(0, 0)};
    parent[start] = start;
    queue[0] = start;
    std::size_t head{0u};
    std::size_t tail{1u};
    std::uint16_t best{start};
    std::int32_t best_dist{goal_dist(0, 0)};

    while (head < tail && best_dist > 0) {
        const std::uint16_t cell{queue[head++]};
        const std::int32_t cx{(static_cast<std::int32_t>(cell) % SIDE) - R};
        const std::int32_t cy{(static_cast<std::int32_t>(cell) / SIDE) - R};
        for (const TileCoord step : NEIGHBOURS) {
            const std::int32_t nx{cx + step.x};
            const std::int32_t ny{cy + step.y};
            if (std::abs(nx) > R || std::abs(ny) > R) {
                continue;
            }
            const std::uint16_t n{cell_of(nx, ny)};
            if (parent[n] != UNSEEN) {
                continue;
            }
            if (!is_walkable(TileCoord{origin->x + nx, origin->y + ny})) {
                parent[n] = BLOCKED;
                continue;
            }
            parent[n] = cell;
            queue[tail++] = n;
            if (const std::int32_t d{goal_dist(nx, ny)}; d < best_dist) {
                best_dist = d;
                best = n;
                if (d == 0) {
                    break;
                }
            }
        }
    }

    if (best == start) {
        return std::nullopt;
    }
    std::int32_t length{1};
    std::uint16_t first{best};
    while (parent[first] != start) {
        first = parent[first];
        ++length;
    }
    const std::int32_t fx{(static_cast<std::int32_t>(first) % SIDE) - R};
    const std::int32_t fy{(static_cast<std::int32_t>(first) / SIDE) - R};
    const auto next{normalize_coord(TileCoord{origin->x + fx, origin->y + fy})};
    if (!next.has_value()) {
        return std::nullopt;
    }
    return DetourStep{*next, length, best_dist == 0};
}

std::optional<TileCoord> WorldGrid::step_away(TileCoord from, TileCoord threat) const noexcept {
    // The 8 neighbours in rotational order. Candidates are taken at fixed turns from the flight
    // direction, so every threat direction gets the same treatment (audit B24: the old fixed
    // fallback list had {1,-1} but not {-1,1} and could step onto the threat).
    static constexpr std::array<TileCoord, 8> RING{
        TileCoord{1, 0},  TileCoord{1, 1},   TileCoord{0, 1},  TileCoord{-1, 1},
        TileCoord{-1, 0}, TileCoord{-1, -1}, TileCoord{0, -1}, TileCoord{1, -1},
    };
    // Straight away, then 45 degrees either side, then 90 degrees either side.
    static constexpr std::array<std::size_t, 5> TURNS{0u, 1u, 7u, 2u, 6u};

    const TileCoord away{shortest_delta(threat, from)};
    const TileCoord dir{away.x > 0 ? 1 : (away.x < 0 ? -1 : 0),
                        away.y > 0 ? 1 : (away.y < 0 ? -1 : 0)};
    const auto walkable_step{[this, from](TileCoord step) -> std::optional<TileCoord> {
        const auto norm{normalize_coord(TileCoord{from.x + step.x, from.y + step.y})};
        return norm.has_value() && is_walkable(*norm) ? norm : std::nullopt;
    }};

    if (dir.x == 0 && dir.y == 0) {
        // Standing on the threat's tile: any open neighbour is away from it.
        for (const TileCoord step : RING) {
            if (const auto next{walkable_step(step)}; next.has_value()) {
                return next;
            }
        }
        return std::nullopt;
    }

    const auto dir_it{std::find(RING.begin(), RING.end(), dir)};
    const std::size_t k{static_cast<std::size_t>(dir_it - RING.begin())};
    const std::int32_t current{chebyshev_distance(from, threat)};
    for (const std::size_t turn : TURNS) {
        const auto next{walkable_step(RING[(k + turn) % RING.size()])};
        // A 90-degree turn off a diagonal flight line can cut toward the threat; skip it.
        if (next.has_value() && chebyshev_distance(*next, threat) >= current) {
            return next;
        }
    }
    return std::nullopt;
}

bool WorldGrid::set_biome(TileCoord pos, BiomeType new_biome) noexcept {
    const auto norm{normalize_coord(pos)};
    if (!norm.has_value()) {
        return false;
    }
    const std::size_t idx{flat_tile_index(*norm)};
    m_biomes[idx] = new_biome;
    const float fert{biome_base_fertility(new_biome)};
    m_fertility[idx] = fert;
    m_flora_max[idx] = (new_biome == BiomeType::Ocean || new_biome == BiomeType::River) ? 0.0f
                                                                                        : fert;
    m_flora[idx] = std::min(m_flora[idx], m_flora_max[idx]);

    recompute_chunk_summary(tile_to_chunk(*norm));
    bump_terrain_revision_with_neighbors(*norm);
    return true;
}

bool WorldGrid::set_mineral(TileCoord pos, ResourceKind new_mineral) noexcept {
    const auto norm{normalize_coord(pos)};
    if (!norm.has_value()) {
        return false;
    }
    m_minerals[flat_tile_index(*norm)] = new_mineral;
    ++summary_of(*norm).terrain_revision;
    return true;
}

float WorldGrid::harvest_flora(TileCoord pos, float requested_amount) noexcept {
    if (requested_amount <= 0.0f) {
        return 0.0f;
    }
    const auto norm{normalize_coord(pos)};
    if (!norm.has_value()) {
        return 0.0f;
    }
    const std::size_t idx{flat_tile_index(*norm)};
    const float harvested{std::min(m_flora[idx], requested_amount)};
    if (harvested <= 0.0f) {
        return 0.0f;
    }

    const float before{m_flora[idx]};
    m_flora[idx] -= harvested;
    ChunkSummary& summary{summary_of(*norm)};
    summary.total_flora -= harvested;
    if (before >= MIN_HARVESTABLE_FLORA && m_flora[idx] < MIN_HARVESTABLE_FLORA) {
        --summary.edible_tiles;
    }
    if (flora_stage(m_flora[idx]) != flora_stage(before)) {
        ++summary.flora_revision;
    }
    return harvested;
}

bool WorldGrid::set_settlement_owner(TileCoord pos, SettlementId owner) {
    const auto norm{normalize_coord(pos)};
    if (!norm.has_value()) {
        return false;
    }
    const std::size_t idx{flat_tile_index(*norm)};
    if (m_settlement_owners[idx] == owner) {
        return true;
    }
    // Look the new owner up first: taking over a slot can release this very tile.
    TerritoryList* const new_list{owner.is_valid() ? territory_list_for(owner) : nullptr};
    if (owner.is_valid() && new_list == nullptr) {
        return false;
    }
    const auto tile{static_cast<std::uint32_t>(idx)};
    const SettlementId previous{m_settlement_owners[idx]};
    if (TerritoryList* const old_list{find_territory_list(previous)}; old_list != nullptr) {
        auto& tiles{old_list->tiles};
        if (const auto it{std::find(tiles.begin(), tiles.end(), tile)}; it != tiles.end()) {
            *it = tiles.back();
            tiles.pop_back();
        }
    }
    if (new_list != nullptr) {
        new_list->tiles.push_back(tile);
    }
    const bool was_settled{previous.is_valid()};
    m_settlement_owners[idx] = owner;
    ChunkSummary& summary{summary_of(*norm)};
    if (was_settled && !owner.is_valid()) {
        --summary.settled_tiles;
    } else if (!was_settled && owner.is_valid()) {
        ++summary.settled_tiles;
    }
    ++summary.terrain_revision;
    return true;
}

bool WorldGrid::set_tile_structure(TileCoord pos, StructureKind structure) noexcept {
    const auto norm{normalize_coord(pos)};
    if (!norm.has_value()) {
        return false;
    }
    const std::size_t idx{flat_tile_index(*norm)};
    if (m_tile_structures[idx] == structure) {
        return true;
    }
    const bool had_structure{m_tile_structures[idx] != StructureKind::None};
    const bool has_structure{structure != StructureKind::None};
    m_tile_structures[idx] = structure;
    ChunkSummary& summary{summary_of(*norm)};
    if (had_structure && !has_structure) {
        --summary.structure_tiles;
    } else if (!had_structure && has_structure) {
        ++summary.structure_tiles;
    }
    ++summary.terrain_revision;
    return true;
}

void WorldGrid::claim_territory_disc(TileCoord center, std::int32_t radius, SettlementId owner) {
    if (!owner.is_valid() || radius < 0) {
        return;
    }
    TerritoryList* const list{territory_list_for(owner)};
    if (list == nullptr) {
        return;
    }
    const std::int64_t r_sq{static_cast<std::int64_t>(radius) * static_cast<std::int64_t>(radius)};
    for (std::int32_t dy{-radius}; dy <= radius; ++dy) {
        for (std::int32_t dx{-radius}; dx <= radius; ++dx) {
            ++m_territory_tile_visits;
            const std::int64_t d_sq{(static_cast<std::int64_t>(dx) * dx) +
                                    (static_cast<std::int64_t>(dy) * dy)};
            if (d_sq > r_sq) {
                continue;
            }
            const auto norm{normalize_coord(TileCoord{center.x + dx, center.y + dy})};
            if (!norm.has_value() || !is_walkable(*norm)) {
                continue;
            }
            const std::size_t idx{flat_tile_index(*norm)};
            if (!m_settlement_owners[idx].is_valid()) {
                m_settlement_owners[idx] = owner;
                list->tiles.push_back(static_cast<std::uint32_t>(idx));
                ChunkSummary& summary{summary_of(*norm)};
                ++summary.settled_tiles;
                ++summary.terrain_revision;
            }
        }
    }
}

void WorldGrid::clear_settlement_territory(SettlementId owner) noexcept {
    if (TerritoryList* const list{find_territory_list(owner)}; list != nullptr) {
        release_all_territory(*list);
    }
}

void WorldGrid::release_territory_beyond(TileCoord center, std::int32_t radius,
                                         SettlementId owner) noexcept {
    TerritoryList* const list{find_territory_list(owner)};
    if (list == nullptr || radius < 0) {
        return;
    }
    const std::int64_t r_sq{static_cast<std::int64_t>(radius) * static_cast<std::int64_t>(radius)};
    auto& tiles{list->tiles};
    std::size_t i{0u};
    while (i < tiles.size()) {
        ++m_territory_tile_visits;
        const std::uint32_t tile{tiles[i]};
        const TileCoord d{shortest_delta(center, tile_coord_of(tile))};
        const std::int64_t d_sq{(static_cast<std::int64_t>(d.x) * d.x) +
                                (static_cast<std::int64_t>(d.y) * d.y)};
        if (d_sq > r_sq && m_tile_structures[tile] == StructureKind::None) {
            unown_tile(tile, false);
            tiles[i] = tiles.back();
            tiles.pop_back();
        } else {
            ++i;
        }
    }
}

std::span<const std::uint32_t> WorldGrid::territory_tiles(SettlementId owner) const noexcept {
    const TerritoryList* const list{find_territory_list(owner)};
    return list != nullptr ? std::span<const std::uint32_t>{list->tiles}
                           : std::span<const std::uint32_t>{};
}

WorldGrid::TerritoryList* WorldGrid::territory_list_for(SettlementId owner) {
    if (!owner.is_valid()) {
        return nullptr;
    }
    if (owner.index >= m_territories.size()) {
        m_territories.resize(static_cast<std::size_t>(owner.index) + 1u);
    }
    TerritoryList& list{m_territories[owner.index]};
    if (list.owner == owner) {
        return &list;
    }
    if (list.owner.is_valid() && owner.generation < list.owner.generation) {
        return nullptr;
    }
    // A newer generation reuses the slot: the old settlement is gone, so its land is too.
    release_all_territory(list);
    list.owner = owner;
    return &list;
}

bool WorldGrid::has_territory_list(SettlementId owner) const noexcept {
    return owner.is_valid() && owner.index < m_territories.size() &&
           m_territories[owner.index].owner == owner;
}

const WorldGrid::TerritoryList* WorldGrid::find_territory_list(
    SettlementId owner) const noexcept {
    return has_territory_list(owner) ? &m_territories[owner.index] : nullptr;
}

WorldGrid::TerritoryList* WorldGrid::find_territory_list(SettlementId owner) noexcept {
    return has_territory_list(owner) ? &m_territories[owner.index] : nullptr;
}

void WorldGrid::release_all_territory(TerritoryList& list) noexcept {
    for (const std::uint32_t tile : list.tiles) {
        ++m_territory_tile_visits;
        unown_tile(tile, true);
    }
    list.tiles.clear();
}

void WorldGrid::unown_tile(std::uint32_t tile, bool clear_structure) noexcept {
    ChunkSummary& summary{summary_of(tile_coord_of(tile))};
    m_settlement_owners[tile] = SettlementId{};
    --summary.settled_tiles;
    if (clear_structure && m_tile_structures[tile] != StructureKind::None) {
        m_tile_structures[tile] = StructureKind::None;
        --summary.structure_tiles;
    }
    ++summary.terrain_revision;
}

TileCoord WorldGrid::tile_coord_of(std::uint32_t tile) const noexcept {
    const auto width{static_cast<std::uint32_t>(m_width)};
    return TileCoord{static_cast<std::int32_t>(tile % width),
                     static_cast<std::int32_t>(tile / width)};
}

bool WorldGrid::degrade_fertility(TileCoord pos, float amount) noexcept {
    if (amount <= 0.0f) {
        return false;
    }
    const auto norm{normalize_coord(pos)};
    if (!norm.has_value()) {
        return false;
    }
    const std::size_t idx{flat_tile_index(*norm)};
    m_fertility[idx] = std::max(0.10f, m_fertility[idx] - amount);
    return true;
}

const ChunkSummary& WorldGrid::chunk_summary(ChunkCoord chunk) const noexcept {
    static constexpr ChunkSummary EMPTY_SUMMARY{};
    if (!is_valid_chunk(chunk)) {
        return EMPTY_SUMMARY;
    }
    return m_chunk_summaries[flat_chunk_index(chunk)];
}

template <typename Pred>
bool WorldGrid::any_chunk_in_radius(TileCoord center, std::int32_t chunk_radius,
                                    Pred&& pred) const noexcept {
    if (chunk_radius < 0) {
        return false;
    }
    const ChunkCoord c{tile_to_chunk(center)};
    const std::int32_t min_y{std::max(0, c.y - chunk_radius)};
    const std::int32_t max_y{std::min(m_chunks_y - 1, c.y + chunk_radius)};

    for (std::int32_t cy{min_y}; cy <= max_y; ++cy) {
        for (std::int32_t dx{-chunk_radius}; dx <= chunk_radius; ++dx) {
            const std::int32_t raw_cx{c.x + dx};
            if (!m_wrap_x && (raw_cx < 0 || raw_cx >= m_chunks_x)) {
                continue;
            }
            const std::int32_t cx{m_wrap_x ? positive_mod(raw_cx, m_chunks_x) : raw_cx};
            if (pred(m_chunk_summaries[flat_chunk_index(ChunkCoord{cx, cy})])) {
                return true;
            }
        }
    }
    return false;
}

template <typename Pred>
bool WorldGrid::any_chunk_in_tile_window(TileCoord origin, std::int32_t radius,
                                         Pred&& pred) const noexcept {
    if (radius < 0) {
        return false;
    }
    const std::int32_t min_y{std::max(0, origin.y - radius)};
    const std::int32_t max_y{std::min(m_height - 1, origin.y + radius)};
    std::int32_t min_x{origin.x - radius};
    std::int32_t max_x{origin.x + radius};
    if (m_wrap_x && max_x - min_x + 1 >= m_width) {
        min_x = 0;
        max_x = m_width - 1;
    } else if (!m_wrap_x) {
        min_x = std::max(0, min_x);
        max_x = std::min(m_width - 1, max_x);
    }
    if (min_y > max_y || min_x > max_x) {
        return false;
    }

    for (std::int32_t cy{min_y / CHUNK_SIZE}; cy <= max_y / CHUNK_SIZE; ++cy) {
        // Walk the raw x span one chunk at a time; wrapped columns map through positive_mod.
        for (std::int32_t x{min_x}; x <= max_x;) {
            const std::int32_t nx{m_wrap_x ? positive_mod(x, m_width) : x};
            const std::int32_t cx{nx / CHUNK_SIZE};
            if (pred(m_chunk_summaries[flat_chunk_index(ChunkCoord{cx, cy})])) {
                return true;
            }
            x += std::min((cx + 1) * CHUNK_SIZE, m_width) - nx;
        }
    }
    return false;
}

bool WorldGrid::has_water_in_chunk_radius(TileCoord center,
                                          std::int32_t chunk_radius) const noexcept {
    return any_chunk_in_radius(center, chunk_radius,
                               [](const ChunkSummary& s) noexcept { return s.water_tiles > 0u; });
}

bool WorldGrid::has_flora_in_chunk_radius(TileCoord center,
                                          std::int32_t chunk_radius) const noexcept {
    return any_chunk_in_radius(center, chunk_radius,
                               [](const ChunkSummary& s) noexcept { return s.edible_tiles > 0u; });
}

std::optional<TileCoord> WorldGrid::find_nearest_water(TileCoord origin,
                                                       std::int32_t radius) const noexcept {
    if (!any_chunk_in_tile_window(origin, radius, [](const ChunkSummary& s) noexcept {
            return s.water_tiles > 0u;
        })) {
        return std::nullopt;
    }
    return find_nearest_tile(origin, radius,
                             [this](TileCoord norm) noexcept { return is_water(norm); });
}

std::optional<TileCoord> WorldGrid::find_nearest_flora(TileCoord origin, std::int32_t radius,
                                                       float min_flora) const noexcept {
    // edible_tiles counts tiles at or above MIN_HARVESTABLE_FLORA, so it can rule chunks out
    // only for thresholds at least that high.
    if (min_flora >= MIN_HARVESTABLE_FLORA &&
        !any_chunk_in_tile_window(origin, radius, [](const ChunkSummary& s) noexcept {
            return s.edible_tiles > 0u;
        })) {
        return std::nullopt;
    }
    return find_nearest_tile(origin, radius, [this, min_flora](TileCoord norm) noexcept {
        return m_flora[flat_tile_index(norm)] >= min_flora;
    });
}

bool WorldGrid::is_territory_clear(TileCoord center, std::int32_t radius) const noexcept {
    if (radius < 0) {
        return false;
    }
    for (std::int32_t dy{-radius}; dy <= radius; ++dy) {
        for (std::int32_t dx{-radius}; dx <= radius; ++dx) {
            const auto norm{normalize_coord(TileCoord{center.x + dx, center.y + dy})};
            if (!norm.has_value()) {
                continue;
            }
            if (m_settlement_owners[flat_tile_index(*norm)].is_valid()) {
                return false;
            }
        }
    }
    return true;
}

std::optional<TileCoord> WorldGrid::find_nearest_mineral(TileCoord origin, std::int32_t radius,
                                                         ResourceKind kind) const noexcept {
    return find_nearest_tile(origin, radius, [this, kind](TileCoord norm) noexcept {
        return m_minerals[flat_tile_index(norm)] == kind;
    });
}

std::optional<TileCoord> WorldGrid::find_nearest_forest_flora(TileCoord origin,
                                                              std::int32_t radius,
                                                              float min_flora) const noexcept {
    // edible_tiles counts tiles at or above MIN_HARVESTABLE_FLORA, so it can rule chunks out
    // only for thresholds at least that high.
    if (min_flora >= MIN_HARVESTABLE_FLORA &&
        !any_chunk_in_tile_window(origin, radius, [](const ChunkSummary& s) noexcept {
            return s.edible_tiles > 0u;
        })) {
        return std::nullopt;
    }
    return find_nearest_tile(origin, radius, [this, min_flora](TileCoord norm) noexcept {
        const std::size_t idx{flat_tile_index(norm)};
        return m_biomes[idx] == BiomeType::Forest && m_flora[idx] >= min_flora;
    });
}

std::optional<TileCoord> WorldGrid::find_nearest_clay_source(TileCoord origin,
                                                             std::int32_t radius) const noexcept {
    return find_nearest_tile(origin, radius, [this](TileCoord norm) noexcept {
        const std::size_t idx{flat_tile_index(norm)};
        if (m_minerals[idx] == ResourceKind::Clay) {
            return true;
        }
        return is_walkable(norm) && !is_water(norm) && has_adjacent_water(norm);
    });
}

ChunkSummary& WorldGrid::summary_of(TileCoord norm) noexcept {
    return m_chunk_summaries[flat_chunk_index(tile_to_chunk(norm))];
}

void WorldGrid::bump_terrain_revision_with_neighbors(TileCoord norm) noexcept {
    constexpr std::array<TileCoord, 4> EDGES{
        TileCoord{1, 0}, TileCoord{-1, 0}, TileCoord{0, 1}, TileCoord{0, -1},
    };
    const ChunkCoord own{tile_to_chunk(norm)};
    ++m_chunk_summaries[flat_chunk_index(own)].terrain_revision;
    // Readers only test for a change, so a chunk reached twice may be bumped twice.
    for (const TileCoord step : EDGES) {
        const auto n{normalize_coord(TileCoord{norm.x + step.x, norm.y + step.y})};
        if (!n.has_value()) {
            continue;
        }
        if (const ChunkCoord c{tile_to_chunk(*n)}; c != own) {
            ++m_chunk_summaries[flat_chunk_index(c)].terrain_revision;
        }
    }
}

std::size_t WorldGrid::flat_tile_index(TileCoord norm) const noexcept {
    return (static_cast<std::size_t>(norm.y) * static_cast<std::size_t>(m_width)) +
           static_cast<std::size_t>(norm.x);
}

std::size_t WorldGrid::flat_chunk_index(ChunkCoord chunk) const noexcept {
    return (static_cast<std::size_t>(chunk.y) * static_cast<std::size_t>(m_chunks_x)) +
           static_cast<std::size_t>(chunk.x);
}

bool WorldGrid::is_valid_chunk(ChunkCoord chunk) const noexcept {
    return chunk.x >= 0 && chunk.x < m_chunks_x && chunk.y >= 0 && chunk.y < m_chunks_y;
}

void WorldGrid::recompute_all_chunk_summaries() noexcept {
    for (std::int32_t cy{0}; cy < m_chunks_y; ++cy) {
        for (std::int32_t cx{0}; cx < m_chunks_x; ++cx) {
            recompute_chunk_summary(ChunkCoord{cx, cy});
        }
    }
}

void WorldGrid::recompute_chunk_summary(ChunkCoord chunk) noexcept {
    if (!is_valid_chunk(chunk)) {
        return;
    }

    const std::int32_t start_x{chunk.x * CHUNK_SIZE};
    const std::int32_t start_y{chunk.y * CHUNK_SIZE};
    const std::int32_t end_x{std::min(m_width, start_x + CHUNK_SIZE)};
    const std::int32_t end_y{std::min(m_height, start_y + CHUNK_SIZE)};

    float total_flora{0.0f};
    std::uint16_t water_tiles{0u};
    std::uint16_t edible_tiles{0u};
    std::uint16_t settled_tiles{0u};
    std::uint16_t structure_tiles{0u};

    for (std::int32_t y{start_y}; y < end_y; ++y) {
        for (std::int32_t x{start_x}; x < end_x; ++x) {
            const std::size_t idx{flat_tile_index(TileCoord{x, y})};
            const BiomeType b{m_biomes[idx]};
            if (b == BiomeType::Ocean || b == BiomeType::River) {
                ++water_tiles;
            }
            const float f{m_flora[idx]};
            total_flora += f;
            if (f >= MIN_HARVESTABLE_FLORA) {
                ++edible_tiles;
            }
            if (m_settlement_owners[idx].is_valid()) {
                ++settled_tiles;
            }
            if (m_tile_structures[idx] != StructureKind::None) {
                ++structure_tiles;
            }
        }
    }

    ChunkSummary& summary{m_chunk_summaries[flat_chunk_index(chunk)]};
    summary.total_flora = total_flora;
    summary.water_tiles = water_tiles;
    summary.edible_tiles = edible_tiles;
    summary.settled_tiles = settled_tiles;
    summary.structure_tiles = structure_tiles;
}

} // namespace sim
