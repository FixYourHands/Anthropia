# Feature: Behavior, Needs & Decision-Making

## Overview
Controls moment-to-moment individual human autonomy using biological drives, emotional/stress states, short-term memory, and a cache-friendly SoA **Utility AI** scoring loop.

## Core Data & Mechanics
- **Hot Dynamic State Arrays (`0.0f` to `1.0f`, SoA):**
  - **Biological Needs:** `hunger`, `thirst`, `fatigue`, `warmth`, `health`, `social_need`.
  - **Emotional & Crisis States:** `fear` (immediate danger response), `stress` (sustained load driving Inferior Grip hysteresis at `> 0.85f` / `< 0.65f`), `anger`, `grief`.
- **Utility AI Action Evaluation (Hot Loop):**
  - Candidate actions: `Forage`, `Drink`, `Rest`, `SeekShelter`, `Flee`, `Hunt`, `Craft`, `Build`, `Experiment`, `Socialize`, `Teach`, `ShareFood`, `Attack`, `Defend`, `Rally`, `ProtectDependant`, `Migrate`, `Farm`, `GatherMaterial`.
  - Score = `BaseUrgency * TraitMult * AppraisalLens * LocalContext * KnowledgeGate * Momentum` (`Momentum` is `ACTIVE_ACTION_MOMENTUM` = `1.15f` for the agent's current action and `1.0f` otherwise; full `19 × 16` weight table and response curves live in [utility_ai_matrix.md](utility_ai_matrix.md)).
  - Reads **only** packed SoA trait columns (`-1.0f..1.0f`), dynamic state arrays (`0.0f..1.0f`), and `32×32` spatial chunk neighbors—no virtual dispatch or string lookups.
  - **Anti-Oscillation & Threat Interrupts:** Staggered evaluation (2–4 decisions per simulated game-second) pairs with a short `action_lock_ticks` commitment window to prevent ping-ponging. Nearby threats or damage immediately break `action_lock_ticks`, spike `fear`, add `stress`, and force re-scoring.
- **Short-Term Memory Ring Buffer:** Fixed-capacity per-person buffer (`std::array<MemoryEntry, 8>`) storing recent high-impact events with generational `PersonId` / `TileCoord` references (predator/raid sightings, starvation, gifts, attacks) to bias choices. The buffer is short-term: a new event overwrites the oldest. A lasting grudge is written to the `grudge` value of the holder's `SocialLink` instead (planned Phase 3C, audit P2-9; `DECISIONS.md` §4, *Spec-Drift Contract*, item 6).
- **Action Reasoning String (Debug/Inspector):** Computed on-demand only for the selected entity in the UI, exposing the top 2–3 contributing factors behind the current action.

## Connections to Other Systems
- **Personality (`personality.md`):** Supplies the 16 SoA trait columns, Judging/Perceiving appraisal lenses, and Inferior Grip stress overrides.
- **Knowledge (`knowledge_and_education.md`):** Gates which actions are possible and how efficient they are.
- **Combat (`combat_and_warfare.md`):** Drives divergent crisis behavior during raids (`Defend`/`Attack` vs. `Rally` vs. `ProtectDependant` vs. `Flee`).
- **Health & Medicine (`health_and_medicine.md`):** Limb injuries (`LimbHealth`), `pain`, `bleed_rate`, and active diseases feed `stress` (Inferior Grip) and modulate movement/work efficiency and `Rest`/`SeekShelter` urgency.
- **World (`world_and_ecology.md`):** Tile temperature, flora/fauna, water, and hazards drive `LocalContext` via chunk queries.

## Implementation Checklist
- [x] `PersonStorage` SoA dynamic state vectors (`needs`, `fear`, `stress`, `anger`, `grief`) with fixed-timestep decay & clamping
- [x] `SlotMap` generational ID handles (`PersonId`) + `32×32` `ChunkGrid` spatial buckets
- [x] Action catalog + SoA Utility AI scorer + `action_lock_ticks` anti-oscillation
- [x] Threat/damage interrupt triggers (`fear` spike + `stress` accumulation + lock break)
- [x] Fixed-size `MemoryRingBuffer` + on-demand inspector "Why is this person doing X?" readout

## Brainstorm Notes
- *(Add new daily actions, hobbies, vices, or mood/stress ideas here.)*
