# Architecture & Design Decisions Log

Summary of the finalized engineering, game design, and workflow decisions for **Anthropia** *(formerly working title Society Simulation Game)*, kept synchronized with the per-domain specifications in `features/`.

## 1. Visual Style & World Projection
- **Graphics Style:** `2:1` Isometric 2D with Game Boy / Nintendo DS-level readable sprite and tile visuals so rendering stays lightweight and ~95% of CPU budget remains available for deep simulation (`features/director_and_ui.md`).
- **Semantic Zoom & Map Modes:** Smooth transitions across **Micro** (sprites, huts, action icons), **Meso** (group banners, supply/forage paths, settlement footprints), and **Macro** (borders, army tokens, diplomatic arrows, Biome/Population/Knowledge/Diplomacy heatmaps).
- **World Scale & Ecology (`features/world_and_ecology.md`):**
  - Start with a `256×256` chunked (`32×32` chunks) regional grid for Phases 0–3, scaling to a full east–west wrapping cylindrical planet (`1024×512+`) in Phase 4.
  - **Hybrid Flat-SoA WorldGrid + `ChunkSummary` Cache:** Terrain/climate/biome/mineral/flora columns stored flat for cache-contiguous ecology steps (`advance_ecology`), paired with per-`32×32`-chunk `ChunkSummary` caches and `WildlifeStorage` (`Prey` / `Predator` SoA + `WildlifeChunkGrid`) for $O(1)$ AI/LOD queries.

## 2. Language, Architecture & Rendering Strategy
- **Language & Build:** Modern **ISO C++20** (`-std=c++20`, strict `-Wall -Wextra -Wpedantic -Werror -Wconversion -Wsign-conversion` / `/W4 /WX`) managed with CMake, using `doctest` for headless unit/integration tests and `sim_cli` for soak runs.
- **Core / Client Split:** Strict separation between pure C++20 **`sim_core`** (headless, zero graphics/UI includes, explicit `std::mt19937_64` determinism) and **`game_client`** (rendering, input, Dear ImGui).
- **Renderer Choice & Portability:** Confirmed **Raylib + Dear ImGui** for Phase 0 `game_client/`, wrapped behind a thin `IRenderBackend` boundary so rendering/input stay cleanly portable to SDL3 later without touching `sim_core` or ImGui panels.

## 3. Player Roles & Initial Mode
- **Long-Term Modes:** Support Observer/Director, Guided Lineage/Nation, and Possess/Command modes (`features/director_and_ui.md`).
- **Initial Milestone:** Build **Observer / Director Mode** first (time controls, semantic zoom overlays, entity/hierarchy inspector with on-demand AI reasoning, sandbox spawning/nudging brushes, Chronicle). Guided and Possess modes follow in Phase 6.

## 4. Scale, Eras & Performance (4-Tier Hybrid LOD)
- **Hierarchy (`features/social_and_hierarchy.md`):** `Tier 0: Person` $\rightarrow$ `Tier 1: Band / Group` $\rightarrow$ `Tier 2: Settlement / City` $\rightarrow$ `Tier 3: Polity / Country`. Each tier carries aggregated stats derived from lower tiers.
- **Decoupled Civic vs. Conflict Affiliations & Three-Layer Combat (`features/social_and_hierarchy.md`, `features/combat_and_warfare.md`):**
  - Separate **civic residency** (`BandId` / `SettlementId` / `PolityId`) from active **`InformalGroupId`** (`Pair`, `HuntingParty`/`RaidingParty`, emotion-contagion `Mob`, persistent `Gang`) and **`MilitaryUnitId`** (`Army` $\rightarrow$ `Company` $\rightarrow$ `Squad` with formal OOB, logistics, and martial `SubcultureOverlay`) so citizens participate in street or military conflict without corrupting settlement census or LOD totals.
  - Both domains share **one low-level `TacticalUnit` / `Party` micro tactical execution layer**, with a **priority invariant** ensuring active military deployment overrides informal mob/gang participation.
- **Hybrid LOD:** Simulate Tier 0 individuals inside the zoomed-in camera focus bubble, and step Tier 1–3 statistical rates (including macro SIR epidemiology and stat rollups) outside focus / at macro zoom.
- **LOD Determinism Contract (audit P0-1):**
  - The **focus area is a recorded simulation input**, not camera state read during a tick: a set of chunks (wrapping across the x seam) submitted to `sim_core` and recorded with the tick it takes effect, so `sim_cli`, tests and replays reproduce the same LOD transitions without a camera.
  - **Hydrate and Dehydrate never draw from `SimEngine`'s generator (`m_rng`).** Each draws from its own keyed stream, `stream_key(world_seed, lod_epoch, container_id, RngPurpose::LodHydrate / LodDehydrate)` (`src/sim_core/core/rng_stream.hpp`), so expanding or compressing one container can't shift any other random draw.
  - `SimEngine` exposes no generator accessor. Code outside the engine (client Director, tests) uses keyed streams or a local generator.
- **Dehydrate / Hydrate:** Preserve **Notable Individuals** (leaders, inventors, generals, veterans/outlaws, gang bosses, `Tier 2+` renowned figures—including limb scars/amputations, lifetime stats, and `MilestoneRingBuffer` biographies) and statistical distributions across zoom transitions so history remains consistent.
- **Power Levels, 13 Eras & Tech Obsolescence (`features/era_progression.md`):**
  - Bands, Settlements, and Polities independently compute a local `PowerLevel` (Knowledge + Resources/Infrastructure + Population) and active `EraId` (`0..12`, Early Paleolithic $\rightarrow$ Information & Digital Era), enabling asynchronous tech neighbors.
  - Early-era tasks remain fluid Utility AI roles, while later eras unlock specialized full-time roles.
  - Older weapons/tools retire only when replacement tech wins on $\text{TechUtility}(T) = \text{BasePower} \times \text{SupplyFactor} \times \text{ExperienceBonus} \times \text{CulturalAffinity}$.

## 5. Personality, Behavior, Health, Culture, Communication, Notoriety & Chronicle
- **Personality (`features/personality.md`, Two-Layer Hot/Cold SoA):** Cold `CognitiveType` (`std::uint8_t`, `0..15`) mapping to a 4-function Jungian stack `[Dom, Aux, Tert, Inf]` and `FUNCTION_TRAIT_WEIGHTS[8][16]`, expanding at spawn/maturation/inheritance into **16 hot SoA behavioral trait columns (`-1.0f..1.0f`)**, plus **Inferior Grip** stress inversion (`enter > 0.85f`, `exit < 0.65f` hysteresis).
- **Decision Making & Storage (`features/behavior_and_needs.md`, `features/utility_ai_matrix.md`):** SoA `PersonStorage` backed by typed generational `SlotMap` handles (`PersonId`, `BandId`, `SettlementId`, `PolityId`, `WildlifeId`) and `32×32` `SpatialChunkGrid` buckets; `19 × 16` Utility AI scoring (`BaseUrgency * TraitMult * AppraisalLens * LocalContext * KnowledgeGate * Momentum`, expanded in Phase 3A with `Farm` and `GatherMaterial`) with `action_lock_ticks`, immediate threat interrupts (`fear` spike separate from `stress`), 8-slot `MemoryRingBuffer`, and on-demand `explain_decision()`.
- **Phase 3A Headless Settlements (`features/social_and_hierarchy.md`, `features/naming_and_lineages.md`):** `SettlementStorage` (`SlotMap<SettlementData, SettlementId>`) with mutually exclusive civic residency (`BandId` $\rightarrow$ `SettlementId`), `WorldGrid` territory & structure tile columns (`m_settlement_owners`, `m_tile_structures`), separate stockpile resources (`food`, `timber`, `stone`, `flint`, `clay`), early structures (`Hearth`, `Hut`, `Granary`, `CropPlot`, `Workshop`), and `Toponymic` settlement/settler naming via `NameTable`.
- **Health, Limb Injuries & Disease (`features/health_and_medicine.md`, Planned Phase 2+):**
  - Two-layer Hot/Cold SoA health: hot `health`, `pain`, `bleed_rate`, 6-byte `LimbHealth` (`head`, `torso`, `left_arm`, `right_arm`, `left_leg`, `right_leg`), `injury_flags`, and `disease_flags` with an $O(1)$ healthy fast-path, paired with a sparse `SlotMap`-backed `AfflictionPool` (0 bytes for healthy people).
  - 4 disease channels (chunk-local `ChunkGrid` respiratory contagion, waterborne sanitation, wound sepsis, environmental/nutritional deficiency) collapsing into Tier 1–3 macro **SIR** rates.
- **Culture & Subcultures (`features/culture.md`, Deferred Phase 2–5+):** Shared values, `TabooMask`, rituals, `LanguageId` drift, `BeliefSystemId`, and lightweight **`SubcultureOverlay`** deltas for subgroups—including distinct **Military Subcultures** (weapon preferences, tactical doctrine, martial ethos). Phase 1 already provides individual receiver hooks (`conformity`, `deference`, `honesty`, `pragmatism`, `Si`/`Ne`, `GroupNorm`/`CovertOrTaboo`).
- **Knowledge Tree & Transmission (`features/knowledge_and_education.md`, `features/knowledge_taxonomy.md`):**
  - Starting preset: **Basic Instincts** first (Phases 1–4); **Zero Knowledge** (`0.0 XP` everywhere, Curiosity/`Ne`/`Ti` trial-and-error) in Phase 5.
  - Exhaustive cycle-checked prerequisite **DAG** across Root Tier 0 + 9 branches (data-driven `data/knowledge.json`), continuous **Mastery XP (`0.0–100.0`)**, sparse Tier 0 `KnowledgeMap`, Tier 1–3 unions/histograms, and transmission via **Observation/Face-to-Face $\rightarrow$ Scrolls/Books/Libraries $\rightarrow$ Mass Media $\rightarrow$ Global Internet**.
- **Communication, Media & Information Networks (`features/communication_and_media.md`, Planned Phase 1–5):**
  - Era- and tech-gated **8-tier communication ladder (`0..7`)**: `0` Gestures/LOS $\rightarrow$ `1` Speech/Shouting (`LanguageId` gated) $\rightarrow$ `2` Primitive Signals (drums/horns/smoke) $\rightarrow$ `3` Oral Runners $\rightarrow$ `4` `Writing` Letters $\rightarrow$ `5` `Postal` & `Print` $\rightarrow$ `6` `Telegraph` & `Telephony` $\rightarrow$ `7` `Radio` & `Internet`.
  - Enforces a **Known-Location Gate** (`ContactMemory` / `GeographicKnowledge` with stale-address forwarding trails), **infrastructure resilience** (reroute through an alternate active physical channel first, then stepwise degrade down the ladder on severance/sabotage), and macro LOD transit timers so higher comms tiers compress request/order latency while cargo moves at Era transport speed.
- **Notoriety, Infamy & Renown (`features/notoriety_and_reputation.md`, Planned Phase 2+):**
  - Event-driven 4-domain reputation (`Infamy`, `Authority`, `Scholarly`, `Martial`) mapped to `NotorietyTier` (`0..3`), keeping secret `crimes_committed` and gang-internal `respect` separate from witness-gated `known_crimes` / `bounty_value` (local persistence, slow cross-border decay).
  - Gated by `RecognitionScope` (`Local` $\rightarrow$ `Settlement` $\rightarrow$ `Regional` $\rightarrow$ `PolityWide` $\rightarrow$ `Global`), driving `Authority` bodyguard retinues and resource multipliers, assassination `casus_belli`/stability shocks, peaceful-to-abduction foreign `Scholarly` poaching, weighted group rollups, and automatic **Notable Individual** preservation for `Tier 2+` figures.
- **Event-Driven Lifetime Stats & Chronicle (`features/stats_and_chronicle.md`, Planned Phase 2+):**
  - Zero per-tick scan cost: cold SoA counters (`battles_fought`, `kills`, secret `crimes_committed` vs. witnessed `known_crimes`/`bounty_value`, era-aware `wealth`) updated only on discrete events.
  - Zero-heap-string POD `MilestoneRingBuffer` biographies stored only for **Notable Individuals**, plus periodic Tier 1–3 macro rollups feeding the global `Chronicle`.

## 6. C++20 Coding Standards & Repo Organization
- **Standards & Tooling:** `CODING_STANDARDS.md`, `.clang-format`, `.clang-tidy`, and `AGENTS.md`.
- **Conventions:**
  - `snake_case` filenames; one primary class per `.hpp`/`.cpp` pair (with documented POD/enum/template exceptions).
  - K&R attached opening braces (`BreakBeforeBraces: Attach`), 4-space indentation, 100-char limit.
  - `m_snake_case` for private/protected members; `UPPER_SNAKE_CASE` for constants (e.g., `SPEED_IN_MPH`); `PascalCase` for types/`enum class`; `snake_case` for functions/locals/public POD fields.
  - Uniform brace initialization `{}` (noting the `std::vector(count, value)` exception), `const`/`constexpr`/`[[nodiscard]]`/`noexcept`, `static_cast` over C-style casts, `enum class` with compact underlying types, and smart pointers / contiguous value storage + typed IDs instead of raw owning pointers.
- **Feature Brainstorming:** Organized into individual per-domain files under `features/`.
