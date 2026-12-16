# Feature: Space Exploration & Off-World Bodies *(Planned: `BodyId` reserved in Phase 4; content Phase 7+)*

## Overview
Late-era societies can leave the home world. A space program launches crews and cargo along
an abstract **transit graph** to other **world bodies**: a near-empty Moon, a cold Mars, and
later stations or asteroids. Each body is a full tile map that people can live on. Colonies
depend on resupply from home until they can support themselves. After that they may break
away.

Space follows the same rule as the rest of Anthropia: nothing is scripted. A space program
happens because a society has the knowledge, the resources and the motive (prestige, rivalry,
mining, escape). Colonies succeed or fail through the same needs, stockpile, crisis and
culture systems that run villages on Earth.

Design rules:

- **One engine, many bodies.** Every body lives inside the same `SimEngine`, so families, the
  `SocialGraph`, knowledge, Notables and the Chronicle stay global. A colonist on Mars is
  still someone's daughter on Earth.
- **Bodies are tile maps; space is not.** Off-world surfaces reuse `WorldGrid`. The space
  between them is a small graph of nodes and transfer edges, because empty space has no
  tiles worth deciding about.
- **An empty body costs nothing per tick.** A body with no residents and no focus chunks gets
  no ecology, wildlife or agent work.
- **Cost scales with off-world population, not with the number of bodies.** Off-world rules
  (life support, radiation, low gravity) run only over that body's residents.
- **Deterministic.** Bodies tick in ascending `BodyId` order. Body-level draws use keyed
  streams. The focus set includes the body.

## What Exists Today (Phase 3B)
- `SimEngine` owns exactly one `WorldGrid m_world`, one `ChunkGrid m_chunk_grid` and one
  `WildlifeChunkGrid m_wildlife_grid` (`src/sim_core/sim_engine.hpp`).
- A person's location is a bare `TileCoord` in `PersonStorage::m_positions`. Nothing records
  which world it belongs to.
- `WorldGrid(width, height, wrap_x)` already works at any size, with optional cylindrical
  wrap. Off-world surfaces need no new grid class.
- `BiomeType`, `ResourceKind` and `StructureKind` are compact `std::uint8_t` enums ending in
  `Count`.
- The knowledge tree already has `Orbital Mechanics → Planetary Science` (Branch IV) and
  `Aerospace & Rocketry` (Branch VII) (`features/knowledge_taxonomy.md`).
- `EraId` (planned, Phase 4) stops at `12` (Information & Digital Era).

## Core Data & Mechanics

### 1. World Bodies

```cpp
/// Index of a world body. Bodies are created at world generation and never destroyed,
/// so this is a plain index, not a generational handle.
struct BodyId {
    std::uint8_t value{0u};
    [[nodiscard]] friend constexpr bool operator==(BodyId a, BodyId b) noexcept = default;
};

inline constexpr BodyId HOME_BODY{0u};
inline constexpr BodyId IN_TRANSIT_BODY{0xFFu};   // person is aboard a vessel
inline constexpr std::size_t MAX_BODIES{8u};

enum class AtmosphereKind : std::uint8_t { Breathable, Thin, None };

/// Static physical description, loaded from data/bodies.json.
struct BodyDef {
    std::uint32_t name_id{0u};          // NameTable token
    std::int32_t width{0};
    std::int32_t height{0};
    bool wrap_x{true};
    AtmosphereKind atmosphere{AtmosphereKind::Breathable};
    std::uint16_t gravity_permille{1000u};    // 1000 = home world; Moon ~165; Mars ~380
    std::uint16_t day_length_hours{24u};      // Moon ~709; Mars ~25
    std::uint16_t radiation_per_day{0u};      // surface dose units, unshielded
    bool has_native_life{true};               // false: ecology and wildlife are skipped
};

/// Everything that today exists once in SimEngine, once per body.
struct WorldBody {
    BodyDef def{};
    WorldGrid grid;
    ChunkGrid chunks;
    WildlifeChunkGrid wildlife_chunks;
};
```

`SimEngine` holds a fixed-capacity array of `WorldBody` (`MAX_BODIES`). Phase 4 creates only
`HOME_BODY`. The existing `world()` and `chunk_grid()` accessors return body 0, and new
`body(BodyId)` accessors sit next to them, so Phase 4 changes no behavior.

**Default bodies** (sizes in proportion to the home world's circumference; Phase 4 home is
`1024 × 512`):

| Body | Size | Atmosphere | Gravity | Native life | Character |
| :--- | :-: | :-: | :-: | :-: | :--- |
| Home world | `1024 × 512` | Breathable | 1000 | yes | Everything that exists today |
| Moon | `256 × 128` | None | 165 | no | Maria plains, highlands, craters, polar ice in shadowed craters, helium-3 in regolith |
| Mars | `512 × 256` | Thin | 380 | no | Dust plains, a great canyon, volcanoes, polar ice caps, subsurface ice, dust storms |

### 2. Positions Carry a Body
- `PersonStorage` gains a `m_bodies` column (`std::vector<BodyId>`, 1 B per person). It moves
  with swap-and-pop like every other column. A person's place is `(body, TileCoord)`.
- A person is in the `ChunkGrid` of their own body only. People aboard a vessel
  (`IN_TRANSIT_BODY`) are in no chunk grid.
- `BandData` and `SettlementData` gain a `BodyId body` field. A band or settlement never spans
  two bodies. Civic residency rules (`BandId` / `SettlementId` mutual exclusion) are unchanged.
  A member's body always equals their container's body.
- Wildlife stays on the body where it spawned. Off-world wildlife exists only as
  livestock brought in by colonists (Brainstorm Notes).

### 3. The Transit Graph

```cpp
enum class NodeKind : std::uint8_t { Surface, LowOrbit, Station, Belt };

struct OrbitalNode {
    NodeKind kind{NodeKind::Surface};
    BodyId body{HOME_BODY};          // Surface/LowOrbit: the body; others: nearest body
};

struct TransferEdge {
    std::uint8_t from_node{0u};
    std::uint8_t to_node{0u};
    std::uint32_t base_transit_ticks{0u};   // Earth→Moon ~72 h; Earth→Mars ~6–9 months
    std::uint16_t fuel_cost{0u};            // abstract delta-v in fuel units per tonne
    std::uint32_t window_period_ticks{0u};  // 0 = always open; Earth→Mars ~26 months
    std::uint32_t window_length_ticks{0u};
    std::uint32_t window_phase_ticks{0u};
};
```

- **Launch windows are pure functions of the tick:**
  `open = (tick + phase) % period < length`. No randomness and no stored state, so
  the client can draw a "next window" countdown.
- The graph comes from `data/bodies.json` and does not change during a run.
- Surface ↔ LowOrbit edges are where launch and landing risk lives. Orbit ↔ orbit edges are
  where transit time and supplies matter.

### 4. Vessels

```cpp
enum class VesselState : std::uint8_t { Docked, InTransit, Arrived, Lost };

struct VesselData {
    VesselId id{};
    std::uint32_t name_id{0u};
    SettlementId home_port{};               // owning settlement / spaceport
    std::uint8_t at_node{0u};
    std::uint8_t to_node{0u};
    std::uint64_t depart_tick{0u};
    std::uint64_t arrival_tick{0u};
    VesselState state{VesselState::Docked};
    std::vector<PersonId> crew{};
    StockpileInventory cargo{};
    float life_support_days{0.0f};
    float hull{1.0f};
};
```

- `VesselStorage` is a `SlotMap<VesselData, VesselId>` (new `using VesselId =
  SlotHandle<VesselTag>;` in `sim_types.hpp`), the same pattern as `SettlementStorage`.
- **Boarding** removes a person from their body's `ChunkGrid` and sets their body to
  `IN_TRANSIT_BODY`. Their `BandId` / `SettlementId` residency is kept or dropped as the
  mission requires: crew rotations keep it, colonists drop it. **Landing** reverses this on
  the destination body at the vessel's landing tile.
- **During transit** crew run a reduced Utility AI set: Rest, Socialize, Eat from cargo,
  Repair, Study. Needs advance normally. Running out of `life_support_days` causes deaths.
  Social links formed aboard persist, so long voyages forge strong bonds and grudges.
- **Hazards** (launch failure, micrometeoroid, solar storm) are rolled once at departure and
  once per transit segment, never per tick. Each roll uses
  `stream_key(seed, depart_tick, vessel_slot, RngPurpose::TransitHazard)`.
- A lost vessel is a Chronicle **Major** entry. Its crew are archived like any dead Notable.

### 5. Living Off-World: Habitats and Life Support
- **No new hot column for everyone.** Home-world people never touch life support. After the
  normal person pass, each body whose atmosphere is not `Breathable` runs a **life-support
  pass** over its own residents.
- **Inside vs. outside.** A tile is *pressurized* when it holds a `Habitat` structure (or one
  connected to it through an `Airlock`). Inside, people breathe from the settlement's
  stockpile. Outside, they breathe from a suit.
- **Settlement life-support stocks** are new `StockpileInventory` entries: `oxygen`, `water`,
  `power`. Each resident draws them every hour. A shortfall raises `stress` and `fear` first,
  then causes suffocation deaths, with the same triage as `crisis_and_collapse.md` upkeep
  overload.
- **Suits** are a sparse side table (`SuitPool`), one record for each person currently outside
  a pressurized tile. It follows the side-table contract (DECISIONS §4, LOD Identity
  contract, item 8): `PersonStorage` holds a `suit_ids` handle column and the record stores
  its owner `PersonId`. Suit air is a hard timer. A Utility AI interrupt fires
  `ReturnToHabitat` well before it runs out.
- **New structures** (appended to `StructureKind` before `Count`): `Habitat`, `Airlock`,
  `Greenhouse` (food without soil), `SolarArray` (power), `IceMiner` and `ElectrolysisPlant`
  (ISRU: ice → water → oxygen), `LaunchPad`, `Spaceport`.
- **New biomes and resources** (appended before `Count`): `BiomeType::Regolith`,
  `Highland`, `CraterFloor`, `IceCap`, `DustPlain`; `ResourceKind::WaterIce`, `Helium3`,
  `RareMetals`. Arrays sized by `Count` grow by these entries. Nothing in `sim_core`
  serializes these enums today, so appending is safe.

### 6. Body Health Effects
- **Radiation:** cumulative dose for off-world people is a field in a cold, sparse
  `OffworldHealth` side table (same contract as `SuitPool`). Shielded habitat tiles divide
  the body's `radiation_per_day`. High lifetime dose adds to cancer risk in
  `health_and_medicine.md`.
- **Low gravity:** off-world residents lose `gravity_tolerance` (`0..1`, same side table) over
  time. Returning to a high-gravity body with low tolerance means a long recovery and a risk
  of injury.
- **Off-world-born people** start with tolerance set by their birth body. People born on the
  Moon may be unable to live on Earth at all. That gives a strong, physical basis for a
  separate identity (Culture hooks below).

### 7. How a Space Program Happens
1. **Knowledge:** `Aerospace & Rocketry` (exists) makes launches possible. New nodes, added
   under Branch VII:
   `Closed-Loop Life Support [Prereq: Ecology, Biochemistry, Aerospace & Rocketry]`,
   `In-Situ Resource Utilization [Prereq: Planetary Science, Electrochemistry]`,
   `Radiation Shielding [Prereq: Atomic & Nuclear Physics, Materials Science]`,
   `Space Medicine [Prereq: Physiology, Radiation Shielding]`.
   Following the knowledge-gate rule (DECISIONS §4, Spec-Drift Contract, item 1), each feature
   checks its own node, never `EraId`.
2. **Resources:** a `Spaceport` needs industrial inputs (`oil`/fuel, metals, `silicon`) and
   power. Every launch spends fuel from the settlement's stockpile according to the edge's
   `fuel_cost`.
3. **Motive:** a Polity-level Utility AI goal, `SpaceProgram`, scored from prestige (notoriety
   `Authority` and `Scholarly`), rivalry (a peer polity already launched), economic pull
   (`Helium3`, `RareMetals`) and push (overcrowding, persecution of a subculture). Push
   factors can produce Plymouth-style colonies of dissidents.
4. **Missions** scale up in order: uncrewed probe (reveals a body's map in the client) →
   crewed landing (Chronicle Major: "first footstep") → outpost (`Settlement` on the body with
   a rotating crew) → colony (residents who are born and die there).

### 8. Colonies, Dependence and Independence
- An off-world settlement keeps a `ColonyLink { SettlementId parent; PolityId parent_polity; }`
  side record while it depends on a parent.
- **Self-sufficiency** = the fraction of life-support and food upkeep the colony produces
  itself over a rolling year. Below 1.0, every missed resupply window works like a
  `SupplyFactor` bottleneck in `crisis_and_collapse.md`.
- **Independence** fires (Chronicle Major) when self-sufficiency stays above a threshold for
  years and the colony has enough grievance or cultural distance from its parent (distinct
  `SubcultureOverlay`, many off-world-born residents, slow resupply). It is a crisis event,
  not a button, and it may lead to war over the launch pads.
- **Abandonment:** a colony that falls to zero residents leaves ruins and dormant structures
  that a later program can reoccupy, as Era Regression does on Earth.

### 9. LOD, Focus and Determinism
- The **focus set** (DECISIONS §4, LOD Determinism Contract) becomes a set of
  `(BodyId, ChunkCoord)` pairs. It is still a recorded simulation input.
- A body with no focus chunks runs entirely in macro: containers dehydrated, ecology skipped
  if `has_native_life == false`. A dormant Moon outpost costs about as much as one dehydrated
  settlement.
- **Tick order:** home body, then other bodies in ascending `BodyId`, then vessels in
  ascending slot order, then cross-body events (arrivals, resupply deliveries). Fixed order
  keeps replays identical.
- **New `RngPurpose` values** (appended to the enum): `BodyGenerate` (keyed on the body index
  at tick 0), `LaunchOutcome`, `TransitHazard`, `OffworldBirth`.
- **Communication:** light delay (Earth–Mars: 3–22 minutes) rounds to zero at a one-hour
  tick. Radio news crosses at once once both ends have the relay tier. Only goods and people
  need vessels.

## Connections to Other Systems
- **World & Ecology ([world_and_ecology.md](world_and_ecology.md)):** body generation reuses
  the terrain pipeline with per-body noise parameters. `has_native_life == false` skips
  ecology and wildlife.
- **Era Progression ([era_progression.md](era_progression.md)):** proposes `13` **Space Age**
  (`rocket_engineer`, `mission_controller`, `astronaut`) and `14` **Interplanetary**
  (`habitat_engineer`, `isru_technician`, `colony_administrator`), plus obsolescence: Earth
  occupations that do not exist off-world.
- **Knowledge ([knowledge_taxonomy.md](knowledge_taxonomy.md)):** the four new nodes above.
  Off-world settlements keep their own `knowledge_union`, so a colony cut off from home can
  forget things (Dark Age in a dome).
- **Behavior & Needs ([behavior_and_needs.md](behavior_and_needs.md)):** `ReturnToHabitat`
  interrupt, reduced in-transit action set, isolation and confinement stress in long
  transits.
- **Health ([health_and_medicine.md](health_and_medicine.md)):** radiation dose, gravity
  tolerance, decompression injuries.
- **Culture ([culture.md](culture.md)):** off-world identity, homeworld nostalgia memes,
  `FrontierLife` shocks, grievances against a distant parent polity.
- **Crisis & Collapse ([crisis_and_collapse.md](crisis_and_collapse.md)):** resupply as a
  single-point bottleneck; habitat breaches as disasters; colony abandonment.
- **Combat ([combat_and_warfare.md](combat_and_warfare.md)):** fights over spaceports and
  launch windows; blockades that cut resupply. No space-battle layer is planned.
- **Territory ([territory.md](territory.md)):** each body has its own influence grid;
  territory never crosses bodies.
- **Notoriety & Chronicle ([notoriety_and_reputation.md](notoriety_and_reputation.md),
  [stats_and_chronicle.md](stats_and_chronicle.md)):** firsts (first orbit, first landing,
  first off-world birth) are Major entries and make their people Notables.
- **Director & UI ([director_and_ui.md](director_and_ui.md)):** a body switcher with a
  separate camera per body; a stylized solar-system view of the transit graph (nodes, vessels
  in flight, window countdowns); per-body tile palettes. All of it sits behind
  `IRenderBackend` with no new backend calls.

## Implementation Checklist
- [ ] **Phase 4 — Reserve `BodyId` (no behavior change):** `BodyId` type; `WorldBody` array in
  `SimEngine` holding only `HOME_BODY`; `m_bodies` column in `PersonStorage`; `body` field on
  `BandData` / `SettlementData`; focus set keyed by `(BodyId, ChunkCoord)`; `validate_invariants`
  checks (DECISIONS §4, *Multi-Body Worlds Contract*). *Tests:* existing suite unchanged;
  swap-and-pop keeps `m_bodies` aligned; every member's body equals their container's body.
- [ ] **Phase 7 — Slice 1, Bodies:** `data/bodies.json`, `BodyDef`, body generation for Moon
  and Mars, new biomes and resources, skipping ecology for lifeless bodies. *Tests:* same seed
  ⇒ identical Moon; a lifeless body with no residents does no per-tick work (visit counter).
- [ ] **Slice 2 — Transit graph & vessels:** `TransferEdge` windows, `VesselStorage`,
  boarding and landing, in-transit action set, hazard rolls. *Tests:* window function matches
  hand-computed ticks; boarding removes the person from the chunk grid and landing restores
  them on the destination body; a vessel replay is identical.
- [ ] **Slice 3 — Life support:** pressurized tiles, settlement `oxygen`/`water`/`power`,
  `SuitPool`, `ReturnToHabitat` interrupt. *Tests:* a sealed habitat with stocks sustains its
  residents; a person outside with an empty suit dies; the life-support pass visits only
  off-world residents.
- [ ] **Slice 4 — Space program AI:** knowledge nodes, `Spaceport`/`LaunchPad`,
  `SpaceProgram` polity goal, probe → landing → outpost → colony.
- [ ] **Slice 5 — Colonies:** `ColonyLink`, self-sufficiency, resupply bottleneck,
  independence and abandonment events; radiation and gravity side table; off-world births.
- [ ] **Slice 6 — Client:** body switcher, solar-system view, per-body palettes.

## Brainstorm Notes
- Livestock and crops brought from home as the only off-world "wildlife"; a greenhouse
  failure is a famine.
- Terraforming as a centuries-long project that slowly changes Mars's `AtmosphereKind` and
  enables native ecology. It is a good fit for the multi-generational scale of the game.
- Orbital stations as tiny bodies (`32 × 32`, no surface outside the hull).
- Asteroid mining towns as frontier settlements: high wages, high `Infamy`, company rule.
- "Lost colony": a colony cut off for generations regresses, forgets its origin and
  rediscovers its own ruins. That would be a strong Chronicle story.
- Possess mode on a lone astronaut during the first landing.
- Tuning targets: launches per decade per spacefaring polity, colony survival rate at 10 and
  100 years, share of off-world-born residents at independence.
