# Feature: Knowledge, Skills & Education

## Overview
Models gradual, decentralized learning from ground zero (or basic survival instincts) through **Mastery XP thresholds** and evolving **transmission mediums** (oral $\rightarrow$ books $\rightarrow$ mass media $\rightarrow$ internet).

## Core Data & Mechanics
- **Domains & Mastery XP (`0.0` to `100.0`):**
  - Each domain (`Agriculture`, `Toolmaking`, `Firecraft`, `Construction`, `Medicine`, `Writing`, `Metallurgy`, `Governance`, `Computing`, etc.) unlocks tiered capabilities at thresholds (e.g., `Agriculture Lv 1` at `10 XP` = single-tile planting; `Lv 2` at `35 XP` = irrigation; `Lv 3` at `75 XP` = crop rotation).
- **Starting Presets:**
  - **Basic Instincts (First Focus):** Starter survival domains begin at `Lv 1`.
  - **Zero Knowledge:** All domains begin at `0.0 XP`; survival requires Curiosity-driven trial-and-error and observation.
- **Procedural Skills:** Practice increases execution speed and quality; slow decay if unused.
- **Multi-Channel Transmission:**
  1. **Observation & Face-to-Face:** Proximity-based learning around camps/worksites; speed scales with teacher mastery & `Teaching` skill.
  2. **Scrolls, Books & Libraries:** Literate masters author `Book` records storing `(Domain, MaxTeachableLevel)` so knowledge survives death.
  3. **Mass Media (Print/Radio/TV):** Settlement/Polity-wide broadcasts update population knowledge distributions.
  4. **Internet:** Connected polities share a global digital knowledge pool gated by literacy, Curiosity, and network access.

## Connections to Other Systems
- **Knowledge Taxonomy ([knowledge_taxonomy.md](knowledge_taxonomy.md)):** Defines the exhaustive 9-branch Knowledge Tree (from Root Tier 0 survival up through Mathematics, Physics, Psychology, Sociology, History, Law, Engineering, and AI) and its prerequisite DAG across Tiers 0–3.
- **Behavior (`behavior_and_needs.md`):** Foraging/crafting drip XP into matching domains; `Experiment` triggers breakthroughs.
- **Social (`social_and_hierarchy.md`):** Settlement & Polity tiers track aggregate knowledge histograms and libraries/media infrastructure.

## Implementation Checklist
- [ ] Data-driven `knowledge.json` schema (domains, thresholds, prerequisites, materials)
- [ ] Person `KnowledgeMap` + practice XP drip + Curiosity `Experiment` action
- [ ] Face-to-face `Teach` and passive `Observe` actions
- [ ] `Book` artifact & Library storage (Phase 3)
- [ ] Mass Media & Internet macro diffusion hooks (Phase 5)

## Brainstorm Notes
- *(Add specific tech domains, discoveries, inventions, or misinformation/rumor ideas here.)*
