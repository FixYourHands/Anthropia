# Feature: Combat, Conflict & Warfare

## Overview
Handles violence, tactical grouping, and conflict across all simulation scales—from single-person self-defense, pairs, street mobs, and criminal gangs up to tribal raids, sieges, and multi-nation wars.

To support rich informal street/band conflict alongside intricate national militaries without duplicating movement/combat code or tangling `if (is_military)` branches, the architecture splits **who forms the group and why** into two separate domains over **one shared low-level tactical execution layer**.

## Core Data & Mechanics

### 1. Three-Layer Conflict Architecture
- **Shared Low-Level Tactical Layer (`TacticalUnit` / `Party` Primitive — Tier 0–1 Execution):**
  - Reused by *both* informal groups and military squads whenever agents move and fight together inside the micro camera bubble.
  - Handles group movement cohesion (follow leader/anchor, spacing, basic formation/flanking), shared waypoint/target selection, group morale checks (`Rally` vs. `Flee`/`Rout`), and Tier 0 damage/weapon/`LimbHealth`/`fear` interrupts.
- **Domain A — Informal & Emergent Conflict Groups (`InformalGroup`, Planned Phase 3C):**
  - Bottom-up, organic groupings layered *on top of* civic residency (see [social_and_hierarchy.md](social_and_hierarchy.md)):
    - **Pairs & Hunting/Escort Parties:** Small, short-lived trust/affection links (`2–6` people) sharing protection, foraging, or travel.
    - **Mobs & Riot Crowds:** Volatile, temporary crowds sparked by acute crisis, injustice, or `anger`/`fear` contagion around high-`aggression`/`boldness` instigators; dissolve automatically once the crisis, target, or timer decays.
      - **Linear contagion (audit P1-6):** Contagion is never pairwise. Per chunk and per check, one pass sums instigator `anger`/`fear`, and a second pass scores each candidate against that sum, so a 1,000-person chunk costs O(k), not about 1M pair checks. This is the same pattern as disease contagion (`DECISIONS.md` §4, item 7).
    - **Gangs & Raider Bands:** Semi-permanent informal factions organized around a charismatic/feared boss, hideout/turf, extortion/smuggling, or scarcity raids; funded via loot/illicit wealth rather than state taxation, with loyalty governed by `fear`, `respect`, and `wealth` splits.
      - **Grudges and vendettas (audit P2-9):** A person's lasting grudge is a `grudge` value on their `SocialLink` to the target, not a `MemoryRingBuffer` entry, so 8 newer memories can't erase it. A gang's vendetta is a small fixed list on the gang record keyed by the target's `HistoricalFigureId`; starting one makes the target Notable, so the gang still finds them after Dehydrate/Hydrate (`DECISIONS.md` §4, *Spec-Drift Contract*, item 6).
  - **Characteristics:** Fluid join/leave via Utility AI, ad-hoc personal gear/looting, zero formal rank hierarchy, and fragile morale unless bolstered by high `vengefulness`/`boldness` or boss `fear`.
- **Domain B — Institutional Country Militaries (`Polity` Forces, Phase 5):**
  - Top-down, state-organized forces tied to a Tier 3 `Polity` and its `Settlement` manpower/economy/laws:
    - **Order of Battle (OOB) & Command Chain:** Multi-echelon structure (`Army` $\rightarrow$ `Company`/`Cohort` $\rightarrow$ tactical `Squad`s) with appointed/promoted commanders (`Te`, `ambition`, `battles_won`) and `OrderCompliance` gating.
    - **Doctrine & Martial Subculture ([culture.md](culture.md)):** Per-army `SubcultureOverlay` defining preferred weapons (`TechUtility`), formations (phalanx, skirmish, shock cavalry, combined arms), engagement rules, and surrender/prisoner norms.
    - **Logistics, Training & Mobilization:** Recruitment/conscription pools from settlements (directly impacting farm/workshop labor), drill/unit cohesion, supply trains/depots, camp attrition/disease, war exhaustion, and demobilization.
    - **Priority Invariant:** Active military duty overrides informal mob/gang participation while deployed, preventing contradictory group states.

### 2. Individual Combat & Crisis Reactions (Tier 0)
- Weapon/tool tier (bare hands $\rightarrow$ flint/spear $\rightarrow$ bronze/iron $\rightarrow$ firearms/modern), governed by `TechUtility(T)` in [era_progression.md](era_progression.md).
- Health, injury/bleeding states, stamina, immediate `fear` spike vs. `boldness`, and sustained `stress` (which can trigger **Inferior Grip** reactions during prolonged raids or battles).
- Divergent raid/threat actions: `Defend`/`Attack` (high `boldness`/`aggression`/`vengefulness`), `Rally` (warn & boost nearby morale via `Fe`/`sociability`), `ProtectDependant` (`altruism`/`empathy` + kinship), `SeekShelter`, or `Flee` (high `fear`/`paranoia`, low `boldness`).
- `MeleeCombat` / ranged skill & tactical modifiers (`Te`/`Ti` tactics, terrain cover, group flanking).

### 3. Raids, Organized Warfare & Hybrid LOD
- **Raids & Skirmishes (Tier 1–2):**
  - Triggered by famine/scarcity, gang turf disputes, border friction, `vengefulness` memories, or high-`aggression` leaders.
  - Objectives: drive off rivals, steal stockpiles, extort settlements, or seize territory.
- **Organized Warfare (Tier 3):**
  - Formal war declarations, strategic campaign goals, pitched battles, sieges, war exhaustion, and peace treaties (tribute, border cession, vassalage, annexation).
- **Hybrid LOD Resolution:**
  - **Informal Groups:** Transient `Pair`s and `Mob`s compress into `Settlement` unrest/crime rates on `Dehydrate` (preserving Notable gang bosses/outlaws); persistent `Gang`s retain macro presence/strength counters. Gang bosses, outlaws with bounties and commanders are must-keep Notables referenced by `HistoricalFigureId`, so the gang, bounty or army still finds them after Hydrate (`DECISIONS.md` §4, items 1, 3 and 5).
  - **Militaries:** `Army` entities persist continuously at Tier 3 Macro LOD outside the focus bubble—stepping strategic movement, supply consumption, camp attrition, and statistical battle resolution—and hydrate their `Squad`s into Tier 0 tactical units when zoomed in.

## Connections to Other Systems
- **Social & Hierarchy ([social_and_hierarchy.md](social_and_hierarchy.md)):** Decouples civic membership (`Band`/`Settlement`/`Polity`) from active `InformalGroup` and `MilitaryUnit` affiliations, keeping `Dehydrate`/`Hydrate` headcounts exact.
- **Personality ([personality.md](personality.md)):** `aggression`, `boldness`, `paranoia`, `vengefulness`, `empathy`, `deference`, and `Inferior Grip` shape mob contagion, gang loyalty, order compliance, raid defense vs. flight, cruelty, and surrender.
- **Knowledge ([knowledge_and_education.md](knowledge_and_education.md)):** Metallurgy, tactics, fortifications, and medicine directly shape casualty rates.
- **Stats & Chronicle ([stats_and_chronicle.md](stats_and_chronicle.md)):** War losses, gang crimes, and Notable commanders/outlaws roll up into Tier 1–3 rates and spawn historical Chronicle entries.
- **Notoriety & Renown ([notoriety_and_reputation.md](notoriety_and_reputation.md)):** Drives guard/bounty-hunter pursuit of `Infamy` targets (and gang vendettas on kill), `Authority` bodyguard retinues and assassination `casus_belli`/stability shocks, hostile abduction/raid fallbacks for foreign `Scholarly` poaching, and `Martial`/group notoriety morale modifiers.
- **Communication & Media ([communication_and_media.md](communication_and_media.md)):** Governs tactical `HandSignals`/horns/smoke raid warnings, `KnownLocation` scouting/dispatch latency, supply-convoy coordination speedups, and wartime severance of telegraph/radio/postal infrastructure (forcing alternate-channel rerouting or stepwise fallback to primitive signals).
- **Culture ([culture.md](culture.md) — Phase 3C–5+):** Military subcultures define distinct fighting doctrines, preferred weapons, and rules of engagement per army/society.
- **Health & Medicine ([health_and_medicine.md](health_and_medicine.md)):** Hits target 6 body regions (`LimbHealth`), creating bleeding/fractures/amputations, limb-specific combat penalties, and camp disease attrition.
- **Power Levels & Eras ([era_progression.md](era_progression.md)):** Unlocks Era weapons based on group/country `PowerLevel` (knowledge + resources) while retiring prior-era arms only when newer tech beats them across effectiveness, supply, experience, and cultural affinity.

## Implementation Checklist
- [x] **Phase 1:** Tier 0 scalar `health` damage from predator attacks, predator threat detection, threat interrupts, and `Flee`/`Defend`/`Rally` responses
- [ ] **Phase 3C+:** `LimbHealth` injury and healing (see [health_and_medicine.md](health_and_medicine.md)) and hostile-human threat detection
- [ ] **Phase 3C:** Shared `TacticalUnit` / party movement, follow-leader cohesion, and `Pair`/hunting-party defense
- [ ] **Phase 3C:** Emotion-contagion `Mob` lifecycle + persistent `Gang`/`RaidingParty` turf, looting, and stockpile raids; `SocialLink` grudges and gang vendettas
  - `ACCEPTANCE:` `tests/test_combat.cpp`: "mob contagion is linear in chunk residents", "a gang vendetta still finds its target after Dehydrate/Hydrate"; `tests/test_social_graph.cpp`: "a grudge survives 8 newer memories and outranks a weak link at the edge cap"
- [ ] **Phase 5:** `Polity` military OOB (`Army` $\rightarrow$ `Unit`/`Squad`), conscription/mobilization, martial doctrine, supply lines, macro/micro battle resolver, and peace treaties

## Brainstorm Notes
- *(Add specific weapon eras, armor types, siege mechanics, gang extortion/smuggling loops, or war-crime/diplomacy ideas here.)*
