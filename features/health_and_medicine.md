# Feature: Health, Limb Injuries & Disease

## Overview
Provides a cache-friendly, data-oriented **Two-Layer Hot/Cold Health System** supporting **6-region limb health**, **wound lifecycles**, and **multi-vector diseases** at Tier 0, while collapsing cleanly into **SIR epidemiological rates** and sanitation modifiers at Tiers 1–3 under Hybrid LOD.

---

## Core Data & Mechanics

### 1. Two-Layer Hot/Cold Storage (`PersonStorage` SoA)
- **Hot SoA Columns (17–20 B/person: `health` 4, `pain` 4, `bleed_rate` 1 or 4, `limb_health` 6, `active_affliction_mask` 2; about 200 KB for 10,000 Tier 0 agents, which fits in L2. `health` already exists in `PersonStorage`, so this system adds 13–16 B):**
  - `health[N]` (`float`, `0.0f..1.0f`): Overall vitality / consciousness floor.
  - `pain[N]` (`float`, `0.0f..1.0f`): Drives movement/work penalties and feeds directly into `stress` (severe untreated injuries can trigger **Inferior Grip**).
  - `bleed_rate[N]` (`float` or quantized `uint8_t`): Continuous `health` drain until bandaged or clotted.
  - `limb_health[N]` (`LimbHealth` — **6 bytes/person**): Quantized `std::uint8_t` (`0..100`) per region:
    - `head`, `torso`, `left_arm`, `right_arm`, `left_leg`, `right_leg`.
  - `active_affliction_mask[N]` (`std::uint16_t` bitmask): conditions that need per-tick work: `Bleeding`, `Fracture`, `Burn`, `Infected`, `Concussed`, `Incubating`, `Symptomatic`.
- **Cold Permanent Mask (audit P1-5):**
  - `permanent_trait_mask[N]` (`std::uint32_t` bitmask): `Scarred`, `AmputatedLeftArm`, `AmputatedRightArm`, `AmputatedLeftLeg`, `AmputatedRightLeg`, and one `Immunity` bit per disease archetype. The 5 trait bits leave 27 immunity bits, more than the 8–12 archetypes in §3. It never enters the hot loop; limb penalties read it only when an amputation or scar changes.
- **Cold budget (12 B/person):** `permanent_trait_mask` (4 B) plus the `affliction_ids` handle column (8 B, a `SlotHandle` of two `std::uint32_t`). The hot loop reads `affliction_ids` only for agents whose `active_affliction_mask` is non-zero.
- **Zero-Cost Healthy Fast Path:** Any hot injury/disease update skips healthy agents in $O(1)$ via `active_affliction_mask[i] == 0u`. Permanent bits never block it, so a healed amputee with immunities stays on the fast path for life.
- **Cold / Sparse Affliction Pool (0 bytes for healthy people):**
  - Only agents with active wounds or illnesses hold a sparse `SlotMap` / pool record storing exact wound targets, bandage/treatment quality, incubation timers, and infection progression.
  - Records are freed back to the pool as soon as the agent heals.
  - **Ownership (audit P1-12):** `PersonStorage` holds an `affliction_ids` column (invalid = none) that moves with swap-and-pop. Each record stores its owner `PersonId`. `SimEngine::despawn_person` frees the record; Dehydrate first folds it into the container's SIR and injury counts. `validate_invariants()` checks that every live record's owner is alive and points back (`DECISIONS.md` §4, item 8).

### 2. Limb Health & Wound Lifecycle (6 Body Regions)
- **Mechanical Gameplay Penalties:**
  - **Arms (`left_arm`, `right_arm`):** Scales `Forage`, `Craft`, `Build`, `Toolmaking`, and `MeleeCombat` throughput. Crippling/losing the dominant arm imposes an off-hand penalty (`-40%`) and blocks two-handed weapons (`bow`, `rifle`).
  - **Legs (`left_leg`, `right_leg`):** Scales movement speed directly—crippled legs impair `Hunt`, `Migrate`, and `Flee`, pushing agents toward `SeekShelter` or relying on allies (`ProtectDependant`, `ShareFood`).
  - **Torso & Head (`torso`, `head`):** Reduces consciousness/stamina ceiling and spikes `pain` $\rightarrow$ `stress`.
- **Wound Lifecycle:**
  1. `Fresh Wound` (`Bleeding` / `Blunt` / `Fracture` / `Burn`) from combat, predators, accidents, or hazards.
  2. `Treated / Bandaged` via self-aid or a healer (`First Aid`, `Herbalism`, `Classical Surgery & Medicine`, `Antiseptics`).
  3. `Infected / Sepsis` if left untreated in unsanitary conditions; prevented/cured by `Herbalism`, `Antiseptics`, or `Antibiotics`.
  4. `Resolved` into full recovery, `Scarred`, or permanent `Amputation` (preserved on **Notable Individuals** across Dehydrate $\leftrightarrow$ Hydrate).

### 3. Sickness & Disease System (~8–12 Archetypes, 4 Vectors)
Instead of simulating individual pathogens, diseases map cleanly onto **4 transmission channels**:
1. **Respiratory / Crowd Contagion** *(e.g., `Cold`, `Influenza`, `Smallpox`, `Pneumonic Plague`)*:
   - Checked at low cadence (e.g., once per game-hour) **only within `32×32` `ChunkGrid` buckets**—never an $O(N^2)$ world scan.
   - **Linear per chunk (audit P1-6):** No pairwise checks inside a chunk either. One pass counts the chunk's infectious residents per disease, `I_c`; a second pass gives each susceptible resident `p = 1 - (1 - β)^I_c`, with `β` per archetype and adjusted for sanitation. Cost is O(k) for k residents. Draws come from a keyed stream (`RngPurpose::Contagion`) keyed on the resident's handle, like every engine draw since audit B14 (`DECISIONS.md` §4, item 7).
2. **Waterborne / Sanitation** *(e.g., `Dysentery`, `Cholera`)*:
   - Risk scales with Tier 2 `Settlement` population density minus `Hydraulics / Urban Sanitation` level.
3. **Wound Infection / Sepsis:**
   - Local complication of untreated `Bleeding` / `Burn` flags.
4. **Environmental & Nutritional Deficiency:**
   - `Hypothermia / Frostbite` (prolonged low `warmth`), `Heatstroke`, and `Malnutrition / Scurvy` (prolonged scarcity / poor diet diversity).

- **3-Stage Illness Lifecycle:** `Incubating` $\rightarrow$ `Symptomatic` (drains `fatigue`/`health`, elevates `pain`/`stress`, biases Utility AI toward `Rest` and seeking a `herbalist_healer` / `physician`) $\rightarrow$ `Recovered` (clears the active bits and sets the disease's immunity bit in `permanent_trait_mask`) or `Fatal`.

### 4. Macro LOD & Epidemiology (Tiers 1–3)
- **Tier 1–3 Statistical Sync:** Out-of-focus `Band`, `Settlement`, and `Polity` containers do not tick individual limbs; they step compact **SIR (`Susceptible / Infected / Recovered`)** compartment counts plus injury/sanitation modifiers.
- **Armies, Trade & Plagues:** Caravans and marching armies propagate SIR infection rates along travel/supply routes, creating organic war attrition and quarantine responses.

---

## Connections to Other Systems
- **Behavior & Utility AI ([behavior_and_needs.md](behavior_and_needs.md), [utility_ai_matrix.md](utility_ai_matrix.md)):** `pain` and `bleed_rate` feed `stress` (driving Inferior Grip) and boost `Rest`, `SeekShelter`, and `Flee` urgencies; leg/arm penalties modulate task efficiency.
- **Combat & Warfare ([combat_and_warfare.md](combat_and_warfare.md)):** Hits target specific body regions (`Head`, `Torso`, limbs); armor reduces region damage; camp sanitation and `Military Logistics` determine disease casualties on campaign.
- **Knowledge & Eras ([knowledge_taxonomy.md](knowledge_taxonomy.md), [era_progression.md](era_progression.md)):** Medical care evolves from `herbalist_healer` $\rightarrow$ `physician` $\rightarrow$ `Immunology & Vaccination` / `Epidemiology & Public Health`, reducing infection mortality and unlocking settlement sanitation.
- **Social & Hybrid LOD ([social_and_hierarchy.md](social_and_hierarchy.md)):** Dehydrate/Hydrate preserves limb scars/amputations on **Notable Individuals** and matches statistical injury/sickness distributions for regular citizens.
- **Crisis & Collapse ([crisis_and_collapse.md](crisis_and_collapse.md)):** Sanitation decay, malnutrition, and coupled SIR plague cascades drain specialist labor and accelerate societal collapse.

## Implementation Checklist
- [ ] Hot SoA health columns in `PersonStorage` (`LimbHealth`, `pain`, `bleed_rate`, `active_affliction_mask`) + cold `permanent_trait_mask`
  - `ACCEPTANCE:` `tests/test_health.cpp`: "a healed amputee with immunities takes the healthy fast path"
- [ ] Cold sparse `AfflictionPool` (`SlotMap`-backed) allocated only for injured/sick agents
  - `ACCEPTANCE:` `tests/test_health.cpp`: "despawn and swap-and-pop keep AfflictionPool records pointing at their owners"
- [ ] Chunk-local contagion pass (`ChunkGrid`, hourly cadence) + Tier 2/3 SIR macro epidemic rates
  - `ACCEPTANCE:` `tests/test_health.cpp`: "contagion visits each chunk resident at most twice per pass", "seeded infection rate matches 1-(1-beta)^I within tolerance"
- [ ] Medical treatment hooks (`Herbalism`, `Medicine`, `Sanitation`) and Utility AI pain/limp modifiers
- [ ] Inspector UI body-region health silhouette & active injury/illness readout

## Brainstorm Notes
- *(Add prosthetics/peg-legs in later Eras, chronic trauma traits, quarantine policies, or herbal/vaccine supply chains here.)*
