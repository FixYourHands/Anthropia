# Feature: Combat, Conflict & Warfare

## Overview
Handles violence and conflict across all simulation scales—from single-person self-defense and predator encounters up to tribal raids, sieges, and multi-nation wars.

## Core Data & Mechanics
- **Individual Combat & Crisis Reactions (Tier 0):**
  - Weapon/tool tier (bare hands $\rightarrow$ flint/spear $\rightarrow$ bronze/iron $\rightarrow$ firearms/modern).
  - Health, injury/bleeding states, stamina, immediate `fear` spike vs. `boldness`, and sustained `stress` (which can trigger **Inferior Grip** reactions during prolonged raids).
  - Divergent raid/threat actions: `Defend`/`Attack` (high `boldness`/`aggression`/`vengefulness`), `Rally` (warn & boost nearby morale via `Fe`/`sociability`), `ProtectDependant` (`altruism`/`empathy` + kinship), `SeekShelter`, or `Flee` (high `fear`/`paranoia`, low `boldness`).
  - `MeleeCombat` skill & tactical modifiers (`Te`/`Ti` tactics, terrain cover).
- **Raids & Skirmishes (Tier 1–2):**
  - Triggered by famine/scarcity, border friction, `vengefulness` memories, or high-`aggression` leaders.
  - Objectives: drive off rivals, steal stockpiles, seize fertile territory.
- **Organized Warfare (Tier 3):**
  - Army mobilization from settlement manpower reserves (impacts economy/farming!).
  - Supply lines, attrition, pitched battle resolution (both micro-rendered when zoomed in and statistical when macro), sieges, war exhaustion, and peace treaties (tribute, border cession, vassalage, annexation).

## Connections to Other Systems
- **Personality (`personality.md`):** `aggression`, `boldness`, `paranoia`, `vengefulness`, `empathy`, and `Inferior Grip` shape initiation, raid defense vs. flight, cruelty, and surrender.
- **Knowledge (`knowledge_and_education.md`):** Metallurgy, tactics, fortifications, and medicine directly shape casualty rates.
- **Social (`social_and_hierarchy.md`):** War losses shift polity stability and spawn historical Chronicle entries.
- **Culture (`culture.md` — Phase 3–5+):** Military subcultures define distinct fighting doctrines, preferred weapons, and rules of engagement per army/society.
- **Health & Medicine (`health_and_medicine.md`):** Hits target 6 body regions (`LimbHealth`), creating bleeding/fractures/amputations, limb-specific combat penalties, and camp disease attrition.
- **Power Levels & Eras (`era_progression.md`):** Unlocks Era weapons based on group/country `PowerLevel` (knowledge + resources) while retiring prior-era arms only when newer tech beats them across effectiveness, supply, experience, and cultural affinity.

## Implementation Checklist
- [ ] Damage, injury, healing, and morale-flee mechanics for Tier 0 agents
- [ ] Predator & hostile-human threat detection
- [ ] Band raid goal & stockpile looting (Tier 1–2)
- [ ] Polity war declaration, army marching/supply, battle resolver, and peace treaties (Tier 3)

## Brainstorm Notes
- *(Add specific weapon eras, armor types, siege mechanics, or war-crime/diplomacy ideas here.)*
