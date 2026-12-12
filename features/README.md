# Feature Design Docs (`features/`)

Living feature-by-feature brainstorming and implementation checklists for **Society Simulation Game**.  
Keeping each domain in its own file prevents cluttering [game_design_and_architecture_plan.md](../game_design_and_architecture_plan.md) or [CODING_STANDARDS.md](../CODING_STANDARDS.md).

## Feature Files

| File | Scope |
| :--- | :--- |
| [personality.md](personality.md) | MBTI cognitive spectrum, primal temperament axes, inheritance |
| [behavior_and_needs.md](behavior_and_needs.md) | Needs/biology, Utility AI decision loop, short-term memory |
| [knowledge_and_education.md](knowledge_and_education.md) | Mastery XP tiers, Basic Instincts vs. Zero Knowledge, oral $\rightarrow$ internet channels |
| [social_and_hierarchy.md](social_and_hierarchy.md) | Pairing, relationships, bands $\rightarrow$ cities $\rightarrow$ countries, Hybrid LOD |
| [combat_and_warfare.md](combat_and_warfare.md) | Skirmishes, raids, armies, supply, armor/weapons, war & peace treaties |
| [world_and_ecology.md](world_and_ecology.md) | Biomes, weather/seasons, wildlife, resources, map projection |
| [director_and_ui.md](director_and_ui.md) | Isometric camera, semantic zoom, inspector, Director tools, Chronicle |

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
