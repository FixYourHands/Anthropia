# Feature: Personality System

## Overview
Defines how each human thinks, prioritizes goals, interacts with others, and generates a readable **16-type MBTI badge** without locking every member of a type into identical behavior.

## Core Data & Mechanics
- **MBTI Cognitive Spectrum (`-1.0` to `+1.0` per axis, or 8 cognitive function floats `Se, Si, Ne, Ni, Te, Ti, Fe, Fi`):**
  - `E / I`: Social energy, diplomacy, teaching reach vs. solo focus and independent work.
  - `N / S`: Pattern-seeking and invention/experimentation vs. hands-on efficiency and tradition.
  - `T / F`: Systematic logic, engineering, and strategy vs. empathy, harmony, and morale.
  - `J / P`: Structure, planning, stockpiling, and laws vs. improvisation, wandering, and adaptability.
  - Derived 4-letter MBTI string (`INTP`, `ENTJ`, etc.) computed for the UI inspector.
- **3 Primal Temperament Axes (`-1.0` to `+1.0`):**
  - **Aggression $\leftrightarrow$ Peacefulness** (drives raiding, dominance, combat vs. compromise).
  - **Boldness $\leftrightarrow$ Caution** (drives risky exploration/experiments vs. fleeing and hoarding).
  - **Altruism $\leftrightarrow$ Self-Interest** (drives sharing food, free teaching vs. selfishness/corruption).
- **Inheritance & Drift:** Offspring blend parent traits with random mutation; major life traumas/successes can apply slight long-term drift.

## Connections to Other Systems
- **Behavior (`behavior_and_needs.md`):** Multiplies Utility AI candidate action weights.
- **Knowledge (`knowledge_and_education.md`):** `N` + `Boldness` boosts discovery; `E` + `F` boosts teaching.
- **Social (`social_and_hierarchy.md`):** Drives compatibility, faction clashes, and emergent leadership style.

## Implementation Checklist
- [ ] `PersonalityProfile` compact struct (~32–48 bytes) + MBTI label derivation
- [ ] Trait-to-Utility-AI weight multiplier table
- [ ] Trait inheritance & variation generator for births
- [ ] Inspector UI radar/bars + MBTI badge display

## Brainstorm Notes
- *(Add new personality ideas, cognitive function effects, or mental states here.)*
