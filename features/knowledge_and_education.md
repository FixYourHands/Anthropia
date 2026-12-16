# Feature: Knowledge, Skills & Education

## Overview
Models gradual, decentralized learning from ground zero (or basic survival instincts) through **Mastery XP thresholds** and evolving **transmission mediums** (oral $\rightarrow$ books $\rightarrow$ mass media $\rightarrow$ internet).

## Core Data & Mechanics
- **Domains & Mastery XP (`0.0` to `100.0`):**
  - Each domain (`Agriculture`, `Toolmaking`, `Firecraft`, `PrimitiveConstruction`, `Medicine`, `Writing`, `Metallurgy`, `Governance`, `Computing`, etc.) unlocks capability levels at thresholds (e.g., `Agriculture Lv 1` at `10 XP` = founding gate & `CropPlot` planting/harvesting; `Lv 2` at `35 XP` = improved yield & moisture resilience; `Lv 3` at `75 XP` = fertility-preserving crop rotation; `PrimitiveConstruction Lv 1` at `10 XP` = founding gate & `Hearth`/`Hut`/`Granary`/`Workshop` construction).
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
- **Knowledge Taxonomy ([knowledge_taxonomy.md](knowledge_taxonomy.md)):** Defines the exhaustive 9-branch Knowledge Tree (from `KnowledgeBranch::Root` survival up through Mathematics, Physics, Psychology, Sociology, History, Law, Engineering, and AI) and its prerequisite DAG across Tiers 0–3.
- **Behavior (`behavior_and_needs.md`):** Foraging/crafting drip XP into matching domains; `Experiment` triggers breakthroughs.
- **Social (`social_and_hierarchy.md`):** Settlement & Polity tiers track aggregate knowledge histograms and libraries/media infrastructure.
- **Notoriety & Renown ([notoriety_and_reputation.md](notoriety_and_reputation.md)):** High Mastery XP, discoveries, and authored books raise `Scholarly` notoriety; `RecognitionScope` spreads along Oral $\rightarrow$ Books $\rightarrow$ Mass Media $\rightarrow$ Internet channels, unlocking `Teach` attraction and foreign poaching (peaceful recruitment offers first, escalating to raids/abduction on refusal).
- **Communication & Media ([communication_and_media.md](communication_and_media.md)):** Gates `CommTier` `0..7` communication channels (gestures/speech $\rightarrow$ `Writing` letters $\rightarrow$ `Postal`/`Print` $\rightarrow$ `Telegraph`/`Radio`/`Internet`), enforces `Writing` literacy / `scribe_archivist` requirements, and ties transmission speed to active physical infrastructure.
- **Crisis & Collapse ([crisis_and_collapse.md](crisis_and_collapse.md)):** Specialist mortality, foreign brain drain, and library destruction cause Dark Age knowledge loss, while surviving `Book`s and ruins speed later rediscovery.

## Implementation Checklist
- [ ] Data-driven `knowledge.json` schema (domains, thresholds, prerequisites, materials)
- [x] Person `KnowledgeMap` + practice XP drip + Curiosity `Experiment` action
- [x] Face-to-face `Teach` and passive `Observe` actions
- [x] **Phase 3A:** `Agriculture` (`CropPlot` lifecycle + `Lv 3` fertility preservation) and `PrimitiveConstruction` (`Hearth`/`Hut`/`Granary`/`Workshop`) execution gates
- [ ] **Phase 3C:** `PhoneticWriting` domain (`SpokenLanguage` + `Counting`, `Settlement` members only; no Era or metal gate, audit P2-2) + `Book` artifact & Library storage
- [ ] Mass Media & Internet macro diffusion hooks (Phase 5)

## Brainstorm Notes
- *(Add specific tech domains, discoveries, inventions, or misinformation/rumor ideas here.)*
