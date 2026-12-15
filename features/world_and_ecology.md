# Feature: World, Biomes & Ecology

## Overview
Provides the isometric 2D physical world—terrain, climate, regenerating wild food/wildlife, mineral veins, and seasonal cycles—that drives survival, migration, and settlement placement.

## Core Data & Mechanics

### 1. Terrain, Biomes & Climate
- **Map Geometry:** `256×256` chunked (`32×32`) regional grid for Phases 0–3, expanding to a wrapping cylindrical planet (`1024×512+`) in Phase 4.
- **Tile Layers:**
  - Physical: Elevation, moisture, temperature $\rightarrow$ Biome (`Ocean`, `River`, `Grassland`, `Forest`, `Savanna`, `Desert`, `Mountain`, `Tundra`).
  - Ecological: Soil fertility, wild plants (berries, tubers, timber), wildlife herds & predators (with logistic regrowth and over-hunting depletion).
  - Mineral: Surface flint/stone, clay, copper, tin, iron, coal, oil.
  - Civilizational: Structures, farms, roads, territory owner ID.
- **Seasons & Weather:** Temperature/rainfall shifts alter plant regrowth, crop yields, and exposure/warmth needs.

### 2. Wildlife Species Catalog & Prehistoric $\rightarrow$ Modern Transitions
- **Compact `SpeciesDef` Catalog (`WildlifeStorage` SoA):**
  - Rather than adding per-species code branches, `WildlifeStorage` adds a compact `std::uint16_t species_id` (`2 bytes`/animal) indexing a data-driven `SpeciesDef` table (`speed`, `size`, `meat_yield`, `hide_yield`, `aggression`, `pack_size`, `biome_mask`, `temp_range`, `reproduction_rate`).
  - Technically supports hundreds of species at zero extra CPU overhead per catalog entry (since tick cost scales only with active live animals), with **~20–45 distinct species** across the 8 biomes recommended for meaningful gameplay roles (**Small Prey**, **Herd Prey**, **Dangerous Megafauna**, **Solitary Ambush Predators**, and **Pack Predators**).
- **No Real-Time Darwinian Genetics (Use Ecological & Cultural Replacement Instead):**
  - Because human history spans thousands rather than tens of millions of years, avoid full genetic mutation/speciation engines and transition prehistoric fauna into modern fauna via **three lightweight rules**:
    1. **Climate Shift + Over-Hunting Niche Replacement:** Prehistoric megafauna (mammoths, saber-tooths, giant sloths) have slow reproduction, high cold/steppe affinity, and high meat yields. As global climate warms and human hunting tech advances (`Spear` $\rightarrow$ `Atlatl` $\rightarrow$ `Bow` in [era_progression.md](era_progression.md)), slow-breeding megafauna suffer habitat loss + over-hunting extinction, allowing fast-breeding modern fauna (deer, boars, wolves, foxes) to expand into vacated niches—while isolated mountains/islands/tundra can preserve relict populations longer.
    2. **Selective Domestication (`WildAncestor` $\rightarrow$ `DomesticatedVariant`):** Domesticable wild species link to a domesticated counterpart (`Wolf` $\rightarrow$ `Dog` in `Era 3`; `Aurochs` $\rightarrow$ `Cattle`, `Wild Boar` $\rightarrow$ `Pig`, `Mouflon` $\rightarrow$ `Sheep`, `Wild Horse` $\rightarrow$ `Domestic Horse` in `Era 4+`). Managed herds shift over generations toward docile temperament and higher milk/wool/meat/draft utility without simulating DNA.
    3. **Optional Gradual Era Turnover (`successor_species_id`):** If Era 0 spans deep prehistoric time before climate shifts alone explain turnover, `SpeciesDef` may specify a `successor_species_id` and gradual `turnover_window` so archaic and modern variants coexist smoothly during transitions instead of popping instantaneously.

## Connections to Other Systems
- **Behavior (`behavior_and_needs.md`):** Resource scarcity forces migration or conflict; rivers/fertile soil anchor villages.
- **Era Progression (`era_progression.md`):** Hunting weapon unlocks accelerate megafauna depletion; `Era 3–4` unlocks `dog_handler` and `pastoral_herder` domestication paths.
- **Director UI (`director_and_ui.md`):** Director tools can paint biomes, spawn herds, or trigger droughts/winters.
- **Crisis & Collapse ([crisis_and_collapse.md](crisis_and_collapse.md)):** Soil exhaustion from intensive farming, multi-year droughts/winters, and mineral vein depletion act as primary ecological triggers for famine and societal regression.

## Implementation Checklist
- [x] Procedural noise terrain + moisture/temperature biome generator
- [x] `32×32` chunked spatial grid + fast neighbor lookup
- [x] Flora regrowth & wildlife herd/predator simulation
- [ ] Data-driven `SpeciesDef` catalog + `species_id` column in `WildlifeStorage`
- [ ] Climate/over-hunting megafauna niche replacement, domestication variants (`WildAncestor` $\rightarrow$ `DomesticatedVariant`), and optional `successor_species_id` turnover
- [ ] Seasonal cycle affecting temperature & crop growth

## Brainstorm Notes
- *(Add natural disasters, disease/plague vectors, or ocean/sailing ideas here.)*
