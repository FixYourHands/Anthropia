# Game Design & Architecture Summary (`docs/gdd.md`)

Concise reference for finalized design and technical architecture decisions in **Society Simulation Game**.

## 1. Core Concept & Visual Direction
- **Genre:** Emergent zero-to-civilization society simulation spanning primitive bands, tribes, villages, cities, nations, and warfare.
- **Graphics & View:** **Isometric 2D** (`2:1` projection) with **Game Boy / Nintendo DS-level** readable sprite/tile visuals so ~95% of CPU/frame budget goes to deep simulation.
- **World Scale:**
  - **Phases 0–3:** `256×256` regional grid divided into `32×32` chunks.
  - **Phase 4+:** East–west wrapping cylindrical planet (`1024×512+`) with biome, ecology (regrowing flora/wildlife), mineral, and territory layers.
- **Semantic Zoom:** Smooth transition across **Micro** (people, huts, action icons), **Meso** (group banners, supply paths, settlements), and **Macro** (borders, armies, diplomacy/knowledge/biome heatmaps).

## 2. Technical Architecture
- **Language & Build:** C++20 + CMake; contiguous SoA storage + generational `SlotMap` handles + `doctest` unit tests + headless `sim_cli` soak runner (with `nlohmann/json` data configs planned).
- **Core / Client Split:** Pure C++20 **`sim_core`** (no graphics/UI includes) paired with **`game_client`** (Dear ImGui + thin `IRenderBackend` wrapper, keeping Raylib-to-SDL3 portability intact).

## 3. Player Modes
- **Initial Milestone (Observer / Director Mode):** Pause/`1x`–`50x`/fast-forward controls, hierarchy/entity inspector (including Utility AI reasoning), sandbox brushes (spawn people/herds, alter terrain, trigger disasters/Eureka/wars), and historical Chronicle log.
- **Phase 6 Expansion:** Guided Lineage/Nation mode and Possess/Command toggle layered over the same autonomous simulation.

## 4. 4-Tier Hierarchical Hybrid LOD
- **Hierarchy:**
  - **Tier 0 (`Person`):** Individual needs, personality, skills, knowledge mastery, memory, and pairwise social graph (`affection`, `trust`, `fear`, `respect`).
  - **Tier 1 (`Band`):** ~2–30 people; pooled food, emergent leader, **Cohesion** (low cohesion triggers splits/migration).
  - **Tier 2 (`Settlement`):** Permanent housing, stockpiles, role specialization, local laws, libraries/media.
  - **Tier 3 (`Polity`):** Multi-settlement borders, emergent governance, taxation, diplomacy (`trade`, `truce`, `alliance`, `war`), organized armies/supply.
- **Hybrid LOD Loop:** Active camera bubble simulates Tier 0 individuals; out-of-focus / zoomed-out regions step Tier 1–3 statistical rates derived from aggregated stats. The focus area is a **recorded simulation input** (a chunk set applied at a recorded tick), not camera state read mid-tick, so headless runs and replays match the client.
- **Dehydrate / Hydrate:** Store age/trait/skill/knowledge distributions plus preserved **Notable Individuals** (leaders, inventors, generals) when compressing to macro, and re-instantiate consistent individuals when zooming back in. Both draw from a keyed stream `hash(world_seed, container_id, lod_epoch)`, never from a shared generator (since audit B14 the engine has none).

## 5. Personality, Behavior & Knowledge
- **Two-Layer Hot/Cold Personality (SoA):**
  - **Cold Cognitive Identity (`1 B/person`):** `CognitiveType` (`uint8_t`, `0..15`) mapping via `TYPE_STACKS[16][4]` to a 4-function Jungian stack `[Dom, Aux, Tert, Inf]` (`Ti, Te, Fi, Fe, Si, Se, Ni, Ne`) and `FUNCTION_TRAIT_WEIGHTS[8][16]` (`512 B`), deriving a readable 16-type badge for UI inspection.
  - **16 Hot Behavioral Trait Columns (`-1.0f..1.0f`):** `aggression`, `boldness`, `altruism`, `conformity`, `paranoia`, `sociability`, `deference`, `vengefulness`, `industriousness`, `frugality`, `patience`, `curiosity`, `honesty`, `pragmatism`, `empathy`, `ambition`—seeded from the stack + jitter and stored separately from dynamic states (`hunger`, `thirst`, `fatigue`, `warmth`, `health`, `fear`, `stress`, `anger`, `grief` on `0.0f..1.0f`).
  - **Inferior Grip (Stress Inversion):** Hysteresis latch (`enter > 0.85f`, `exit < 0.65f`) shifts active multipliers toward the agent's 4th (`Inferior`) function under sustained extreme stress.
- **Decision Engine:** Staggered SoA Utility AI (`19 × 16` matrix: `BaseUrgency * TraitMult * AppraisalLens * LocalContext * KnowledgeGate * Momentum`, where `Momentum` is `1.15` for the action already running, including `Farm` and `GatherMaterial` for settled labor) with `action_lock_ticks` anti-oscillation, immediate threat interrupts (`fear` spike + lock break), and a fixed-size short-term memory ring buffer (`SlotMap` generational handles + `32×32` chunk queries).
- **Starting Presets:** **Basic Instincts** first (Phases 1–4); **Zero Knowledge** (`0.0 XP` everywhere, curiosity trial-and-error) added in Phase 5.
- **Knowledge & Media Channels:** Continuous **Mastery XP (`0.0–100.0`)** per domain unlocking capability levels (`Lv N`) at thresholds, transmitted via **Observation/Face-to-Face $\rightarrow$ Scrolls/Books/Libraries $\rightarrow$ Mass Media $\rightarrow$ Global Internet**.

## 6. Phased Delivery Plan
1. **Phase 0 — Skeleton:** CMake + C++20 `sim_core`/`game_client` split, `IRenderBackend` isometric camera, Dear ImGui shell, headless CLI, unit test harness.
2. **Phase 1 — Living Individuals:** SoA `PersonStorage` (`SlotMap` handles + `32×32` `ChunkGrid`), needs/emotions, 2-layer Jungian + 16-trait personality, Utility AI, Basic Instincts foraging/water/shelter/fleeing.
3. **Phase 2 — Social & Knowledge:** Pairing, reproduction, social graph, Tier 1 `Band` formation/splitting, Mastery XP thresholds, face-to-face teaching.
4. **Phase 3 — Settlements & Raids:**
   - **Phase 3A (Headless Foundation):** Tier 2 `SettlementStorage`, `BandId -> SettlementId` civic residency migration, territory footprints on `WorldGrid`, `Toponymic` naming, separate multi-resource stockpiles (`food`, `timber`, `stone`, `flint`, `clay`), early structures (`Hearth`, `Hut`, `Granary`, `CropPlot`, `Workshop`), and `Farm` / `GatherMaterial` Utility AI actions.
   - **Phase 3B (Client Settlements):** `WorldRenderer` territory footprints, structure sprites (`Hearth`, `Hut`, `Granary`, `CropPlot`, `Workshop`), settlement banners/minimap markers, and `InspectorPanel` Settlement Inspector.
   - **Phase 3C+:** `Writing` (gated by the `PhoneticWriting` knowledge node alone, not by Era or metals) + Books/Libraries, `Mob`/`Gang` scarcity raids, persistent grudges as social-graph edges.
5. **Phase 4 — Hybrid LOD & Director:** Active micro bubble, macro statistical ticks, Dehydrate/Hydrate, ecology LOD (only disturbed tiles stepped; daily cadence and per-chunk herd counts outside focus), map modes, Chronicle with tiered retention (Major entries kept, routine entries in a fixed ring), metals + `EraId`/`PowerLevel`, wrapping planet.
6. **Phase 5 — Countries, War & Zero Knowledge:** Tier 3 `Polity`, diplomacy, armies/supply/treaties, Mass Media & Internet diffusion, Zero Knowledge preset.
7. **Phase 6 — Extra Player Modes:** Guided Lineage/Nation and Possess/Command modes.
