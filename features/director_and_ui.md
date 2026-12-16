# Feature: Director Mode, Camera & UI

## Overview
Delivers the isometric 2D view, **Semantic Zoom**, deep inspection panels, **Director Mode** god tools (initial game mode), and future **Guided / Possess** modes.

## Core Data & Mechanics
- **Isometric 2D Camera:** Smooth pan/zoom with Game Boy / DS-level readable pixel/sprite aesthetics behind a thin `IRenderBackend` boundary (Raylib first, SDL3-swappable).
- **Semantic Zoom & Map Modes:**
  - Micro: Individual sprites, action icons, huts, hearths, granaries, crop plots, workshops, territory perimeters, campfires.
  - Meso: Group banners, settlement crests & stability bars, territory footprints, supply/forage paths.
  - Macro: Country/settlement borders, army tokens, diplomatic arrows, heatmaps (Biome, Population, Knowledge/Tech, Diplomacy).
  - **Tier rule (implemented, `render/lod_policy.hpp`):** one `LodPolicy` picks the tier from camera zoom alone, never from screen size, visible chunk count or population, so a fixed zoom looks the same on every display and never changes mid-pan. Every boundary has hysteresis:

    | Boundary | Enter | Leave |
    | :--- | :--- | :--- |
    | Micro (sorted sprite scene) | zoom ≥ 2.30 | zoom < 2.10 |
    | Meso full sprites (otherwise silhouettes) | zoom ≥ 0.85 | zoom < 0.78 |
    | Meso (from Macro markers) | zoom ≥ 0.55 | zoom < 0.50 |

  - **Frame cost (implemented):** the renderer walks only the `ChunkGrid` / `WildlifeChunkGrid` occupants of visible chunks; `VisualTracker` reads positions once per sim tick, not per frame; long Inspector lists are clipped to the rows on screen.
- **Deep Inspector (Dear ImGui):**
  - Click any Person, Band, Settlement, or Country to inspect stats, `<Name> [Leader] [MBTI]` header card (with active action present-participle badge, cognitive stack, and Band/Settlement badge), Jungian/MBTI badge + Inferior Grip state + 16 behavioral trait bars, Mastery XP levels, social links, AI action reasoning, `Highlight Group` toggle (plus automatic green glow on an inspected leader's Band/Settlement members), camera snap on person inspection, and Settlement stockpiles (`food`, `timber`, `stone`, `flint`, `clay`), structures, and residents.
  - **Planned Inspector Restructure (Next UI Task):** Add a dedicated `Health` tab in the Entity Inspector (aligned with [health_and_medicine.md](health_and_medicine.md)), add a dedicated `Band / Group` tab in the Person Inspector, and move the Personality traits section to the bottom of the `Overview` tab.
- **Director Tools:** Time controls (Pause, `1x`–`50x`, Fast-Forward N Years), spawn humans/animals, edit terrain/resources, trigger disasters or "Eureka" inspirations, spark wars.
- **Chronicle Panel:** Filterable historical timeline of discoveries, births/deaths of notable figures, city foundings, and wars. Recent routine events show in full; older ones show as per-year digest counts, and Major events are always available ([stats_and_chronicle.md](stats_and_chronicle.md), *Tiered Retention*). The client can export the full log to a file.

## Connections to Other Systems
- Reads aggregate and micro state from `sim_core` without embedding simulation logic inside rendering or ImGui callbacks.
- **Stats & Chronicle (`stats_and_chronicle.md`):** Displays individual battle/kill/crime/wealth ledgers, Notable biographies, and filtered Chronicle history.

## Implementation Checklist
- [x] Thin `IRenderBackend` + `2:1` isometric projection & camera pan/zoom
- [x] **Phase 3B:** Settlement territory footprints, structure sprites (`Hearth`, `Hut`, `Granary`, `CropPlot`, `Workshop`), Settlement crests/minimap markers, Settlement Inspector UI, leader/group green highlighting (`Highlight Group` toggle), camera snap on person inspect, and header action participle / `<Name> [Leader] [MBTI]` layout
- [ ] **Next UI Task:** Entity Inspector `Health` tab, Person Inspector `Band / Group` tab, and moving Personality traits to the bottom of the `Overview` tab
- [ ] Semantic zoom level transitions & map-mode overlays
- [x] Dear ImGui entity/hierarchy inspector + time controls
- [ ] Director sandbox brushes + Chronicle log panel
- [ ] Phase 6: Guided Lineage & Possess Ruler modes

## Brainstorm Notes
- *(Add UI widget ideas, audio/pixel-art style notes, or player-mode mechanics here.)*
