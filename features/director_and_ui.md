# Feature: Director Mode, Camera & UI

## Overview
Delivers the isometric 2D view, **Semantic Zoom**, deep inspection panels, **Director Mode** god tools (initial game mode), and future **Guided / Possess** modes.

## Core Data & Mechanics
- **Isometric 2D Camera:** Smooth pan/zoom with Game Boy / DS-level readable pixel/sprite aesthetics behind a thin `IRenderBackend` boundary (Raylib first, SDL3-swappable).
- **Semantic Zoom & Map Modes:**
  - Micro: Individual sprites, action icons, huts, campfires.
  - Meso: Group banners, supply/forage paths, settlement footprints.
  - Macro: Country borders, army tokens, diplomatic arrows, heatmaps (Biome, Population, Knowledge/Tech, Diplomacy).
- **Deep Inspector (Dear ImGui):**
  - Click any Person, Band, Settlement, or Country to inspect stats, Jungian/MBTI badge + Inferior Grip state + 16 behavioral trait bars, Mastery XP levels, social links, and AI action reasoning.
- **Director Tools:** Time controls (Pause, `1x`–`50x`, Fast-Forward N Years), spawn humans/animals, edit terrain/resources, trigger disasters or "Eureka" inspirations, spark wars.
- **Chronicle Panel:** Filterable historical timeline of discoveries, births/deaths of notable figures, city foundings, and wars.

## Connections to Other Systems
- Reads aggregate and micro state from `sim_core` without embedding simulation logic inside rendering or ImGui callbacks.
- **Stats & Chronicle (`stats_and_chronicle.md`):** Displays individual battle/kill/crime/wealth ledgers, Notable biographies, and filtered Chronicle history.

## Implementation Checklist
- [ ] Thin `IRenderBackend` + `2:1` isometric projection & camera pan/zoom
- [ ] Semantic zoom level transitions & map-mode overlays
- [ ] Dear ImGui entity/hierarchy inspector + time controls
- [ ] Director sandbox brushes + Chronicle log panel
- [ ] Phase 6: Guided Lineage & Possess Ruler modes

## Brainstorm Notes
- *(Add UI widget ideas, audio/pixel-art style notes, or player-mode mechanics here.)*
