# Feature: Cultural Naming, Lineages & Dialect Drift

## Overview
Governs how individuals (`Person`), families/dynasties, gangs, and places (`Settlement`, `Polity`) receive, inherit, and evolve names across **mononym**, **two-part**, and **three-part** cultural structures—combining curated cultural root pools with phonetic/syllable generation, dialect drift when languages diverge, lifecycle/notoriety mutations, and **zero-heap-string SoA storage (`NameToken` interning)**.

---

## Core Data & Mechanics

### 1. Layer 1 — Hybrid Name Generation (`LanguageId` Phonology + Curated Roots)
Rather than relying solely on fixed static lists that repeat or freeze across millennia, each `LanguageId` ([culture.md](culture.md)) combines two inputs:
- **Curated Seed Banks (in-code `NameTable` pools; external `data/names.json` planned):** Starter cultures can specify curated given names, clan roots, and meaningful morphemes (e.g., *Stone*, *River*, *Wolf*, *Iron*, *Sun*) tagged by Era flavor—early Era bands favor nature/animal roots, while later Eras unlock occupational, urban, and abstract virtue names.
- **Phonetic & Syllable Grammar:** Each `LanguageId` defines consonant/vowel weights, syllable templates (`CV`, `CVC`, `VCV`), and gender/status suffixes. When a `Band` or `Polity` splits and `LanguageId` diverges over generations, mutating a few consonant/vowel probabilities automatically produces distinct-yet-related daughter-dialect names (*Kaelen* $\rightarrow$ *Gaelar* / *Kalin*).
- **Settlement & Polity Place Naming:** Uses the founding culture's `LanguageId` phonology combined with geography, biome/river context, or founder morphemes (*"Riverford"*, *"Kael's Stead"*, *"Oakvale"*), with optional drift or renaming on conquest. `NameTable::generate_settlement_name()` interns Tier 2 place names deterministically, and `FamilyNameSource::Toponymic` lets un-clanned settlers adopt their settlement's root surname.

### 2. Layer 2 — Cultural `NamingRule` Grammar & Offspring Inheritance
Every `CultureId` (and optional `SubcultureOverlay` for noble houses, religious orders, or street gangs) defines a compact POD `NamingRule`:

| Field | Supported Variants | Simulation Behavior |
| :--- | :--- | :--- |
| **`Structure`** | `Mononym`, `TwoPart`, `ThreePart` | `Given` only; `Given + Family` (or `Family + Given`); `Given + Middle + Family`. |
| **`Order`** | `GivenFirst`, `FamilyFirst` | Controls display ordering (e.g., Western `Given Middle Family` vs. East Asian `Family Given`). |
| **`FamilySource`** | `Patrilineal`, `Matrilineal`, `HigherStatusParent`, `Patronymic`, `Matronymic`, `Bilateral`, `Toponymic`, `None` | Determines surname passed to offspring: fixed father/mother clan, higher-`Authority`/`Notoriety` parent's house, dynamic parent-derived affix (*Tor-son*, *Tor-dottir*, *ibn Tor*), dual surname, or settlement origin (*"of Red Ford"*). |
| **`MiddleSource`** | `None`, `RandomPool`, `GrandparentGiven`, `OtherParentClan`, `Patronymic`, `AdultRiteName` | Populates middle name from cultural pool, ancestral honor, second parent's clan, patronymic, or coming-of-age ceremony. |
| **`Mutations`** | `BirthRiteRename`, `GangAlias`, `NotorietyEpithet`, `RegnalNumeral` | Enables adult rite renames, underworld aliases, earned `NotorietyTier::Renowned`+ epithets, and ruler numerals. |

- **Mixed-Culture Parents:**
  - When parents come from different cultures/naming styles, offspring inherit the `NamingRule` of the **raising household / dominant settlement culture** (or the higher-`Authority`/`Notoriety` parent if independent).
  - If the governing `NamingRule` uses `Bilateral` inheritance, the child blends or hyphenates both parents' clan names cleanly.

### 3. Lifecycle, Subculture & Notoriety Mutations
- **Coming-of-Age / Rite Rename:** Cultures with `BirthRiteRename` can swap or append a chosen adult/warrior name at maturation.
- **Gang & Subculture Aliases (`SubcultureOverlay`):** Street gangs, monastic orders, or secret societies can assign internal aliases/monikers (*"Ash-Blade"*) without erasing legal birth tokens in settlement records.
- **Notoriety Epithets ([notoriety_and_reputation.md](notoriety_and_reputation.md)):** Reaching `NotorietyTier >= 2` (`Renowned` / `Legendary`) attaches an earned epithet (*"the Red"*, *"Iron-Maker"*, *"Lawgiver"*) reflecting the triggering domain.
- **Regnal Numerals:** Ascending to `Authority` `NotorietyTier::Legendary` (`Sovereign`) within a ruling house increments a `regnal_numeral` per repeating given name (`"Kael II"`, `"Kael III"`).

### 4. Layer 3 — Zero-Heap-String SoA Storage & Hybrid LOD
- **Compact `PersonStorage` Columns (~16 bytes/person, zero heap allocations):**
  - `given_name_id` (`std::uint32_t`)
  - `middle_name_id` (`std::uint32_t`, `0` if unused by culture)
  - `family_name_id` (`std::uint32_t`, `0` if mononym)
  - `alias_or_epithet_id` (`std::uint16_t`; always `0` today): indexes a separate, deduplicated `EpithetTable`, **not** `NameTable` (audit P2-8). `NameTable` only grows and its `std::uint32_t` ids will pass 65,535 once phonetic generation lands, but distinct epithets and gang aliases are far fewer, so a 16-bit pool keeps `NameTokens` at 16 B. A full `EpithetTable` returns the closest curated epithet instead of failing (`DECISIONS.md` §4, *Spec-Drift Contract*, item 5).
  - `regnal_numeral` (`std::uint8_t`) + `naming_rule_id` (`std::uint8_t`)
- **Interned `NameTable` & Lazy Formatting:** Unique name strings live once in a central intern pool (`NameTable`). Full display names are formatted **lazily on demand** only when Dear ImGui inspects an entity or logs a `Chronicle` milestone ([stats_and_chronicle.md](stats_and_chronicle.md)).
- **Hybrid LOD Conservation ([social_and_hierarchy.md](social_and_hierarchy.md)):**
  - Preserved **Notable Individuals** keep their exact `NameToken` tuple and `regnal_numeral` across `Dehydrate`/`Hydrate`.
  - **Names after death (audit P1-2):** Lazy formatting must not depend on the person still being in `PersonStorage`. A Notable's `NameTokens` are copied into its `HistoricalFigureId` registry record (and updated on rename, epithet or numeral), and a Chronicle entry about anyone else stores its own `NameTokens` copy. Lineage links that reach a Notable ancestor store the `HistoricalFigureId`, so "Kael II" can still find Kael I after his slot is reused (`DECISIONS.md` §4, items 1–2).
  - Dehydrated `Settlement`s retain dominant `family_name_id` frequencies alongside `LanguageId`/`NamingRule` so re-hydrated citizens preserve authentic local clans and dynasties.

---

## Connections to Other Systems
- **Culture & Language ([culture.md](culture.md)):** Supplies `LanguageId` phonetic drift and `SubcultureOverlay` naming overrides (noble dynasties, orders, gang aliases).
- **Social & Hierarchy ([social_and_hierarchy.md](social_and_hierarchy.md)):** Links pairing/kinship inheritance, mixed-culture household rules, `Toponymic` settlement names, and `Dehydrate`/`Hydrate` clan-frequency conservation.
- **Notoriety & Renown ([notoriety_and_reputation.md](notoriety_and_reputation.md)):** Drives `HigherStatusParent` clan selection, `NotorietyTier::Renowned`+ earned epithets, `Authority` `NotorietyTier::Legendary` regnal numerals, and `Gang` internal aliases.
- **Stats & Chronicle ([stats_and_chronicle.md](stats_and_chronicle.md)):** Consumes lazy on-demand formatted names, epithets, and regnal numerals for Notable biographies and `Chronicle` entries.
- **Era Progression ([era_progression.md](era_progression.md)):** Shifts naming flavor from early Era nature/animal roots toward occupational, civic, and dynastic surnames.

---

## Implementation Checklist
- [x] **Phase 2:** Interned `NameTable` + compact `NameToken` SoA columns in `PersonStorage`, in-code seed banks, `Mononym` / `TwoPart` / `ThreePart` `NamingRule`s, and offspring inheritance
- [x] **Phase 3A:** `NameTable::generate_settlement_name()` + `FamilyNameSource::Toponymic` (`RULE_TWO_PART_TOPONYMIC`) for headless `Settlement` naming and settler naturalization
- [ ] **Phase 3C+:** External `data/names.json` seed banks, `LanguageId` syllable/morpheme generator, mixed-culture household rules, occupational surnames, and `Gang` aliases in the `EpithetTable`
  - `ACCEPTANCE:` `tests/test_names.cpp`: "a full EpithetTable falls back to a curated epithet" + `static_assert(sizeof(NameTokens) == 16)` (ships with whichever of gang aliases or notoriety epithets comes first)
- [ ] **Phase 4:** Hybrid LOD `family_name_id` frequency conservation across `Dehydrate`/`Hydrate` + `LanguageId` phonetic drift on `Band` splits
  - `ACCEPTANCE:` `tests/test_chronicle.cpp`: "Chronicle formats a dead person's name after despawn and slot reuse"
- [ ] **Phase 5:** `NotorietyTier::Renowned`+ epithets and `Authority` `NotorietyTier::Legendary` `regnal_numeral` tracking for ruling dynasties

## Brainstorm Notes
- *(Add patronymic affix tables per language family, noble house motto generation, or historical place-renaming traditions here.)*
