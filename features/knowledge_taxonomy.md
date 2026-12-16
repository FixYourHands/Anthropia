# Feature: Knowledge Taxonomy & Prerequisite Tree

## Overview
Defines the exhaustive hierarchical **Knowledge Tree (DAG)** spanning from ground-zero survival up through modern formal, natural, social, and applied sciences. Every field is represented as a node with explicit prerequisites (`[Prereq: ...]`), continuous `Mastery XP (0.0–100.0)`, and tier-gated unlocks across **Tier 0 (`Person`) $\rightarrow$ Tier 1 (`Band`) $\rightarrow$ Tier 2 (`Settlement`) $\rightarrow$ Tier 3 (`Polity`)**.

## Core Data & Mechanics
- **DAG Prerequisite Gating:** A person cannot gain XP in or unlock a child field unless **all required parent nodes** meet their minimum threshold (either in the person's own `KnowledgeMap`, via an active nearby `Teach` mentor, or via an accessible `Book` / `Library` / media pool).
- **Starting Presets:**
  - **Basic Instincts (Phases 1–4):** Root branch survival fields start at `Lv 1`.
  - **Zero Knowledge (Phase 5):** All nodes start at `0.0 XP`; Root branch nodes are bootstrapped through Curiosity/`Ne`/`Ti` `Experiment` trial-and-error and observation.
- **4-Tier Knowledge Aggregation:**
  - **Tier 0 (`Person`):** Sparse `KnowledgeMap` storing `Mastery XP (0.0–100.0)` only for discovered fields.
  - **Tier 1 (`Band`):** Tracks the **union/max** of live members' practical knowledge; lost if all masters perish before `Writing` exists.
  - **Tier 2 (`Settlement`):** Tracks specialist knowledge distributions plus persistent `Book` / `Library` / `Guild` repositories preserving prerequisite chains across generations.
  - **Tier 3 (`Polity / Country`):** Tracks institutionalized national knowledge (codified law, bureaucracy, universities, mass media, internet pools), enabling complex multi-branch fields even when no single citizen holds every prerequisite personally.

---

## Hierarchical Knowledge Tree

### Root Branch (`KnowledgeBranch::Root`): Embodied Survival & Pre-Literate Foundations
- **Sensory Ecology & Survival**
  - `Danger Avoidance` *(predator & hazard recognition)*
  - `Water Seeking` *(tracks, valleys, springs)*
  - `Foraging & Flora Recognition` *(edible vs. toxic plants)*
  - `Natural Shelter & Microclimate` *(caves, windbreaks, insulation)*
  - `Basic Signaling & Vocalization` *(alarm calls, pointing, proto-speech)*
- **First Manipulation**
  - `Firecraft` *(ember preservation $\rightarrow$ friction/spark ignition $\rightarrow$ controlled hearth $\rightarrow$ high-heat kilns)*
  - `Lithic Toolmaking` *(flint knapping $\rightarrow$ grinding/polishing $\rightarrow$ hafted spears & axes)*

---

### Branch I: Language, History, Philosophy & Humanities
- `Spoken Language` `[Prereq: Basic Signaling]`
  - `Storytelling & Oral Tradition` $\rightarrow$ `Mythology & Folklore`
  - `Rhetoric & Oratory` $\rightarrow$ `Persuasion & Propaganda`
  - `Symbolic Tallying & Tokens`
    - `Pictographic / Ideographic Writing`
      - `Phonetic Writing & Literacy` `[Prereq: Spoken Language]`
        - *Writing gate (audit P2-2):* the first runtime node is `KnowledgeDomain::PhoneticWriting` with prerequisites `SpokenLanguage` + `Counting`, learnable only by `Settlement` members. Until the full taxonomy ships, it stands in for `Symbolic Tallying` and `Pictographic Writing` too. It gates Writing on knowledge alone, never on Era or metals (`DECISIONS.md` §4, *Spec-Drift Contract*, item 1).
        - `Grammar & Philology` $\rightarrow$ `Poetics & Literature`
        - `Linguistics` *(Phonetics $\rightarrow$ Syntax $\rightarrow$ Semantics $\rightarrow$ Historical Linguistics $\rightarrow$ Sociolinguistics)* `[Prereq: Comparative Languages]`
        - `Translation & Multilingualism`
        - `Archival Record-Keeping` $\rightarrow$ `Chronicles & Annals`
          - `Historiography & Critical History` `[Prereq: Phonetic Writing, Formal Logic]`
            - `Archaeology` `[Prereq: Historiography, Geology & Stratigraphy]`
            - `Genealogy & Prosopography` *(tracking lineages & elites)*
            - `Economic & Military History`
        - `Philosophy` `[Prereq: Phonetic Writing, Rhetoric & Oratory]`
          - `Natural Philosophy` *(early precursor to empirical science)*
          - `Ethics & Moral Philosophy` $\rightarrow$ `Bioethics`, `AI Ethics`
          - `Epistemology` *(theory of knowledge & evidence)*
          - `Metaphysics & Ontology`
          - `Political Philosophy` $\rightarrow$ `Ideology & Social Contract Theory`
          - `Aesthetics & Art Theory`
          - `Philosophy of Science` `[Prereq: Empirical Scientific Method]`
        - `Theology & Comparative Religion` `[Prereq: Mythology & Folklore, Phonetic Writing]`
          - `Ritual & Liturgy` $\rightarrow$ `Canon Law & Doctrine` $\rightarrow$ `Comparative Religion`

---

### Branch II: Mathematics, Logic & Formal Sciences
- `Counting & Number Sense` `[Prereq: Symbolic Tallying]`
  - `Basic Arithmetic` *(addition, subtraction, multiplication, division, fractions)*
    - `Accounting & Double-Entry Bookkeeping` `[Prereq: Basic Arithmetic, Phonetic Writing]`
    - `Practical Geometry & Surveying` *(areas, volumes, land measurement)*
      - `Trigonometry`
        - `Euclidean & Analytic Geometry` `[Prereq: Elementary Algebra]`
          - `Differential Geometry & Topology` `[Prereq: Calculus & Real Analysis]`
    - `Elementary Algebra` `[Prereq: Basic Arithmetic]`
      - `Combinatorics & Probability Theory`
        - `Descriptive & Inferential Statistics`
          - `Biostatistics & Epidemiology` `[Prereq: Microbiology / Medicine]`
          - `Psychometrics` `[Prereq: Experimental Psychology]`
          - `Econometrics` `[Prereq: Macroeconomics]`
          - `Bayesian Inference & Decision Theory` `[Prereq: Formal Logic]`
      - `Linear Algebra` `[Prereq: Elementary Algebra, Practical Geometry]`
        - `Optimization & Operations Research`
        - `Numerical Analysis` `[Prereq: Calculus & Real Analysis]`
      - `Calculus & Real Analysis` `[Prereq: Elementary Algebra, Trigonometry]`
        - `Differential Equations`
          - `Dynamical Systems & Chaos Theory`
          - `Control Theory & Cybernetics` `[Prereq: Classical Mechanics or Electronics]`
      - `Number Theory` $\rightarrow$ `Modern Cryptography` `[Prereq: Formal Logic, Computer Science]`
    - `Formal Logic` `[Prereq: Rhetoric & Oratory or Elementary Algebra]`
      - `Symbolic & Mathematical Logic`
      - `Set Theory & Foundations of Math`
      - `Computability & Complexity Theory` `[Prereq: Algorithms & Data Structures]`

---

### Branch III: Physical Sciences (Physics & Chemistry)
- `Empirical Scientific Method` `[Prereq: Natural Philosophy, Formal Logic, Phonetic Writing]`
- **Physics Tree**
  - `Simple Machines & Statics` *(levers, pulleys, ramps)* `[Prereq: Basic Arithmetic, Practical Geometry]`
  - `Optics & Lenses` `[Prereq: Practical Geometry, Glassmaking]`
    - `Microscopy & Telescopy` *(unlocks Microbiology & Observational Astronomy)*
    - `Wave Optics & Spectroscopy` `[Prereq: Trigonometry]`
    - `Photonics & Lasers` `[Prereq: Quantum Mechanics]`
  - `Classical Mechanics` `[Prereq: Simple Machines, Elementary Algebra, Trigonometry; full mastery: Calculus]`
    - `Acoustics & Wave Mechanics`
    - `Fluid Mechanics & Aerodynamics` `[Prereq: Calculus & Real Analysis]`
    - `Ballistics` `[Prereq: Classical Mechanics]`
  - `Thermodynamics & Heat` `[Prereq: Firecraft, Calculus & Real Analysis]`
    - `Statistical Mechanics` `[Prereq: Probability Theory]`
  - `Electricity & Magnetism` `[Prereq: Calculus & Real Analysis, Classical Mechanics]`
    - `Electromagnetism & Maxwellian Theory`
    - `Radio & RF Physics`
  - `Atomic & Nuclear Physics` `[Prereq: Electromagnetism, Inorganic Chemistry]`
    - `Quantum Mechanics` `[Prereq: Linear Algebra, Differential Equations]`
      - `Condensed Matter & Semiconductor Physics`
      - `Particle Physics`
  - `Relativity & Gravitation` `[Prereq: Electromagnetism, Differential Geometry]`
    - `Astrophysics & Cosmology` `[Prereq: Atomic & Nuclear Physics, Observational Astronomy]`
- **Chemistry Tree**
  - `Alchemy & Proto-Chemistry` *(distillation, dyes, pigments, acids)* `[Prereq: Firecraft, Herbalism]`
  - `Inorganic Chemistry & Atomic Theory` `[Prereq: Alchemy, Empirical Scientific Method, Basic Arithmetic]`
    - `Analytical Chemistry & Stoichiometry`
    - `Physical Chemistry` `[Prereq: Thermodynamics & Heat, Calculus]`
    - `Electrochemistry` `[Prereq: Electricity & Magnetism]`
    - `Organic Chemistry`
      - `Biochemistry` `[Prereq: Cell Biology]`
      - `Polymer & Synthetic Chemistry`
      - `Pharmacology & Toxicology` `[Prereq: Human Anatomy & Physiology]`
    - `Materials Science` `[Prereq: Metallurgy, Inorganic Chemistry]` $\rightarrow$ `Composites`, `Nanotechnology`

---

### Branch IV: Earth, Atmospheric & Space Sciences
- `Cartography & Wayfinding` `[Prereq: Practical Geometry & Surveying]`
  - `Celestial Navigation` `[Prereq: Observational Astronomy, Trigonometry]`
  - `Geodesy & GIS` `[Prereq: Computer Science, Statistics]`
- `Weather Lore & Seasonal Tracking`
  - `Meteorology` `[Prereq: Thermodynamics & Heat, Fluid Mechanics]` $\rightarrow$ `Climatology`
- `Mineral Prospecting`
  - `Geology & Stratigraphy` `[Prereq: Inorganic Chemistry]`
    - `Soil Science (Pedology)` `[Prereq: Agriculture]`
    - `Hydrology`
    - `Seismology & Geophysics` `[Prereq: Acoustics & Wave Mechanics]`
- `Observational Astronomy` `[Prereq: Practical Geometry, Optics & Lenses]`
  - `Orbital Mechanics` `[Prereq: Classical Mechanics, Calculus]` $\rightarrow$ `Planetary Science`
- `Ecology` `[Prereq: Botany, Zoology, Descriptive & Inferential Statistics]`
  - `Conservation Biology & Resource Sustainability`

---

### Branch V: Biological, Agricultural & Medical Sciences
- **Botany & Food Production**
  - `Botany & Plant Taxonomy` `[Prereq: Foraging & Flora Recognition]`
    - `Agriculture` *(Lv 1 Planting $\rightarrow$ Lv 2 Irrigation $\rightarrow$ Lv 3 Crop Rotation)*
      - `Selective Breeding & Agronomy` `[Prereq: Agriculture Lv 3]`
      - `Plant Pathology & Pest Control` `[Prereq: Inorganic Chemistry / Biology]`
- **Zoology & Husbandry**
  - `Zoology & Animal Behavior` `[Prereq: Hunting / Tracking]`
    - `Animal Husbandry & Domestication` $\rightarrow$ `Selective Livestock Breeding`
    - `Veterinary Medicine` `[Prereq: Human Anatomy]`
- **Medicine & Life Sciences**
  - `First Aid & Trauma Care`
  - `Herbalism & Poultices` `[Prereq: Foraging & Flora Recognition]`
  - `Human Anatomy & Dissection` `[Prereq: Phonetic Writing]`
    - `Classical Surgery & Medicine` `[Prereq: Human Anatomy, Herbalism]`
    - `Physiology` `[Prereq: Human Anatomy, Chemistry]`
      - `Neuroscience` `[Prereq: Biochemistry, Electricity & Magnetism]`
  - `Cell Biology` `[Prereq: Microscopy, Botany or Zoology]`
    - `Microbiology & Germ Theory` `[Prereq: Microscopy]`
      - `Immunology & Vaccination`
      - `Epidemiology & Public Health` `[Prereq: Statistics, Urban Sanitation]`
    - `Genetics & Heredity` `[Prereq: Probability Theory]`
      - `Molecular Biology` `[Prereq: Biochemistry]` $\rightarrow$ `Genetic Engineering & Biotechnology`

---

### Branch VI: Behavioral & Social Sciences
- **Psychology Tree**
  - `Folk Psychology & Social Intuition` *(reading emotion, deception, intent)*
    - `Philosophical Psychology` `[Prereq: Philosophy]`
      - `Experimental Psychology` `[Prereq: Empirical Scientific Method, Descriptive & Inferential Statistics]`
        - `Cognitive Psychology` *(memory, attention, heuristics)* $\rightarrow$ `Cognitive Science` `[Prereq: Linguistics, Computer Science]`
        - `Developmental Psychology` *(childhood learning & maturation)*
        - `Social Psychology` *(conformity, authority, groupthink, bias)*
        - `Personality & Differential Psychology` `[Prereq: Psychometrics]`
        - `Clinical Psychology & Psychiatry` `[Prereq: Neuroscience, Classical Medicine]`
        - `Behavioral Economics` `[Prereq: Microeconomics]`
- **Sociology & Anthropology Tree**
  - `Kinship & Tribal Custom`
    - `Ethnography & Cultural Anthropology` `[Prereq: Phonetic Writing, Historiography]`
    - `Physical Anthropology` `[Prereq: Human Anatomy, Archaeology]`
    - `Sociology` `[Prereq: Historiography, Descriptive & Inferential Statistics, Social Psychology]`
      - `Demography & Population Dynamics` `[Prereq: Statistics]`
      - `Organizational & Institutional Sociology` *(bureaucracies, guilds, armies)*
      - `Urban Sociology` `[Prereq: Urban Planning]`
      - `Criminology & Deviance` `[Prereq: Codified Law]`
      - `Media & Mass Communication Studies` `[Prereq: Printing / Mass Media]`
- **Economics Tree**
  - `Barter & Gift Reciprocity`
    - `Trade, Coinage & Credit` `[Prereq: Basic Arithmetic]`
      - `Banking, Insurance & Finance` `[Prereq: Accounting, Probability Theory]`
      - `Microeconomics` `[Prereq: Elementary Algebra]`
        - `Game Theory` `[Prereq: Probability Theory, Formal Logic]`
        - `Industrial Organization & Trade Theory`
      - `Macroeconomics` `[Prereq: Descriptive & Inferential Statistics, Microeconomics]`
        - `Monetary & Fiscal Policy`
        - `Development & Welfare Economics`
- **Law & Political Science Tree**
  - `Customary Law & Taboos` $\rightarrow$ `Codified Law & Jurisprudence` `[Prereq: Phonetic Writing]`
    - `Contract & Property Law`
    - `Constitutional & Administrative Law`
    - `International Law & Treaty Craft`
  - `Governance` *(Chieftainship $\rightarrow$ Council/Monarchy $\rightarrow$ Bureaucracy)*
    - `Statecraft & Public Administration` `[Prereq: Accounting, Codified Law]`
    - `Political Science & Comparative Government` `[Prereq: Historiography, Sociology, Political Philosophy]`
    - `Geopolitics & Grand Strategy` `[Prereq: Cartography, Macroeconomics, Historiography]`

---

### Branch VII: Engineering, Craft, Industry & Computing
- **Artisanal & Material Crafts**
  - `Pottery & Ceramics` `[Prereq: Firecraft]` $\rightarrow$ `Glassmaking` *(unlocks Optics & Lenses)*
  - `Basketry, Textiles & Weaving` $\rightarrow$ `Tailoring & Looms`
  - `Carpentry & Joinery` `[Prereq: Lithic Toolmaking]` $\rightarrow$ `Shipbuilding & Rigging` $\rightarrow$ `Naval Architecture` `[Prereq: Fluid Mechanics]`
- **Metallurgy & Manufacturing**
  - `Copper & Bronze Metallurgy` `[Prereq: Firecraft, Mineral Prospecting]`
    - `Ironworking & Forging` `[Prereq: High-Heat Furnaces]`
      - `Steelmaking & Metallurgy` `[Prereq: Inorganic Chemistry, Thermodynamics]`
      - `Precision Machining & Interchangeable Parts` `[Prereq: Simple Machines, Practical Geometry]` $\rightarrow$ `Industrial Automation & Robotics` `[Prereq: Control Theory, Computer Science]`
- **Civil & Structural Engineering**
  - `Primitive Construction` *(lean-tos, mudbrick, timber huts)*
    - `Masonry & Fortification`
      - `Architecture & Structural Engineering` `[Prereq: Simple Machines & Statics, Practical Geometry]`
        - `Hydraulics, Canals & Aqueducts` `[Prereq: Surveying, Fluid Mechanics]`
        - `Urban Planning & Sanitation` `[Prereq: Demography, Public Health]`
- **Mechanical, Power & Aerospace Engineering**
  - `Mechanisms, Gears & Clockwork` `[Prereq: Simple Machines, Metallurgy]`
    - `Printing Press & Mechanical Publishing`
    - `Steam & Combustion Engines` `[Prereq: Thermodynamics, Steelmaking]` $\rightarrow$ `Railways & Automotive Engineering`
    - `Aerodynamics & Aviation` `[Prereq: Fluid Mechanics, Combustion Engines]`
      - `Aerospace & Rocketry` `[Prereq: Orbital Mechanics, Control Theory, Materials Science]`
- **Electrical & Information Engineering**
  - `Telegraphy & Basic Circuits` `[Prereq: Electricity & Magnetism]`
    - `Electrical Power Grids & Motors`
    - `Radio, Telephony & Broadcast Engineering` `[Prereq: Radio & RF Physics]`
    - `Digital Logic & Microelectronics` `[Prereq: Formal Logic, Semiconductor Physics]`
- **Computer Science & AI**
  - `Algorithms & Data Structures` `[Prereq: Elementary Algebra, Formal Logic]`
    - `Programming Languages, Compilers & OS` `[Prereq: Digital Logic & Microelectronics]`
    - `Computer Networking & Internet Protocols` `[Prereq: Radio/Telecom, OS]`
    - `Databases & Distributed Systems`
    - `Cybersecurity & Applied Cryptography` `[Prereq: Number Theory]`
    - `Machine Learning & Artificial Intelligence` `[Prereq: Linear Algebra, Calculus, Probability, Cognitive Science]`

---

### Branch VIII: Military Science & Security
- `Hunting & Melee Combat` $\rightarrow$ `Skirmish & Small-Unit Tactics`
  - `Formed Infantry, Cavalry & Combined Arms` `[Prereq: Animal Husbandry / Metallurgy]`
  - `Siegecraft & Fortification Engineering` `[Prereq: Masonry, Simple Machines]`
  - `Military Logistics & Supply` `[Prereq: Accounting, Statecraft]`
  - `Operational Art & Grand Tactics` `[Prereq: Cartography, Economic & Military History]`
  - `Gunpowder, Ballistics & Artillery` `[Prereq: Inorganic Chemistry, Ballistics, Steelmaking]`
  - `Signals Intelligence, Espionage & Cyber Warfare` `[Prereq: Cryptography, Computer Networking]`

---

### Branch IX: Arts, Media & Culture
- `Cave Art & Carving` $\rightarrow$ `Painting & Sculpture`
  - `Perspective & Color Theory` `[Prereq: Practical Geometry, Optics]`
  - `Photography & Cinematography` `[Prereq: Optics, Chemistry or Electronics]`
- `Vocal Chant & Percussion` $\rightarrow$ `Instrument Making` `[Prereq: Carpentry / Metallurgy]`
  - `Music Theory & Harmony` `[Prereq: Basic Arithmetic]`
  - `Audio Recording & Electronic Synthesis` `[Prereq: Acoustics, Electronics]`
- `Ritual Dance & Storytelling` $\rightarrow$ `Theater & Dramatic Arts` $\rightarrow$ `Interactive & Digital Media` `[Prereq: Computer Science]`

---

## Connections to Other Systems
- **Knowledge & Education ([knowledge_and_education.md](knowledge_and_education.md)):** Defines Mastery XP thresholds (`Lv 1/2/3`), teaching speed, and Oral $\rightarrow$ Book $\rightarrow$ Mass Media $\rightarrow$ Internet channels over this DAG.
- **Behavior ([behavior_and_needs.md](behavior_and_needs.md) & [utility_ai_matrix.md](utility_ai_matrix.md)):** `KnowledgeGate(A)` returns `0.0f` when required domain/prerequisite thresholds are unmet; `Experiment` drives breakthrough discoveries weighted by `Curiosity` and `Ne`/`Ti`.
- **Social & Hierarchy ([social_and_hierarchy.md](social_and_hierarchy.md)):** Aggregates individual `KnowledgeMap`s into Band unions, Settlement specialist histograms/libraries, and Polity institutions.
- **Culture ([culture.md](culture.md) — Phase 3C–5+):** Cultural values and taboos can accelerate or restrict specific branches (e.g., dissecting anatomy, philosophy, or weapons doctrine).
- **Combat ([combat_and_warfare.md](combat_and_warfare.md)):** Branch VIII and Metallurgy/Logistics directly modify combat power, supply capacity, fortifications, and casualties.

## Implementation Checklist
- [ ] Data-driven `data/knowledge.json` schema mapping node IDs, parent prerequisite pairs `(DomainId, min_xp)`, unlock thresholds, and material gates
- [ ] `KnowledgeRegistry` (`sim_core`) with cycle-checked DAG validation on load
- [ ] Tier 0 sparse `KnowledgeMap` + `can_learn(person, domain)` prerequisite evaluator
- [ ] Tier 1 Band knowledge union & Tier 2/3 Settlement/Polity aggregate knowledge pools

## Brainstorm Notes
- Consider adding a **"Lost Knowledge / Dark Age"** mechanic where a settlement or polity retains `Book` prerequisites only if its `Libraries` survive war/fire—if libraries burn before copies exist elsewhere, high-tier fields become temporarily locked until rediscovered or re-imported.
