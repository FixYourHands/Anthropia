# Utility AI Action & Multiplier Matrix (`sim_core`)

Reference specification for the Phase 1–2 Utility AI scoring engine, mapping dynamic needs/emotions, the 16 SoA behavioral traits, Jungian appraisal lenses, `MemoryRingBuffer` biases, and `ChunkGrid` context into a single cache-friendly scoring loop.

## 1. Core Scoring Formula

Every candidate `ActionId` is scored uniformly without per-action `if/else` personality branches:

$$\text{Score}(A) = \text{BaseUrgency}(A) \times \text{TraitMult}(A) \times \text{AppraisalLens}(A) \times \text{LocalContext}(A) \times \text{KnowledgeGate}(A) \times \text{Momentum}(A)$$

* **Early Exit:** If `BaseUrgency(A) <= 0.001f`, `LocalContext(A) == 0.0f`, or `KnowledgeGate(A) == 0.0f`, skip remaining terms immediately.
* **Momentum & Anti-Oscillation:**
  * Multiply the agent's `current_action` by `1.15f` (`ACTIVE_ACTION_MOMENTUM`) to prevent jitter between near-tied scores.
  * Hold `action_lock_ticks` for each action's `min_lock_ticks` unless interrupted by nearby threats or combat damage (`fear` spike + lock break).

### Term Definitions
1. **`BaseUrgency(A)` (`0.0f` to `1.0f+`):**
   * Uses quadratic response curves (`x * x`) on dynamic states (`0.0f..1.0f`) so low needs stay quiet and critical needs dominate survival, plus low steady baselines (`~0.15f–0.20f`) for proactive tasks when survival needs are calm.
2. **`TraitMult(A)` (`std::exp2(std::clamp(bias, -2.0f, 2.0f))`, strictly `0.25f..4.0f`):**
   * Dot product of the agent's 16 effective traits (`-1.0f..1.0f`, including `INFERIOR_GRIP_DELTAS` when `PersonFlag::InInferiorGrip` is latched at `stress > 0.85f` until `< 0.65f`) against row `A` of `TRAIT_ACTION_WEIGHTS[ACTION_COUNT][16]` (`ACTION_COUNT` is `ActionId::Count`, currently 19).
   * `bias = 0.0f` $\rightarrow$ `1.0×`; `+1.0f` $\rightarrow$ `2.0×`; `-1.0f` $\rightarrow$ `0.5×`.
3. **`AppraisalLens(A)` (`~0.6f` to `1.5f`):**
   * Driven by `ActionTag` bitflags and `CognitiveType` (`TYPE_STACKS[cognitive_type]`):
     * **Perceiving (`Se/Si/Ne/Ni`):** `Ne` boosts `Novel`; `Ni` boosts `DelayedPayoff`; `Si` boosts actions matching positive `MemoryRingBuffer` entries, and a `ThreatSeen` memory boosts only `ThreatAction` responses, never other actions (B16a); `Se` boosts `ImmediateStimulus` / close targets.
     * **Judging (`Te/Ti/Fe/Fi`):** `Fe` boosts `GroupNorm` and penalizes `CovertOrTaboo`; `Fi` resists norm pressure on value-aligned acts; `Te` boosts productive/defensive throughput; `Ti` boosts `Experiment` and ignores arbitrary taboos.
4. **`LocalContext(A)` (`0.0f` to `1.5f`):**
   * Sourced from `32×32` `ChunkGrid` neighbor queries: resource/target presence (`0.0f` if none in range), distance falloff `1.0f / (1.0f + dist * 0.05f)`, and threat/ally ratios.
   * **Threat context (audit P2-H, B16b):** `step_people` counts once per decision `ally_count` (other people in the agent's own and adjacent chunks, from the `ChunkGrid` bucket sizes) and `threat_count` (predators within the threat radius). `ally_support = min(ally_count, 3) / 3`; `outnumbered = max(threat_count, 1) > ally_count`.
     * `Flee`: `min(1.5, 0.9 + 0.4 * (1 - health) + (outnumbered ? 0.2 : 0))`.
     * `Defend`: `0.7 + 0.3 * ally_support`.
     * `Rally`: `0.9 * ally_support`, so `0.0f` with no allies.
     * `Hunt`: `0.8` with `Toolmaking Lv 1` (armed), `0.36` without; weapon tier is context, not a knowledge gate.
5. **`KnowledgeGate(A)` (`0.0f` or `1.0f`):**
   * **Decision (audit P2-G, recorded in B6, shipped in B16b):** survival actions (`Drink`, `Forage`, `Hunt`, `Rest`, `SeekShelter`, `Flee`) are **always open** (`1.0f`) under both presets, so `ZeroKnowledge` can't lock a population out of food and water. A non-survival action is `0.0f` while its prerequisite is unmet and exactly `1.0f` once met: no partial floor, no mastery bonus above 1. Mastery shows up in outcomes (work rate, yields), not in the score.
   * Prerequisites: `Build` needs `NaturalShelter Lv 1`; `Craft` and `GatherMaterial` need `Toolmaking Lv 1`; `Teach` needs a teachable peer (`can_teach`). `Farm`'s prerequisite (`Agriculture Lv 1` or an existing `CropPlot`) lives in `can_farm`, so its gate is `1.0f`. Under `ZeroKnowledge`, `Experiment` trains the root domains, so every gate can open.
   * **XP grants follow the DAG (B6):** every XP grant goes through `SimEngine::grant_xp_with_memory`, which checks `KnowledgeRegistry::can_learn` (a present mentor's knowledge counts for Teach). If the primary domain is locked, the grant goes to the action's fallback domain if one is set and that domain is learnable (Hunt → `Toolmaking`, Craft and clay gathering → `Toolmaking`, Build → `NaturalShelter`), and otherwise to nothing. Farm has no fallback.

---

## 2. Action Metadata & Urgency Inputs

| `ActionId` | `BaseUrgency` Input | `min_lock_ticks` | `ActionTag` Flags | `LocalContext` & `KnowledgeGate` |
| :--- | :--- | :---: | :--- | :--- |
| `Drink` | `thirst * thirst` | `10` | `ImmediateStimulus` | Water tile in range; `Si` recalls known water |
| `Forage` | `hunger * hunger` | `12` | `ImmediateStimulus` | Edible flora in chunk; Basic Instincts unlocked |
| `Hunt` | `hunger * hunger` *(or `0.12f` if armed)* | `16` | `ImmediateStimulus`, `Risky` | Prey in chunk; scaled by weapon tier / `Toolmaking` |
| `Rest` | `fatigue * fatigue` | `16` | — | Bonus near shelter/fire + `(1.0f - health)` injury recovery |
| `SeekShelter` | `max(warmth_def², fear * 0.6f)` | `12` | `ImmediateStimulus` | Shelter/cover tile in chunk; non-combatant raid refuge |
| `Flee` | `fear * fear` *(threat interrupt)* | `6` | `ThreatAction`, `ImmediateStimulus` | `0.0f` if `local_threat == 0`; scales with `(1 - health)` & outnumbered |
| `Defend` | `local_threat * 0.9f` *(threat interrupt)* | `8` | `ThreatAction`, `GroupNorm` | Threat near camp/allies; scales with nearby ally count |
| `Attack` | `max(anger², grudge_mem, hunger * 0.5f)` | `8` | `ThreatAction`, `Risky` | Hostile/rival in range; boosted by negative `MemoryRingBuffer` entry (from Phase 3C also by `SocialLink::grudge`, audit P2-9) |
| `Rally` | `local_threat * 0.8f` *(threat interrupt)* | `6` | `ThreatAction`, `GroupNorm` | Allies in chunk; warns neighbors & boosts ally morale |
| `ProtectDependant` | `local_threat * dependant_danger` | `10` | `ThreatAction`, `GroupNorm` | Kin/child in threat radius; escorts toward safety |
| `Experiment` | `0.15f * calm_needs_factor` | `20` | `Novel` | Suppressed if `hunger > 0.5f` or `fear > 0.2f` |
| `Build` | `max(shelter_need * 0.7f, 0.20f * calm)` | `24` | `DelayedPayoff`, `GroupNorm` | Materials available + `PrimitiveConstruction Lv 1` |
| `Craft` | `max(tool_deficit * 0.5f, 0.18f * calm)` | `20` | `DelayedPayoff` | Materials available + `Toolmaking` tier |
| `Socialize` | `social_need * social_need` | `12` | `GroupNorm` | Friendly agent in same/adjacent chunk |
| `ShareFood` | `ally_hunger * has_surplus` | `8` | `GroupNorm` | Hungry ally/kin nearby + personal/band food surplus |
| `Teach` | `ally_skill_gap * 0.35f` | `18` | `GroupNorm`, `DelayedPayoff` | Master > novice XP in same chunk |
| `Migrate` | `max(scarcity², low_cohesion²)` | `30` | `Novel`, `DelayedPayoff` | Local resources depleted or `Band` cohesion fractured |
| `Farm` | `max(hunger * 0.6f, 0.22f * calm)` | `20` | `DelayedPayoff`, `GroupNorm` | Settled in `Settlement` + (`Agriculture Lv 1` or existing `CropPlot`) |
| `GatherMaterial` | `0.20f * calm` *(boosted by deficit)* | `18` | `ImmediateStimulus`, `DelayedPayoff` | Settled in `Settlement` with material stockpile below target reserve |

*(Where `calm_needs_factor = std::clamp(1.0f - std::max({hunger, thirst, fear}), 0.0f, 1.0f)`.)*

---

## 3. `TRAIT_ACTION_WEIGHTS[19][16]` Reference Matrix

Columns match `TraitId` order (`0..15`):
`Agg` (Aggression), `Bold` (Boldness), `Alt` (Altruism), `Conf` (Conformity), `Para` (Paranoia), `Soc` (Sociability), `Def` (Deference), `Veng` (Vengefulness), `Ind` (Industriousness), `Frug` (Frugality), `Pat` (Patience), `Cur` (Curiosity), `Hon` (Honesty), `Prag` (Pragmatism), `Emp` (Empathy), `Amb` (Ambition).

| `ActionId` | `Agg` | `Bold` | `Alt` | `Conf` | `Para` | `Soc` | `Def` | `Veng` | `Ind` | `Frug` | `Pat` | `Cur` | `Hon` | `Prag` | `Emp` | `Amb` |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| **`Drink`** | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.1` | `0.0` | `0.0` | `0.1` | `0.0` | `0.0` |
| **`Forage`** | `0.0` | `-0.1` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.3` | `0.2` | `0.1` | `0.0` | `0.0` | `0.1` | `0.0` | `0.0` |
| **`Hunt`** | `0.4` | `0.6` | `0.0` | `0.0` | `-0.1` | `0.0` | `0.0` | `0.0` | `0.2` | `0.0` | `0.2` | `0.1` | `0.0` | `0.1` | `-0.2` | `0.2` |
| **`Rest`** | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `-0.3` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `-0.2` |
| **`SeekShelter`** | `-0.1` | `-0.4` | `0.0` | `0.1` | `0.4` | `0.0` | `0.1` | `0.0` | `0.0` | `0.2` | `0.0` | `-0.1` | `0.0` | `0.2` | `0.0` | `0.0` |
| **`Flee`** | `-0.2` | `-0.8` | `0.0` | `0.0` | `0.5` | `0.0` | `-0.2` | `-0.3` | `0.0` | `0.1` | `0.0` | `0.0` | `0.0` | `0.2` | `0.0` | `-0.1` |
| **`Defend`** | `0.4` | `0.7` | `0.4` | `0.2` | `-0.2` | `0.0` | `0.3` | `0.2` | `0.0` | `0.0` | `0.0` | `0.0` | `0.1` | `0.0` | `0.2` | `0.1` |
| **`Attack`** | `0.8` | `0.5` | `-0.2` | `-0.3` | `0.1` | `0.0` | `-0.2` | `0.6` | `0.0` | `0.0` | `-0.2` | `0.0` | `-0.3` | `0.1` | `-0.6` | `0.3` |
| **`Rally`** | `0.0` | `0.3` | `0.3` | `0.2` | `-0.3` | `0.6` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.1` | `0.0` | `0.4` | `0.3` |
| **`ProtectDependant`** | `0.0` | `0.3` | `0.8` | `0.1` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.2` | `-0.2` | `0.7` | `0.0` |
| **`Experiment`** | `0.0` | `0.3` | `0.0` | `-0.3` | `-0.1` | `0.0` | `-0.1` | `0.0` | `0.2` | `-0.2` | `0.2` | `0.9` | `0.0` | `0.1` | `0.0` | `0.2` |
| **`Build`** | `0.0` | `0.0` | `0.1` | `0.2` | `0.1` | `0.0` | `0.2` | `0.0` | `0.7` | `0.3` | `0.5` | `-0.1` | `0.0` | `0.2` | `0.0` | `0.2` |
| **`Craft`** | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.0` | `0.6` | `0.2` | `0.5` | `0.2` | `0.0` | `0.2` | `0.0` | `0.1` |
| **`Socialize`** | `-0.2` | `0.0` | `0.2` | `0.2` | `-0.5` | `0.8` | `0.1` | `0.0` | `-0.1` | `0.0` | `0.0` | `0.1` | `0.0` | `0.0` | `0.3` | `0.1` |
| **`ShareFood`** | `-0.2` | `0.0` | `0.8` | `0.2` | `-0.3` | `0.3` | `0.1` | `-0.1` | `0.0` | `-0.5` | `0.0` | `0.0` | `0.2` | `-0.1` | `0.6` | `0.0` |
| **`Teach`** | `0.0` | `0.0` | `0.5` | `0.1` | `-0.4` | `0.5` | `0.1` | `0.0` | `0.1` | `0.0` | `0.4` | `0.2` | `0.2` | `0.0` | `0.3` | `0.2` |
| **`Migrate`** | `0.0` | `0.4` | `0.0` | `-0.4` | `0.1` | `0.0` | `-0.3` | `0.0` | `0.0` | `-0.2` | `-0.2` | `0.5` | `0.0` | `0.2` | `0.0` | `0.2` |
| **`Farm`** | `0.0` | `-0.1` | `0.1` | `0.2` | `0.0` | `0.0` | `0.1` | `0.0` | `0.7` | `0.3` | `0.6` | `-0.1` | `0.1` | `0.3` | `0.0` | `0.1` |
| **`GatherMaterial`** | `0.0` | `0.0` | `0.1` | `0.1` | `0.0` | `0.0` | `0.1` | `0.0` | `0.7` | `0.3` | `0.4` | `0.0` | `0.0` | `0.4` | `0.0` | `0.1` |

*(Total size in `sim_core`: `ACTION_COUNT × 16 × 4 bytes` (1,216 bytes at 19 actions) as a `constexpr` array.)*

---

## 4. On-Demand Inspector Explanations

Do **not** construct explanation strings in the hot Utility AI loop. Instead, when Dear ImGui inspects a selected `PersonId`, call an on-demand `explain_decision(person_id)` helper that re-evaluates the winning action and reports the top 2–3 drivers:
* `BaseUrgency` state (e.g., `fear: 0.84`, `hunger: 0.78`)
* Top 2 non-zero `effective_trait[t] * TRAIT_ACTION_WEIGHTS[A][t]` terms
* Whether `InInferiorGrip` is active (and which Inferior function is driving the delta)
* Key `LocalContext` / `KnowledgeGate` modifier (e.g., `ally_in_danger`, `Agriculture Lv 1`)
