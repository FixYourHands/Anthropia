# Feature Design Docs (`features/`)

Living feature-by-feature brainstorming and implementation checklists for **Anthropia** *(formerly working title Society Simulation Game)*.  
Keeping each domain in its own file prevents cluttering [game_design_and_architecture_plan.md](../game_design_and_architecture_plan.md) or [CODING_STANDARDS.md](../CODING_STANDARDS.md).

## Feature Files

| File | Scope |
| :--- | :--- |
| [personality.md](personality.md) | Two-layer Jungian stack + 16 SoA behavioral traits, Inferior Grip, inheritance |
| [behavior_and_needs.md](behavior_and_needs.md) | Needs/emotions, Utility AI loop, interrupts, short-term memory |
| [utility_ai_matrix.md](utility_ai_matrix.md) | Dedicated `19 × 16` action-trait weight matrix, response curves & lens hooks |
| [knowledge_and_education.md](knowledge_and_education.md) | Mastery XP levels, Basic Instincts vs. Zero Knowledge, oral $\rightarrow$ internet channels |
| [communication_and_media.md](communication_and_media.md) | Era-gated 8-level `CommTier` comms (gestures $\rightarrow$ internet), known-location addressing, infra rerouting & supply speedup |
| [knowledge_taxonomy.md](knowledge_taxonomy.md) | Exhaustive hierarchical Knowledge Tree (Root branch + Branches I–IX) & DAG prerequisites |
| [era_progression.md](era_progression.md) | Power levels, 13-Era progression, occupation unlocks & experience/culture-aware obsolescence |
| [social_and_hierarchy.md](social_and_hierarchy.md) | Pairing, relationships, bands $\rightarrow$ cities $\rightarrow$ countries, Hybrid LOD |
| [culture.md](culture.md) | *(Phase 3C–5+)* Emergent bottom-up culture: learned values, host norms, experience shocks, grievances, schism/syncretism, meme registry, subcultures |
| [territory.md](territory.md) | *(Phase 3C–5)* Terrain-weighted influence field, contested frontiers, marches, presence, polity union |
| [naming_and_lineages.md](naming_and_lineages.md) | Cultural naming rules (mononym/2-part/3-part), hybrid phonology/drift, offspring lineages & `NameToken` interning |
| [combat_and_warfare.md](combat_and_warfare.md) | Skirmishes, raids, armies, supply, armor/weapons, war & peace treaties |
| [health_and_medicine.md](health_and_medicine.md) | Two-layer SoA 6-region limb health, wound lifecycles, 4-vector diseases & macro SIR LOD |
| [stats_and_chronicle.md](stats_and_chronicle.md) | Event-driven lifetime stats (battles, kills, crimes, wealth), Notable biographies & macro rollups |
| [notoriety_and_reputation.md](notoriety_and_reputation.md) | 4-domain notoriety (`Infamy`, `Authority`, `Scholarly`, `Martial`), bounties, security, poaching & group rollups |
| [crisis_and_collapse.md](crisis_and_collapse.md) | Non-corrupt societal regression, upkeep overload, Dark Ages, succession/plague cascades & fragmentation |
| [world_and_ecology.md](world_and_ecology.md) | Biomes, weather/seasons, `SpeciesDef` wildlife, prehistoric $\rightarrow$ modern turnover & domestication, resources, map projection |
| [space_and_offworld.md](space_and_offworld.md) | *(`BodyId` Phase 4; content Phase 7+)* Multi-body worlds (Moon, Mars), transit graph & vessels, habitats/life support, colonies & independence |
| [director_and_ui.md](director_and_ui.md) | Isometric camera, semantic zoom, inspector, Director tools, Chronicle |
| [character_appearance.md](character_appearance.md) | *(Planned, client-side)* Indexed-palette person sprites, whole-outfit bodies + head/held-item overlays, one-batch palette shader |

## Template for New Feature Files

```markdown
# Feature: <Name>

## Overview
What this system does and why it exists.

## Core Data & Mechanics
- Key stats, states, and rules.

## Connections to Other Systems
- What feeds into this system and what it affects.

## Implementation Checklist
- [ ] Sub-feature / milestone 1
- [ ] Sub-feature / milestone 2

## Brainstorm Notes
- Raw ideas go here.
```
