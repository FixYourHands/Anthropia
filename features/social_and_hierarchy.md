# Feature: Social Graph, Hierarchy & Hybrid LOD

## Overview
Governs how individuals bond, reproduce, form groups, settle into cities, unite into countries, and aggregate cleanly across the **4-tier Hybrid LOD simulation**.

## Core Data & Mechanics
- **Personal Social Graph:** Pairwise `{ affection, trust, fear, respect }` plus kinship links (parents, partner, children).
- **4-Tier Hierarchy:**
  - **Tier 0 (`Person`):** Individual micro simulation (active in zoomed-in camera bubble).
  - **Tier 1 (`Band / Group`, ~2–30 people):** Shared camp, pooled food, emergent leader, **Cohesion** score (low cohesion triggers group splits/migration).
  - **Tier 2 (`Settlement / Village / City`):** Permanent housing, stockpiles, role specialization (farmers, smiths, guards, scholars), territory radius, local laws.
  - **Tier 3 (`Polity / Country`):** Multi-settlement borders, governance type (emerges from leader traits + social tech), taxation, diplomacy (`trade`, `truce`, `alliance`, `war`).
- **Hybrid LOD Sync:**
  - **Dehydrate (Micro $\rightarrow$ Macro):** Compresses out-of-focus individuals into statistical histograms (ages, traits, skills, knowledge) while preserving **Notable Individuals** (leaders, inventors, generals).
  - **Hydrate (Macro $\rightarrow$ Micro):** Instantiates representative individuals matching stored distributions + restores preserved Notable Individuals when zooming back in.

## Connections to Other Systems
- **Personality (`personality.md`):** Drives pair bonding, leader emergence, governance style, and schisms.
- **Power Levels & Eras (`era_progression.md`):** Each `Band`, `Settlement`, and `Polity` computes a local `PowerLevel` and `EraId` from its knowledge and resources, unlocking Era occupations and phasing out obsolete roles gradually.
- **Stats & Chronicle (`stats_and_chronicle.md`):** Rolls up battle/kill/crime/wealth counters into Tier 1–3 rates and preserves Notable Individual stats across Dehydrate/Hydrate.
- **Combat (`combat_and_warfare.md`):** Escalates from Tier 1 skirmishes to Tier 3 wars.

## Implementation Checklist
- [ ] Social relationship graph & pair-bonding/reproduction rules
- [ ] Tier 1 `Band` formation, leadership selection, and cohesion splitting
- [ ] Tier 2 `Settlement` founding, stockpiles, and job specialization
- [ ] Dehydrate / Hydrate round-trip tests (headcount & notable figure conservation)
- [ ] Tier 3 `Polity` borders, governance emergence, and diplomacy

## Brainstorm Notes
- See [culture.md](culture.md) for deferred (Phase 2–5+) culture, language, religion/ideology, and subgroup subculture ideas.
- *(Add law/crime or governance emergence ideas here.)*
