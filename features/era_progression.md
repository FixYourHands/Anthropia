# Feature: Power Levels, Era Progression & Tech Obsolescence *(Planned: Phase 4)*

## Overview
Tracks **Power Levels** and **Technological & Occupational Eras** (`0..12`, from Early Paleolithic to Information & Digital Era) independently per **Band (Tier 1)**, **Settlement (Tier 2)**, and **Polity (Tier 3)**. Reaching an Era unlocks its weapons, infrastructure, and occupations, while phasing out obsolete prior-era gear only when replacement tech is genuinely superior in **effectiveness, local supply, user experience, and cultural fit**.

> [!IMPORTANT]
> **Knowledge gates features; Era only describes them (audit P2-2, `DECISIONS.md` §4, *Spec-Drift Contract*, item 1).** Any feature that needs a technology checks the knowledge node for it (for example `PhoneticWriting` for letters, scrolls and Books), never `EraId`. `EraId` is a label computed from knowledge and resources for display, `PowerLevel`, AI flavor and obsolescence. The Era column in the table below gives the era in which a technology *typically* appears, not a gate. This is why Writing can ship in Phase 3C, before metals (`copper`, `tin`) and `EraId` exist in Phase 4; historically, proto-writing (Uruk, about 3300 BCE) also came before bronze.

---

## Core Data & Mechanics

### 1. Group, Settlement & Country Power Levels
- Rather than advancing on a global calendar timer, every `Band`, `Settlement`, and `Polity` computes a local **`PowerLevel`** from three pillars:
  1. **Knowledge Score:** Number and prerequisite depth of mastered domains in [knowledge_taxonomy.md](knowledge_taxonomy.md) (e.g., `Firecraft`, `Metallurgy`, `Writing`, `Thermodynamics`, `Microelectronics`).
  2. **Resource & Infrastructure Score:** Local stockpile/extraction access to era-gating materials (`flint`, `copper`, `tin`, `iron`, `coal`, `oil`, `silicon`) plus active workshops/facilities (`kiln`, `bloomery`, `printing_press`, `factory`, `power_grid`).
  3. **Population & Specialization Capacity:** Available surplus labor able to support specialized non-subsistence roles.
- **Era Promotion & Regression:** Crossing an Era's `(Knowledge + Resource)` thresholds assigns that group/settlement/country its active `EraId` (`std::uint8_t`, `0..12`) and increases its macro military/economic `PowerLevel` rating. Conversely, sustained upkeep deficits, depleted bottlenecks, or specialist/infrastructure loss trigger functional **Era Regression** ([crisis_and_collapse.md](crisis_and_collapse.md)) while leaving ruins and surviving books for later recovery.
- **Per-Settlement Desynchronization:** Neighboring valleys and polities can occupy different Eras simultaneously—driving asymmetric trade, migration, deterrence, and conquest.

### 2. Era Weapon Unlocks & Experience/Culture-Aware Obsolescence
- Entering an Era grants access to that Era's weapons, tools, and occupations.
- **Smart Retirement (No Blind Deletion):** Prior-era weapons and tools are retired (`obsoleted`) only when newer technology yields higher practical utility for that group/person:
  $$\text{TechUtility}(T) = \text{BasePower}(T) \times \text{SupplyFactor}(T) \times \text{ExperienceBonus}(T) \times \text{CulturalAffinity}(T)$$
- Older tech remains active whenever it is **still more beneficial or culturally favored**:
  - **Experience & Mastery Inertia:** Veteran units with high skill XP in an older weapon (e.g., lifelong `Archery 85` vs. unfamiliar early `Matchlock 5`) retain the older weapon until training/doctrine catches up.
  - **Resource & Logistics Bottlenecks:** A Bronze Age town cut off from tin falls back to flint/copper; a polity without iron, coal, or gunpowder keeps bows and spears in service.
  - **Cultural & Subcultural Retention ([culture.md](culture.md)):** High traditionalism (`Si` / `-curiosity`), religious taboos, or martial `SubcultureOverlay` identities (e.g., steppe horse-archers, dueling swords, ritualized weapons) apply a `CulturalAffinity` multiplier favoring traditional gear or resisting disruptive new weapons.
- Once newer tech surpasses prior-era gear across supply, proficiency, and cultural acceptance, obsolete occupations and workshops phase out gradually into historical memory.

---

## 3. Era & Occupation Progression Table
*(Approximate historical spans for flavor only; transitions in `sim_core` are driven strictly by local knowledge, resource, and power thresholds. A technology listed under an Era is unlocked by its knowledge node, not by reaching that Era.)*

| `EraId` | Era | Key Tech & Weapons Unlocked | Unlocked Occupations / Roles | Phased-Out / Obsoleted (When Replaced) |
| :---: | :--- | :--- | :--- | :--- |
| `0` | **Early (Lower) Paleolithic** *(~3.3M–300k BP)* | Oldowan flakes, Acheulean handaxes, controlled fire, wooden spears | `lithic_knapper`, `fire_tender`, `persistence_hunter`, `carcass_scavenger`, `hide_scraper` | Toolless raw-food scavenging |
| `1` | **Middle Paleolithic** *(~300k–50k BP)* | Hafted stone points, Levallois flaking, tailored hide clothing, pigment use | `hafting_assembler`, `ambush_coordinator`, `pigment_processor`, `hide_tailor` | Unhafted hand-held chopping as primary hunting method |
| `2` | **Upper Paleolithic** *(~50k–12k BP)* | Bow & arrow, atlatl, bone needles, cordage/nets, oil lamps, symbolic art | `bowyer_fletcher`, `cordage_net_weaver`, `bone_carver`, `ritual_shaman`, `herbalist_healer` | Close-range thrusting-spear hunting as sole large-game tactic |
| `3` | **Mesolithic / Epipaleolithic** *(~12k–10k BP)* | Microliths, dugout canoes, fishhooks/harpoons, storage pits, dog domestication | `boatwright`, `fisher_harpooneer`, `cache_tender`, `dog_handler` | Purely nomadic megafauna tracking |
| `4` | **Neolithic** *(~10k–4.5k BCE)* | Domesticated crops/livestock, fired pottery, ground stone axes, looms, mudbrick | `farmer`, `pastoral_herder`, `potter`, `loom_weaver`, `miller_baker`, `stonemason`, `village_elder` | Full-time nomadic foraging/scavenging *(in settled bands)* |
| `5` | **Chalcolithic / Copper Age** *(~4.5k–3.3k BCE)* | Copper smelting, kiln firing, early wheel/cart, irrigation canals, stamp seals | `copper_miner`, `smelter`, `coppersmith`, `wheelwright_carter`, `irrigation_digger` | Ground-stone axe/adze making for fine woodworking/prestige |
| `6` | **Bronze Age** *(~3.3k–1.2k BCE)* | Tin-copper alloying, writing/cuneiform, bronze plow, spoked chariot, walled cities | `bronzesmith`, `scribe_archivist`, `tax_collector`, `standing_soldier`, `caravaneer_merchant`, `shipwright` | Independent village stone knapping |
| `7` | **Iron Age** *(~1.2k–500 BCE)* | Bloomery iron smelting, carburized steel edges, iron plowshares, early coinage | `blacksmith`, `charcoal_burner`, `minter_moneychanger`, `siege_engineer` | Pure-bronze weaponsmith & tin-dependent tooling |
| `8` | **Classical Antiquity** *(~500 BCE–500 CE)* | Waterwheels, concrete/arches, paved road networks, aqueducts, codified law | `civil_engineer`, `jurist_advocate`, `physician`, `banker`, `postal_courier` | Informal clan-feud arbiters *(in urban centers)* |
| `9` | **Medieval / Post-Classical** *(~500–1450 CE)* | Heavy moldboard plow, three-field rotation, windmills, blast furnaces, mechanical clocks | `wind_water_miller`, `cooper`, `farrier`, `clockmaker`, `guild_master`, `apothecary` | Chariot warrior, bronze-scale armorer |
| `10` | **Early Modern / Age of Sail** *(~1450–1760 CE)* | Movable-type printing, oceangoing caravels, gunpowder firearms, astrolabe/sextant | `printer_typesetter`, `gunsmith`, `navigator_cartographer`, `marine_insurer`, `chartered_factor` | Manuscript copyist, longbowman, plate-armorer |
| `11` | **Industrial Revolution** *(~1760–1914 CE)* | Steam engine, mechanized looms, Bessemer steel, telegraph, railways, internal combustion | `factory_machinist`, `locomotive_engineer`, `telegraph_operator`, `chemical_engineer`, `industrial_miner` | Handloom weaver, stagecoach driver, town crier, village blacksmith |
| `12` | **Information & Digital Era** *(~1950 CE–Present)* | Transistors, microprocessors, internet, automated robotics, generative AI | `software_engineer`, `data_analyst`, `network_admin`, `robotics_technician` | Switchboard operator, typesetter, human ledger clerk, film projectionist |

---

## 4. Role Assignment & Simulation Rules
- **Threshold-Driven Unlocks:** Discovering a technology unlocks its new occupations immediately, while older roles phase out gradually only after replacement goods cross a local supply, experience, and cultural efficiency threshold (allowing transitional coexistence).
- **Fluid Early-Era Tasks:** Treat early-era roles (`lithic_knapper`, `fire_tender`, `persistence_hunter`, etc.) as fluid Utility AI tasks rather than locked classes; scale task selection and output with behavioral traits (`curiosity`, `patience`, `boldness`, `industriousness`) and skill proficiencies.
- **Role Specialization in Tier 2–3:** As surplus food and `PowerLevel` rise, settlements allocate dedicated full-time specialists (`bronzesmith`, `scribe_archivist`, `civil_engineer`, `gunsmith`) tracked via settlement labor ratios in Hybrid LOD.

## Connections to Other Systems
- **Knowledge & Taxonomy ([knowledge_and_education.md](knowledge_and_education.md), [knowledge_taxonomy.md](knowledge_taxonomy.md)):** Supplies the prerequisite DAG and Mastery XP thresholds feeding into group/country `PowerLevel` and Era promotion.
- **Combat & Warfare ([combat_and_warfare.md](combat_and_warfare.md)):** Determines available weapon/armor classes per Era and evaluates `TechUtility(T)` so armies adopt superior Era weapons or retain experienced/culturally favored legacy arms.
- **Culture ([culture.md](culture.md) — Phase 3C–5+):** Traditionalism (`Si`), taboos, and `SubcultureOverlay` martial doctrines bias which prior-era tools/weapons persist vs. retire.
- **Social & Hierarchy ([social_and_hierarchy.md](social_and_hierarchy.md)):** Tracks per-Band, per-Settlement, and per-Polity `EraId`, `PowerLevel`, and occupation specialization ratios across Micro and Macro LOD.
- **Crisis & Collapse ([crisis_and_collapse.md](crisis_and_collapse.md)):** Governs facility upkeep triage, single-point resource bottlenecks (`SupplyFactor`), and bidirectional Era regression during Dark Ages.

## Implementation Checklist
- [ ] **Phase 4:** `EraId` (`std::uint8_t`, `0..12`) as a computed label + `data/eras.json` definitions (knowledge and resource thresholds, typical weapons/occupations); metal resources (`copper`, `tin`) in `SettlementResource`
- [ ] **Phase 4:** Per-Band / Settlement / Polity `PowerLevel` evaluator and local `EraId` promotion
- [ ] **Phase 5:** `TechUtility(T)` gear/weapon selector factoring `BasePower × Supply × Experience × CulturalAffinity`
- [ ] **Phase 5:** Gradual occupation transition & transitional coexistence rules in Utility AI and Tier 2 labor allocation

## Brainstorm Notes
- *(Add transitional edge cases, asymmetrical Era warfare modifiers, or cargo-cult/captured-weapon adoption rules here.)*
