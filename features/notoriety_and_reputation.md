# Feature: Notoriety, Infamy & Renown

## Overview
Models individual and group **reputation, status tiers (`NotorietyTier`), and societal consequences** across four orthogonal domains (**Infamy**, **Authority**, **Scholarly**, **Martial**). Crossing thresholds grants concrete statuses (e.g., *Outlaw*, *Most Wanted*, *Sovereign*, *Grand Luminary*, *War Champion*) that shape interactions, bodyguard security, resource access, bounty hunting, foreign scholar recruitment, and the fallout of killing a notable figure—all updated **strictly on discrete events** with zero per-tick scans.

---

## Core Data & Mechanics

### 1. Four Orthogonal Notoriety Domains
Rather than collapsing reputation into one scalar, every notable individual (`Person`) and group (`Band`, `Gang`, `MilitaryUnit`, `Settlement`, `Polity`) tracks four independent scores mapped to `NotorietyTier` (`0 = None`, `1 = Notable`, `2 = Renowned`, `3 = Legendary`):

| Domain | Primary Event Inputs | `NotorietyTier::Recognized` (1) | `NotorietyTier::Renowned` (2) | `NotorietyTier::Legendary` (3) |
| :--- | :--- | :--- | :--- | :--- |
| **`Infamy`** *(Crime)* | Witnessed/investigated `known_crimes`, gang raids, civilian kills, jailbreaks | **Suspect / Petty Outlaw** | **Infamous Criminal** | **Most Wanted / Scourge** |
| **`Authority`** *(Politics)* | Settlement/Polity office rank, command tier, subjects governed | **Local Elder / Official** | **Magistrate / Governor** | **Sovereign / High Ruler** |
| **`Scholarly`** *(Knowledge)* | Peak domain Mastery XP ([knowledge_and_education.md](knowledge_and_education.md)), discoveries, authored books | **Skilled Practitioner** | **Renowned Master** | **Grand Luminary / Sage** |
| **`Martial`** *(Combat)* | Combat kills, `battles_won`, duels won, heroic `Rally` saves | **Blooded Veteran** | **War Champion** | **Mythic Warlord / Hero** |

> [!NOTE]
> Domains are independent: one person can simultaneously be an *Infamous Criminal* and a *War Champion*, or a *Sovereign* and a *Renowned Master*.

### 2. Public vs. Gang-Internal Crime Reputation Split
- **Public `Infamy` & Bounties (`known_crimes`):**
  - Public criminal notoriety rises **only** from crimes that are witnessed (gated by nearby witnesses' `paranoia`/`honesty`/`Fe` per [stats_and_chronicle.md](stats_and_chronicle.md)) or uncovered by settlement investigations.
  - Unwitnessed offenses stay in private `crimes_committed` and never alert guards or place public bounties.
- **Underworld / Gang-Internal Respect (`Gang` Power & Rank):**
  - Respected criminal acts—high-value heists, daring raids, eliminating rivals, or gang-sanctioned hits—still increase a member's internal `respect`, `fear`, and **power/rank within their own `Gang`** even when the general public never witnessed the crime.
  - This lets secretive masterminds rise to gang leadership internally without automatically triggering public manhunts until a witness or rival leaks evidence.

### 3. Visibility & `RecognitionScope` Gate ("Well Known")
Reputation only triggers external responses inside the geographic/social reach where the person or group is actually known:
- **Scope Tiers:** `Local` (camp/neighborhood) $\rightarrow$ `Settlement` $\rightarrow$ `Regional` (neighboring settlements/bands) $\rightarrow$ `PolityWide` $\rightarrow$ `Global`.
- **Channel Propagation ([knowledge_and_education.md](knowledge_and_education.md)):**
  - *Oral & Travelers:* Spreads `Local` $\rightarrow$ `Regional` slowly along trade/migration paths.
  - *Writing, Books & Couriers:* Spreads `Scholarly`, `Authority`, and `Infamy` across `PolityWide` and neighboring polities.
  - *Mass Media & Internet:* Propagates major `NotorietyTier::Renowned`+ statuses toward `Global` reach.

### 4. Consequence Matrix (Interactions, Privileges & Killing Fallout)

#### A. Criminal `Infamy` & Bounty Lifecycle
- **Bounty Issuance:** `Infamy` reaching `NotorietyTier::Recognized` or `Renowned` sets/scales `bounty_value` in the affected `Settlement`/`Polity` from crime severity.
- **Bounty Targets Are Notable (audit P1-3):** Issuing a bounty promotes its target to a Notable Individual with a `HistoricalFigureId`, even at `Infamy` `NotorietyTier::Recognized`, and the bounty record keys on that id rather than a `PersonId`, so it still points at the right person after Dehydrate/Hydrate. Capture, death or pardon ends the bounty. If the issuing container is at its Notable cap, the smallest bounty folds into the authority's `wanted_count` aggregate and its record is dropped (`DECISIONS.md` §4, item 3).
- **Persistence & Cross-Border Decay:**
  - **Local Persistence:** Bounties **persist indefinitely** inside the issuing `Settlement`/`Polity` until the target is captured, killed, or formally pardoned.
  - **Cross-Border Decay:** When a fugitive operates outside the issuing authority's borders, foreign recognition and bounty urgency **decay slowly over time**—unless `RecognitionScope` reaches `Global` or formal extradition treaties exist.
- **Interactions:**
  - Settlement guards and bounty hunters score `Capture`/`Attack` higher (scaled by `bounty_value`, `boldness`, and `pragmatism`).
  - High-`paranoia` citizens flee/avoid; `Gang`s gain recruitment appeal and internal `fear`/`respect` bonuses.
- **Killing an Infamous Target:**
  - Awards `bounty_payout` if claimed within a recognizing authority, and boosts the killer's `Martial` renown and civic `respect`.
  - **Vendetta Risk:** If the victim belonged to a `Gang`, loyal gangmates record `AttackedBy` memories and may launch retaliatory vendettas against the killer.
  - **Grudges outlive the memory buffer (audit P2-9):** The 8-slot `MemoryRingBuffer` holds only recent events, so a gang feud would be overwritten within hours. Each gangmate's lasting grudge is a `grudge` value on their `SocialLink` to the killer, which decays slowly (slower for high `vengefulness`) and counts toward link salience so the 32-edge cap keeps it. The gang's vendetta is a small fixed list on the gang record, keyed by the killer's `HistoricalFigureId`; starting one makes the killer Notable, as a bounty does, and a full list drops its weakest vendetta (`DECISIONS.md` §4, *Spec-Drift Contract*, item 6).

#### B. Political `Authority` (Security, Resources & Assassination Fallout)
- **High Security & Resource Access:**
  - Higher `Authority` tiers allocate scaled **bodyguard/escort retinues** (`recommended_guard_escort` drawn from settlement guards or `Polity` elite units) and **resource access multipliers** (`1.5x–5.0x` priority on food, medicine, high-tier arms/armor, and treasury stipends).
- **Interactions:**
  - High-`deference`/`conformity` subjects show elevated `OrderCompliance` and yield disputes; ambitious rivals (`ambition` high, `honesty` low) only attempt coups/assassinations when perceived guard coverage or loyalty weakens.
- **Killing a High-Authority Target (Grave Consequences):**
  - **Stability & Succession Shock:** Triggers `polity_stability_shock`, risking immediate Succession Crises, civil unrest, or riot `Mob` formation.
  - **Mass Grief & Vengeance:** Loyal subjects, kin, and bodyguards suffer acute `grief`/`anger` spikes (and threat interrupts to pursue the killer).
  - **Killer Infamy & Manhunt:** Inflicts massive `Infamy` + maximum-tier bounty inside the victim's polity.
  - **Diplomatic War Trigger (`Casus Belli`):** If slain by an agent or soldier of another `Polity`, triggers immediate hostility escalation or formal war declaration.

#### C. `Scholarly` Mastery & Foreign Poaching Escalation
- **Local Benefits:** High `Scholarly` tiers accelerate `Teach` XP transfer, attract nearby novices, and elevate `Settlement`/`Polity` prestige (`PowerLevel` cultural pull).
- **Well-Known Foreign Recruitment (`RecognitionScope >= Regional`):**
  - Once a master's work is known beyond their home settlement, rival societies/polities with surplus wealth or libraries evaluate poaching/recruitment:
  - **Stage 1 — Peaceful Recruitment (Default):** Foreign envoys/patrons extend offers (stipends, `wealth`, prestige, library/workshop access). The scholar evaluates the offer via Utility AI—weighing `ambition`, `curiosity`, and `pragmatism` against `conformity`, local `affection`/kinship, and homeland stability.
  - **Stage 2 — Hostile Fallback (Raids & Abduction):** If peaceful offers are rejected and the scholar holds high-value strategic knowledge (e.g., `Metallurgy`, `Gunpowder`, `Microelectronics`), hostile/high-`aggression` rivals may escalate to covert abductions or targeted capture raids.
- **Killing a Renowned Scholar:** Inflicts long-term local research/teaching setbacks (unless preserved in `Book`s) and diplomatic outrage from allied/scholarly polities.

#### D. `Martial` Valor
- **Interactions:** Boosts nearby ally morale during `Rally`, deters low-`boldness` foes before melee contact, and increases capture ransom value in Tier 3 warfare.
- **Killing a Martial Legend:** Grants major `Martial` prestige to the victor (and `Chronicle` entry), while risking morale shock or `vengefulness` retaliation from the fallen hero's unit/allies.

### 5. Event-Driven Group Notoriety & Hybrid LOD
- **Weighted Group Rollup (Zero Per-Tick Scan):**
  - `Band`, `Gang`, `MilitaryUnit`, `Settlement`, and `Polity` profiles combine **group milestone history** (raids completed, battles won, discoveries/libraries) with a **weighted contribution from notable members** (bosses, generals, luminaries).
  - Recomputed **strictly on discrete membership or milestone events** (join, leave, promotion, death, battle, raid, discovery)—never scanned per tick.
- **Group Effects:**
  - *Infamous `Gang`:* Increases regional unrest/guard patrols and attracts high-`aggression`/`ambition` recruits.
  - *Renowned `MilitaryUnit`:* Carries unit morale/intimidation modifiers across battles even as individual soldiers rotate.
  - *Renowned `Settlement` / `Polity`:* Amplifies scholar/artisan immigration pull and diplomatic weight.
- **Hybrid LOD Conservation ([social_and_hierarchy.md](social_and_hierarchy.md)):**
  - Any person reaching **`NotorietyTier::Renowned` or `NotorietyTier::Legendary`** in any domain is automatically flagged as a **Notable Individual** preserved across `Dehydrate` $\rightarrow$ `Hydrate` transitions, along with active bounties and group notoriety profiles.
  - **The Notable set is bounded (audit P1-7):** Each container keeps at most `4 + population / 50` Notables. Leaders, bounty targets and commanders are never demoted. Others are ranked by their highest domain score plus a role bonus; when the container is over its cap, or a figure has had no notable event for `NOTABLE_IDLE_TICKS`, the lowest-ranked one is demoted to `Obscured` (it keeps its `HistoricalFigureId` and name record but drops its biography buffer). Dead Notables are archived, not kept in `PersonStorage` (`DECISIONS.md` §4, item 5).

---

## Connections to Other Systems
- **Stats & Chronicle ([stats_and_chronicle.md](stats_and_chronicle.md)):** Supplies discrete event counters (`crimes_committed`, `known_crimes`, `bounty_value`, `kills`, `battles_won`, `discoveries_made`, `books_authored`) and logs `NotorietyTier::Renowned`+ milestones in the global `Chronicle`.
- **Combat & Warfare ([combat_and_warfare.md](combat_and_warfare.md)):** Drives guard/bounty-hunter pursuit, gang vendettas, `Authority` bodyguard retinues, assassination `casus_belli`, scholarly abduction fallback raids, and `Martial` unit morale.
- **Social & Hierarchy ([social_and_hierarchy.md](social_and_hierarchy.md)):** Governs gang-internal `respect`/rank progression, `Authority` resource priority, weighted group rollups, and `Dehydrate`/`Hydrate` Notable preservation.
- **Knowledge & Education ([knowledge_and_education.md](knowledge_and_education.md)):** Feeds `Scholarly` Mastery XP thresholds, advances `RecognitionScope` across Oral $\rightarrow$ Books $\rightarrow$ Mass Media $\rightarrow$ Internet, and gates foreign scholar recruitment/poaching.
- **Communication & Media ([communication_and_media.md](communication_and_media.md)):** Governs the active medium, `KnownLocation` reach, and infrastructure availability used to spread `RecognitionScope`, circulate cross-border bounties, and deliver foreign scholar recruitment offers.
- **Naming & Lineages ([naming_and_lineages.md](naming_and_lineages.md)):** Awards `NotorietyTier::Renowned`+ earned epithets, increments `Authority` `NotorietyTier::Legendary` regnal numerals, feeds `HigherStatusParent` clan inheritance, and supports internal `Gang` aliases.
- **Personality & Utility AI ([personality.md](personality.md), [utility_ai_matrix.md](utility_ai_matrix.md)):** Trait profiles (`ambition`, `curiosity`, `conformity`, `paranoia`, `boldness`, `vengefulness`, `deference`) determine how agents pursue renown, accept foreign poaching offers, obey rulers, or hunt bounties.

---

## Implementation Checklist
- [ ] **Phase 3C:** Base event-driven `NotorietyProfile` tracking for `Martial` feats, early `Band` leadership `Authority`, and `Scholarly` local mastery (`Local`/`Regional` scope)
- [ ] **Phase 3C:** Witness-gated `Infamy` + `bounty_value` (local persistence, slow cross-border decay), gang-internal respect/power from respected crimes, `SocialLink` grudges and gang vendettas, and weighted `Gang`/`Settlement` rollups
- [ ] **Phase 4:** Automatic `NotorietyTier::Renowned`+ **Notable Individual** tagging across `Dehydrate`/`Hydrate` and `RecognitionScope` propagation via `Writing`/Libraries
  - `ACCEPTANCE:` `tests/test_notoriety.cpp`: "bounty target stays addressable across Dehydrate/Hydrate; overflow folds into wanted_count"; `tests/test_lod.cpp`: "Notables per container never exceed the cap and must-keep figures are never demoted"
- [ ] **Phase 5:** Full `Polity` `Authority` bodyguard retinues & resource multipliers, assassination `casus_belli` / stability shocks, peaceful-to-abduction foreign `Scholarly` poaching, and Mass Media/Internet `Global` reach

## Brainstorm Notes
- *(Add specific criminal epithets, pardon/amnesty decrees, diplomatic prisoner-exchange/extradition treaties, or Nobel-style scholarly prizes here.)*
