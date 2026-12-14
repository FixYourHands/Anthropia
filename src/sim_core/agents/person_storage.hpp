#pragma once

#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/core/slot_map.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <vector>

namespace sim {

enum class BiologicalSex : std::uint8_t {
    Female = 0,
    Male = 1
};

/// Compact per-person state bitflags stored in hot SoA storage.
enum class PersonFlag : std::uint8_t {
    None = 0,
    InInferiorGrip = 1u << 0u,
    ThreatInterrupted = 1u << 1u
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
    LearnedSkill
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
};

/// On-demand breakdown of why an action won Utility AI evaluation for inspector UI.
struct DecisionExplanation {
    ActionId action{ActionId::Rest};
    CognitiveType cognitive_type{CognitiveType::INTP};
    CognitiveFunction inferior_function{CognitiveFunction::Fe};
    bool in_inferior_grip{false};
    float total_score{0.0f};
    float base_urgency{0.0f};
    float trait_multiplier{1.0f};
    float appraisal_lens{1.0f};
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

    /// Pre-allocates capacity across all sparse and dense SoA columns.
    void reserve(std::size_t capacity);

    /// Spawns a person from cognitive type + stack weights + deterministic PRNG jitter.
    [[nodiscard]] PersonId spawn(const PersonSpawnDesc& desc, std::mt19937_64& rng);

    /// Spawns an offspring inheriting blended Jungian axes and traits from two live parents.
    /// Falls back to a valid default spawn if either parent handle is stale.
    [[nodiscard]] PersonId spawn_offspring(PersonId parent_a, PersonId parent_b, TileCoord pos,
                                           std::mt19937_64& rng);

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

    /// Evaluates candidate actions for one agent using local chunk context flags.
    [[nodiscard]] ActionId evaluate_utility_action(std::size_t dense_idx, bool threat_nearby,
                                                   bool food_nearby, bool water_nearby,
                                                   bool shelter_nearby) const noexcept;

    /// Computes an on-demand explanation for the UI inspector (never call in hot tick loops).
    [[nodiscard]] std::optional<DecisionExplanation> explain_decision(
        PersonId id, ActionId action, float base_urgency, float local_context = 1.0f,
        float knowledge_gate = 1.0f) const noexcept;

    // --- Read-only SoA spans for hot simulation loops & rendering ---
    [[nodiscard]] std::span<const PersonId> ids() const noexcept { return m_ids; }
    [[nodiscard]] std::span<const TileCoord> positions() const noexcept { return m_positions; }
    [[nodiscard]] std::span<const BiologicalSex> sexes() const noexcept { return m_sexes; }
    [[nodiscard]] std::span<const float> ages() const noexcept { return m_ages; }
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
    [[nodiscard]] std::span<const MemoryRingBuffer> memories() const noexcept { return m_memories; }

    // --- Safe per-handle mutators (no-op returning false on stale IDs) ---
    bool set_position(PersonId id, TileCoord pos) noexcept;
    bool set_trait(PersonId id, TraitId trait, float value) noexcept;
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
    bool record_memory(PersonId id, const MemoryEntry& entry) noexcept;
    bool clear_threat_interrupt(PersonId id) noexcept;
    bool apply_damage(PersonId id, float amount) noexcept;
    bool relieve_hunger(PersonId id, float amount) noexcept;
    bool relieve_thirst(PersonId id, float amount) noexcept;
    bool relieve_social(PersonId id, float amount) noexcept;
    bool relieve_fear_and_stress(PersonId id, float fear_relief, float stress_relief) noexcept;
    bool recover_rest(PersonId id, float delta_hours) noexcept;

private:
    bool set_unit_column(std::vector<float>& column, PersonId id, float value) noexcept;
    [[nodiscard]] PersonId push_person(TileCoord pos, CognitiveType type, BiologicalSex sex,
                                       float age_years,
                                       const std::array<float, TRAIT_COUNT>& traits);

    DenseSlotTable<PersonId> m_slots{};

    // Identity & spatial SoA columns
    std::vector<PersonId> m_ids{};
    std::vector<TileCoord> m_positions{};
    std::vector<BiologicalSex> m_sexes{};
    std::vector<float> m_ages{};
    std::vector<std::uint8_t> m_flags{};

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

    // Decision state & short-term memory
    std::vector<ActionId> m_current_actions{};
    std::vector<std::uint16_t> m_action_lock_ticks{};
    std::vector<MemoryRingBuffer> m_memories{};
};

} // namespace sim
