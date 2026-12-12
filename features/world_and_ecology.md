# Feature: World, Biomes & Ecology

## Overview
Provides the isometric 2D physical world—terrain, climate, regenerating wild food/wildlife, mineral veins, and seasonal cycles—that drives survival, migration, and settlement placement.

## Core Data & Mechanics
- **Map Geometry:** `256×256` chunked (`32×32`) regional grid for Phases 0–3, expanding to a wrapping cylindrical planet (`1024×512+`) in Phase 4.
- **Tile Layers:**
  - Physical: Elevation, moisture, temperature $\rightarrow$ Biome (`Ocean`, `River`, `Grassland`, `Forest`, `Savanna`, `Desert`, `Mountain`, `Tundra`).
  - Ecological: Soil fertility, wild plants (berries, tubers, timber), wildlife herds & predators (with logistic regrowth and over-hunting depletion).
  - Mineral: Surface flint/stone, clay, copper, tin, iron, coal, oil.
  - Civilizational: Structures, farms, roads, territory owner ID.
- **Seasons & Weather:** Temperature/rainfall shifts alter plant regrowth, crop yields, and exposure/warmth needs.

## Connections to Other Systems
- **Behavior (`behavior_and_needs.md`):** Resource scarcity forces migration or conflict; rivers/fertile soil anchor villages.
- **Director UI (`director_and_ui.md`):** Director tools can paint biomes, spawn herds, or trigger droughts/winters.

## Implementation Checklist
- [ ] Procedural noise terrain + moisture/temperature biome generator
- [ ] `32×32` chunked spatial grid + fast neighbor lookup
- [ ] Flora regrowth & wildlife herd/predator simulation
- [ ] Seasonal cycle affecting temperature & crop growth

## Brainstorm Notes
- *(Add natural disasters, disease/plague vectors, or ocean/sailing ideas here.)*
