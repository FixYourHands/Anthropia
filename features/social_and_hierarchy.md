# Feature: Social Graph, Hierarchy & Hybrid LOD

## Overview
Governs how individuals bond, reproduce, form informal and institutional groups, settle into cities, unite into countries, and aggregate cleanly across the **4-tier Hybrid LOD simulation**.

## Core Data & Mechanics
- **Personal Social Graph:** Pairwise `{ affection, trust, fear, respect }` plus kinship links (parents, partner, children), at most 32 links per person (the least salient non-kin link is evicted).
  - **Persistent grudges (planned Phase 3C, audit P2-9):** A lasting grudge is a fifth link value, `grudge` (`0..1`), raised by being attacked, a killed partner or kin, or a witnessed crime against kin, and decaying slowly (slower for high `vengefulness`). It counts toward salience so the edge cap keeps it. The 8-slot `MemoryRingBuffer` stays short-term. Group vendettas live on the group record keyed by `HistoricalFigureId`, and culture-level grudges in `GrievanceLedger` (`DECISIONS.md` §4, *Spec-Drift Contract*, item 6).
- **4-Tier Civic Hierarchy:**
  - **Tier 0 (`Person`):** Individual micro simulation (active in zoomed-in camera bubble).
  - **Tier 1 (`Band` — Nomadic/Early Group, ~2–30 people):** Shared camp, pooled food, emergent leader, **Cohesion** score (low cohesion triggers group splits/migration).
  - **Tier 2 (`Settlement / Village / City`):** Permanent housing (`Hut`), `Hearth`, `Granary` stockpiles (`food`, `timber`, `stone`, `flint`, `clay`), `CropPlot`s, `Workshop`s, territory footprints (`WorldGrid` tile ownership), and role specialization (`Farm`, `GatherMaterial`, `Build`, `Craft`). Local laws are planned for Phase 3C+, `EraId`/`PowerLevel` tracking for Phase 4.
    - **Phase 3A Founding & Residency Migration:** A nomadic `Band` (`>= 6` members, `cohesion >= 0.55f`) possessing `Agriculture Lv 1` or `PrimitiveConstruction Lv 1` near fresh water and fertile land founds a `Settlement`, migrating its members cleanly from `BandId` to `SettlementId` (mutually exclusive civic residency), transferring `pooled_food` into `StockpileInventory::food`, and retiring the `Band`. Unsettled adults nearby can immigrate into existing settlements with spare capacity.
  - **Tier 3 (`Polity / Country`):** Multi-settlement borders, governance type (emerges from leader traits + social tech), taxation, diplomacy (`trade`, `truce`, `alliance`, `war`).
- **Decoupled Grouping & Affiliation Model (Civic vs. Informal vs. Military):**
  - A person's **civic residency** (`BandId` / `SettlementId` / `PolityId`) is stored separately from their **active affiliations** so settled citizens can still form temporary pairs, join street mobs, belong to gangs, or enlist in armies without corrupting settlement census or LOD totals:
    - **Informal Groups (`InformalGroupId`):** Organic, bottom-up associations—`Pair`s, `HuntingParty` / `RaidingParty` groups, volatile emotion-driven `Mob`s, and persistent `Gang`s—governed by social graph edges, emotion contagion, and shared personal/illicit goals.
    - **Military Units (`MilitaryUnitId`):** Institutional `Polity`-owned formations (`Army` $\rightarrow$ `Company` $\rightarrow$ `Squad`) governed by conscription/enlistment, formal rank/command, doctrine, and state logistics (detailed in [combat_and_warfare.md](combat_and_warfare.md)).
  - **Priority & Invariant Rule:** Active military deployment takes precedence over informal mob/gang participation; both informal groups and military squads share the same low-level micro tactical movement/combat loop (`TacticalUnit`) without merging their organizational rules.
- **Hybrid LOD Sync:**
  - **Dehydrate (Micro $\rightarrow$ Macro):** Compresses out-of-focus individuals into statistical histograms (ages, traits, skills, knowledge) while preserving **Notable Individuals** (leaders, inventors, generals, prominent gang bosses). Transient `Pair`s/`Mob`s fold into `Settlement` unrest/crime rates; `Army` formations persist as Tier 3 macro entities.
  - **Hydrate (Macro $\rightarrow$ Micro):** Instantiates representative individuals matching stored distributions, restores preserved Notable Individuals, and re-expands active `Army` `Squad`s when zooming back in.
  - **Determinism Contract:** The focus area is a recorded simulation input (a set of chunks, wrapping across the x seam, applied at a recorded tick), never camera state read mid-tick. Hydrate and Dehydrate draw only from a keyed stream `stream_key(world_seed, lod_epoch, container_id, RngPurpose)` and never from `SimEngine`'s shared generator, so the same seed and the same recorded focus inputs give the same world in the client, `sim_cli` and tests (see `DECISIONS.md` §4).
  - **Unit of Dehydrate (audit P1-4):** A whole civic container (`Band` or `Settlement`) dehydrates or hydrates at once, keyed to its anchor chunk (camp or settlement center). It dehydrates only after the anchor has been outside the focus set plus `LOD_FOCUS_MARGIN_CHUNKS` for `LOD_DEHYDRATE_DELAY_TICKS` in a row, and hydrates as soon as the anchor is back in focus, so no container is half-detailed. Unaffiliated people and wildlife go into a per-chunk `WandererPool`. Hydrated people + dehydrated container headcounts + `WandererPool` headcounts always equal the total population.
  - **Notable identity (audit P1-1, P1-7):** Notables carry a never-reused `HistoricalFigureId`; a returning Notable gets a new `PersonId` that the `FigureRegistry` points at. `leader_id`, kin links touching a Notable, bounties and Chronicle subjects store the `HistoricalFigureId`. Each container holds at most `4 + population / 50` Notables; leaders, bounty targets and commanders are never demoted, idle ones are demoted to `Obscured`, and dead ones are archived. Full rules: `DECISIONS.md` §4, *LOD Identity, Notables & Side-Table Contract*.

## Connections to Other Systems
- **Personality (`personality.md`):** Drives pair bonding, leader emergence, mob contagion, gang loyalty, governance style, and schisms.
- **Power Levels & Eras (`era_progression.md`):** Each `Band`, `Settlement`, and `Polity` computes a local `PowerLevel` and `EraId` from its knowledge and resources, unlocking Era occupations and phasing out obsolete roles gradually.
- **Stats & Chronicle (`stats_and_chronicle.md`):** Rolls up battle/kill/crime/wealth counters into Tier 1–3 rates and preserves Notable Individual stats across Dehydrate/Hydrate.
- **Notoriety & Renown ([notoriety_and_reputation.md](notoriety_and_reputation.md)):** Governs gang-internal `respect`/power progression from respected crimes (even when unwitnessed publicly), `Authority` resource/security privileges, event-driven weighted group notoriety rollups on membership/milestone events, and automatic `Tier 2+` Notable Individual conservation.
- **Communication & Media ([communication_and_media.md](communication_and_media.md)):** Enforces `KnownLocation` addressing (with forwarding trails for moving targets), inter-group supply request/dispatch latency, and `Band`/`Settlement`/`Polity` diplomatic courier & telecom networks.
- **Naming & Lineages ([naming_and_lineages.md](naming_and_lineages.md)):** Governs cultural offspring name inheritance, mixed-culture household rules, `Toponymic` settlement naming, and `Dehydrate`/`Hydrate` clan-frequency conservation.
- **Crisis & Collapse ([crisis_and_collapse.md](crisis_and_collapse.md)):** Tracks institutional legitimacy, succession vacuums, polity fragmentation, and de-urbanization of failing settlements back into nomadic `Band`s.
- **Combat (`combat_and_warfare.md`):** Houses the shared tactical layer plus the separate rules for `InformalGroup` conflict (pairs, mobs, gangs, raids) and `Polity` military warfare.

## Implementation Checklist
- [x] Social relationship graph & pair-bonding/reproduction rules
- [x] Tier 1 `Band` formation, leadership selection, and cohesion splitting
- [ ] **Phase 3C:** Decoupled `InformalGroupId` (`Pair` / `Mob` / `Gang`) affiliation slot on `PersonStorage` and `SocialLink::grudge` (`MilitaryUnitId`: Phase 5)
- [x] Phase 3A: Tier 2 `Settlement` founding (`BandId` -> `SettlementId` migration), territory footprints, multi-resource stockpiles (`food`, `timber`, `stone`, `flint`, `clay`), and early structures (`Hearth`, `Hut`, `Granary`, `CropPlot`, `Workshop`)
- [ ] **Phase 4:** Dehydrate / Hydrate round-trip tests (headcount, army, & notable figure conservation)
  - `ACCEPTANCE:` `tests/test_lod.cpp`: "Dehydrate/Hydrate round trip conserves headcount per container and in the WandererPool", "a container straddling the focus edge is never half-detailed", "Notable keeps its HistoricalFigureId, leader role and kin links across Dehydrate/Hydrate", "Notables per container never exceed the cap and must-keep figures are never demoted"
- [ ] **Phase 5:** Tier 3 `Polity` borders, governance emergence, diplomacy, and institutional military linkage

## Brainstorm Notes
- See [culture.md](culture.md) for planned (Phase 3C–5+) culture, language, religion/ideology, and subgroup subculture ideas (including `SubcultureOverlay` for gangs, guilds, and military orders).
- *(Add law/crime, gang extortion/turf, or governance emergence ideas here.)*
