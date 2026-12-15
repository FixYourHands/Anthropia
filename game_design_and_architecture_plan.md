# Society Simulation — Master Design & Architecture Plan

> **Historical Planning Note:** This document captures the initial pre-Phase-0 architecture proposal. Phases 0–3B are now implemented using contiguous SoA storage + `SlotMap` handles, Raylib + Dear ImGui behind `IRenderBackend`, `doctest` (`tests/`), and `src/sim_core/social/`. For finalized decisions and current specs, see [DECISIONS.md](DECISIONS.md), [docs/gdd.md](docs/gdd.md), and [features/README.md](features/README.md).

## 1. Vision & Core Pillars

- **Genre:** Emergent Isometric 2D Society & Civilization Simulation (Game Boy / Nintendo DS-level readable pixel/sprite visuals; God/Observer sandbox first, expandable to Guided Tribe & Possess modes).
- **Core Fantasy:** Watch humanity rise organically from small bands of instinct-driven survivors into toolmakers, tribes, cities, nations, and empires—driven by individual personalities, knowledge discovery, and cultural transmission.
- **Architectural Pillars:**
  1. **Headless-First Simulation:** All world state and AI live in pure C++20 with zero rendering dependencies, so you can run automated tests and fast-forward 500 years in seconds via CLI. Keeping graphics simple (Game Boy / DS-tier 2D) reserves ~95% of CPU/frame budget for deep simulation.
  2. **Hierarchical Aggregation (Hybrid LOD):** Micro (individual people) and Macro (bands, cities, countries) share a synchronized stat model that adapts cleanly to zoom level and camera focus.
  3. **Data-Driven Systems:** Personalities, needs, utility actions, and knowledge domains are defined in data (JSON/tables), making it easy to expand from **Basic Instincts** to **Zero Knowledge** without rewriting engine code.

---

## 2. Recommended C++ Tech Stack (AI-Friendly & Fast)

Because you are leading the architecture and using AI to write much of the C++ implementation, keeping the dependency graph small, modular, and deterministic is critical.

| Layer | Recommended Choice | Why It Fits This Project |
| :--- | :--- | :--- |
| **Language & Build** | **C++20 + CMake** | Clean modern features (`std::span`, concepts, `std::format`), universal IDE/AI support, easy dependency management via `FetchContent` or `vcpkg`. |
| **Simulation Core (`sim_core`)** | Pure C++20 + **EnTT** (or custom SoA ECS) | Decoupled from graphics. EnTT handles tens of thousands of entities/components cleanly, or a custom Structure-of-Arrays (SoA) keeps cache locality tight. |
| **2D Isometric Renderer (`game_client`)** | **SDL2/SDL3** or **Raylib** | Minimal boilerplate. Raylib is especially fast to prototype isometric tilemaps and sprite batching; SDL2/3 gives lower-level control if needed later. |
| **Director / Inspector UI** | **Dear ImGui** | Essential for a deep simulation: instant entity inspectors, personality charts, tech graphs, time controls, and heatmaps without building custom UI frameworks first. |
| **Data & Serialization** | **nlohmann/json** (configs) + binary/JSON snapshots | Human-readable definitions for traits/knowledge/recipes; fast save/load for world snapshots. |
| **Testing & Verification** | **Catch2** or **doctest** | Lets you write deterministic simulation tests (e.g., *"do 20 starving agents migrate toward food?"*, *"does dehydrate -> hydrate preserve population totals?"*). |

### Recommended Repository Layout

```text
society-sim/
├── CMakeLists.txt
├── data/                       # JSON definitions: biomes, knowledge graph, actions, traits
├── src/
│   ├── sim_core/               # Pure C++20 simulation (NO graphics/window includes)
│   │   ├── world/              # Tile grid, biomes, resources, spatial hash
│   │   ├── agents/             # Needs, personality, utility AI, memory, skills
│   │   ├── knowledge/          # Discovery, observation, teaching, tech graph
│   │   ├── hierarchy/          # Group -> Settlement -> Polity aggregation & LOD
│   │   ├── history/            # Chronicle event log
│   │   └── sim_engine.hpp/cpp  # Fixed-timestep deterministic tick loop
│   ├── sim_cli/                # Headless runner for profiling & multi-century soak tests
│   └── game_client/            # Isometric camera, sprite/tile renderer, Dear ImGui panels
└── tests/                      # Unit + deterministic integration tests
```

---

## 3. World & Isometric 2D Map Model

### Grid & Projection
- **Map Geometry:** Start with a **finite wrapping cylindrical grid** (east–west wraps seamlessly; north–south bounded by polar ice) using square grid coordinates projected into **2:1 Isometric** screen space (`screenX = (gx - gy) * halfW`, `screenY = (gx + gy) * halfH`).
- **Chunking:** Divide the world into `32×32` tile chunks for fast spatial queries, fog/LOD tracking, and dirty-chunk rendering.

### Tile Data Layers
Each tile stores lightweight packed data:
- **Physical:** Elevation, moisture, temperature $\rightarrow$ derived **Biome** (tundra, temperate forest, savanna, desert, river valley, coast).
- **Ecological:** Soil fertility, wild flora biomass (berries, tubers, timber), wildlife density (herd size, predators), mineral deposits (flint, clay, copper, iron).
- **Civilizational:** Territory owner (`PolityID` / `SettlementID`), structures (campfires, huts, farms, walls, roads), stockpile references.

### Semantic Zoom Levels
As the player zooms out, visuals and overlays swap cleanly:
1. **Micro Zoom (Tile / Person):** Individual sprites, movement paths, speech/action icons (foraging, sleeping, arguing, knapping flint), huts, campfires.
2. **Meso Zoom (Band / Settlement):** Group banners, settlement footprints, trade/foraging routes, local resource circles.
3. **Macro Zoom (Continent / Planet):** Nation borders, capital markers, army tokens, diplomatic/war arrows, and map-mode heatmaps (Population, Tech Level, Biome, Unrest).

---

## 4. Micro Simulation: Individual Humans (`Person`)

Every simulated individual has five core components:

### A. Biology, Needs & Crisis States (`0.0f` to `1.0f`, Hot SoA)
- **Vitals & Drives:** `health`, `age`, biological sex, `hunger`, `thirst`, `fatigue`, `warmth`, `social_need`.
- **Emotional / Crisis States:** `fear` (immediate danger response), `stress` (accumulating load driving Inferior Grip), `anger`, `grief`.

### B. Two-Layer Personality Model: Cold Jungian Stack + 16 Hot SoA Traits
Designed for cache-friendly C++20 SoA iteration while keeping every individual nuanced and readable:

1. **Layer 1 — Cold Cognitive Identity (`uint8_t cognitive_type[N]`, `0..15`):**
   - Maps via `constexpr TYPE_STACKS[16][4]` to a 4-function Jungian stack `[Dominant, Auxiliary, Tertiary, Inferior]` drawn from `{Ti, Te, Fi, Fe, Si, Se, Ni, Ne}`, and via `FUNCTION_TRAIT_WEIGHTS[8][16]` (`512 B`) to baseline trait deltas.
   - *Derived Display Type:* Computes the readable **16-type MBTI badge** (e.g., `INTP`, `ENTJ`) for the player inspector.
   - *Appraisal Filtering:* Perceiving (`Se/Si` vs. `Ne/Ni`) tunes memory weighting vs. novelty/delayed-payoff bias; Judging (`Te/Ti` vs. `Fe/Fi`) selects the primary morality/witness lens.
   - *Inferior Grip (Stress Inversion):* Hysteresis latch (`enter stress > 0.85f`, `exit stress < 0.65f`) shifts active multipliers toward the 4th (`Inferior`) function under sustained extreme stress.
2. **Layer 2 — 16 Hot Behavioral Trait Columns (`-1.0f` to `+1.0f`, SoA):**
   - Seeded at spawn/maturation from the 4-function stack (`1.0f / 0.6f / 0.3f / 0.1f`) + parent inheritance + jitter:
     - **Baseline:** `aggression`, `boldness`, `altruism`.
     - **Social & Group:** `conformity`, `paranoia`, `sociability`, `deference`, `vengefulness`.
     - **Resource & Risk:** `industriousness`, `frugality`, `patience`, `curiosity`.
     - **Moral & Cognitive:** `honesty`, `pragmatism`, `empathy`, `ambition`.

### C. Skills (`0.0` to `100.0`)
Procedural competencies that improve through practice and decay slowly if unused:
- `Foraging`, `Hunting`, `Toolmaking`, `Construction`, `MeleeCombat`, `Agriculture`, `Medicine`, `Leadership`, `Teaching`.

### D. Personal Knowledge & Memory
- **Knowledge Mastery Map:** Continuous Mastery XP (`0.0` to `100.0`) per domain (see Section 5), unlocking tiered capabilities as thresholds are crossed.
- **Social Graph:** Map of `PersonID -> { affection, trust, fear, respect }`, updated by interactions (shared food, fighting together, teaching, theft, betrayal).
- **Short-Term Memory Ring Buffer:** Recent events (`"saw wolf at (120,44)"`, `"starved yesterday"`, `"learned fire from Kael"`) used to bias utility scores and form grudges or alliances.

### E. Utility AI Decision Loop
Rather than brittle `if/else` trees, every candidate action computes a continuous score:

$$\text{Score}(\text{Action}) = \text{BaseUrgency}(\text{Needs}) \times \text{PersonalityMultiplier} \times \text{ContextFactor} \times \text{KnowledgeGate}$$

- **Examples:**
  - *Forage & Examine Plants:* High when Hunger is elevated and edible flora is nearby; grants small drips of `Agriculture XP`.
  - *Experiment / Innovate:* Triggers when primary survival needs are satisfied (`Hunger < 0.4`, `Safety > 0.7`) and scales strongly with **Intuition (`N`) + Boldness**.
  - *Share Food / Teach:* Competes with *Hoard Food*; **Feeling (`F`)**, **Altruism**, and **Affection** push cooperation above selfishness.
  - *Challenge Leader / Fight:* Driven by **Aggression**, **Hunger** (resource competition), or low **Trust/Respect**.

---

## 5. Tiered Knowledge Mastery & Multi-Channel Transmission

Instead of a global player-clicked tech tree or simple binary tech flags, knowledge is **gradual, embodied in people, and eventually stored in physical and digital media**.

### A. Mastery XP & Unlock Thresholds
Each Knowledge Domain in `data/knowledge.json` (e.g., `Agriculture`, `Toolmaking`, `Firecraft`, `Medicine`, `Writing`, `Metallurgy`, `Governance`, `Computing`) tracks continuous **Mastery XP (`0.0–100.0`)**:
- **Example (`Agriculture`):**
  - Foraging and investigating wild plants earns small amounts of `Agriculture XP`.
  - **Level 1 (`10+ XP` — Basic Planting):** Can plant and tend one crop tile at a time with modest yield.
  - **Level 2 (`35+ XP` — Irrigation & Plots):** Builds organized fields, irrigation ditches, and higher-yield plots.
  - **Level 3 (`75+ XP` — Crop Rotation & Breeding):** Supports dense urban populations and surplus specialization.
- **Prerequisites & Material Gates:** Higher domains require prerequisite domain levels and nearby materials (e.g., `Metallurgy` requires `Firecraft Lv 2` + ore).

### B. Starting Presets
- **Preset 1 — Basic Instincts (First Implementation Focus):**
  - Humans spawn with starter survival domains at **Level 1**: `Foraging`, `WaterSeeking`, `NaturalShelter`, `DangerAvoidance`, `BasicSignaling`.
  - Survival is immediately viable while still primitive, letting you test grouping, tool/agriculture mastery, and early settlements right away.
- **Preset 2 — Zero Knowledge (Phase 5 Expansion):**
  - Humans spawn at **`0.0 XP` across all domains** (not even knowing which plants are edible).
  - Survival depends on **Intuition/Boldness** trial-and-error (eating unknown plants risks poisoning; encountering predators teaches danger) and rapid **Observational Learning**.

### C. Evolving Knowledge Transmission Channels
Teaching speed scales with $(\text{TeacherMastery} - \text{StudentMastery}) \times \text{TeachingSkill} \times \text{MediumBandwidth}$ (capped by the teacher's/record's level). As society advances, new communication channels unlock:

| Era / Tech Gate | Medium | Simulation & CPU Behavior |
| :--- | :--- | :--- |
| **Pre-Language / Oral** | Observation & Face-to-Face | Adjacent people around a campfire or worksite transfer Mastery XP directly. Knowledge dies if all masters perish. |
| **Writing + Paper** | Scrolls, Books & Libraries | High-mastery authors create `Book` artifacts storing `(Domain, MaxTeachableLevel)`. Literate agents visiting Libraries learn asynchronously centuries later. |
| **Printing / Radio / TV** | Mass Media | Settlements/Polities with media infrastructure broadcast selected knowledge across *all citizens in range* per day—cheap macro updates with no proximity checks. |
| **Telecom / Computing** | Global Internet | Connected Polities share a **global accessible knowledge pool**; individual uptake is gated only by literacy, Curiosity/`N`, and network access. |

---

## 6. Hierarchical Scale & Hybrid LOD Simulation

To achieve your vision—detailed individuals when zoomed in, fast multi-country simulation across a planet—every entity belongs to a **4-tier hierarchy** where higher tiers aggregate real stats from lower tiers.

```text
Tier 3: Polity / Country   (Borders, diplomacy, treaties, wars, taxes, armies)
          ▲
Tier 2: Settlement / City  (Buildings, stockpiles, laws, specialization, tech level)
          ▲
Tier 1: Band / Group       (2–30 people; shared camp, cohesion, pooled food, leader)
          ▲
Tier 0: Individual Person  (Needs, personality, skills, personal relationships, pathing)
```

### How Each Tier Holds & Updates Stats
- **Tier 1 (`Band / Group`):** Aggregates member count, age/sex distribution, average/max skills, union of group knowledge, pooled food, average personality profile, combat power, and **Cohesion** (drops if personalities clash or food runs low, causing the band to split!).
- **Tier 2 (`Settlement`):** Aggregates multiple bands/households into permanent infrastructure: housing capacity, food production/day, stored surplus, defense rating, specialization ratios (farmers/crafters/guards), and dominant cultural traits.
- **Tier 3 (`Polity / Country`):** Aggregates settlements, total manpower, treasury/surplus, diplomatic relations (`war`, `truce`, `trade`, `alliance`), army stacks, and governance type (emerges from ruler/elite personalities and unlocked social tech like `chieftainship` $\rightarrow$ `law_code` $\rightarrow$ `bureaucracy`).

### The Hybrid LOD Engine (Zoom & Camera Bubble)
At any tick, the world is partitioned into two simulation modes:

1. **Active Micro Zone (Camera Viewport + Buffer, when zoomed in):**
   - Runs **Tier 0** individual ticks (pathfinding, utility AI, person-to-person interactions).
   - Periodically rolls up summary changes into Tier 1–3 containers so macro dashboards stay accurate.
2. **Macro Statistical Zone (Outside Camera, or Whole Map when zoomed out):**
   - Skips Tier 0 individual ticks entirely.
   - Steps **Tier 1 / 2 / 3** using statistical rates derived directly from their aggregated stats:
     - *Population growth/attrition* from food surplus, shelter, medicine skill, and war casualties.
     - *Tech diffusion & discovery* from population size $\times$ average Curiosity $\times$ Teaching/Writing bonuses.
     - *Faction stability & war outcomes* from Leadership, Cohesion, Combat Power, and supply lines.

### Seamless Hydration & Dehydration (Zero History Loss)
- **Dehydrate (Micro $\rightarrow$ Macro):** When the player zooms out or pans away, Tier 0 individuals in that chunk are summarized into Tier 1/2 statistical distributions (age histogram, trait means/variances, skill pools, knowledge frequencies) **and Notable Individuals** (leaders, great inventors, warlords) are preserved as lightweight persistent records.
- **Hydrate (Macro $\rightarrow$ Micro):** When the player zooms back in, Tier 0 agents are instantiated to match the stored distributions and exact headcount, restoring all preserved Notable Individuals with their real names, memories, and traits.

---

## 7. Social Evolution: Pairing $\rightarrow$ Tribes $\rightarrow$ Cities $\rightarrow$ War

1. **Pairing & Band Formation:** Agents with compatible personalities, proximity, and high `affection/trust` pair up; offspring inherit blended personality traits and learn from parents. Bands naturally cap around ~25–40 people under primitive logistics; if **Cohesion** drops below a threshold, a dissenting subgroup splits off and migrates.
2. **Tribes $\rightarrow$ Villages $\rightarrow$ Cities:** Unlocking `food_preservation` or `agriculture` + `permanent_housing` anchors migration. Overlapping resource zones create shared camps that merge into Villages. Surplus food unlocks role specialization (full-time smiths, healers, builders, guards) $\rightarrow$ multi-district Cities.
3. **Countries & Governance:** Connected settlements sharing culture/trade or unified by conquest form a **Polity**. Governance emerges organically (e.g., high-`Aggression` conqueror forms a Warlord Chiefdom; high-`Sociability` elders form a Council).
4. **Conflict & Warfare:**
   - *Tier 1 Skirmishes:* Driven by starvation, predator/territory competition, or aggressive leaders.
   - *Tier 2 Raids:* Bands/villages steal stockpiles or capture territory.
   - *Tier 3 Organized War:* Polities raise armies from Settlement manpower, march along supply paths, fight pitched battles or sieges resolved by combat skill, equipment tech, morale, and terrain, and conclude with peace treaties, tribute, or annexation.

---

## 8. Director / Observer Mode (Initial Playable Scope)

Before adding Guided Tribe or Possess modes later, **Director Mode** serves as both the core game experience and your ultimate debugging/testing lens:
- **Time Controls:** Pause, `1x`, `5x`, `20x`, and `"Simulate N Years"` fast-forward.
- **World Inspector:** Click any tile, Person, Band, Settlement, or Country to inspect live stats, Jungian/MBTI type + Inferior Grip state + 16 behavioral trait bars, needs/emotions, Knowledge Mastery levels, relationships, and action reasoning (*"Why is Kael planting wheat? -> Hunger low, Agriculture Lv 1 (14.2 XP), Ni + patience +0.6"*).
- **Director Tools:** Spawn humans/herds, paint terrain/resources, trigger droughts/plagues/boons, spark a war, or plant a "Eureka" inspiration in an agent.
- **Chronicle Panel:** Filterable historical timeline recording major milestones (first fire, tribe founding, splits, inventions, wars, fallen empires).

---

## 9. Phased Build Roadmap (AI-Assisted C++ Workflow)

To keep complexity manageable and avoid premature optimization, build in vertical slices where every phase is playable and testable:

| Phase | Focus & Deliverable | Verification Milestone |
| :--- | :--- | :--- |
| **Phase 0: Skeleton** | CMake + C++20 + Raylib/SDL2 + Dear ImGui + `sim_core` / `game_client` split + isometric tilemap camera + Catch2 tests. | Empty procedural biome world renders in isometric 2D; headless CLI runs 1,000 empty ticks with zero crashes. |
| **Phase 1: Living Individuals** | SoA `PersonStorage` (`SlotMap` handles + `32×32` `ChunkGrid`), needs/emotions, 2-layer Jungian + 16-trait personality, Inferior Grip, Utility AI, Basic Instincts preset, foraging, drinking, resting, predator avoidance. | 30 spawned humans survive, forage, flee or defend against danger, and die of starvation/age; inspector shows MBTI badge, traits & why each person chose their action. |
| **Phase 2: Social & Knowledge** | Pairing, reproduction, family/social graph, Tier 1 `Band` formation & splitting, Mastery XP thresholds (`Firecraft`, `Toolmaking`, `Agriculture Lv 1`), face-to-face teaching. | Bands form, split when overcrowded, gain XP from foraging/experimenting, cross Lv 1 thresholds, and teach children faster as mastery grows. |
| **Phase 3: Settlements & Conflict** | Tier 2 `Settlement`, huts, stockpiles, farming plots, `Writing` + Books/Libraries, specialized roles, resource scarcity skirmishes & raids. | Primitive bands settle near rivers, farm, author/read books in libraries, and raid neighbors during droughts. |
| **Phase 4: Hybrid LOD & Director** | Active camera bubble + Macro statistical tick + Dehydrate/Hydrate with Notable Individuals + Map Modes + Chronicle. | Zooming out runs a full multi-continent world at high FPS; zooming back in restores living individuals & named leaders cleanly. |
| **Phase 5: Countries & War** | Tier 3 `Polity`, borders, diplomacy, organized armies/supply, governance emergence, Mass Media & Internet knowledge channels, plus the **Zero Knowledge** preset. | Multiple nations rise, sign treaties, wage wars, broadcast/network knowledge globally, and a "Zero Knowledge" world bootstraps from scratch. |
| **Phase 6: Extra Player Modes** | Add **Guided Lineage/Nation** mode and **Possess/Command** toggle on top of the autonomous sim. | Seamless switching between Observer, Guided, and Possess modes. |

---

## 10. Key Decisions to Confirm Before Phase 0

1. **Rendering Library:** Would you like to start with **Raylib + Dear ImGui** (fastest to get isometric tiles & debug panels on screen) or **SDL2/SDL3 + Dear ImGui** (more manual setup, maximum long-term rendering control)?
2. **Initial World Size for Phase 0–3:** Start with a **medium regional map (e.g., `256×256` tiles)** while building Micro/Meso systems, then scale to planetary wrapping maps (`1024×512+`) in Phase 4?
3. **Project Location:** Confirmed: `F:\Programming\Projects\Society Simulation Game`.
