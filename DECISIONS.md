# Architecture & Design Decisions Log

Summary of the finalized engineering, game design, and workflow decisions established during initial project planning for **Society Simulation Game**.

## 1. Visual Style & World Projection
- **Graphics Style:** Isometric 2D with Game Boy / Nintendo DS-level readable sprite and tile visuals so rendering stays lightweight and ~95% of CPU budget remains available for deep simulation.
- **Map Scale Progression:** Start with a `256×256` chunked (`32×32` chunks) regional grid for Phases 0–3, scaling to a full east–west wrapping cylindrical planet (`1024×512+`) in Phase 4.

## 2. Language, Architecture & Rendering Strategy
- **Language & Build:** Modern **ISO C++20** (`-std=c++20`) managed with CMake.
- **Core / Client Split:** Strict separation between pure C++20 **`sim_core`** (headless, zero graphics/UI includes, deterministic ticks) and **`game_client`** (rendering, input, Dear ImGui).
- **Renderer Flexibility:** Wrap graphics/input behind a thin backend interface (`IRenderBackend`) so starting with Raylib + Dear ImGui stays cleanly portable to SDL3 later without touching `sim_core` or ImGui panels. *(Pending final confirmation between Raylib vs. SDL3 when starting Phase 0.)*

## 3. Player Roles & Initial Mode
- **Long-Term Modes:** Support Observer/Director, Guided Lineage/Nation, and Possess/Command modes.
- **Initial Milestone:** Build **Observer / Director Mode** first (time controls, semantic zoom overlays, entity/hierarchy inspector, sandbox spawning/nudging tools, Chronicle). Guided and Possess modes follow in Phase 6.

## 4. Scale & Performance (4-Tier Hybrid LOD)
- **Hierarchy:** `Tier 0: Person` $\rightarrow$ `Tier 1: Band / Group` $\rightarrow$ `Tier 2: Settlement / City` $\rightarrow$ `Tier 3: Polity / Country`. Each tier carries aggregated stats derived from lower tiers.
- **Hybrid LOD:** Simulate Tier 0 individuals inside the zoomed-in camera focus bubble, and step Tier 1–3 statistical rates outside focus / at macro zoom.
- **Dehydrate / Hydrate:** Preserve **Notable Individuals** (leaders, inventors, generals) and statistical distributions across zoom transitions so history remains consistent.

## 5. Personality, Behavior & Knowledge Systems
- **Personality (Two-Layer Hot/Cold SoA):** Cold `CognitiveType` (`uint8_t`, `0..15`) mapping to a 4-function Jungian stack `[Dom, Aux, Tert, Inf]` and `FUNCTION_TRAIT_WEIGHTS[8][16]`, expanding at spawn/maturation into **16 hot SoA behavioral trait columns (`-1.0f..1.0f`)** (`aggression`, `boldness`, `altruism`, `conformity`, `paranoia`, `sociability`, `deference`, `vengefulness`, `industriousness`, `frugality`, `patience`, `curiosity`, `honesty`, `pragmatism`, `empathy`, `ambition`), plus **Inferior Grip** stress inversion (`enter > 0.85f`, `exit < 0.65f` hysteresis).
- **Decision Making & Storage:** SoA `PersonStorage` backed by typed generational `SlotMap` handles (`PersonId`, `BandId`, etc.) and `32×32` chunk spatial buckets; Utility AI scoring (`NeedOrCrisisUrgency * TraitMultiplier * AppraisalLens * LocalContext * KnowledgeGate`) with `action_lock_ticks`, immediate threat interrupts (`fear` spike), and fixed-size short-term memory.
- **Starting Preset:** Focus on **Basic Instincts** first (Phase 1–4), while keeping systems data-driven so **Zero Knowledge** (Phase 5) is a clean world-gen preset.
- **Knowledge & Transmission:** Continuous **Mastery XP (`0.0–100.0`)** with unlock thresholds per domain, spreading via evolving channels: **Observation/Face-to-Face $\rightarrow$ Books/Libraries $\rightarrow$ Mass Media $\rightarrow$ Global Internet**.

## 6. C++20 Coding Standards & Repo Organization
- **Standards & Tooling:** `CODING_STANDARDS.md`, `.clang-format`, `.clang-tidy`, and `AGENTS.md`.
- **Conventions:**
  - `snake_case` filenames; one primary class per `.hpp`/`.cpp` pair (with documented POD/enum/template exceptions).
  - K&R attached opening braces (`BreakBeforeBraces: Attach`), 4-space indentation.
  - `m_snake_case` for private/protected members; `UPPER_SNAKE_CASE` for constants (e.g., `SPEED_IN_MPH`); `PascalCase` for types/`enum class`; `snake_case` for functions/locals/public POD fields.
  - Uniform brace initialization `{}` (noting the `std::vector(count, value)` exception), `const`/`constexpr`/`[[nodiscard]]`/`noexcept`, `static_cast` over C-style casts, `enum class` with compact underlying types, and smart pointers / contiguous value storage + typed IDs instead of raw owning pointers.
- **Feature Brainstorming:** Organized into individual per-domain files under `features/`.
