# Feature: Combat, Conflict & Warfare

## Overview
Handles violence and conflict across all simulation scales—from single-person self-defense and predator encounters up to tribal raids, sieges, and multi-nation wars.

## Core Data & Mechanics
- **Individual Combat (Tier 0):**
  - Weapon/tool tier (bare hands $\rightarrow$ flint/spear $\rightarrow$ bronze/iron $\rightarrow$ firearms/modern).
  - Health, injury/bleeding states, stamina, morale/retreat threshold (driven by `Caution` vs. `Boldness`).
  - `MeleeCombat` skill & tactical modifiers (`T` trait, terrain cover).
- **Raids & Skirmishes (Tier 1–2):**
  - Triggered by famine/scarcity, border friction, revenge memories, or high-`Aggression` leaders.
  - Objectives: drive off rivals, steal stockpiles, seize fertile territory.
- **Organized Warfare (Tier 3):**
  - Army mobilization from settlement manpower reserves (impacts economy/farming!).
  - Supply lines, attrition, pitched battle resolution (both micro-rendered when zoomed in and statistical when macro), sieges, war exhaustion, and peace treaties (tribute, border cession, vassalage, annexation).

## Connections to Other Systems
- **Personality (`personality.md`):** `Aggression`, `Caution`, and `T/F` affect initiation, cruelty, and surrender.
- **Knowledge (`knowledge_and_education.md`):** Metallurgy, tactics, fortifications, and medicine directly shape casualty rates.
- **Social (`social_and_hierarchy.md`):** War losses shift polity stability and spawn historical Chronicle entries.

## Implementation Checklist
- [ ] Damage, injury, healing, and morale-flee mechanics for Tier 0 agents
- [ ] Predator & hostile-human threat detection
- [ ] Band raid goal & stockpile looting (Tier 1–2)
- [ ] Polity war declaration, army marching/supply, battle resolver, and peace treaties (Tier 3)

## Brainstorm Notes
- *(Add specific weapon eras, armor types, siege mechanics, or war-crime/diplomacy ideas here.)*
