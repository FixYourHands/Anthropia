# Feature: Communication, Media & Information Networks *(Planned: Phase 3C–5)*

## Overview
Governs how individuals (`Person`) and groups (`Band`, `Gang`, `MilitaryUnit`, `Settlement`, `Polity`) exchange warnings, tactical cues, personal letters, trade/supply requests, treaties, and knowledge across distances.

Communication is strictly constrained by **unlocked technology & Era**, **shared language & literacy**, **knowledge of the recipient's location**, and **active physical infrastructure**—while higher communication tiers dramatically compress coordination and resupply latency across the simulation.

---

## Core Data & Mechanics

### 1. Eight-Level Era & Tech Communication Ladder (`CommTier`, `0..7`)
Every transmission selects the **highest valid medium** supported by both sender and recipient (or sender + courier relay).

> [!NOTE]
> **Knowledge is the gate; the Era is typical (audit P2-2).** Each `CommTier` unlocks from the knowledge node named in the table. The Era in parentheses is when that node usually appears, not a requirement, because `EraId` is only a computed label (`DECISIONS.md` §4, *Spec-Drift Contract*, item 1). `CommTier::Letter` therefore ships in Phase 3C without metals or `EraId`.

| `CommTier` | Medium / Channel | Required Tech / Era (`knowledge_taxonomy.md` & `era_progression.md`) | Range & Latency | Constraints & Capabilities |
| :---: | :--- | :--- | :--- | :--- |
| **`0`** `Gesture` | **Gestures, Hand Signals & Facial Cues** | Always unlocked (`Era 0`) | Line-of-sight / same or adjacent tile (`~0` latency) | Works across unshared `LanguageId` for basic intent (`Threat`, `Follow`, `Stop`, `Attack`, `Share`); blocked by walls, darkness, or fog. |
| **`1`** `Speech` | **Spoken Speech & Shouting** | Vocal / Basic Instincts (`Era 0`) | Same/adjacent `Chunk` (`~0` latency) | Modulated by shared `LanguageId` ([culture.md](culture.md)); unshared tongues reduce clarity until translators or bilingual contact bridge them. |
| **`2`** `Signal` | **Long-Range Primitive Signals** *(Drums, Horns, Smoke, Signal Fires)* | `Firecraft` / `Vocal Chant & Percussion` (`Era 0–2`) | Multi-chunk / ridge-to-ridge (`ticks`) | Pre-agreed **low-bandwidth codes only** (`RaidAlarm`, `Rally`, `Help`); cannot convey complex manifests or detailed letters. |
| **`3`** `Runner` | **Oral Runners & Envoys** | `Era 0+` (foot), `Animal Husbandry` / `Wheel` (`Era 3–5`) | Regional / cross-map (days–weeks by travel speed) | Requires `KnownLocation` of recipient; prone to memory drift (`honesty`) or ambush en route. |
| **`4`** `Letter` | **Written Letters, Scrolls & Dispatches** | `PhoneticWriting` (prereqs `SpokenLanguage` + `Counting`, learned in a `Settlement`; typically `Era 5–6`) + writing materials (`clay` tablets first) | Anywhere with a `KnownLocation` (courier travel speed) | High fidelity (zero memory drift); requires sender/receiver `Writing` literacy **or** a `scribe_archivist`; interceptable unless encrypted. |
| **`5`** `Postal` | **Organized Postal Relays & Print Media** | `Postal` / `Paved Roads` (`Era 8+`), `Printing Press` (`Era 10+`) | Polity-wide & cross-border (relay-mount / ship / rail speed) | Cuts letter transit `2x–5x`; introduces civic `AddressBook`/registries; `Print` broadcasts news, decrees, and bounties region-wide. |
| **`6`** `Wire` | **Telegraph & Telephony** | `Telegraphy & Basic Circuits` (`Era 11`), `Telephony` (`Era 11–12`) | Connected wire network (`1–2` ticks) | Requires wired trunk + `telegraph_operator` / power; vulnerable to line-cutting; transforms remote supply, rail, and army coordination. |
| **`7`** `Broadcast` | **Radio Broadcast & Digital Internet** | `Radio` (`Era 11–12`), `Computer Networking & Internet Protocols` (`Era 12`) | Continental / Global (`0–1` ticks) | Wireless/packet routing; supports encrypted channels (`Cryptography`), global location directories, mass knowledge diffusion, and instant multi-region logistics. |

### 2. Known-Location Gate & Stale-Address Forwarding
No person or group can dispatch a remote message (`CommTier::Runner` and up) to an unknown destination:
- **Individual `ContactMemory` (Bounded Ring Buffer / SoA):**
  - Stores `{ target_id, last_known_coord, observed_tick, confidence }`, populated **only** via direct observation, `Socialize` rumor/location sharing, scouts, maps, or registries.
- **Group `GeographicKnowledge` (`Band` / `Settlement` / `Polity`):**
  - Tracks known coordinates of settlements, diplomatic capitals, trade hubs, and active armies (expanded by scouts, embassies, `Cartography`, and `Postal`/`Internet` directories).
- **Unknown Target:** Remote sending (`SendLetter`, `RequestSupply`, `DispatchEnvoy`) is blocked (`score = 0.0f` / unavailable) until a location is scouted, asked from travelers, or looked up.
- **Moving Targets & Forwarding Trails:** If the recipient moved after `observed_tick`, the courier arrives at `last_known_coord` and **queries locals or postal records for a forwarding trail**. If a recent trail exists, delivery proceeds with added transit delay; otherwise the message fails and returns undelivered.

### 3. Physical Infrastructure, Alternate-Path Rerouting & Stepwise Fallback
Advanced communication (`CommTier::Postal` to `CommTier::Broadcast`) depends on active physical infrastructure—postal relay stations, roads/bridges, telegraph trunks, power grids, radio towers, and network nodes:
1. **Reroute First:** When primary infrastructure is destroyed or severed (by raids, sieges, sabotage, or disasters), a group first attempts to **reroute through an alternate active physical channel** if one is available (e.g., surviving telegraph line, backup radio relay, coastal shipping post).
2. **Stepwise Degradation:** If no alternate physical path exists at that tier, the group automatically **steps down to the highest remaining working method** available to them (e.g., `Internet`/`Telegraph` $\rightarrow$ `Postal` $\rightarrow$ `Written/Oral Courier` $\rightarrow$ **`Primitive Signals`** such as smoke/drums/horns, or local speech/gestures if all else fails).

### 4. Cross-System Acceleration (Information Speed vs. Cargo Speed)
Higher communication tiers compress **request, order, and coordination latency**, while physical goods and armies still travel at their Era transport speed:
$$\text{TotalResupplyTime} = \text{RequestLatency}(\text{CommTier}, \text{Dist}) + \text{PrepTime} + \text{CargoTransitTime}(\text{TransportTier}, \text{Dist})$$
- **Distant Supply & Relief Convoys:** A starving outpost using foot runners waits weeks just for its plea to arrive before wagons depart; with `Telegraph` or `Radio`, allied depots dispatch rail/truck/airlift convoys almost immediately and dynamically reroute around blockades.
- **Military Command & Intelligence ([combat_and_warfare.md](combat_and_warfare.md)):** Enables silent tactical `HandSignals`, early `Smoke`/`Horn` raid warnings, coordinated multi-front campaigns (`Operational Art`), and wartime `Signals Intelligence` / line sabotage.
- **Trade & Diplomacy ([social_and_hierarchy.md](social_and_hierarchy.md)):** Accelerates treaty negotiation, call-to-arms, and market price/scarcity discovery so caravans head directly toward genuine shortages.
- **Knowledge & Notoriety Reach ([knowledge_and_education.md](knowledge_and_education.md), [notoriety_and_reputation.md](notoriety_and_reputation.md)):** Drives `RecognitionScope` (`Local` $\rightarrow$ `Global`), cross-border bounty circulation, and foreign scholarly outreach.

### 5. Hybrid LOD Rules
- **Micro Bubble (`ChunkGrid`):** Gestures, speech, and shouts resolve via zero-allocation neighboring-chunk queries.
- **In-Flight Couriers & Macro Transit:** Couriers inside the focus bubble travel on tile paths; outside focus / at macro LOD, inter-settlement dispatches step cleanly via arrival timers during `Dehydrate`/`Hydrate` so diplomacy and supply dispatches never stall.

---

## Connections to Other Systems
- **Knowledge & Education ([knowledge_and_education.md](knowledge_and_education.md), [knowledge_taxonomy.md](knowledge_taxonomy.md)):** Unlocks `Writing`, `Printing Press`, `Telegraphy`, `Radio`, `Internet`, and `Cryptography`, and governs `Oral` $\rightarrow$ `Internet` learning channels.
- **Era Progression ([era_progression.md](era_progression.md)):** Ties communication occupations (`scribe_archivist`, `postal_courier`, `printer_typesetter`, `telegraph_operator`, `network_admin`) and transport speeds (`foot`, `cart`, `ship`, `rail`) to `PowerLevel`.
- **Culture ([culture.md](culture.md)):** `LanguageId` divergence degrades vocal/written clarity across unshared tongues while leaving `CommTier::Gesture` and basic `CommTier::Signal` alarms functional.
- **Combat & Warfare ([combat_and_warfare.md](combat_and_warfare.md)):** Uses `HandSignals`/`Horns`/`Smoke` tactically and makes telegraph/radio/postal infrastructure prime sabotage targets forcing rerouting or fallback.
- **Social & Hierarchy ([social_and_hierarchy.md](social_and_hierarchy.md)):** Tracks `KnownLocation` directories, inter-settlement supply dispatches, and diplomatic messaging across `Band`, `Settlement`, and `Polity`.
- **Notoriety & Renown ([notoriety_and_reputation.md](notoriety_and_reputation.md)):** Advances `RecognitionScope` (`Local` $\rightarrow$ `Global`), spreads bounties, and gates foreign scholar recruitment reach.

---

## Implementation Checklist
- [ ] **Phase 3C:** Local `ChunkGrid` `Gesture` / `Speech` comprehension check (`LanguageId` hook) + bounded `ContactMemory` (`KnownLocation`)
- [ ] **Phase 3C:** `CommTier::Signal` primitive signals (`Smoke`/`Drums`/`Horns` `RaidAlarm`) + `CommTier::Runner` oral runners & `CommTier::Letter` `PhoneticWriting` letters with stale-address forwarding trails
  - `ACCEPTANCE:` `tests/test_knowledge.cpp`: "a settlement with SpokenLanguage and Counting can learn PhoneticWriting with no metals and no EraId"
- [ ] **Phase 4:** Hybrid LOD macro transit timers for inter-settlement couriers/supply requests + `GeographicKnowledge` maps
- [ ] **Phase 5:** `CommTier::Postal` to `CommTier::Broadcast` infrastructure (`Postal`, `Print`, `Telegraph`, `Radio`, `Internet`), alternate-path rerouting, wartime severance fallback, `Cryptography`, and logistics dispatch speedup

## Brainstorm Notes
- *(Add postal interception/espionage rules, diplomatic embassy networks, censorship/propaganda filters, or emergency beacon ideas here.)*
