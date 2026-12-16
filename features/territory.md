# Feature: Emergent Territory, Borders & Frontiers *(Planned: Phase 3C–5)*

## Overview
Territory is computed, not drawn. Every band, settlement, and (later) polity projects
**influence** outward from where its people actually live and work. Influence fades with
terrain-weighted travel cost, so rivers, mountains, and dense forest become natural borders on
their own. Where two rivals' influence overlaps at similar strength, the land becomes a
**contested frontier**, which drives raids, border friction, and cultural mixing.

The system grows through the same tiers as society:

| Tier | Territory shape | How it emerges here |
| :--- | :--- | :--- |
| **Nomadic band** | Fluid, overlapping home ranges anchored on water, flint, migration corridors | Soft sources seeded at the band's camp and its known key nodes; soft-vs-soft overlap is only contested at key nodes |
| **Settled village** | Core (dwellings, granary) → worked fields → shared outer commons | Existing hard tile claims (core) + influence field falloff (fields → commons) |
| **Chiefdom / confederation / polity** | Union of member settlements; rival polities separated by empty **marches**; marked by stelae and watchtowers | Influence merged per polity; march cells classified between rival polities; marker structures act as extra sources |

Design rules:

- **No stored polygons.** Borders are a rendering of the influence field.
- **Integer math, fixed iteration order.** Territory feeds raids and diplomacy, so it must
  replay identically.
- **Never per tick.** Recomputed monthly when dirty, otherwise seasonally.
- **Cost scales with sources and reach, not map size or population.**

## What Exists Today (Phase 3A)
- `SettlementData::territory_radius` (6 → max 16 tiles) with `WorldGrid::claim_territory_disc`,
  `set_settlement_owner`, `settlement_owner(pos)`, and `clear_settlement_territory`.
- `ChunkSummary::settled_tiles` counts claimed tiles per 32 × 32 chunk.

This spec **keeps** those per-tile claims as the hard **core layer** (structures, fields:
land actually worked). It adds a coarser **influence layer** above them and makes core claims
respect it.

## Core Data & Mechanics

### 1. Three Layers

1. **Core claims (existing, per tile):** hard ownership of worked land. Only one settlement per
   tile. Changes when settlements found, grow, or are abandoned.
2. **Influence field (new, per cell):** top-two claimants per **influence cell** with strengths
   and a classification (held / frontier / contested / march).
3. **Polity union (Phase 5):** a polity's territory is the set of cells whose owner unit is
   that polity. Until polities exist, the political unit is the settlement or band itself.

### 2. Influence Cells

Chunks (32 × 32) are too coarse: the default 256 × 256 world has only 8 × 8 chunks, smaller than
one settlement's spacing. Influence uses its own grid:

```cpp
inline constexpr std::int32_t DEFAULT_INFLUENCE_CELL{8};   // tiles per cell side
// World config may choose 16 or 32 for giant maps. Must divide ChunkGrid::CHUNK_SIZE.
```

| World | Cell size | Cells | Memory (16 B/cell) |
| :--- | :-: | :-: | :-: |
| 256 × 256 (default) | 8 | 1,024 | 16 KB |
| 4096 × 4096 | 8 | 262,144 | 4 MB |
| 16384 × 16384 | 16 | 1,048,576 | 16 MB |

### 3. Data Structures (`src/sim_core/world/territory_grid.hpp`)

```cpp
enum class PoliticalKind : std::uint8_t { Band, Settlement, Polity };

/// One claimant. Rebuilt in ascending (kind, slot index) order on every recompute, so a
/// cell's uint32 unit index is valid until the next recompute.
struct PoliticalUnit {
    PoliticalKind kind{PoliticalKind::Settlement};
    std::uint32_t slot_index{0u};
    std::uint32_t generation{0u};
    std::uint32_t polity_unit{NO_UNIT};   // index of the containing polity unit, if any
    bool soft{false};                     // bands: overlapping ranges, not hard claims
};

enum class SourceKind : std::uint8_t { Settlement, BandCamp, BandKeyNode, Stele, Watchtower };

struct InfluenceSource {
    std::uint32_t unit{0u};          // index into units
    std::uint32_t seed_cell{0u};
    std::uint16_t strength{0u};      // S, 0..65535
    std::uint16_t reach{0u};         // R, cost budget
    SourceKind kind{SourceKind::Settlement};
};

enum class CellClass : std::uint8_t { Unclaimed, Core, Held, Frontier, Contested, March };

inline constexpr std::uint32_t NO_UNIT{0xFFFFFFFFu};

class TerritoryGrid final {
public:
    [[nodiscard]] std::uint32_t owner_at(TileCoord pos) const noexcept;
    [[nodiscard]] CellClass class_at(TileCoord pos) const noexcept;
    [[nodiscard]] std::span<const BorderPair> border_pairs() const noexcept;
    void mark_dirty() noexcept;
    void note_entry(TileCoord from, TileCoord to, std::uint32_t unit) noexcept;  // presence
    void recompute(const WorldGrid& world, std::span<const InfluenceSource> sources) noexcept;

private:
    std::int32_t m_cell_size{DEFAULT_INFLUENCE_CELL};
    std::int32_t m_cells_x{0};
    std::int32_t m_cells_y{0};
    bool m_wrap_x{false};

    // SoA per cell (16 B/cell):
    std::vector<std::uint32_t> m_owner{};       // unit index or NO_UNIT
    std::vector<std::uint32_t> m_rival{};       // best claimant from a *different* political unit
    std::vector<std::uint16_t> m_owner_str{};
    std::vector<std::uint16_t> m_rival_str{};
    std::vector<std::uint16_t> m_friction{};    // entry cost, rebuilt only when terrain changes
    std::vector<std::uint8_t> m_presence_owner{};
    std::vector<std::uint8_t> m_presence_rival{};
    std::vector<std::uint8_t> m_presence_intruder{};
    std::vector<CellClass> m_class{};
    std::vector<std::uint8_t> m_flags{};        // KeyNode (water/flint), HasCoreTiles

    std::vector<PoliticalUnit> m_units{};
    std::vector<BorderPair> m_border_pairs{};   // sorted (unit_a < unit_b)

    // Reused scratch (never reallocated after warm-up):
    std::vector<std::uint32_t> m_best_cost{};
    std::vector<std::uint32_t> m_visit_stamp{};
    std::uint32_t m_stamp{0u};
    std::vector<std::uint64_t> m_heap{};        // (cost << 32 | cell), unique keys
    bool m_dirty{true};
};

/// Shared frontier between two units: drives diplomacy tension and culture contact.
struct BorderPair {
    std::uint32_t unit_a{0u};
    std::uint32_t unit_b{0u};
    std::uint16_t contested_cells{0u};
    std::uint16_t frontier_cells{0u};
};
```

`TerritoryGrid` lives on `SimEngine` beside `WorldGrid`. It holds no pointers into storages;
units carry `(slot_index, generation)` so stale references are detectable.

### 4. Terrain Friction (per cell, rebuilt only on terrain change)

`m_friction[c]` = mean entry cost of the cell's tiles, with `BASE_COST = 16`:

| Terrain | Cost | Notes |
| :--- | :-: | :--- |
| Grassland / plains | 16 | baseline |
| Light forest | 24 | |
| Dense forest / swamp | 40 | |
| Hills | 32 | |
| Mountain | 96 | |
| River tile present in cell | +48 | rivers are strong dividers *between* cells |
| Deep water / ocean | impassable | until an Era unlocks boats; then 64 |
| Road (later) | ×½ | infrastructure projects power |

### 5. Source Strength & Reach

Computed per recompute from host state. Integer, saturated to `uint16`.

**Settlement:**
```
S = 4000
  + 2000 · isqrt(residents)
  +  600 · built_structures
S = S · (4 + era_index) / 4                  // later eras project power further
S = S · (128 + stability_q8 / 2) / 256       // unstable settlements project less
R = 6 · BASE_COST · cell_scale + 2 · BASE_COST · bit_width(residents)
```
`cell_scale = 8 / cell_size` (rounded up to 1) keeps reach in *tiles* constant across cell
sizes.

**Band (soft):** `S = 1500 + 800 · isqrt(members)`, `R` 1.5 × the settlement formula
(mobile peoples range further but claim less). Seeds: the camp cell plus up to 3 known key-node
cells (water, flint) the band used in the last year, each at `S / 2`.

**Marker structures (Phase 4–5, knowledge-gated):** `Stele`: `S = 3000`, `R = 3 · BASE_COST`,
seeded at the structure, owned by its settlement. Extends a claim to a chosen line without
needing population there. `Watchtower`: same, plus synthetic presence in its sight radius and
intruder detection (§8).

### 6. Propagation (bounded multi-source Dijkstra)

For each source in ascending order:

1. Bump `m_stamp`; push `seed_cell` at cost 0.
2. Pop the minimum `(cost << 32 | cell)` key. Keys are unique, so pop order never depends on
   the heap implementation.
3. Influence at that cell: `I = S · (R − cost) / R` (zero at the edge of reach).
4. Merge `I` into the cell (§7).
5. Relax 8 neighbors: orthogonal cost `+ friction[n]`, diagonal `+ friction[n] · 181 / 128`
   (≈ √2). Skip impassable cells, cells with `cost ≥ R`, and cells already settled this stamp
   at lower cost. X wraps when `WorldGrid::wrap_x()` is true.

Each source touches only the cells inside its reach (≈ 100–400). 10k sources ≈ 3M relaxations
per recompute: a few milliseconds, once a month at most.

### 7. Merging Claimants

Per cell, keep the best claimant and the best claimant **from a different political unit**:

- **Political unit** = `polity_unit` if the source's unit belongs to a polity, else the unit
  itself. Two villages of the same polity never contest each other.
- **Same unit:** take the **max** of its sources' influence, not the sum, so many small
  hamlets don't automatically outweigh one strong town.
- **Ties:** lower unit index wins (deterministic).
- **Presence bonus** (applied after all sources): `str += min(presence, 255) · PRESENCE_GAIN`
  (`PRESENCE_GAIN = 24`) for the owner and rival slots.

### 8. Presence (patrols & daily use)

- `note_entry(from, to, unit)` is called when a person's move crosses into a new **cell**
  (a cell-index compare on the existing movement path; no extra scan). It increments the
  owner, rival, or intruder counter for the destination cell (saturating `uint8`).
- Counters halve every month, so presence measures *recent* use.
- **LOD fairness:** outside the focus bubble nobody walks. Each recompute uses
  `max(observed, synthetic)` where `synthetic = f(residents, Martial norm)` spread over the
  unit's Held cells. Observation can reveal more presence but never makes an unobserved
  region systematically weaker. The focus area is a recorded input, so this stays deterministic.
- `m_presence_intruder` above a threshold in a `Core`/`Held` cell raises a `Defend` interrupt
  for residents who perceive it, and a Watchtower raises the perception chance.

### 9. Classification

`ratio_q8 = rival_str · 256 / owner_str`.

| Class | Rule |
| :--- | :--- |
| `Unclaimed` | `owner_str < FLOOR` (1000) |
| `Core` | Cell contains core-claimed tiles of the owner (`HasCoreTiles`) |
| `Held` | `ratio_q8 < 128` (rival under half the owner's strength) |
| `Frontier` | `128 ≤ ratio_q8 < 180` |
| `Contested` | `ratio_q8 ≥ 180` **and** owner/rival units aren't allied **and** not soft-vs-soft (unless the cell is a `KeyNode`) |
| `March` *(Phase 5)* | `owner_str < MARCH_FLOOR` (2500) and within 2 cells of `Held` cells of ≥ 2 mutually hostile polities |

Hysteresis: a cell leaves `Contested` only once `ratio_q8 < 160`, so borders don't flicker
each recompute. After classification, rebuild `m_border_pairs` by counting `Contested` and
`Frontier` cells per unordered unit pair.

### 10. Update Cadence

- **Dirty triggers:** settlement founded/abandoned; residents change by ±20% since the last
  recompute; marker structure built or destroyed; polity membership or alliance change;
  terrain change (also rebuilds friction for affected cells).
- **Schedule:** recompute at the next month boundary if dirty, otherwise every season.
- Runs after `advance_culture` reads last month's border pairs, so the two systems never read
  half-updated state.

## Effects (consumers)

Every output has a consumer. No territory field exists only for display.

| Consumer | Uses | Effect |
| :--- | :--- | :--- |
| **Raids** (`combat_and_warfare.md`) | `Contested`/`Frontier` cells, `border_pairs` | Raid target selection prefers rivals across contested borders; grievances add priority |
| **Foraging & farming** | `class_at` | `Forage`/`Hunt` prefer `Held`; risk weighting rises in `Contested` |
| **Defense** | intruder presence | `Defend` interrupts; watchtower detection |
| **Settlement growth** | `owner_at` | `claim_territory_disc` only claims tiles in cells the settlement owns, so claims stop at rivers and rival land |
| **Founding** | `class_at` | No founding in another unit's `Core`/`Held`; `Frontier` allowed (colonization push); `March` discouraged |
| **Migration** | `class_at` | `Migrate` avoids `Contested`; bands displaced when a settlement's hard claim overrides their soft range |
| **Culture** ([culture.md](culture.md)) | `border_pairs` | Contested/frontier cells add `ContactLedger` edges (hybridization); hosts with ≥ 20% of owned cells `Frontier`/`Contested` emit a monthly `FrontierLife` shock (+Martial, −Trust) |
| **Diplomacy** (Phase 5) | `border_pairs` | Border tension = weighted contested count; feeds truce/war decisions |
| **Renderer** (`game_client`) | const snapshot of cells | Map mode; borders via marching squares with sub-cell smoothing; contested hatching. Smoothing lives in the client only |

## Invariants (enforce in code review)

- `TerritoryGrid` never reads `m_rng`; recompute is a pure function of (world, sources,
  presence counters).
- Sources are built in ascending `(kind, slot_index)` order; heap keys are unique.
- A cell's unit indices are only valid against the `m_units` built in the same recompute.
  Consumers that keep a unit across months must store `(kind, slot_index, generation)`.
- Core tile claims stay a subset of cells owned by the same settlement (after Slice 3).
- No per-tick allocation: the heap, stamps, and cost buffers are reused scratch.
- `sim_core` exposes only the cell grid; no rendering geometry is stored.

## Connections to Other Systems
- **World (`world_and_ecology.md`):** terrain → friction; key-node flags from water and flint;
  `wrap_x` cylinder.
- **Social (`social_and_hierarchy.md`):** settlement/band/polity hosts are the sources;
  `territory_radius` core claims become bounded by owned cells.
- **Culture ([culture.md](culture.md)):** frontier exposure shocks, contact-driven
  hybridization, identity-marker recognition at borders, grievances raising raid priority.
- **Combat (`combat_and_warfare.md`):** raid targeting, defense interrupts, march patrols.
- **Communication (`communication_and_media.md`):** watchtower/signal networks extend detection
  and coordination along borders.
- **Crisis & Collapse ([crisis_and_collapse.md](crisis_and_collapse.md)):** collapsing
  settlements lose strength and their cells revert to rivals or `Unclaimed`.
- **Director & UI (`director_and_ui.md`):** territory and contested-frontier map modes.

## Implementation Checklist

- [ ] **Slice 1 — Grid & friction:** `TerritoryGrid` storage, cell sizing, friction rebuild,
  wrap-x neighbors. *Tests:* friction matches terrain; wrap-x neighbors are correct at the
  seam.
- [ ] **Slice 2 — Settlement influence:** sources from `SettlementData`, bounded Dijkstra,
  top-2 merge, classification with hysteresis, monthly/seasonal cadence.
  *Tests:* same seed ⇒ identical grid; a river between two equal villages places the border
  on the river; two equal villages on open plain produce a `Contested` strip midway; no
  flicker across repeated recomputes.
- [ ] **Slice 3 — Core claims respect influence:** `claim_territory_disc` filtered by owned
  cells; founding rules. *Test:* a growing village cannot claim tiles across a rival's held
  cells.
- [ ] **Slice 4 — Presence & bands:** `note_entry`, monthly halving, synthetic LOD presence,
  soft band sources and key nodes. *Tests:* patrols tip a contested cell to `Frontier`; two
  bands overlapping on open land are not `Contested`, but are at a shared spring.
- [ ] **Slice 5 — Consumers:** raid targeting, foraging preference, `Defend` interrupts,
  `border_pairs` → culture `ContactLedger` and `FrontierLife` shock.
- [ ] **Slice 6 — Renderer map mode** in `game_client` behind `IRenderBackend`.
- [ ] **Phase 5:** polity units and union, alliances, `March` classification, steles and
  watchtowers, roads reducing friction.

## Brainstorm Notes
- Sacred sites (a culture's `SacredGrove` meme) could act as extra sources that are
  hard to dislodge, so holy land gets fought over.
- Seasonal ranges: pastoral bands could switch seed sets summer/winter, producing
  transhumance corridors.
- Smuggling: trade between units that share contested cells but have no truce could
  bypass taxes once markets exist.
- Tuning targets: average border length per settlement, fraction of land contested, raid
  frequency vs. contested-cell count.
