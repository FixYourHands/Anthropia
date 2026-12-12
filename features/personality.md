# Feature: Personality System

## Overview
Defines how each human thinks, prioritizes goals, reacts under acute stress, and generates a readable **16-type Jungian / MBTI badge** without locking every member of a type into identical behavior. Uses a **Two-Layer Hot/Cold SoA** architecture so the hot Utility AI loop reads only flat `float` arrays.

## Core Data & Mechanics
- **Layer 1 — Cognitive Identity (Cold, 1 Byte/Person):**
  - `CognitiveType` (`std::uint8_t`, `0..15`) mapping via `constexpr TYPE_STACKS[16][4]` to a 4-function Jungian stack `[Dominant, Auxiliary, Tertiary, Inferior]` drawn from `{Ti, Te, Fi, Fe, Si, Se, Ni, Ne}`.
  - Precomputed `constexpr FUNCTION_TRAIT_WEIGHTS[8][16]` (`512` bytes) maps cognitive functions to baseline behavioral trait deltas.
  - Derived 4-letter type badge (`INTP`, `ENTJ`, etc.) is computed from `CognitiveType` for the UI inspector.
- **Layer 2 — 16 Behavioral Trait Axes (Hot SoA `float` Arrays, `-1.0f` to `+1.0f`):**
  - Stored in contiguous Structure-of-Arrays (SoA) columns separate from dynamic states (`hunger`, `stress`, `fear`, `anger`, `grief`).
  - **Baseline Temperament:** `aggression` (vs. peacefulness), `boldness` (vs. caution), `altruism` (vs. self-interest).
  - **Social & Group Dynamics:** `conformity` (vs. individualism), `paranoia` (vs. credulity), `sociability` (vs. solitude), `deference` (vs. defiance), `vengefulness` (vs. forgiveness).
  - **Resource, Labor & Risk:** `industriousness` (vs. sloth), `frugality` (vs. prodigality), `patience` (vs. impulsivity), `curiosity` (vs. traditionalism).
  - **Moral & Cognitive Multipliers:** `honesty` (vs. deceit), `pragmatism` (vs. dogmatism), `empathy` (vs. callousness), `ambition` (vs. contentment).

### Cognitive Function $\rightarrow$ Trait & Perception Mapping
| Function | Trait Boosts | Mechanical / Perception Hook |
| :--- | :--- | :--- |
| **`Te`** (Extraverted Thinking) | `industriousness`, `ambition`, `pragmatism` | Prioritizes group throughput, delegation, and explicit rule enforcement. |
| **`Ti`** (Introverted Thinking) | `curiosity`, `-conformity`, `paranoia` | Overrides consensus if rules contradict observed mechanics; favors solo discovery. |
| **`Fe`** (Extraverted Feeling) | `conformity`, `sociability`, `altruism` (in-group) | High utility for peacekeeping, rallying, reputation, and adherence to local taboos. |
| **`Fi`** (Introverted Feeling) | `honesty`, `-pragmatism` (dogmatism), `empathy` | Refuses value-violating acts under peer pressure; strong personal loyalty/grudges. |
| **`Se`** (Extraverted Sensing) | `boldness`, `-patience` (impulsivity), `aggression` | Heavy weight on immediate local stimuli/opportunities; discounts long-term penalties. |
| **`Si`** (Introverted Sensing) | `-curiosity` (traditionalism), `frugality`, `patience` | Heavy weight on historical memory logs; prefers proven routines, tiles, and customs. |
| **`Ne`** (Extraverted Intuition) | `curiosity`, `-frugality`, `-conformity` | Boosts novelty/exploration bonuses; tests new combinations; drops stale habits. |
| **`Ni`** (Introverted Intuition) | `patience`, `ambition`, `paranoia` | Boosts multi-step/delayed-payoff plans (farming, stockpiling); anticipates scarcity/threats early. |

- **Spawn, Maturation & Inheritance:**
  - Seed traits from weighted sum of stack (`Dom = 1.0f`, `Aux = 0.6f`, `Tert = 0.3f`, `Inf = 0.1f`) $\times$ `FUNCTION_TRAIT_WEIGHTS` + per-agent jitter (`±0.15f`), clamped to `[-1.0f, 1.0f]`.
  - Offspring derive `CognitiveType` by blending parents' 4 Jungian axis preferences with mutation, and blend parents' trait columns with the seeded stack + jitter.
- **Appraisal Filtering & Stress Inversion ("Inferior Grip"):**
  - **Perceiving (`Se`/`Si` vs. `Ne`/`Ni`)** tunes memory-log weighting vs. novelty and delayed-payoff scoring in $O(1)$ without extra spatial scans.
  - **Judging (`Te`/`Ti` vs. `Fe`/`Fi`)** selects the morality/witness-appraisal lens (group approval, personal conviction, tangible outcome, or logical consistency).
  - **Inferior Grip (Hysteresis Latch):** Tracked via `PersonFlags::InInferiorGrip`. Agents **enter** Inferior Grip when `stress > 0.85f` and **exit** only when `stress < 0.65f`, blending precomputed `INFERIOR_GRIP_DELTAS[cognitive_type]` into active multipliers until stress recovers.

## Connections to Other Systems
- **Behavior (`behavior_and_needs.md`):** Hot Utility AI reads SoA trait columns (`-1.0f..1.0f`), dynamic states (`0.0f..1.0f`), and Inferior Grip flags directly.
- **Knowledge (`knowledge_and_education.md`):** `curiosity` + `Ne`/`Ti` boosts discovery; `Fe` + `sociability` boosts teaching and rumor spread.
- **Social (`social_and_hierarchy.md`):** `conformity`, `deference`, `paranoia`, and `ambition` drive compatibility, faction schisms, and emergent leadership.
- **Combat (`combat_and_warfare.md`):** `boldness`, `aggression`, `vengefulness`, and `empathy` diverge crisis reactions (`Defend` vs. `Rally` vs. `Protect` vs. `Flee`).

## Implementation Checklist
- [ ] `cognitive_tables.hpp` (`CognitiveFunction`, `CognitiveType`, `TraitId`, `TYPE_STACKS`, `FUNCTION_TRAIT_WEIGHTS`, `INFERIOR_GRIP_DELTAS`)
- [ ] SoA `PersonStorage` cold `cognitive_type` + 16 hot `float` trait vectors (`-1.0f..1.0f`)
- [ ] Spawn seeding, inheritance & Inferior Grip hysteresis latch (`> 0.85f` / `< 0.65f`)
- [ ] Inspector UI 16-trait bars, Jungian stack badge, and Inferior Grip indicator

## Brainstorm Notes
- *(Add new cognitive-lens nuances, trauma drift rules, or mental states here.)*
