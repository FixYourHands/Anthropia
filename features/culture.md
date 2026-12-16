# Feature: Emergent Culture, Subcultures & Martial Doctrine *(Planned: Phase 3C–5+)*

## Overview
Models shared **values, practices, taboos, rituals, language, religion, and ideology** as an
**emergent, bottom-up** property of the people who hold them, not as scripted group stats.

Culture is a two-way loop:

1. **Individuals hold learned values** (`ValueVector`), shaped by parents, peers, prestigious
   people, and what they lived through.
2. **Each civic host (`Band` / `Settlement`) has a norm** computed *from* its members.
3. **Members are pulled toward the norm** in proportion to their `conformity` trait.

Change enters the loop only through things that actually happen in the simulation: births,
deaths, raids, famines, migrations, trade contact, successful or failed leaders. A war leaves a
permanent mark because it shifts the values of the young people who lived through it, who then
age into leadership and raise children. Nothing in this spec writes "war → +Martial" directly
onto a group.

Design rules (non-negotiable):

- **No scripted group drift.** Every norm change must trace back to member values, contact, or
  the weak ecological restoring force (see *Monthly Update*).
- **Every discrete practice has a gameplay hook** (see *Meme Registry*). No cosmetic-only state.
- **Integer fixed-point state.** Culture accumulates over centuries; floats would let replays
  diverge across compilers. All persistent culture state is `int8`/`int16`/`uint16`.
- **LOD-native.** Out-of-focus hosts carry distributions, not individuals (see *Hybrid LOD*).

> [!NOTE]
> **Prior hooks already in place (Phase 1):** `conformity`, `deference`, `honesty`,
> `pragmatism`, `Si`/`Ne` (`cognitive_tables.hpp`), and the `GroupNorm` / `CovertOrTaboo`
> action tags (`utility_ai_matrix.md`). This spec consumes them; it does not duplicate them.

## Concepts & Vocabulary

| Term | Meaning |
| :--- | :--- |
| **Value axis** | One of 16 continuous dimensions (e.g. Collectivism ↔ Individualism). |
| **`ValueVector`** | A person's *learned* position on every axis. Distinct from innate personality traits. |
| **Host** | The civic container whose norm a person feels: their `Band` or `Settlement` (mutually exclusive residency). Later `Polity` aggregates hosts. |
| **Norm** | The host's prestige-weighted central value per axis, plus its spread (variance). |
| **`Culture`** | A named *identity* with a lineage (parent cultures), a language, and a meme set. A person belongs to exactly one (`primary_culture`). |
| **Culture mix** | Which cultures are present in a host, and in what shares. A conquered city can hold several. |
| **Meme** | A discrete practice (inheritance rule, taboo, ritual, justice norm, identity marker). |
| **Grievance** | A persistent record that one culture harmed another. Drives targeted hostility. |
| **`SubcultureOverlay`** | Sparse per-axis/per-meme deltas for a subgroup (`MilitaryUnit`, `Gang`, guild, priesthood) over its parent culture. |

## Core Data & Mechanics

### 1. Value Axes (Value Level 1 — continuous)

16 axes. Positive pole first. One scale everywhere: `int16` in `[-10000, +10000]`
(`VALUE_MAX = 10000`) for both person values and host norms. Tables that list small deltas use
**percent units** (1 = 100 value points) so they fit in `int8`.

| # | Axis (`ValueAxis`) | + pole ↔ − pole | Primary gameplay pull |
| :-: | :--- | :--- | :--- |
| 0 | `Collectivism` | Collective ↔ Individual | `ShareFood`, pooled stockpiles, cohesion |
| 1 | `Martial` | Martial honor ↔ Pacifism | `Attack`, raid initiation, `Rally` |
| 2 | `Xenophilia` | Open ↔ Insular | out-group `Socialize`, trade, contact diffusion rate, immigration |
| 3 | `SacredAuthority` | Sacred ↔ Secular | ritual weight, priest/leader legitimacy (later `BeliefSystemId`) |
| 4 | `Hierarchy` | Hierarchical ↔ Egalitarian | `deference` pressure, leader order compliance, inequality tolerance |
| 5 | `Tradition` | Traditional ↔ Innovative | `Experiment`, knowledge adoption speed, meme stickiness |
| 6 | `Retribution` | Retributive ↔ Restorative | blood-feud vs. compensation memes, grievance decay |
| 7 | `KinLoyalty` | Kin-first ↔ Civic-first | nepotism in leadership, band fission lines |
| 8 | `Honor` | Honor/shame ↔ Pragmatic | reputation weighting, surrender norms |
| 9 | `Austerity` | Austere ↔ Indulgent | food reserve targets, feast frequency |
| 10 | `CommunalProperty` | Communal ↔ Private property | theft definition, inheritance memes |
| 11 | `Rootedness` | Rooted ↔ Mobile | `Migrate`, settlement founding/abandonment thresholds |
| 12 | `FutureOrientation` | Long-term ↔ Present | `Farm` vs. `Forage`, granary investment |
| 13 | `Trust` | Generalized trust ↔ Suspicion | stranger interaction, trade friction, `paranoia` pressure |
| 14 | `RoleRigidity` | Rigid roles ↔ Fluid roles | occupation switching, who may hunt/fight/lead |
| 15 | `NatureReverence` | Reverent ↔ Dominion | over-hunting/clearing restraint, totem memes |

**Slice 1 ships 8 axes** (0, 1, 2, 4, 5, 6, 13, 3). The enum reserves all 16 so data layout and
saves don't change when the rest are switched on.

### 2. Per-Person State (SoA columns in `PersonStorage`)

```cpp
inline constexpr std::size_t VALUE_AXIS_COUNT{16};
inline constexpr std::size_t CULTURE_AI_SLOTS{12};

struct CultureTag {};
using CultureId = SlotHandle<CultureTag>;   // generational: stale IDs never alias a new culture

/// Learned values. Not inherited genetically: built from parents at birth, then shaped monthly.
/// int16 (not int8) so small monthly pulls don't round to zero (see Step F).
struct ValueVector {
    std::array<std::int16_t, VALUE_AXIS_COUNT> v{};
};

// New PersonStorage columns (moved together on swap-and-pop, like every other column):
std::vector<ValueVector> m_values{};                                   // 32 B
std::vector<CultureId> m_primary_cultures{};                           // 8 B
std::vector<std::array<std::int8_t, CULTURE_AI_SLOTS>> m_culture_ai{}; // 12 B, rebuilt monthly
```

52 bytes per live person. 50k in the focus bubble ≈ 2.6 MB; even 1M fully live ≈ 52 MB.
`conformity` is **not** duplicated: it is the existing `TraitId::Conformity` column.

### 3. Per-Host State (embedded in `BandData` and `SettlementData`)

```cpp
inline constexpr std::size_t MAX_HOST_CULTURES{4};

struct CultureShare {
    CultureId culture{};
    std::uint16_t share_q16{0u};   // fraction of residents, 0..65535
};

struct CultureHostState {
    std::array<std::int16_t, VALUE_AXIS_COUNT> norm{};       // prestige-weighted mean
    std::array<std::uint16_t, VALUE_AXIS_COUNT> stddev{};    // spread, value points
    std::array<CultureShare, MAX_HOST_CULTURES> mix{};       // sorted desc by share; rest = "other"
    std::array<std::int8_t, CULTURE_AI_SLOTS> norm_ai{};     // norm-derived AI bias
    std::uint64_t taboo_mask{0u};                            // union of dominant culture taboos
    std::uint16_t schism_seasons{0u};                        // hysteresis counter
    std::uint16_t syncretism_seasons{0u};                    // hysteresis counter
    std::uint16_t recent_deaths_violent{0u};                 // reset seasonally; war-weariness
};
```

About 140 bytes per host. 10k hosts ≈ 1.4 MB. `Band → Settlement` founding copies the band's
`CultureHostState`; de-urbanization (`crisis_and_collapse.md`) copies it back.

### 4. Culture Identity (`CultureStorage`, `SlotMap<CultureId>`)

```cpp
struct CultureData {
    CultureId id{};
    std::uint32_t name_id{0u};            // NameTable-interned; generated via naming_and_lineages
    CultureId parent_a{};                 // schism parent, or first syncretic parent
    CultureId parent_b{};                 // second syncretic parent (invalid otherwise)
    std::uint64_t founded_tick{0u};
    std::uint16_t language_id{0u};        // LanguageId (Phase 4–5 drift)
    std::array<std::int16_t, VALUE_AXIS_COUNT> centroid{}; // population-weighted over hosts
    std::uint32_t population{0u};         // recomputed monthly
    MemeSet memes{};                      // see Meme Registry
    std::uint64_t taboo_mask{0u};         // TabooMask over food/action taboo bits
};
```

A culture with `population == 0` for a full year is retired from the live `SlotMap`. Its record is
copied into the Chronicle as `CultureHistory` so lineage trees survive.

### 5. Grievances (`GrievanceLedger`)

```cpp
enum class GrievanceKind : std::uint8_t { Raid, Massacre, Conquest, BrokenTruce, Enslavement };

struct Grievance {
    CultureId victim{};
    CultureId offender{};
    std::uint16_t intensity{0u};    // 0..65535
    GrievanceKind kind{GrievanceKind::Raid};
    std::uint64_t origin_tick{0u};
};
// Flat std::vector<Grievance>, kept sorted by (victim, offender). Sparse: dozens to low
// thousands of entries world-wide. No per-tick access; AI reads the cached result.
```

- **Created/raised** by events: a raid on a host adds `kind`-scaled intensity for the *dominant*
  culture of victim and offender hosts.
- **Decays** yearly: −4% oral; −1% once the victim culture has `Writing` (histories, holy texts).
  Decay is scaled by the victim's `Retribution` norm (retributive cultures forget more slowly).
- **Effects:** raises `Attack` bias against the offender culture's hosts; blocks truce
  formation above a threshold; feeds the *Grievance* shock to members; can trigger schism
  (see §9).

### 6. Experience Shocks (how history becomes culture)

Events emit a shock to each person who **lived through it** (was in the host or the event's
radius). Shocks change *individual* values only; norms follow on their own.

```cpp
enum class CultureShockKind : std::uint8_t {
    RaidVictim, RaidSuccess, RaidFailure, BattleSurvived, KinKilledByOutsider,
    Famine, Abundance, Plague, ForeignTradeContact, ForeignKindness, LeaderBetrayal,
    FrontierLife, Count
};

struct CultureShockDef {
    CultureShockKind kind;
    std::array<std::int8_t, VALUE_AXIS_COUNT> delta;  // percent units at plasticity 1.0
    bool raises_grievance;
};
inline constexpr std::array<CultureShockDef, ...> CULTURE_SHOCKS{ /* constexpr table */ };
```

Sample rows (percent units):

| Shock | Martial | Xenophilia | Trust | Collectivism | Other |
| :--- | :-: | :-: | :-: | :-: | :--- |
| `RaidVictim` | +6 | −8 | −6 | +4 | grievance |
| `RaidSuccess` | +4 | −2 | 0 | 0 | +2 `Honor` |
| `RaidFailure` | −5 | 0 | 0 | 0 | — |
| `KinKilledByOutsider` | +5 | −6 | −4 | 0 | +6 `Retribution`, grievance |
| `Famine` | 0 | −2 | −2 | +5 | +6 `FutureOrientation`, +4 `Austerity` |
| `ForeignTradeContact` | −1 | +3 | +2 | 0 | — |
| `FrontierLife` (monthly, see `territory.md`) | +1 | 0 | −1 | 0 | — |

**Plasticity by age** (`Q8`, 256 = 1.0): `0–7`: 128 (felt through family) · `8–25`: 256 ·
`26–40`: 96 · `41+`: 40. This is what produces cohort effects: a war shapes the children who
saw it, and the norm moves 15–25 years later when that cohort dominates the adult population.

Shocks are applied at the event (they are rare). A person's total shock movement per month is
capped at ±12 percent units (±1200 points) per axis so a single bad month cannot flip a personality.

### 7. Transmission at Birth

```
child.v[k] = (mother.v[k] + father.v[k]) / 2                 // vertical
           + (host.norm[k] - parent_mean) / 4                // oblique: the wider community
           + mutation                                        // ±300 uniform, keyed stream
```

`mutation` draws from `stream_key(world_seed, tick, child_id, RngPurpose::CultureMutation)` (a
new `RngPurpose`), never from `m_rng`, so culture can't shift other random draws.

`primary_culture` at birth: the father's or mother's culture, chosen by the dominant
inheritance meme. A minority-culture child in a host whose dominant culture holds ≥ 75% share
switches to the dominant culture with probability `0.25 × parental_conformity`. This is the
only assimilation path; adults never relabel.

### 8. Monthly Update (`SimEngine::advance_culture`, on month boundary)

All math in `int32`/`int64`, results saturated to the storage type. Every fixed-point multiply
goes through one helper, `scale_q(x, rate, shift)`, that **rounds half away from zero**. A bare
`>>` floors (C++20 defines it as arithmetic), which would make every negative move one point
larger than its positive mirror and slowly bias all norms downward.

**Step A — Prestige weights.** For each resident, `w_i = 256 + prestige_i` (`Q8`).
`prestige_i` = leader bonus + skill/knowledge level + offspring count + stockpile contribution,
clamped to `[0, 1024]`. Replaced by `notoriety_and_reputation.md` `Authority`/`Martial` once
implemented. **This is the payoff-biased learning term**: values held by people who prosper get
more weight, so "what works spreads" without anyone scripting it.

**Step B — Norm from members (bottom-up).**

```
target[k]  = Σ w_i · v_i[k] / Σ w_i                         // int64 accumulator
norm[k]   += scale_q(target[k] − norm[k], ALPHA_Q16, 16)      // ALPHA ≈ 0.15 / month
stddev[k]  = isqrt(Σ w_i · (v_i[k] − norm[k])^2 / Σ w_i)      // integer sqrt, deterministic
```

**Step C — Contact diffusion (horizontal, between hosts).**

```
openness_s  = (norm_s[Xenophilia] + 10000) / 2               // 0..10000
norm_s[k]  += Σ_n contact[s][n] · openness_s · (norm_n[k] − norm_s[k]) · GAMMA
```

`contact[s][n]` comes from a decaying `ContactLedger`: trades, intermarriages, migrants, shared
contested cells (`territory.md` `border_pairs`). Edges below a floor are pruned. Process hosts in ascending
slot order, reading a **snapshot** of last month's norms so order can't matter.

**Step D — Ecological restoring force.**

```
norm[k] += scale_q(biome_baseline[k] − norm[k], DELTA_Q16, 16)   // DELTA ≈ 0.005 / month
```

`biome_baseline` is a small constexpr table per dominant biome (harsh/scarce biomes lean
`Collectivism` and `FutureOrientation`; rich river valleys lean `Hierarchy`). This term is weak
on purpose. It keeps norms from wandering forever without overriding history.

**Step E — Restoring force against runaway militarism.** `recent_deaths_violent / residents`
above 5% in a season emits a war-weariness shock (−Martial, +Collectivism) to bereaved kin, and
`RaidFailure` strips the prestige bonus from the raid leader. Together with Step D these break
the "aggressive leader → raids → more aggression" positive feedback loop.

**Step F — Pull members toward the norm (top-down).**

```
c_i      = conformity_i quantized to Q8 (0..256)
v_i[k]  += scale_q((norm[k] − v_i[k]) · c_i, BETA_Q16, 24)    // BETA ≈ 0.04 / month
```

**Soft bounds.** Any step that pushes a value *away* from zero is scaled by
`(MAX − |x|) / MAX`. Values approach the poles asymptotically instead of slamming into a clamp.

**Step G — Rebuild AI caches.** `norm_ai` per host and `m_culture_ai` per person (§11).

**Cost:** focus-bubble people × 16 axes ≈ 1M integer ops/month for 50k people, plus
hosts × axes + contact edges. Negligible.

### 9. Schism, Assimilation & Syncretism (seasonal)

Distance between a host and its dominant culture's centroid:
`D = Σ_k |norm[k] − centroid[k]| / (VALUE_AXIS_COUNT · 10000)` in `[0, 1]`.

| Transition | Condition (all must hold) | Result |
| :--- | :--- | :--- |
| **Schism** | `D ≥ T_SPLIT` (0.30) for 8 consecutive seasons (`schism_seasons`) · contact with the culture's other hosts below `C_LOW` · a **trigger**: grievance against a host of its own culture, *or* a leader with high `ambition`, *or* (later) `BeliefSystemId` divergence | New `Culture` forked; `parent_a` = old; memes copied; language begins drifting; name from `naming_and_lineages` daughter-dialect rules |
| **Re-merge (siblings)** | Two cultures sharing a parent with centroid distance `< T_MERGE` (0.08) for 20 seasons · high mutual contact | Smaller culture absorbed into larger; lineage recorded |
| **Syncretism** | Two cultures each `≥ 30%` share in one host for 160 seasons (≈ 40 years) · `syncretism_seasons` counter | New hybrid `Culture` (`parent_a`, `parent_b`); centroid = share-weighted mean; memes merged by §10 conflict rules; residents' children inherit it |
| **Assimilation** | Handled per birth (§7); a culture vanishes when its population reaches 0 | — |

Counters reset to 0 as soon as a condition fails. `T_MERGE ≪ T_SPLIT` gives hysteresis, so
cultures can't flicker between split and merged. `T_SPLIT` scales up by 25% for every 256
live cultures, a soft cap that prevents fragmentation explosions on huge maps.

### 10. Meme Registry (Value Level 2 — discrete practices)

**Rule: a meme exists only if it changes a decision or an outcome.** Most "flavor" is
*derived* at render time from axes and local resources instead of being stored.

```cpp
enum class MemeHook : std::uint8_t {
    FoodChoice, Inheritance, Justice, Marriage, RitualEvent, CorpseHandling,
    Hospitality, IdentityMarker, ResourceRestraint, Count   // no "None" enumerator
};

enum class MemeGroup : std::uint8_t { None, Inheritance, Justice, Marriage, Burial };

struct MemeDef {
    MemeId id;
    std::string_view key;                               // debug/UI only, not hot path
    MemeHook hook;
    MemeGroup exclusive_group;                          // at most one meme per group
    std::array<std::int8_t, VALUE_AXIS_COUNT> affinity; // axes that favor adoption
    MemeAdoption adoption;                              // which event/condition introduces it
};

inline constexpr std::array<MemeDef, MEME_COUNT> MEME_TABLE{ /* ... */ };

struct MemeSet {
    std::bitset<256> active{};
    std::uint64_t food_taboo_species{0u};   // parameter: bitmask over SpeciesDef ids
    std::uint32_t totem_species{0u};        // parameter for IdentityMarker memes
};
```

**Schema enforcement:**

1. `MemeHook` has no `None` value, so every row must name a real hook.
2. `static_assert` that `MEME_TABLE[i].id == i` and every `exclusive_group` member is unique per
   culture by construction (`MemeSet::activate` clears the group first).
3. A **consumer registry** test: every `MemeHook` value is consumed by at least one system
   function (registered via a constexpr list next to the consumer). Adding a hook without a
   consumer fails `sim_core_tests`.
4. `IdentityMarker` memes (dyes, roof styles, totems) are only legal because they feed the
   in-group recognition check: same marker ⇒ `Trust` bonus at first contact and `Attack`
   hesitation. The renderer may also draw them, but that is not their justification.

**Adoption is event-driven, not rolled at random.** `MemeAdoption` kinds:

- `ThresholdEvent`: e.g. ≥ 3 sickness events from one food species in 5 years ⇒
  `FoodTaboo(species)`.
- `AxisDrift`: a host norm crossing an affinity threshold for N seasons (e.g. `Retribution`
  > +4000 ⇒ `BloodFeud`; < −2000 ⇒ `Wergild`).
- `Invention`: a high-`curiosity`/`Ne` person proposes it; spreads if their prestige is high.
- `Contact`: copied from a neighbor culture with probability ∝ contact × openness.

**Starter set (≈ 20):**

| Group / hook | Memes | Concrete effect |
| :--- | :--- | :--- |
| Inheritance | `Patrilineal`, `Matrilineal`, `Partible`, `CommunalReturn` | Who receives tools/stockpile shares/leadership on death |
| Justice | `BloodFeud`, `Wergild`, `Exile`, `ElderArbitration` | Response to intra/inter-group killing; feud chains vs. resource transfer |
| Marriage | `Exogamy`, `Endogamy` | Pairing search radius; contact-ledger edges between hosts |
| Burial / `CorpseHandling` | `Inhumation`, `Cremation`, `Exposure` | Corpse disease transmission (`health_and_medicine.md`), grief relief |
| `RitualEvent` | `HarvestFeast`, `FuneralRite`, `WarDance`, `ComingOfAge` | Cohesion/stress/grief relief; pre-raid boldness; conformity boost at maturity |
| `FoodChoice` | `FoodTaboo(species)` | Excludes species from `Forage`/`Hunt` targets |
| `Hospitality` | `GuestRight` | Strangers inside the host aren't valid `Attack` targets; trade bonus |
| `IdentityMarker` | `Totem(species)`, `DyeColor(flora)` | In-group recognition (above) |
| `ResourceRestraint` | `SacredGrove`, `HuntingSeason` | Chunks/species protected from depletion |

Grow past ~20 only when a new meme has a consumer ready in the same change.

### 11. Utility AI Integration (hot path)

Per-tick action scoring must stay a lookup. Culture contributes through two monthly-built
caches:

- **`CultureAiSlot`** (12 slots) maps onto `ActionId`s via a constexpr table:
  `Aggress` (`Attack`), `Guard` (`Defend`, `Rally`), `Share` (`ShareFood`),
  `OutgroupSocial` (`Socialize` toward other hosts/cultures), `IngroupSocial`, `Teach`,
  `Innovate` (`Experiment`), `Obey` (order compliance), `Ritual`, `RiskForage` (`Hunt`),
  `Settle` (`Farm`, `Build`), `Roam` (`Migrate`).
- **Host `norm_ai[slot]`** = Σ over axes of `norm[k] × AXIS_SLOT_WEIGHT[k][slot]` (constexpr
  16 × 12 table, same style as the 19 × 16 personality matrix), divided by `VALUE_MAX`
  (via `scale_q`), then saturated to `int8`.
- **Person `m_culture_ai[slot]`** = own-value bias blended toward `norm_ai` by conformity:
  `own + c_i · (norm_ai − own) >> 8`.

Per tick: `score *= 1 + m_culture_ai[slot(action)] / 256`. One byte load, no axis math.
Taboos are a hard filter: `CovertOrTaboo` actions matching `host.taboo_mask` are skipped unless
the person's `conformity` is low *and* the action is unobserved (existing covert rules).
Grievance targeting is resolved at target selection, not scoring: when picking raid/attack
targets, hosts of an offender culture get a priority bonus.

### 12. Hybrid LOD

- **Focus bubble (Tier 0 live):** full per-person loop above.
- **Dehydrate:** the host already stores `norm` and `stddev`; per-person `ValueVector`s are
  dropped. Notable Individuals keep theirs.
- **Macro drift (dehydrated hosts):** Steps C–E run unchanged. Step B/F collapse to: shocks
  apply to `norm` scaled by the plastic-age fraction of the age distribution, and widen
  `stddev`; conformity pressure narrows `stddev` monthly.
- **Hydrate:** sample `v[k] = norm[k] + noise` with noise matching `stddev`, from the
  existing `RngPurpose::LodHydrate` keyed stream. Culture mix shares decide each hydrated
  person's `primary_culture`.

The number of people on the map does not set culture's cost. Hosts and contact edges do.

### 13. Hierarchical Subcultures (`SubcultureOverlay`)

Subgroups (`MilitaryUnit`, `Gang`, later guilds/priesthoods) don't own a full culture. They hold
a sparse overlay on their parent `CultureId`:

```cpp
struct SubcultureOverlay {
    CultureId parent{};
    std::array<std::int8_t, VALUE_AXIS_COUNT> axis_delta{};   // percent units
    std::bitset<256> meme_add{};
    std::bitset<256> meme_remove{};
};
```

Members' effective norm for Step F is `host.norm + overlay.axis_delta × 100` while they're on
duty (soldiers) or in the gang's territory. Overlays drift by the same Step B rule over their
own members.

**Military subculture & fighting culture** (distinct per army, not identical per nation):

- **Weapon & kit preferences:** favored weapon classes/tiers (spear phalanx, skirmish
  bow/sling, heavy shock infantry, cavalry), emerging from which kit won past battles
  (`RaidSuccess`/`BattleSurvived` shocks tagged by weapon class).
- **Tactical doctrine:** skirmish/ambush vs. shield wall vs. shock charge vs. siege/attrition.
- **Martial ethos:** surrender/prisoner norms, loot/pillage rules, courage/retreat thresholds
  layered on soldiers' `OrderCompliance` and `Defend`/`Attack`/`Rally` weights.

### 14. Language, Religion, Government (boundaries)

- **Language (`LanguageId`):** owned by `CultureData`. Schism starts daughter-dialect drift.
  Mutual intelligibility lowers `Teach` / `Socialize` / diplomacy speed until translators or
  `Writing` bridge the gap (`communication_and_media.md`).
- **Religion (`BeliefSystemId`):** its own entity with its own drift and schisms, *not* a
  culture axis. `SacredAuthority` sets how much religion matters in a culture, not which one.
- **Government:** an institution on `Polity` (`social_and_hierarchy.md`), not culture state.
  Culture sets legitimacy: a high-`Hierarchy`, high-`SacredAuthority` norm accepts divine
  kingship; a low-`Hierarchy`, high-`KinLoyalty` norm resists centralization and raises
  `unrest` under it.

## Invariants (enforce in code review)

- Swap-and-pop in `PersonStorage` moves `m_values`, `m_primary_cultures`, `m_culture_ai` with
  every other column.
- Host culture state moves with residency transitions: `Band → Settlement` founding and
  settlement collapse back to band. A person's host is always their single civic residency.
- `CultureHostState::mix` shares sum to ≤ 65535; recomputed when residents change, not per tick.
- No culture code reads `m_rng`. Mutation and hydration use keyed streams.
- All cross-host updates read last month's snapshot; iteration is by ascending slot index.
- No heap allocation in Step A–G inner loops; scratch buffers live on `SimEngine` and are reused.

## Connections to Other Systems
- **Personality & Behavior (`personality.md`, `utility_ai_matrix.md`):** `conformity` scales
  the norm pull (Step F); `curiosity`/`Ne` drive meme invention; `GroupNorm` & `CovertOrTaboo`
  govern taboo obedience. Personality is innate; `ValueVector` is learned. They stay separate.
- **Territory ([territory.md](territory.md)):** shared contested cells add contact edges
  (hybridization) and frontier exposure shocks (+Martial, −Trust); culture identity markers and
  grievances raise border friction.
- **Social (`social_and_hierarchy.md`):** `Band`/`Settlement` embed `CultureHostState`; `Polity`
  aggregates hosts' norms for legitimacy and diplomacy.
- **Combat (`combat_and_warfare.md`):** raids/battles emit shocks and grievances; military
  overlays shape soldier kit and doctrine.
- **Knowledge (`knowledge_and_education.md`):** `Tradition` scales adoption speed; `Writing`
  slows grievance decay and language drift.
- **Health (`health_and_medicine.md`):** burial memes change corpse disease transmission;
  plague emits shocks.
- **Notoriety ([notoriety_and_reputation.md](notoriety_and_reputation.md)):** supplies the
  prestige weights of Step A once implemented.
- **Naming & Lineages ([naming_and_lineages.md](naming_and_lineages.md)):** `LanguageId` drives
  name phonology and daughter-dialect drift; `CultureId` and `SubcultureOverlay` define
  `Mononym`/`TwoPart`/`ThreePart` naming rules and new culture names on schism/syncretism.
- **Crisis & Collapse ([crisis_and_collapse.md](crisis_and_collapse.md)):** legitimacy
  mismatch between culture norms and governance raises `unrest`.
- **Chronicle (`stats_and_chronicle.md`):** schisms, syncretisms, extinct cultures, and
  grievance origins are Chronicle events; `CultureHistory` preserves lineage trees.

## Implementation Checklist

Each slice is independently testable. Tests are `doctest` in `sim_core_tests`.

- [ ] **Slice 1 — Values & norms:** `ValueVector` + `CultureId` columns; `CultureHostState` on
  `BandData`/`SettlementData`; 8 axes; Steps A, B, F, soft bounds; birth transmission;
  `RngPurpose::CultureMutation`.
  *Tests:* same seed ⇒ identical norms after 500 simulated years; norms stay in range; a
  high-conformity host's `stddev` shrinks; a value within 1% of the norm still moves (no
  rounding dead zone); positive and negative pulls of equal size move equal distances; swap-and-pop keeps values attached to the right
  person.
- [ ] **Slice 2 — Experience shocks:** `CULTURE_SHOCKS` table, age plasticity, monthly cap.
  *Test:* a host raided in year 0 shows a Martial-norm peak 15–25 years later that decays over
  2–3 generations without further raids.
- [ ] **Slice 3 — Restoring forces & AI caches:** Steps D, E, G; `norm_ai`, `m_culture_ai`;
  per-tick multiplier hook.
  *Test:* a forced "always raid" leader doesn't drive Martial to the pole once war-weariness
  and failures accrue (no runaway).
- [ ] **Slice 4 — Contact diffusion:** `ContactLedger`, Step C with snapshot reads.
  *Test:* two isolated hosts diverge; connecting them converges their norms at a rate that
  scales with `Xenophilia`.
- [ ] **Slice 5 — Identity:** `CultureStorage`, culture mix, assimilation at birth, schism /
  re-merge / syncretism with hysteresis, `GrievanceLedger`, Chronicle events.
  *Tests:* no split/merge flicker at thresholds; schism requires a trigger; lineage recorded.
- [ ] **Slice 6 — Meme registry:** `MEME_TABLE` (~20), consumer-registry test, event-driven
  adoption, taboo filtering in action selection.
- [ ] **Slice 7 — LOD:** macro drift, dehydrate/hydrate of values from `norm`/`stddev`.
- [ ] **Phase 4–5:** remaining 8 axes; `SubcultureOverlay` + military doctrine; `LanguageId`
  divergence; `BeliefSystemId`; Polity legitimacy.

## Brainstorm Notes
- Founding myths: the first major shock a culture experiences could be recorded as its
  "origin story" and give that shock's axis deltas extra stickiness.
- Diaspora: a culture whose hosts are all minorities elsewhere could gain `KinLoyalty` and
  `Tradition` (identity preservation pressure).
- Prestige of *foreign* cultures: a militarily dominant neighbor's memes could be copied
  (`Contact` adoption weighted by the neighbor's power level), not just its norms.
- Tuning targets to check in soak runs: number of live cultures per 1,000 people, average
  culture lifespan, how often schisms follow wars.
