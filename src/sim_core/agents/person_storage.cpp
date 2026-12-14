#include "sim_core/agents/person_storage.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sim {

namespace {

template <typename Vec>
void swap_and_pop_at(Vec& vec, std::size_t removed_idx, std::size_t last_idx) noexcept {
    if (removed_idx != last_idx) {
        vec[removed_idx] = std::move(vec[last_idx]);
    }
    vec.pop_back();
}

} // namespace

void PersonStorage::reserve(std::size_t capacity) {
    m_slots.reserve(capacity);
    m_ids.reserve(capacity);
    m_positions.reserve(capacity);
    m_sexes.reserve(capacity);
    m_ages.reserve(capacity);
    m_flags.reserve(capacity);
    m_cognitive_types.reserve(capacity);
    for (auto& col : m_traits) {
        col.reserve(capacity);
    }
    m_health.reserve(capacity);
    m_hunger.reserve(capacity);
    m_thirst.reserve(capacity);
    m_fatigue.reserve(capacity);
    m_warmth.reserve(capacity);
    m_social_need.reserve(capacity);
    m_fear.reserve(capacity);
    m_stress.reserve(capacity);
    m_anger.reserve(capacity);
    m_grief.reserve(capacity);
    m_current_actions.reserve(capacity);
    m_action_lock_ticks.reserve(capacity);
    m_memories.reserve(capacity);
}

PersonId PersonStorage::push_person(TileCoord pos, CognitiveType type, BiologicalSex sex,
                                    float age_years,
                                    const std::array<float, TRAIT_COUNT>& traits) {
    const PersonId id{m_slots.allocate_dense()};
    m_ids.push_back(id);
    m_positions.push_back(pos);
    m_sexes.push_back(sex);
    m_ages.push_back(age_years);
    m_flags.push_back(static_cast<std::uint8_t>(PersonFlag::None));
    m_cognitive_types.push_back(type);

    for (std::size_t t{0}; t < TRAIT_COUNT; ++t) {
        m_traits[t].push_back(clamp_trait(traits[t]));
    }

    m_health.push_back(1.0f);
    m_hunger.push_back(0.0f);
    m_thirst.push_back(0.0f);
    m_fatigue.push_back(0.0f);
    m_warmth.push_back(1.0f);
    m_social_need.push_back(0.0f);

    m_fear.push_back(0.0f);
    m_stress.push_back(0.0f);
    m_anger.push_back(0.0f);
    m_grief.push_back(0.0f);

    m_current_actions.push_back(ActionId::Rest);
    m_action_lock_ticks.push_back(0u);
    m_memories.emplace_back();

    return id;
}

PersonId PersonStorage::spawn(const PersonSpawnDesc& desc, std::mt19937_64& rng) {
    auto traits{compute_base_traits(desc.cognitive_type)};
    if (desc.trait_jitter > 0.0f) {
        std::uniform_real_distribution<float> jitter_dist{-desc.trait_jitter, desc.trait_jitter};
        for (float& trait : traits) {
            trait = clamp_trait(trait + jitter_dist(rng));
        }
    }
    return push_person(desc.position, desc.cognitive_type, desc.sex, desc.age_years, traits);
}

PersonId PersonStorage::spawn_offspring(PersonId parent_a, PersonId parent_b, TileCoord pos,
                                        std::mt19937_64& rng) {
    const auto idx_a{dense_index(parent_a)};
    const auto idx_b{dense_index(parent_b)};
    if (!idx_a.has_value() || !idx_b.has_value()) {
        std::uniform_int_distribution<int> type_dist{0, static_cast<int>(COGNITIVE_TYPE_COUNT) - 1};
        std::uniform_int_distribution<int> sex_dist{0, 1};
        const PersonSpawnDesc fallback{
            pos,
            static_cast<CognitiveType>(type_dist(rng)),
            static_cast<BiologicalSex>(sex_dist(rng)),
            0.0f,
            DEFAULT_TRAIT_JITTER
        };
        return spawn(fallback, rng);
    }

    const CognitiveAxes axes_a{cognitive_axes(m_cognitive_types[*idx_a])};
    const CognitiveAxes axes_b{cognitive_axes(m_cognitive_types[*idx_b])};
    std::bernoulli_distribution pick_a{0.5};
    std::bernoulli_distribution mutate{0.10};

    auto blend_axis{[&](bool a, bool b) -> bool {
        const bool inherited{pick_a(rng) ? a : b};
        return mutate(rng) ? !inherited : inherited;
    }};

    const CognitiveAxes child_axes{
        blend_axis(axes_a.extraverted, axes_b.extraverted),
        blend_axis(axes_a.intuitive, axes_b.intuitive),
        blend_axis(axes_a.thinking, axes_b.thinking),
        blend_axis(axes_a.judging, axes_b.judging)
    };
    const CognitiveType child_type{cognitive_type_from_axes(child_axes)};
    const auto stack_traits{compute_base_traits(child_type)};

    std::uniform_real_distribution<float> jitter_dist{-DEFAULT_TRAIT_JITTER, DEFAULT_TRAIT_JITTER};
    std::array<float, TRAIT_COUNT> child_traits{};
    for (std::size_t t{0}; t < TRAIT_COUNT; ++t) {
        const float parent_avg{0.5f * (m_traits[t][*idx_a] + m_traits[t][*idx_b])};
        const float blended{(0.5f * parent_avg) + (0.5f * stack_traits[t]) + jitter_dist(rng)};
        child_traits[t] = clamp_trait(blended);
    }

    std::uniform_int_distribution<int> sex_dist{0, 1};
    const BiologicalSex sex{static_cast<BiologicalSex>(sex_dist(rng))};
    return push_person(pos, child_type, sex, 0.0f, child_traits);
}

bool PersonStorage::despawn(PersonId id) noexcept {
    const auto res{m_slots.erase(id)};
    if (!res.erased) {
        return false;
    }

    const std::size_t r{res.removed_dense};
    const std::size_t s{res.swapped_from_dense};

    swap_and_pop_at(m_ids, r, s);
    swap_and_pop_at(m_positions, r, s);
    swap_and_pop_at(m_sexes, r, s);
    swap_and_pop_at(m_ages, r, s);
    swap_and_pop_at(m_flags, r, s);
    swap_and_pop_at(m_cognitive_types, r, s);

    for (auto& col : m_traits) {
        swap_and_pop_at(col, r, s);
    }

    swap_and_pop_at(m_health, r, s);
    swap_and_pop_at(m_hunger, r, s);
    swap_and_pop_at(m_thirst, r, s);
    swap_and_pop_at(m_fatigue, r, s);
    swap_and_pop_at(m_warmth, r, s);
    swap_and_pop_at(m_social_need, r, s);

    swap_and_pop_at(m_fear, r, s);
    swap_and_pop_at(m_stress, r, s);
    swap_and_pop_at(m_anger, r, s);
    swap_and_pop_at(m_grief, r, s);

    swap_and_pop_at(m_current_actions, r, s);
    swap_and_pop_at(m_action_lock_ticks, r, s);
    swap_and_pop_at(m_memories, r, s);

    return true;
}

void PersonStorage::clear() noexcept {
    m_slots.clear();
    m_ids.clear();
    m_positions.clear();
    m_sexes.clear();
    m_ages.clear();
    m_flags.clear();
    m_cognitive_types.clear();
    for (auto& col : m_traits) {
        col.clear();
    }
    m_health.clear();
    m_hunger.clear();
    m_thirst.clear();
    m_fatigue.clear();
    m_warmth.clear();
    m_social_need.clear();
    m_fear.clear();
    m_stress.clear();
    m_anger.clear();
    m_grief.clear();
    m_current_actions.clear();
    m_action_lock_ticks.clear();
    m_memories.clear();
}

void PersonStorage::update_inferior_grip(std::size_t dense_idx) noexcept {
    const float current_stress{m_stress[dense_idx]};
    const std::uint8_t grip_bit{static_cast<std::uint8_t>(PersonFlag::InInferiorGrip)};
    const bool gripped{has_flag(m_flags[dense_idx], PersonFlag::InInferiorGrip)};

    // Hysteresis prevents flickering near a single threshold.
    if (!gripped && current_stress > INFERIOR_GRIP_ENTER_THRESHOLD) {
        m_flags[dense_idx] |= grip_bit;
    } else if (gripped && current_stress < INFERIOR_GRIP_EXIT_THRESHOLD) {
        m_flags[dense_idx] &= static_cast<std::uint8_t>(~grip_bit);
    }
}

void PersonStorage::effective_traits(std::size_t dense_idx,
                                     std::array<float, TRAIT_COUNT>& out_traits) const noexcept {
    const bool gripped{has_flag(m_flags[dense_idx], PersonFlag::InInferiorGrip)};
    const std::size_t type_idx{to_index(m_cognitive_types[dense_idx])};

    for (std::size_t t{0}; t < TRAIT_COUNT; ++t) {
        float val{m_traits[t][dense_idx]};
        if (gripped) {
            val = clamp_trait(val + INFERIOR_GRIP_DELTAS[type_idx][t]);
        }
        out_traits[t] = val;
    }
}

bool PersonStorage::apply_threat_interrupt(PersonId id, float fear_spike, float stress_delta,
                                           TileCoord threat_pos, std::uint64_t tick) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }

    const std::size_t i{*idx};
    m_action_lock_ticks[i] = 0u;
    m_flags[i] |= static_cast<std::uint8_t>(PersonFlag::ThreatInterrupted);
    m_fear[i] = clamp_unit(m_fear[i] + std::max(0.0f, fear_spike));
    m_stress[i] = clamp_unit(m_stress[i] + std::max(0.0f, stress_delta));
    update_inferior_grip(i);

    m_memories[i].push(MemoryEntry{tick, PersonId{}, threat_pos, m_fear[i], MemoryKind::ThreatSeen});
    return true;
}

void PersonStorage::advance_needs_and_emotions(float delta_hours) noexcept {
    if (delta_hours <= 0.0f) {
        return;
    }

    const std::size_t count{m_ids.size()};
    for (std::size_t i{0}; i < count; ++i) {
        m_hunger[i] = clamp_unit(m_hunger[i] + (HUNGER_PER_HOUR * delta_hours));
        m_thirst[i] = clamp_unit(m_thirst[i] + (THIRST_PER_HOUR * delta_hours));
        m_fatigue[i] = clamp_unit(m_fatigue[i] + (FATIGUE_PER_HOUR * delta_hours));
        m_social_need[i] = clamp_unit(m_social_need[i] + (SOCIAL_NEED_PER_HOUR * delta_hours));

        m_fear[i] = clamp_unit(m_fear[i] - (FEAR_DECAY_PER_HOUR * delta_hours));
        m_anger[i] = clamp_unit(m_anger[i] - (ANGER_DECAY_PER_HOUR * delta_hours));
        m_stress[i] = clamp_unit(m_stress[i] - (STRESS_DECAY_PER_HOUR * delta_hours));
        m_grief[i] = clamp_unit(m_grief[i] - (GRIEF_DECAY_PER_HOUR * delta_hours));

        float health_loss{0.0f};
        if (m_hunger[i] >= 0.99f) {
            health_loss += STARVATION_HEALTH_LOSS_PER_HOUR * delta_hours;
        }
        if (m_thirst[i] >= 0.99f) {
            health_loss += DEHYDRATION_HEALTH_LOSS_PER_HOUR * delta_hours;
        }
        if (health_loss > 0.0f) {
            m_health[i] = clamp_unit(m_health[i] - health_loss);
        }

        if (m_action_lock_ticks[i] > 0u) {
            --m_action_lock_ticks[i];
        }
        update_inferior_grip(i);
    }
}

ActionId PersonStorage::evaluate_utility_action(std::size_t dense_idx, bool threat_nearby,
                                                bool food_nearby, bool water_nearby,
                                                bool shelter_nearby) const noexcept {
    std::array<float, TRAIT_COUNT> traits{};
    effective_traits(dense_idx, traits);

    const CognitiveType cog_type{m_cognitive_types[dense_idx]};
    const bool gripped{has_flag(m_flags[dense_idx], PersonFlag::InInferiorGrip)};
    const ActionId prev_action{m_current_actions[dense_idx]};

    const float hunger_val{m_hunger[dense_idx]};
    const float thirst_val{m_thirst[dense_idx]};
    const float fatigue_val{m_fatigue[dense_idx]};
    const float warmth_def{clamp_unit(1.0f - m_warmth[dense_idx])};
    const float social_val{m_social_need[dense_idx]};
    const float fear_val{m_fear[dense_idx]};
    const float anger_val{m_anger[dense_idx]};
    const float calm{calm_needs_factor(hunger_val, thirst_val, fear_val)};
    const float mem_threat{m_memories[dense_idx].has_kind(MemoryKind::ThreatSeen) ? 0.5f : 0.0f};

    ActionId best_action{ActionId::Rest};
    float best_score{-1.0f};

    for (std::size_t a{0}; a < ACTION_COUNT; ++a) {
        const ActionId candidate{static_cast<ActionId>(a)};
        float urgency{0.0f};
        float context{1.0f};
        const float knowledge_gate{1.0f};

        switch (candidate) {
        case ActionId::Drink:
            urgency = quadratic_urgency(thirst_val);
            context = water_nearby ? 1.0f : 0.0f;
            break;
        case ActionId::Forage:
            urgency = quadratic_urgency(hunger_val);
            context = food_nearby ? 1.0f : 0.0f;
            break;
        case ActionId::Hunt:
            urgency = std::max(quadratic_urgency(hunger_val), 0.12f * calm);
            context = food_nearby ? 0.8f : 0.0f;
            break;
        case ActionId::Rest:
            urgency = std::max(quadratic_urgency(fatigue_val), 0.08f);
            context = shelter_nearby ? 1.15f : 1.0f;
            break;
        case ActionId::SeekShelter:
            urgency = std::max(quadratic_urgency(warmth_def), fear_val * 0.6f);
            context = shelter_nearby ? 1.0f : 0.25f;
            break;
        case ActionId::Flee:
            urgency = quadratic_urgency(fear_val);
            context = threat_nearby ? 1.2f : 0.0f;
            break;
        case ActionId::Defend:
            urgency = threat_nearby ? 0.9f : 0.0f;
            context = threat_nearby ? 1.0f : 0.0f;
            break;
        case ActionId::Attack:
            urgency = std::max(quadratic_urgency(anger_val), hunger_val * 0.5f);
            context = threat_nearby ? 1.0f : 0.0f;
            break;
        case ActionId::Rally:
            urgency = threat_nearby ? 0.8f : 0.0f;
            context = threat_nearby ? 0.9f : 0.0f;
            break;
        case ActionId::ProtectDependant:
            urgency = threat_nearby ? (0.7f * std::max(0.3f, fear_val)) : 0.0f;
            context = threat_nearby ? 0.9f : 0.0f;
            break;
        case ActionId::Experiment:
            urgency = (hunger_val > 0.5f || fear_val > 0.2f) ? 0.0f : (0.15f * calm);
            break;
        case ActionId::Build:
            urgency = std::max(warmth_def * 0.7f, 0.20f * calm);
            break;
        case ActionId::Craft:
            urgency = 0.18f * calm;
            break;
        case ActionId::Socialize:
            urgency = quadratic_urgency(social_val);
            break;
        case ActionId::ShareFood:
            urgency = (hunger_val < 0.35f && food_nearby) ? 0.20f : 0.0f;
            break;
        case ActionId::Teach:
            urgency = 0.15f * calm;
            break;
        case ActionId::Migrate:
            urgency = (!food_nearby && !water_nearby) ? 0.45f : 0.02f;
            break;
        case ActionId::Count:
            break;
        }

        const float score{score_utility_action(candidate, urgency, traits, cog_type, gripped,
                                               context, knowledge_gate, candidate == prev_action,
                                               mem_threat)};
        if (score > best_score) {
            best_score = score;
            best_action = candidate;
        }
    }

    return best_action;
}

std::optional<DecisionExplanation> PersonStorage::explain_decision(
    PersonId id, ActionId action, float base_urgency, float local_context,
    float knowledge_gate) const noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value()) {
        return std::nullopt;
    }

    const std::size_t i{*idx};
    std::array<float, TRAIT_COUNT> traits{};
    effective_traits(i, traits);

    const CognitiveType type{m_cognitive_types[i]};
    const bool gripped{has_flag(m_flags[i], PersonFlag::InInferiorGrip)};
    const ActionMetadata& meta{ACTION_METADATA[to_index(action)]};

    const float trait_mult{compute_trait_multiplier(action, traits)};
    const float appraisal{compute_appraisal_lens(type, meta.tags, gripped)};
    const float score{score_utility_action(action, base_urgency, traits, type, gripped,
                                           local_context, knowledge_gate,
                                           m_current_actions[i] == action)};

    TraitId top_1{TraitId::Aggression};
    float top_1_val{0.0f};
    TraitId top_2{TraitId::Boldness};
    float top_2_val{0.0f};

    const auto& weights{TRAIT_ACTION_WEIGHTS[to_index(action)]};
    for (std::size_t t{0}; t < TRAIT_COUNT; ++t) {
        const float contrib{traits[t] * weights[t]};
        if (std::abs(contrib) > std::abs(top_1_val)) {
            top_2 = top_1;
            top_2_val = top_1_val;
            top_1 = static_cast<TraitId>(t);
            top_1_val = contrib;
        } else if (std::abs(contrib) > std::abs(top_2_val)) {
            top_2 = static_cast<TraitId>(t);
            top_2_val = contrib;
        }
    }

    return DecisionExplanation{
        action,
        type,
        TYPE_STACKS[to_index(type)][3],
        gripped,
        score,
        base_urgency,
        trait_mult,
        appraisal,
        top_1,
        top_1_val,
        top_2,
        top_2_val
    };
}

bool PersonStorage::set_unit_column(std::vector<float>& column, PersonId id, float value) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    column[*idx] = clamp_unit(value);
    return true;
}

bool PersonStorage::set_position(PersonId id, TileCoord pos) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    m_positions[*idx] = pos;
    return true;
}

bool PersonStorage::set_trait(PersonId id, TraitId trait, float value) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    m_traits[to_index(trait)][*idx] = clamp_trait(value);
    return true;
}

bool PersonStorage::set_health(PersonId id, float value) noexcept {
    return set_unit_column(m_health, id, value);
}

bool PersonStorage::set_hunger(PersonId id, float value) noexcept {
    return set_unit_column(m_hunger, id, value);
}

bool PersonStorage::set_thirst(PersonId id, float value) noexcept {
    return set_unit_column(m_thirst, id, value);
}

bool PersonStorage::set_fatigue(PersonId id, float value) noexcept {
    return set_unit_column(m_fatigue, id, value);
}

bool PersonStorage::set_warmth(PersonId id, float value) noexcept {
    return set_unit_column(m_warmth, id, value);
}

bool PersonStorage::set_social_need(PersonId id, float value) noexcept {
    return set_unit_column(m_social_need, id, value);
}

bool PersonStorage::set_fear(PersonId id, float value) noexcept {
    return set_unit_column(m_fear, id, value);
}

bool PersonStorage::set_stress(PersonId id, float value) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    m_stress[*idx] = clamp_unit(value);
    update_inferior_grip(*idx);
    return true;
}

bool PersonStorage::set_anger(PersonId id, float value) noexcept {
    return set_unit_column(m_anger, id, value);
}

bool PersonStorage::set_grief(PersonId id, float value) noexcept {
    return set_unit_column(m_grief, id, value);
}

bool PersonStorage::set_action(PersonId id, ActionId action, std::uint16_t lock_ticks) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    m_current_actions[*idx] = action;
    m_action_lock_ticks[*idx] = lock_ticks;
    return true;
}

bool PersonStorage::record_memory(PersonId id, const MemoryEntry& entry) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    m_memories[*idx].push(entry);
    return true;
}

bool PersonStorage::clear_threat_interrupt(PersonId id) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    const std::uint8_t interrupt_bit{static_cast<std::uint8_t>(PersonFlag::ThreatInterrupted)};
    m_flags[*idx] &= static_cast<std::uint8_t>(~interrupt_bit);
    return true;
}

bool PersonStorage::apply_damage(PersonId id, float amount) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value() || amount <= 0.0f) {
        return false;
    }
    m_health[*idx] = clamp_unit(m_health[*idx] - amount);
    return true;
}

bool PersonStorage::relieve_hunger(PersonId id, float amount) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value() || amount <= 0.0f) {
        return false;
    }
    m_hunger[*idx] = clamp_unit(m_hunger[*idx] - amount);
    return true;
}

bool PersonStorage::relieve_thirst(PersonId id, float amount) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value() || amount <= 0.0f) {
        return false;
    }
    m_thirst[*idx] = clamp_unit(m_thirst[*idx] - amount);
    return true;
}

bool PersonStorage::relieve_social(PersonId id, float amount) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value() || amount <= 0.0f) {
        return false;
    }
    m_social_need[*idx] = clamp_unit(m_social_need[*idx] - amount);
    return true;
}

bool PersonStorage::relieve_fear_and_stress(PersonId id, float fear_relief,
                                            float stress_relief) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    const std::size_t i{*idx};
    if (fear_relief > 0.0f) {
        m_fear[i] = clamp_unit(m_fear[i] - fear_relief);
    }
    if (stress_relief > 0.0f) {
        m_stress[i] = clamp_unit(m_stress[i] - stress_relief);
        update_inferior_grip(i);
    }
    return true;
}

bool PersonStorage::recover_rest(PersonId id, float delta_hours) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value() || delta_hours <= 0.0f) {
        return false;
    }
    const std::size_t i{*idx};
    m_fatigue[i] = clamp_unit(m_fatigue[i] - (REST_FATIGUE_RECOVERY_PER_HOUR * delta_hours));
    m_stress[i] = clamp_unit(m_stress[i] - (REST_STRESS_RELIEF_PER_HOUR * delta_hours));
    if (m_hunger[i] < 0.70f && m_thirst[i] < 0.70f) {
        m_health[i] = clamp_unit(m_health[i] + (REST_HEALTH_RECOVERY_PER_HOUR * delta_hours));
    }
    update_inferior_grip(i);
    return true;
}

} // namespace sim
