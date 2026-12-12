# Feature: Behavior, Needs & Decision-Making

## Overview
Controls moment-to-moment individual human autonomy using biological drives, short-term memory, and a **Utility AI** scoring loop.

## Core Data & Mechanics
- **Biological Needs (`0.0` to `1.0`):** Hunger, thirst, fatigue/sleep, warmth/exposure, safety, social belonging, health/injuries.
- **Utility AI Action Evaluation:**
  - Candidate actions: `Forage`, `Drink`, `Rest`, `SeekShelter`, `Flee`, `Hunt`, `Craft`, `Build`, `Experiment`, `Socialize`, `Teach`, `ShareFood`, `Attack`, `Migrate`.
  - Score = `NeedUrgency * PersonalityMultiplier * LocalContext * KnowledgeGate`.
  - Staggered AI evaluation (e.g., 2–4 decisions per simulated game-second per active agent, plus immediate interrupt on danger).
- **Short-Term Memory Ring Buffer:** Stores recent high-impact events (predator sightings, starvation, gifts, attacks) to bias immediate choices and avoid oscillating behavior.
- **Action Reasoning String (Debug/Inspector):** Exposes the top 2–3 contributing factors behind the current action.

## Connections to Other Systems
- **Personality (`personality.md`):** Shapes action weights and risk tolerance.
- **Knowledge (`knowledge_and_education.md`):** Gates which actions are possible and how efficient they are.
- **World (`world_and_ecology.md`):** Tile temperature, flora/fauna, water, and hazards drive context scores.

## Implementation Checklist
- [ ] `PersonNeeds` component with fixed-timestep decay & clamping
- [ ] Action catalog + data-driven Utility AI scorer
- [ ] Interrupt triggers (predator nearby, combat hit, critical thirst/hunger)
- [ ] Short-term memory ring buffer + inspector "Why is this person doing X?" readout

## Brainstorm Notes
- *(Add new daily actions, hobbies, vices, or mood/stress ideas here.)*
