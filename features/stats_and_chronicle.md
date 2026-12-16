# Feature: Lifetime Stats, Wealth Ledger & Chronicle

## Overview
Tracks individual and societal history—combat record, kills, crimes, wealth, discoveries, and notable life milestones—at **near-zero per-tick CPU cost** using **event-driven SoA counters**, **bounded Notable biographies**, and **periodic Tier 1–3 macro rollups** feeding the Inspector UI and historical Chronicle.

---

## Core Data & Mechanics

### 1. Event-Driven Cold SoA Ledger (`PersonStorage`)
- **Zero Per-Tick Scan Cost:** Counters live in cold SoA columns separate from hot Utility AI arrays (`hunger`, `traits`, `fear`) and update **only when discrete events occur** (battle resolved, kill, witnessed/unwitnessed crime, trade/tax, discovery).
- **Baseline Individual Columns (~10–14 bytes/person):**
  - `battles_fought` (`std::uint16_t`)
  - `kills` (`std::uint16_t`)
  - `crimes_committed` (`std::uint16_t`)
  - `wealth` (`std::int64_t` or `std::int32_t` in base value units)
- **Extended Counter Categories (~40–60 bytes/person total):**
  - **Combat & Valor:** `battles_won`, `duels_won`, `kills_combatants`, `kills_civilians`, `damage_dealt`, `times_captured`, `battles_fled`.
  - **Crime & Reputation Split:** Keep secret `crimes_committed` separate from public `known_crimes` / `bounty_value` and `times_imprisoned`. Unwitnessed crimes increment `crimes_committed` privately (still raising internal gang `respect`/power on respected jobs per [notoriety_and_reputation.md](notoriety_and_reputation.md)); witnessed crimes (gated by nearby witnesses' `paranoia`/`honesty`/`Fe`) increment `known_crimes`, `bounty_value`, public `Infamy`, and social `fear`/`trust` penalties. Bounties persist locally until capture, death, or pardon, and decay slowly cross-border.
  - **Economy & Labor (Era-Aware):** `wealth`, `lifetime_income`, `taxes_paid`, `debts_owed`, `trades_completed`, `items_crafted`, `buildings_built`. Before `Trade, Coinage & Credit` ([era_progression.md](era_progression.md)), `wealth` tracks personal barter goods/prestige units (or stays `0` under communal band sharing) and transitions seamlessly to minted currency later.
  - **Knowledge & Lineage:** `discoveries_made`, `books_authored`, `students_taught`, `children_parented`.

### 2. Notable Biographies & Emergent Titles
- **Bounded Milestone Ring Buffer (Zero Heap Strings):**
  - Fixed-size POD records (`tick`, `MilestoneKind`, `subject_id`, `location`, `value`) allocated **only for Notable Individuals** (leaders, generals, inventors, top veterans/outlaws)—avoiding unbounded per-person logs on regular citizens.
  - **Ownership (audit P1-12):** Buffers are keyed by `HistoricalFigureId` through a `figure_ids` column in `PersonStorage` that moves with swap-and-pop. `subject_id` is a `HistoricalFigureId` when the subject is Notable; otherwise the record copies the subject's `NameTokens`. Despawn archives the buffer, and demotion to `Obscured` frees it (`DECISIONS.md` §4, items 5 and 8).
  - Formats readable biography lines on demand in the Inspector UI (*"Slew Warlord Kael at Red Ford, Year 18"*).
- **Emergent Epithets & Social Hooks:**
  - Thresholds on lifetime stats (`kills >= 10`, `crimes_committed >= 5`, `discoveries_made >= 3`) feed [notoriety_and_reputation.md](notoriety_and_reputation.md) (`Infamy`, `Authority`, `Scholarly`, `Martial` tiers), unlock display epithets, auto-promote `Tier 2+` individuals to **Notable Individuals** across Hybrid LOD, and update `respect` / `fear` without per-tick cost.

### 3. Tier 1–3 Macro Rollups & Chronicle Integration
- **Low-Cadence Society Analytics:** Updated on a daily or monthly macro cadence rather than every tick:
  - **Tier 1 (`Band`):** Total kills, pooled food/barter wealth, veteran count.
  - **Tier 2 (`Settlement`):** Local treasury, crime rate, average/median wealth, inequality (Gini), output per occupation.
  - **Tier 3 (`Polity`):** National treasury, tax revenue, total war casualties, historical win/loss record.
- **Global Chronicle:** Records major milestones (wars, battles, city foundings, Era transitions, breakthroughs, Notable deaths/crimes) without storing routine individual transactions globally.
- **Tiered Retention (audit P2-6):** The Chronicle has a fixed memory budget and `sim_core` writes no history files (`DECISIONS.md` §4, *Spec-Drift Contract*, item 3):
  - **Major entries** (war declared or ended, settlement founded or abandoned, Era change, first discovery of a knowledge domain anywhere, Notable death, schism) are kept for the whole run. Their number grows with containers and years, not with people.
  - **Routine entries** live in a fixed ring of `CHRONICLE_ROUTINE_CAPACITY` entries (start at 65,536, about 3 MB at about 48 B per entry). An evicted entry is added to a `ChronicleDigest` row keyed by (year, container, kind) that keeps a count and a summed value, so the Chronicle panel can still show "14 raids on Red Ford in Year 212".
  - **Archived Notables** stay whole while a Major entry, a living Notable's lineage link or an active bounty or vendetta refers to them; otherwise they compact to a 32 B stub (`HistoricalFigureId`, `NameTokens`, birth and death ticks).
  - Exporting the full, uncompacted log to a file is a client feature.
- **Names Outlive People (audit P1-2):** A Chronicle entry never formats a name from `PersonStorage`, because the person may be dead or dehydrated and the slot reused. It names a Notable by `HistoricalFigureId` (the registry keeps a copy of the figure's `NameTokens`), and anyone else by a 16-byte `NameTokens` copy stored in the entry. `NameTable` never frees tokens, so the copies stay valid (`DECISIONS.md` §4, item 2).
- **Hybrid LOD Conservation:** Dehydrate $\rightarrow$ Hydrate preserves exact lifetime stats and milestone buffers on **Notable Individuals** and preserves statistical totals/rates on `Band`, `Settlement`, and `Polity`. The Notable set is capped per container, with demotion and archiving of the dead (`DECISIONS.md` §4, item 5).

---

## Connections to Other Systems
- **Combat & Warfare ([combat_and_warfare.md](combat_and_warfare.md)):** Battle resolution increments `battles_fought`/`battles_won` and logs kills, captures, and war casualties.
- **Culture & Law ([culture.md](culture.md), [social_and_hierarchy.md](social_and_hierarchy.md)):** Cultural taboos and settlement laws define what counts as a crime (`crimes_committed` vs. `known_crimes`), taxes, and property rules.
- **Era Progression & Knowledge ([era_progression.md](era_progression.md), [knowledge_taxonomy.md](knowledge_taxonomy.md)):** `Trade, Coinage & Credit` and `Accounting` shift `wealth` from barter/communal pools into currency, taxation, and banking.
- **Director UI ([director_and_ui.md](director_and_ui.md)):** Inspector displays individual ledgers, Notable biographies, and society economic/crime panels; Chronicle filters world history.
- **Naming & Lineages ([naming_and_lineages.md](naming_and_lineages.md)):** Supplies lazy on-demand formatted names, earned epithets, and regnal numerals for Notable biographies and `Chronicle` entries without storing heap strings in `PersonStorage`.

## Implementation Checklist
- [ ] Add `battles_fought`, `kills`, `crimes_committed`, `known_crimes`, and `wealth` cold SoA columns + swap-and-pop to `PersonStorage`
- [ ] Event hooks (`record_battle`, `record_kill`, `record_crime`, `transfer_wealth`) with witness check for `known_crimes`
- [ ] Fixed-size POD `MilestoneRingBuffer` for Notable Individuals + on-demand Inspector biography formatting
  - `ACCEPTANCE:` `tests/test_lod.cpp`: "a dead Notable is archived and its PersonStorage slot is freed", plus the figure-record owner check from `DECISIONS.md` §4, item 8
- [ ] **Phase 4:** Periodic Tier 1–3 macro stat rollups & global `ChronicleLog` with tiered retention (Major entries kept, routine ring + `ChronicleDigest`, archived-Notable stubs)
  - `ACCEPTANCE:` `tests/test_chronicle.cpp`: "Chronicle formats a dead person's name after despawn and slot reuse", "Chronicle memory stays within budget under a synthetic 2,000-year event stream and every Major entry survives", "an evicted routine entry is counted in the ChronicleDigest"

## Brainstorm Notes
- *(Add inheritance/will rules on death, debt-slavery or outlaw exile mechanics, or medal/honor systems here.)*
