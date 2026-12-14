# Feature: Culture, Subcultures & Martial Doctrine *(Deferred: Phase 2–5+)*

## Overview
Models shared **values, rituals, taboos, language, religion, and ideology** across societies—and supports **nested group/subgroup subcultures** (e.g., a polity's military, priesthood, or guild having its own distinct norms and fighting culture).

> [!NOTE]
> **Implementation Timing:** Deferred until **Phase 2–3+** (`Band` and `Settlement` hosts exist). Phase 1 already provides the individual receiver hooks (`conformity`, `deference`, `honesty`, `pragmatism`, `Si`/`Ne`, and `GroupNorm`/`CovertOrTaboo` tags in [utility_ai_matrix.md](utility_ai_matrix.md)).

## Core Data & Mechanics
- **Core Cultural Pillars:**
  - **Values:** Which behavioral traits are admired or shamed (e.g., honoring `boldness`/`aggression` vs. `industriousness`/`altruism`).
  - **Taboos:** Compact bitmask of forbidden actions/targets (e.g., cannibalism, oath-breaking, theft, harming non-combatants) penalized via `conformity` / `honesty` / `Fe` / `Fi`.
  - **Rituals:** Periodic or event-triggered group actions (feasts, funerals, war dances, prayer/ceremonies) that boost `Band`/`Settlement` cohesion and relieve `stress`/`grief`.
  - **Language:** `LanguageId` + divergence/drift over isolated generations; lowers `Teach` / `Socialize` / diplomacy speed across unshared tongues until translators or `Writing` bridge the gap.
  - **Religion & Ideology:** Shared mythic/moral frameworks (`BeliefSystemId`) explaining natural events, legitimizing rulers (`Governance`), or sparking schisms/holy wars.
- **Hierarchical Subcultures (Group $\rightarrow$ Subgroup Overrides):**
  - Instead of duplicating full culture structs, subgroups (`Band`, `Settlement`, `MilitaryOrder`, `Guild`) can hold a lightweight **`SubcultureOverlay`** referencing a parent `CultureId` and overriding only deltas (e.g., stricter `deference`, unique taboos, specialized rituals).
  - **Military Subculture & Fighting Culture:**
    - Distinct per army/military institution rather than identical across all nations.
    - **Weapon & Kit Preferences:** Favored weapon classes/tiers (e.g., spear phalanx vs. skirmish bow/sling vs. heavy shock infantry vs. cavalry).
    - **Tactical Doctrine:** Skirmish/ambush vs. shield-wall formation vs. aggressive shock charge vs. siege/attrition focus.
    - **Martial Ethos:** Surrender/prisoner norms, loot/pillage rules, and courage/retreat thresholds layered onto soldiers' `OrderCompliance` and `Defend`/`Attack`/`Rally` weights.

## Connections to Other Systems
- **Personality & Behavior (`personality.md`, `utility_ai_matrix.md`):** `conformity`, `deference`, `honesty`, `pragmatism`, and `Si`/`Ne` govern how strongly an individual obeys, adopts, or rebels against cultural/subcultural norms (`GroupNorm` & `CovertOrTaboo`).
- **Social (`social_and_hierarchy.md`):** `Band`, `Settlement`, and `Polity` host `CultureId` and subgroup `SubcultureOverlay` records; cultural friction affects cohesion and diplomacy.
- **Combat (`combat_and_warfare.md`):** Military subcultures shape Tier 0 soldier equipment/tactics and Tier 3 army doctrine and battle modifiers.
- **Knowledge (`knowledge_and_education.md`):** Shared language accelerates oral `Teach`; `Writing` and `Books` stabilize doctrines and languages against rapid drift.
- **Communication & Media ([communication_and_media.md](communication_and_media.md)):** `LanguageId` comprehension penalties govern `Tier 1` speech and `Tier 4+` letters/broadcasts until translators or `Writing` bridge the gap, while `Tier 0` gestures and basic `Tier 2` alarm signals work across unshared tongues.
- **Naming & Lineages ([naming_and_lineages.md](naming_and_lineages.md)):** `LanguageId` drives phonetic/syllable name generation and daughter-dialect drift, while `CultureId` and `SubcultureOverlay` define `Mononym`/`TwoPart`/`ThreePart` naming rules, offspring inheritance, and `Gang`/order aliases.

## Implementation Checklist *(Future)*
- [ ] Phase 2–3: `CultureId`, `TabooMask`, `ValueWeights`, and `GroupNorm` hook into Utility AI `AppraisalLens`
- [ ] Phase 3: Ritual events (`cohesion` / `stress` recovery) + `SubcultureOverlay` inheritance for subgroups
- [ ] Phase 4–5: `LanguageId` divergence, `BeliefSystemId` (religion/ideology), and **Military Subculture** (weapon preferences + tactical doctrine)

## Brainstorm Notes
- *(Capture specific ritual types, martial doctrines like Spartan-style phalanx vs. steppe horse-archers, taboo ideas, or schism triggers here.)*
