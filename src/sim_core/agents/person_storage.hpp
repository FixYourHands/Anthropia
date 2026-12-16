#pragma once

#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/core/column_capacity.hpp"
#include "sim_core/core/engine_key.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/core/slot_map.hpp"
#include "sim_core/knowledge/knowledge_registry.hpp"
#include "sim_core/social/name_table.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace sim {

/// Compact per-person state bitflags stored in hot SoA storage.
enum class PersonFlag : std::uint8_t {
    None = 0,
    InInferiorGrip = 1u << 0u,
    ThreatInterrupted = 1u << 1u,
    NativeBorn = 1u << 2u
};

[[nodiscard]] constexpr PersonFlag operator|(PersonFlag a, PersonFlag b) noexcept {
    return static_cast<PersonFlag>(static_cast<std::uint8_t>(a) | static_cast<std::uint8_t>(b));
}

[[nodiscard]] constexpr PersonFlag operator&(PersonFlag a, PersonFlag b) noexcept {
    return static_cast<PersonFlag>(static_cast<std::uint8_t>(a) & static_cast<std::uint8_t>(b));
}

[[nodiscard]] constexpr bool has_flag(std::uint8_t mask, PersonFlag flag) noexcept {
    return (mask & static_cast<std::uint8_t>(flag)) != 0u;
}

/// Classification for fixed-size short-term episodic memories.
enum class MemoryKind : std::uint8_t {
    None = 0,
    ThreatSeen,
    FoodFound,
    Starved,
    AttackedBy,
    HelpedBy,
    LearnedSkill,
    /// The agent could not get any nearer its target; `location` is the target.
    PathBlocked
};

/// Fixed-size memory record stored inside each person's ring buffer.
struct MemoryEntry {
    std::uint64_t tick{0};
    PersonId subject_id{};
    TileCoord location{};
    float intensity{0.0f};
    MemoryKind kind{MemoryKind::None};
};

/// Fixed-capacity 8-slot short-term memory ring buffer (zero heap allocations).
struct MemoryRingBuffer {
    static constexpr std::size_t CAPACITY{8};

    std::array<MemoryEntry, CAPACITY> entries{};
    std::uint8_t head{0};
    std::uint8_t count{0};

    void push(const MemoryEntry& entry) noexcept {
        entries[head] = entry;
        head = static_cast<std::uint8_t>((head + 1u) % CAPACITY);
        if (count < CAPACITY) {
            ++count;
        }
    }

    void clear() noexcept {
        entries = {};
        head = 0u;
        count = 0u;
    }

    /// Returns an entry where reverse_offset = 0 is the most recently recorded memory.
    [[nodiscard]] const MemoryEntry* recent(std::size_t reverse_offset) const noexcept {
        if (reverse_offset >= count) {
            return nullptr;
        }
        const std::size_t idx{(head + CAPACITY - 1u - reverse_offset) % CAPACITY};
        return &entries[idx];
    }

    /// Returns true if any stored entry matches the requested MemoryKind.
    [[nodiscard]] bool has_kind(MemoryKind kind) const noexcept {
        for (std::size_t i{0}; i < count; ++i) {
            const MemoryEntry* entry{recent(i)};
            if (entry != nullptr && entry->kind == kind) {
                return true;
            }
        }
        return false;
    }
};

/// Parameters used when spawning a new individual into PersonStorage.
struct PersonSpawnDesc {
    TileCoord position{0, 0};
    CognitiveType cognitive_type{CognitiveType::INTP};
    BiologicalSex sex{BiologicalSex::Female};
    float age_years{18.0f};
    float trait_jitter{0.15f};
    std::uint8_t naming_rule_id{NameTable::RULE_TWO_PART_PATRILINEAL};
};

/// What the scorer knows about an agent's surroundings when it picks an action (audit P2-3).
/// SimEngine builds it once per decision in one place (SimEngine::local_context reuses that
/// builder), so a new context input is a new field here, not a new scorer parameter.
struct LocalContext {
    bool threat_nearby{false};
    bool food_nearby{false};
    bool water_nearby{false};
    bool shelter_nearby{false};
    bool can_teach{false};
    bool can_farm{false};
    bool can_gather_material{false};
    bool can_build_now{true};
    bool has_company{true};
    /// Other people in the agent's own and adjacent chunks, counted once per decision (P2-H).
    std::uint16_t ally_count{0u};
    /// Predators within the threat radius; 0 when threat_nearby is false.
    std::uint16_t threat_count{0u};
};

/// The action evaluate_utility_action picked and the score it won with.
struct ActionChoice {
    ActionId action{ActionId::Rest};
    float score{-1.0f};
};

/// On-demand breakdown of an action's score for the inspector UI. `score` comes from the same
/// PersonStorage::score_action the decision loop uses, so it matches the decision bit for bit.
struct DecisionExplanation {
    ActionId action{ActionId::Rest};
    CognitiveType cognitive_type{CognitiveType::INTP};
    CognitiveFunction inferior_function{CognitiveFunction::Fe};
    bool in_inferior_grip{false};
    ScoreBreakdown score{};
    TraitId top_trait_1{TraitId::Aggression};
    float top_trait_1_contrib{0.0f};
    TraitId top_trait_2{TraitId::Boldness};
    float top_trait_2_contrib{0.0f};
};

/// Contiguous Structure-of-Arrays (SoA) storage for all Tier 0 people, indexed by
/// generational PersonId handles with O(1) swap-and-pop removal.
class PersonStorage final {
public:
    static constexpr float INFERIOR_GRIP_ENTER_THRESHOLD{0.85f};
    static constexpr float INFERIOR_GRIP_EXIT_THRESHOLD{0.65f};
    static constexpr float DEFAULT_TRAIT_JITTER{0.15f};
    static constexpr float HUNGER_PER_HOUR{0.035f};
    static constexpr float THIRST_PER_HOUR{0.055f};
    static constexpr float FATIGUE_PER_HOUR{0.040f};
    static constexpr float SOCIAL_NEED_PER_HOUR{0.025f};
    static constexpr float FEAR_DECAY_PER_HOUR{0.25f};
    static constexpr float ANGER_DECAY_PER_HOUR{0.15f};
    static constexpr float STRESS_DECAY_PER_HOUR{0.06f};
    static constexpr float GRIEF_DECAY_PER_HOUR{0.02f};
    static constexpr float STARVATION_HEALTH_LOSS_PER_HOUR{0.015f};
    static constexpr float DEHYDRATION_HEALTH_LOSS_PER_HOUR{0.025f};
    static constexpr float DRINK_THIRST_RELIEF_PER_HOUR{1.60f};
    static constexpr float FORAGE_HUNGER_PER_FLORA{1.40f};
    static constexpr float REST_FATIGUE_RECOVERY_PER_HOUR{0.25f};
    static constexpr float REST_STRESS_RELIEF_PER_HOUR{0.08f};
    static constexpr float REST_HEALTH_RECOVERY_PER_HOUR{0.03f};
    static constexpr float HOURS_PER_YEAR{8760.0f};
    static constexpr float OLD_AGE_START_YEARS{65.0f};
    static constexpr float MAX_NATURAL_LIFESPAN_YEARS{95.0f};

    /// Pre-allocates capacity across all sparse and dense SoA columns.
    void reserve(std::size_t capacity);

    /// Spawns a person from cognitive type + stack weights + deterministic PRNG jitter.
    [[nodiscard]] PersonId spawn(
        const PersonSpawnDesc& desc, RngStream& rng, NameTable* name_table = nullptr,
        const KnowledgeRegistry* knowledge_reg = nullptr,
        KnowledgePreset knowledge_preset = KnowledgePreset::BasicInstincts,
        std::uint64_t entry_tick = 0u);

    /// Spawns an offspring inheriting blended Jungian axes, traits, and cultural names from two
    /// live parents. Falls back to a valid default spawn if either parent handle is stale.
    [[nodiscard]] PersonId spawn_offspring(
        PersonId parent_a, PersonId parent_b, TileCoord pos, RngStream& rng,
        NameTable* name_table = nullptr, float status_a = 0.0f, float status_b = 0.0f,
        const KnowledgeRegistry* knowledge_reg = nullptr,
        KnowledgePreset knowledge_preset = KnowledgePreset::BasicInstincts,
        std::uint64_t entry_tick = 0u,
        std::uint32_t settlement_name_id = NameTable::EMPTY_TOKEN_ID);

    /// Removes a person via swap-and-pop across all SoA arrays, invalidating stale handles.
    bool despawn(PersonId id) noexcept;

    [[nodiscard]] bool is_alive(PersonId id) const noexcept { return m_slots.is_alive(id); }

    [[nodiscard]] std::optional<std::size_t> dense_index(PersonId id) const noexcept {
        return m_slots.dense_index(id);
    }

    [[nodiscard]] std::size_t size() const noexcept { return m_ids.size(); }
    [[nodiscard]] bool empty() const noexcept { return m_ids.empty(); }

    void clear() noexcept;

    /// Evaluates Inferior Grip hysteresis (enter > 0.85f, exit < 0.65f) for a dense index.
    void update_inferior_grip(std::size_t dense_idx) noexcept;

    /// Fills out_traits with effective traits (base traits + INFERIOR_GRIP_DELTAS if gripped).
    void effective_traits(std::size_t dense_idx,
                          std::array<float, TRAIT_COUNT>& out_traits) const noexcept;

    /// Breaks action_lock_ticks, spikes fear independently from stress, updates Inferior Grip,
    /// and logs a ThreatSeen memory entry. Returns false if id is stale/invalid.
    bool apply_threat_interrupt(PersonId id, float fear_spike, float stress_delta,
                                TileCoord threat_pos, std::uint64_t tick) noexcept;

    /// Advances biological needs and emotional decay by delta_hours, decrements action locks,
    /// and updates Inferior Grip hysteresis for every live person.
    void advance_needs_and_emotions(float delta_hours) noexcept;

    /// Advances chronological age and applies senescence / natural lifespan mortality. Each
    /// mortality roll draws from stream_key(seed, tick, person, RngPurpose::Mortality).
    void advance_aging(float delta_hours, std::uint64_t seed, std::uint64_t tick) noexcept;

    /// Scores every action with score_action and returns the best (the first on a tie).
    [[nodiscard]] ActionChoice evaluate_utility_action(std::size_t dense_idx,
                                                       const LocalContext& ctx) const noexcept;

    /// The single scorer (audit P2-3/P2-R): BaseUrgency, LocalContext and KnowledgeGate for one
    /// action, multiplied out by score_utility_breakdown. Socialize scores 0 without company.
    /// If the newest memory is PathBlocked, the previous action loses its momentum and most of
    /// its context, and the resource it was after counts as not nearby (so Migrate can win).
    [[nodiscard]] ScoreBreakdown score_action(std::size_t dense_idx, ActionId action,
                                              const LocalContext& ctx) const noexcept;

    /// score_action plus the two traits that moved TraitMult most, for the UI inspector (never
    /// call in hot tick loops).
    [[nodiscard]] std::optional<DecisionExplanation> explain_decision(
        PersonId id, ActionId action, const LocalContext& ctx) const noexcept;

    // --- Read-only SoA spans for hot simulation loops & rendering ---
    [[nodiscard]] std::span<const PersonId> ids() const noexcept { return m_ids; }
    [[nodiscard]] std::span<const TileCoord> positions() const noexcept { return m_positions; }
    [[nodiscard]] std::span<const BiologicalSex> sexes() const noexcept { return m_sexes; }
    [[nodiscard]] std::span<const float> ages() const noexcept { return m_ages; }
    [[nodiscard]] std::span<const std::uint64_t> entry_ticks() const noexcept {
        return m_entry_ticks;
    }
    [[nodiscard]] std::span<const std::uint8_t> flags() const noexcept { return m_flags; }
    [[nodiscard]] std::span<const CognitiveType> cognitive_types() const noexcept {
        return m_cognitive_types;
    }

    [[nodiscard]] std::span<const float> trait_column(TraitId trait) const noexcept {
        return m_traits[to_index(trait)];
    }

    [[nodiscard]] std::span<const float> health() const noexcept { return m_health; }
    [[nodiscard]] std::span<const float> hunger() const noexcept { return m_hunger; }
    [[nodiscard]] std::span<const float> thirst() const noexcept { return m_thirst; }
    [[nodiscard]] std::span<const float> fatigue() const noexcept { return m_fatigue; }
    [[nodiscard]] std::span<const float> warmth() const noexcept { return m_warmth; }
    [[nodiscard]] std::span<const float> social_need() const noexcept { return m_social_need; }
    [[nodiscard]] std::span<const float> fear() const noexcept { return m_fear; }
    [[nodiscard]] std::span<const float> stress() const noexcept { return m_stress; }
    [[nodiscard]] std::span<const float> anger() const noexcept { return m_anger; }
    [[nodiscard]] std::span<const float> grief() const noexcept { return m_grief; }
    [[nodiscard]] std::span<const ActionId> current_actions() const noexcept {
        return m_current_actions;
    }
    [[nodiscard]] std::span<const std::uint16_t> action_lock_ticks() const noexcept {
        return m_action_lock_ticks;
    }
    /// Steps left to follow a detour (WorldGrid::step_toward_with_detour) before greedy steps.
    [[nodiscard]] std::span<const std::uint8_t> detour_ticks() const noexcept {
        return m_detour_ticks;
    }
    [[nodiscard]] std::span<const MemoryRingBuffer> memories() const noexcept { return m_memories; }
    [[nodiscard]] std::span<const BandId> band_ids() const noexcept { return m_band_ids; }
    [[nodiscard]] std::span<const SettlementId> settlement_ids() const noexcept {
        return m_settlement_ids;
    }
    [[nodiscard]] std::span<const KnowledgeMap> knowledge() const noexcept { return m_knowledge; }
    [[nodiscard]] std::span<const std::uint32_t> given_name_ids() const noexcept {
        return m_given_name_ids;
    }
    [[nodiscard]] std::span<const std::uint32_t> middle_name_ids() const noexcept {
        return m_middle_name_ids;
    }
    [[nodiscard]] std::span<const std::uint32_t> family_name_ids() const noexcept {
        return m_family_name_ids;
    }
    [[nodiscard]] std::span<const std::uint16_t> alias_or_epithet_ids() const noexcept {
        return m_alias_or_epithet_ids;
    }
    [[nodiscard]] std::span<const std::uint8_t> regnal_numerals() const noexcept {
        return m_regnal_numerals;
    }
    [[nodiscard]] std::span<const std::uint8_t> naming_rule_ids() const noexcept {
        return m_naming_rule_ids;
    }

    /// Assembles the compact 16-byte NameTokens tuple for a dense person index.
    [[nodiscard]] NameTokens name_tokens(std::size_t dense_idx) const noexcept;

    // --- Structural mutators: SimEngine only (ChunkGrid and civic containers must follow) ---
    bool set_position(EngineKey key, PersonId id, TileCoord pos) noexcept;
    bool set_band(EngineKey key, PersonId id, BandId band_id) noexcept;
    bool set_settlement(EngineKey key, PersonId id, SettlementId settlement_id) noexcept;

    // --- Safe per-handle mutators (no-op returning false on stale IDs) ---
    bool set_age(PersonId id, float age_years) noexcept;
    bool set_trait(PersonId id, TraitId trait, float value) noexcept;
    bool set_name_tokens(PersonId id, const NameTokens& tokens) noexcept;
    bool add_knowledge_xp(PersonId id, KnowledgeDomain domain, float delta_xp);
    [[nodiscard]] KnowledgeMap* knowledge_mut(PersonId id) noexcept;
    bool set_health(PersonId id, float value) noexcept;
    bool set_hunger(PersonId id, float value) noexcept;
    bool set_thirst(PersonId id, float value) noexcept;
    bool set_fatigue(PersonId id, float value) noexcept;
    bool set_warmth(PersonId id, float value) noexcept;
    bool set_social_need(PersonId id, float value) noexcept;
    bool set_fear(PersonId id, float value) noexcept;
    bool set_stress(PersonId id, float value) noexcept;
    bool set_anger(PersonId id, float value) noexcept;
    bool set_grief(PersonId id, float value) noexcept;
    bool set_action(PersonId id, ActionId action, std::uint16_t lock_ticks) noexcept;
    bool set_detour_ticks(PersonId id, std::uint8_t ticks) noexcept;
    bool record_memory(PersonId id, const MemoryEntry& entry) noexcept;
    bool clear_threat_interrupt(PersonId id) noexcept;
    bool apply_damage(PersonId id, float amount) noexcept;
    bool relieve_hunger(PersonId id, float amount) noexcept;
    bool relieve_thirst(PersonId id, float amount) noexcept;
    bool relieve_social(PersonId id, float amount) noexcept;
    bool relieve_fear_and_stress(PersonId id, float fear_relief, float stress_relief) noexcept;
    bool recover_rest(PersonId id, float delta_hours) noexcept;

private:
    /// Per-agent scorer inputs, read once per decision and shared by all candidate actions.
    struct ScoringInputs;
    [[nodiscard]] ScoringInputs scoring_inputs(std::size_t dense_idx,
                                               const LocalContext& ctx) const noexcept;
    [[nodiscard]] static ScoreBreakdown score_prepared(const ScoringInputs& in,
                                                       ActionId action) noexcept;

    bool set_unit_column(std::vector<float>& column, PersonId id, float value) noexcept;
    [[nodiscard]] PersonId push_person(TileCoord pos, CognitiveType type, BiologicalSex sex,
                                       float age_years, std::uint64_t entry_tick,
                                       std::uint8_t initial_flags,
                                       const std::array<float, TRAIT_COUNT>& traits,
                                       const NameTokens& names, KnowledgeMap initial_knowledge);

    DenseSlotTable<PersonId> m_slots{};
    ColumnCapacity m_capacity{};

    // Identity & spatial SoA columns
    std::vector<PersonId> m_ids{};
    std::vector<TileCoord> m_positions{};
    std::vector<BiologicalSex> m_sexes{};
    std::vector<float> m_ages{};
    std::vector<std::uint64_t> m_entry_ticks{};
    std::vector<std::uint8_t> m_flags{};

    // Zero-heap-string NameToken columns (16 bytes/person total)
    std::vector<std::uint32_t> m_given_name_ids{};
    std::vector<std::uint32_t> m_middle_name_ids{};
    std::vector<std::uint32_t> m_family_name_ids{};
    std::vector<std::uint16_t> m_alias_or_epithet_ids{};
    std::vector<std::uint8_t> m_regnal_numerals{};
    std::vector<std::uint8_t> m_naming_rule_ids{};

    // Tier 1 & Tier 2 Civic Residency (mutually exclusive)
    std::vector<BandId> m_band_ids{};
    std::vector<SettlementId> m_settlement_ids{};

    // Layer 1: Cold cognitive archetype (1 byte/person)
    std::vector<CognitiveType> m_cognitive_types{};

    // Layer 2: 16 hot behavioral trait columns (-1.0f..1.0f)
    std::array<std::vector<float>, TRAIT_COUNT> m_traits{};

    // Hot biological needs (0.0f..1.0f)
    std::vector<float> m_health{};
    std::vector<float> m_hunger{};
    std::vector<float> m_thirst{};
    std::vector<float> m_fatigue{};
    std::vector<float> m_warmth{};
    std::vector<float> m_social_need{};

    // Hot emotional & crisis states (0.0f..1.0f)
    std::vector<float> m_fear{};
    std::vector<float> m_stress{};
    std::vector<float> m_anger{};
    std::vector<float> m_grief{};

    // Decision state, knowledge & short-term memory
    std::vector<ActionId> m_current_actions{};
    std::vector<std::uint16_t> m_action_lock_ticks{};
    std::vector<std::uint8_t> m_detour_ticks{};
    std::vector<MemoryRingBuffer> m_memories{};
    std::vector<KnowledgeMap> m_knowledge{};
};

} // namespace sim
