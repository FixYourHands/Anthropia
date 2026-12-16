# Feature: Societal Regression, Crisis & Collapse

## Overview
Models **organic societal regression, Dark Ages, and polity collapse**—even when governments and leaders are **honest and non-corrupt** and act on what they genuinely believe is best. Rather than scripted doom timers, regression emerges naturally from **complexity upkeep overload, supply-chain bottlenecks, personality blind spots, delayed information, coupled ecological/plague/war cascades, succession vacuums, and knowledge loss**.

---

## Core Data & Mechanics

### 1. Six Non-Corrupt Drivers of Regression & Collapse

| Driver | Real-World Mechanism | Simulation Hooks |
| :--- | :--- | :--- |
| **1. Complexity & Upkeep Overload** *(Tainter Collapse)* | Higher-tier institutions (`Aqueducts`, `Libraries`, `Rail`, `Power Grids`, `Standing Armies`) demand high food, energy, material, and specialist upkeep. When surplus shrinks, maintaining complexity costs more than it returns. | Every Era facility and standing formation has labor + resource + energy upkeep ([era_progression.md](era_progression.md)). Prolonged deficit forces triage, decay, and functional **Era Regression**. |
| **2. Single-Point Supply Bottlenecks** | Specialized economies thrive until one vital input (`tin`, `iron`, `coal`, `oil`, `silicon`, imported grain) disappears. | Blockades, depleted mineral veins ([world_and_ecology.md](world_and_ecology.md)), or severed telecom/trade routes ([communication_and_media.md](communication_and_media.md)) crash `SupplyFactor(T)` in `TechUtility`, forcing armies and workshops back onto lower-Era tech. |
| **3. Cognitive Blind Spots & Stress Inversion** | Well-meaning leaders still misjudge crises through temperament, dogma, or panic. | Driven by [personality.md](personality.md): `Si`/`-curiosity` resists urgent reform (`CulturalAffinity`); `Fi`/`-pragmatism` blocks pragmatic survival compromises; `Te` over-taxes/over-conscripts farms; **Inferior Grip** (`stress > 0.85f`) triggers erratic decrees or purges. |
| **4. Information Latency & Fog of Governance** | Central authorities make rational choices based on stale, filtered, or lost provincial reports. | Gated by [communication_and_media.md](communication_and_media.md): slow runners or severed telegraphs cause capitals to levy taxes during unreported famines or deploy relief/armies too late. |
| **5. Coupled Ecological & Plague Cascades** | Societies survive isolated shocks; **compounding cascades** break them (drought $\rightarrow$ famine $\rightarrow$ epidemic $\rightarrow$ labor collapse $\rightarrow$ frontier raids). | Over-farming/droughts ([world_and_ecology.md](world_and_ecology.md)) lower yields $\rightarrow$ malnutrition ([health_and_medicine.md](health_and_medicine.md)) $\rightarrow$ **SIR epidemics** spread along trade/refugee routes $\rightarrow$ sanitation and garrisons fail together. |
| **6. Knowledge Loss & Brain Drain** | Advanced capabilities vanish if masters die and archives burn faster than skills pass on. | Plagues, sieges, library destruction, or foreign **Scholarly poaching** ([notoriety_and_reputation.md](notoriety_and_reputation.md)) drain local Masters faster than `Teach` ([knowledge_and_education.md](knowledge_and_education.md)) replenishes them, triggering genuine **Dark Ages**. |

### 2. Upkeep Triage, Infrastructure Decay & Functional Era Regression
- **Triage Ladder:** When a `Settlement` or `Polity` runs a sustained labor/resource/energy deficit, upkeep is shed progressively:
  1. Non-essential monuments, luxuries, and distant subsidies.
  2. Schools, libraries, advanced transit (`Rail`/`Postal`), and urban sanitation (increasing `Dysentery`/`Cholera` risk in [health_and_medicine.md](health_and_medicine.md)).
  3. Standing garrisons, walls, and core civic administration.
- **Reversible "Dark Ages" (`Era Regression`):**
  - Losing specialist ratios, key inputs, or infrastructure lowers effective `PowerLevel` and `EraId` downward cleanly.
  - **Ruins & Relic Recovery:** Collapsed cities leave **ruins** and surviving `Book` records ([knowledge_and_education.md](knowledge_and_education.md)), allowing future generations (or neighbors) to rediscover lost tech faster than starting from `0.0 XP`.

### 3. Legitimacy, Succession & Collapse Outcomes
- **Institutional Legitimacy (Independent of Corruption):**
  - Even an honest ruler loses citizen legitimacy if food security collapses, raids go unanswered, epidemics rage, or conscription/taxes starve households.
  - Low legitimacy sparks tax strikes, `Mob` riots, `Gang` expansion into state vacuums ([combat_and_warfare.md](combat_and_warfare.md)), and provincial secession.
- **Succession Vacuums:**
  - Death or assassination of an `Authority` `NotorietyTier::Legendary` Sovereign ([notoriety_and_reputation.md](notoriety_and_reputation.md)) without a secure heir fractures polities into competing honest factions, each believing *it* must seize control to save the realm.
- **Multi-Outcome Collapse (No Instant Wipeout):**
  1. **Era Regression:** Polity survives at a lower functional `EraId` after shedding unaffordable systems.
  2. **Fragmentation:** Polity shatters into independent city-states / `Settlement`s or rival warlord successor polities.
  3. **De-Urbanization:** Starving or plague-hit city populations disperse back into nomadic `Band`s ([social_and_hierarchy.md](social_and_hierarchy.md)).
  4. **External Absorption:** Weakened settlements or remnants are annexed by a healthier neighboring `Polity`.

### 4. Ecological Overshoot Feedback
- Intensive farming without crop rotation (`Agriculture Lv 3`) or fertilizers, unchecked deforestation, and river/aquifer strain degrade local soil fertility ([world_and_ecology.md](world_and_ecology.md)), forcing societies either to innovate out of the bottleneck or abandon exhausted urban centers.

---

## Connections to Other Systems
- **Era Progression ([era_progression.md](era_progression.md)):** Adds downward `PowerLevel`/`EraId` regression and facility upkeep/triage rules alongside upward Era unlocks.
- **Social & Hierarchy ([social_and_hierarchy.md](social_and_hierarchy.md)):** Drives institutional legitimacy, succession crises, polity fragmentation, and de-urbanization into `Band`s.
- **World & Ecology ([world_and_ecology.md](world_and_ecology.md)):** Supplies droughts, harsh winters, soil exhaustion, and mineral vein depletion as crisis triggers.
- **Health & Medicine ([health_and_medicine.md](health_and_medicine.md)):** Couples sanitation decay and malnutrition to SIR epidemic cascades and workforce collapse.
- **Knowledge & Education ([knowledge_and_education.md](knowledge_and_education.md)):** Governs specialist mortality, brain drain, library loss, Dark Age XP shrinkage, and ruin/book rediscovery.
- **Personality, Comms & Notoriety ([personality.md](personality.md), [communication_and_media.md](communication_and_media.md), [notoriety_and_reputation.md](notoriety_and_reputation.md)):** Shapes non-corrupt policy blind spots, `Inferior Grip` decrees, delayed provincial feedback, and assassination/poaching destabilization.

---

## Implementation Checklist
- [ ] **Phase 3C+:** Ecological soil depletion, seasonal drought/winter famine triggers, and `Settlement` upkeep deficit & building decay
- [ ] **Phase 4:** Bidirectional `EraId` / `PowerLevel` regression, `Ruins` + surviving `Book` recovery hooks, and de-urbanization back to `Band`s
- [ ] **Phase 5:** `Polity` legitimacy & succession-crisis fragmentation, coupled SIR plague + war exhaustion cascades, delayed-comms policy blind spots, and Chronicle Dark Age logging

## Brainstorm Notes
- *(Add bronze-age-style multi-polity systems collapse dominoes, refugee migration waves, or cultural renaissance triggers here.)*
