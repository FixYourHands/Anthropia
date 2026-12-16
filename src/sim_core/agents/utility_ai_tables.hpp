#pragma once

#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/core/sim_types.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace sim {

inline constexpr float ACTIVE_ACTION_MOMENTUM{1.15f};
inline constexpr float MIN_TRAIT_BIAS{-2.0f};
inline constexpr float MAX_TRAIT_BIAS{2.0f};
inline constexpr float MIN_APPRAISAL_LENS{0.6f};
inline constexpr float MAX_APPRAISAL_LENS{1.5f};

/// Utility AI candidate actions scored uniformly per evaluation tick.
enum class ActionId : std::uint8_t {
    Drink = 0,
    Forage,
    Hunt,
    Rest,
    SeekShelter,
    Flee,
    Defend,
    Attack,
    Rally,
    ProtectDependant,
    Experiment,
    Build,
    Craft,
    Socialize,
    ShareFood,
    Teach,
    Migrate,
    Farm,
    GatherMaterial,
    Count
};

/// Sized from the enum (audit P2-3): a new ActionId resizes every per-action table. std::array
/// zero-fills a missing row, so ACTION_METADATA is checked below for a row per action.
inline constexpr std::size_t ACTION_COUNT{static_cast<std::size_t>(ActionId::Count)};

/// Bitflags describing action traits read by the O(1) Jungian AppraisalLens.
enum class ActionTag : std::uint8_t {
    None = 0,
    ImmediateStimulus = 1u << 0u,
    Risky = 1u << 1u,
    ThreatAction = 1u << 2u,
    GroupNorm = 1u << 3u,
    Novel = 1u << 4u,
    DelayedPayoff = 1u << 5u,
    CovertOrTaboo = 1u << 6u
};

[[nodiscard]] constexpr ActionTag operator|(ActionTag a, ActionTag b) noexcept {
    return static_cast<ActionTag>(static_cast<std::uint8_t>(a) | static_cast<std::uint8_t>(b));
}

[[nodiscard]] constexpr ActionTag operator&(ActionTag a, ActionTag b) noexcept {
    return static_cast<ActionTag>(static_cast<std::uint8_t>(a) & static_cast<std::uint8_t>(b));
}

[[nodiscard]] constexpr bool has_tag(ActionTag flags, ActionTag bit) noexcept {
    return (flags & bit) != ActionTag::None;
}

[[nodiscard]] constexpr std::size_t to_index(ActionId action) noexcept {
    return static_cast<std::size_t>(action);
}

/// Static action configuration specifying commitment duration and appraisal tags.
struct ActionMetadata {
    std::uint16_t min_lock_ticks{0};
    ActionTag tags{ActionTag::None};
};

inline constexpr std::array<ActionMetadata, ACTION_COUNT> ACTION_METADATA{{
    {10u, ActionTag::ImmediateStimulus},                          // Drink
    {12u, ActionTag::ImmediateStimulus},                          // Forage
    {16u, ActionTag::ImmediateStimulus | ActionTag::Risky},       // Hunt
    {16u, ActionTag::None},                                       // Rest
    {12u, ActionTag::ImmediateStimulus},                          // SeekShelter
    {6u, ActionTag::ThreatAction | ActionTag::ImmediateStimulus}, // Flee
    {8u, ActionTag::ThreatAction | ActionTag::GroupNorm},         // Defend
    {8u, ActionTag::ThreatAction | ActionTag::Risky},             // Attack
    {6u, ActionTag::ThreatAction | ActionTag::GroupNorm},         // Rally
    {10u, ActionTag::ThreatAction | ActionTag::GroupNorm},        // ProtectDependant
    {20u, ActionTag::Novel},                                      // Experiment
    {24u, ActionTag::DelayedPayoff | ActionTag::GroupNorm},       // Build
    {20u, ActionTag::DelayedPayoff},                              // Craft
    {12u, ActionTag::GroupNorm},                                  // Socialize
    {8u, ActionTag::GroupNorm},                                   // ShareFood
    {18u, ActionTag::GroupNorm | ActionTag::DelayedPayoff},       // Teach
    {30u, ActionTag::Novel | ActionTag::DelayedPayoff},           // Migrate
    {20u, ActionTag::DelayedPayoff | ActionTag::GroupNorm},       // Farm
    {18u, ActionTag::ImmediateStimulus | ActionTag::DelayedPayoff} // GatherMaterial
}};

/// Every action commits for at least one tick, so a zero lock marks a row left out.
[[nodiscard]] constexpr bool every_action_has_metadata() noexcept {
    for (const ActionMetadata& meta : ACTION_METADATA) {
        if (meta.min_lock_ticks == 0u) {
            return false;
        }
    }
    return true;
}
static_assert(every_action_has_metadata(), "ACTION_METADATA needs a row for every ActionId.");

/// ACTION_COUNT x TRAIT_COUNT trait-action weight matrix.
/// Columns match TraitId order: Agg, Bold, Alt, Conf, Para, Soc, Def, Veng, Ind, Frug, Pat, Cur,
/// Hon, Prag, Emp, Amb.
inline constexpr std::array<std::array<float, TRAIT_COUNT>, ACTION_COUNT> TRAIT_ACTION_WEIGHTS{{
    // Drink
    {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.1f, 0.0f, 0.0f, 0.1f, 0.0f,
     0.0f},
    // Forage
    {0.0f, -0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.3f, 0.2f, 0.1f, 0.0f, 0.0f, 0.1f, 0.0f,
     0.0f},
    // Hunt
    {0.4f, 0.6f, 0.0f, 0.0f, -0.1f, 0.0f, 0.0f, 0.0f, 0.2f, 0.0f, 0.2f, 0.1f, 0.0f, 0.1f, -0.2f,
     0.2f},
    // Rest
    {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -0.3f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
     -0.2f},
    // SeekShelter
    {-0.1f, -0.4f, 0.0f, 0.1f, 0.4f, 0.0f, 0.1f, 0.0f, 0.0f, 0.2f, 0.0f, -0.1f, 0.0f, 0.2f, 0.0f,
     0.0f},
    // Flee
    {-0.2f, -0.8f, 0.0f, 0.0f, 0.5f, 0.0f, -0.2f, -0.3f, 0.0f, 0.1f, 0.0f, 0.0f, 0.0f, 0.2f, 0.0f,
     -0.1f},
    // Defend
    {0.4f, 0.7f, 0.4f, 0.2f, -0.2f, 0.0f, 0.3f, 0.2f, 0.0f, 0.0f, 0.0f, 0.0f, 0.1f, 0.0f, 0.2f,
     0.1f},
    // Attack
    {0.8f, 0.5f, -0.2f, -0.3f, 0.1f, 0.0f, -0.2f, 0.6f, 0.0f, 0.0f, -0.2f, 0.0f, -0.3f, 0.1f,
     -0.6f, 0.3f},
    // Rally
    {0.0f, 0.3f, 0.3f, 0.2f, -0.3f, 0.6f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.1f, 0.0f, 0.4f,
     0.3f},
    // ProtectDependant
    {0.0f, 0.3f, 0.8f, 0.1f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.2f, -0.2f, 0.7f,
     0.0f},
    // Experiment
    {0.0f, 0.3f, 0.0f, -0.3f, -0.1f, 0.0f, -0.1f, 0.0f, 0.2f, -0.2f, 0.2f, 0.9f, 0.0f, 0.1f, 0.0f,
     0.2f},
    // Build
    {0.0f, 0.0f, 0.1f, 0.2f, 0.1f, 0.0f, 0.2f, 0.0f, 0.7f, 0.3f, 0.5f, -0.1f, 0.0f, 0.2f, 0.0f,
     0.2f},
    // Craft
    {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.6f, 0.2f, 0.5f, 0.2f, 0.0f, 0.2f, 0.0f,
     0.1f},
    // Socialize
    {-0.2f, 0.0f, 0.2f, 0.2f, -0.5f, 0.8f, 0.1f, 0.0f, -0.1f, 0.0f, 0.0f, 0.1f, 0.0f, 0.0f, 0.3f,
     0.1f},
    // ShareFood
    {-0.2f, 0.0f, 0.8f, 0.2f, -0.3f, 0.3f, 0.1f, -0.1f, 0.0f, -0.5f, 0.0f, 0.0f, 0.2f, -0.1f, 0.6f,
     0.0f},
    // Teach
    {0.0f, 0.0f, 0.5f, 0.1f, -0.4f, 0.5f, 0.1f, 0.0f, 0.1f, 0.0f, 0.4f, 0.2f, 0.2f, 0.0f, 0.3f,
     0.2f},
    // Migrate
    {0.0f, 0.4f, 0.0f, -0.4f, 0.1f, 0.0f, -0.3f, 0.0f, 0.0f, -0.2f, -0.2f, 0.5f, 0.0f, 0.2f, 0.0f,
     0.2f},
    // Farm
    {0.0f, -0.1f, 0.1f, 0.2f, 0.0f, 0.0f, 0.1f, 0.0f, 0.7f, 0.3f, 0.6f, -0.1f, 0.1f, 0.3f, 0.0f,
     0.1f},
    // GatherMaterial
    {0.0f, 0.0f, 0.1f, 0.1f, 0.0f, 0.0f, 0.1f, 0.0f, 0.7f, 0.3f, 0.4f, 0.0f, 0.0f, 0.4f, 0.0f,
     0.1f}
}};

static_assert(sizeof(TRAIT_ACTION_WEIGHTS) == ACTION_COUNT * TRAIT_COUNT * sizeof(float),
              "TRAIT_ACTION_WEIGHTS must be a dense ACTION_COUNT x TRAIT_COUNT float matrix.");

/// Computes quadratic need urgency (x * x) for unit-range needs/emotions in [0.0f, 1.0f].
[[nodiscard]] constexpr float quadratic_urgency(float state) noexcept {
    const float clamped{clamp_unit(state)};
    return clamped * clamped;
}

/// Computes calm_needs_factor = clamp(1.0f - max({hunger, thirst, fear}), 0.0f, 1.0f).
[[nodiscard]] constexpr float calm_needs_factor(float hunger, float thirst, float fear) noexcept {
    float max_need{hunger};
    if (thirst > max_need) {
        max_need = thirst;
    }
    if (fear > max_need) {
        max_need = fear;
    }
    return clamp_unit(1.0f - max_need);
}

/// Computes the dot product of effective_traits against TRAIT_ACTION_WEIGHTS[action].
[[nodiscard]] constexpr float compute_trait_bias(
    ActionId action, std::span<const float, TRAIT_COUNT> effective_traits) noexcept {
    const auto& weights{TRAIT_ACTION_WEIGHTS[to_index(action)]};
    float bias{0.0f};
    for (std::size_t i{0}; i < TRAIT_COUNT; ++i) {
        bias += effective_traits[i] * weights[i];
    }
    return clamp_range(bias, MIN_TRAIT_BIAS, MAX_TRAIT_BIAS);
}

/// Exact powers of two 2^-2 .. 2^2, indexed by floor(x) - MIN_TRAIT_BIAS.
inline constexpr std::array<double, 5> EXP2_WHOLE_TABLE{0.25, 0.5, 1.0, 2.0, 4.0};

/// 2^x for x clamped to [MIN_TRAIT_BIAS, MAX_TRAIT_BIAS], without libm (audit P2-L): libm exp2
/// is not correctly rounded and differs between platforms. With n = floor(x) and f = x - n in
/// [0, 1), 2^x = 2^n * sqrt(2) * e^t where t = (f - 0.5) ln 2 lies in [-0.35, 0.35]; e^t is the
/// degree-8 Taylor series (truncation error < 1e-8). Only IEEE double +, * and /, so the result
/// is identical on every platform once FMA contraction is off (CMakeLists.txt).
[[nodiscard]] constexpr float trait_exp2(float x) noexcept {
    constexpr double LN2{0.6931471805599453};
    constexpr double SQRT2{1.4142135623730951};
    constexpr std::int32_t TAYLOR_DEGREE{8};

    const float clamped{clamp_range(x, MIN_TRAIT_BIAS, MAX_TRAIT_BIAS)};
    auto whole{static_cast<std::int32_t>(clamped)}; // truncates toward zero
    if (static_cast<float>(whole) > clamped) {
        --whole;
    }
    const double t{(static_cast<double>(clamped) - static_cast<double>(whole) - 0.5) * LN2};
    // Horner form of sum_{k=0..8} t^k / k!: 1 + t(1 + t/2(1 + t/3(...))).
    double series{1.0};
    for (std::int32_t k{TAYLOR_DEGREE}; k >= 1; --k) {
        series = 1.0 + ((t * series) / static_cast<double>(k));
    }
    const auto slot{static_cast<std::size_t>(whole - static_cast<std::int32_t>(MIN_TRAIT_BIAS))};
    return static_cast<float>(EXP2_WHOLE_TABLE[slot] * SQRT2 * series);
}

/// Computes TraitMult(A) = 2^clamp(bias, -2.0f, 2.0f), in [0.25f, 4.0f], via trait_exp2.
[[nodiscard]] constexpr float compute_trait_multiplier(
    ActionId action, std::span<const float, TRAIT_COUNT> effective_traits) noexcept {
    return trait_exp2(compute_trait_bias(action, effective_traits));
}

/// Computes O(1) AppraisalLens(A) in [0.6f, 1.5f] from the agent's Jungian stack, Inferior
/// Grip status and two memory affinities in [0.0f, 1.0f]. Si recalls experience: a positive
/// memory boosts every action, a threat memory only ThreatAction responses (audit P2-I).
// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
[[nodiscard]] constexpr float compute_appraisal_lens(CognitiveType type, ActionTag tags,
                                                     bool in_inferior_grip,
                                                     float positive_mem_match = 0.0f,
                                                     float threat_mem_match = 0.0f) noexcept {
    const auto& stack{TYPE_STACKS[to_index(type)]};
    // Under Inferior Grip, the active lens shifts heavily toward the 4th (Inferior) function.
    const CognitiveFunction primary_fn{in_inferior_grip ? stack[3] : stack[0]};
    const CognitiveFunction secondary_fn{in_inferior_grip ? stack[2] : stack[1]};

    auto fn_lens{[tags, positive_mem_match,
                  threat_mem_match](CognitiveFunction fn) noexcept -> float {
        float offset{0.0f};
        switch (fn) {
        case CognitiveFunction::Ne:
            if (has_tag(tags, ActionTag::Novel)) {
                offset += 0.22f;
            }
            break;
        case CognitiveFunction::Ni:
            if (has_tag(tags, ActionTag::DelayedPayoff)) {
                offset += 0.22f;
            }
            break;
        case CognitiveFunction::Si:
            offset += 0.20f * clamp_unit(positive_mem_match);
            if (has_tag(tags, ActionTag::ThreatAction)) {
                offset += 0.20f * clamp_unit(threat_mem_match);
            }
            if (has_tag(tags, ActionTag::Novel)) {
                offset -= 0.12f;
            }
            break;
        case CognitiveFunction::Se:
            if (has_tag(tags, ActionTag::ImmediateStimulus)) {
                offset += 0.20f;
            }
            break;
        case CognitiveFunction::Fe:
            if (has_tag(tags, ActionTag::GroupNorm)) {
                offset += 0.18f;
            }
            if (has_tag(tags, ActionTag::CovertOrTaboo)) {
                offset -= 0.25f;
            }
            break;
        case CognitiveFunction::Fi:
            if (has_tag(tags, ActionTag::GroupNorm)) {
                offset -= 0.05f;
            }
            break;
        case CognitiveFunction::Te:
            if (has_tag(tags, ActionTag::DelayedPayoff) ||
                has_tag(tags, ActionTag::ThreatAction)) {
                offset += 0.16f;
            }
            break;
        case CognitiveFunction::Ti:
            if (has_tag(tags, ActionTag::Novel)) {
                offset += 0.18f;
            }
            break;
        case CognitiveFunction::Count:
            break;
        }
        return offset;
    }};

    const float lens{1.0f + fn_lens(primary_fn) + (0.5f * fn_lens(secondary_fn))};
    return clamp_range(lens, MIN_APPRAISAL_LENS, MAX_APPRAISAL_LENS);
}

/// The six factors of Score(A) and their product, as the scorer computed them.
struct ScoreBreakdown {
    float base_urgency{0.0f};
    float trait_multiplier{1.0f};
    float appraisal_lens{1.0f};
    float local_context{1.0f};
    float knowledge_gate{1.0f};
    float momentum{1.0f};
    /// base_urgency * trait_multiplier * appraisal_lens * local_context * knowledge_gate *
    /// momentum, or 0 when an early-exit guard fired (then the trait, lens and momentum terms
    /// were not evaluated and keep their neutral defaults).
    float total{0.0f};
};

/// Evaluates the full 6-term Utility AI score with early-exit guards.
[[nodiscard]] inline ScoreBreakdown score_utility_breakdown(
    ActionId action, float base_urgency, std::span<const float, TRAIT_COUNT> effective_traits,
    CognitiveType cognitive_type, bool in_inferior_grip, float local_context, float knowledge_gate,
    bool is_current_action, float positive_mem_match = 0.0f,
    float threat_mem_match = 0.0f) noexcept {
    ScoreBreakdown out{};
    out.base_urgency = base_urgency;
    out.local_context = local_context;
    out.knowledge_gate = knowledge_gate;
    if (base_urgency <= 0.001f || local_context <= 0.0f || knowledge_gate <= 0.0f) {
        return out;
    }

    const ActionMetadata& meta{ACTION_METADATA[to_index(action)]};
    out.trait_multiplier = compute_trait_multiplier(action, effective_traits);
    out.appraisal_lens = compute_appraisal_lens(cognitive_type, meta.tags, in_inferior_grip,
                                                positive_mem_match, threat_mem_match);
    out.momentum = is_current_action ? ACTIVE_ACTION_MOMENTUM : 1.0f;
    out.total = base_urgency * out.trait_multiplier * out.appraisal_lens * local_context *
                knowledge_gate * out.momentum;
    return out;
}

/// The total of score_utility_breakdown.
[[nodiscard]] inline float score_utility_action(
    ActionId action, float base_urgency, std::span<const float, TRAIT_COUNT> effective_traits,
    CognitiveType cognitive_type, bool in_inferior_grip, float local_context, float knowledge_gate,
    bool is_current_action, float positive_mem_match = 0.0f,
    float threat_mem_match = 0.0f) noexcept {
    return score_utility_breakdown(action, base_urgency, effective_traits, cognitive_type,
                                   in_inferior_grip, local_context, knowledge_gate,
                                   is_current_action, positive_mem_match, threat_mem_match)
        .total;
}

/// Returns the human-readable name of an ActionId for UI inspector and logs.
[[nodiscard]] constexpr std::string_view action_name(ActionId action) noexcept {
    switch (action) {
    case ActionId::Drink:
        return "Drink";
    case ActionId::Forage:
        return "Forage";
    case ActionId::Hunt:
        return "Hunt";
    case ActionId::Rest:
        return "Rest";
    case ActionId::SeekShelter:
        return "SeekShelter";
    case ActionId::Flee:
        return "Flee";
    case ActionId::Defend:
        return "Defend";
    case ActionId::Attack:
        return "Attack";
    case ActionId::Rally:
        return "Rally";
    case ActionId::ProtectDependant:
        return "ProtectDependant";
    case ActionId::Experiment:
        return "Experiment";
    case ActionId::Build:
        return "Build";
    case ActionId::Craft:
        return "Craft";
    case ActionId::Socialize:
        return "Socialize";
    case ActionId::ShareFood:
        return "ShareFood";
    case ActionId::Teach:
        return "Teach";
    case ActionId::Migrate:
        return "Migrate";
    case ActionId::Farm:
        return "Farm";
    case ActionId::GatherMaterial:
        return "GatherMaterial";
    case ActionId::Count:
        break;
    }
    return "Unknown";
}

} // namespace sim
