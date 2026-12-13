#pragma once

#include "sim_core/core/sim_types.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace sim {

inline constexpr std::size_t COGNITIVE_FUNCTION_COUNT{8};
inline constexpr std::size_t COGNITIVE_TYPE_COUNT{16};
inline constexpr std::size_t TRAIT_COUNT{16};
inline constexpr std::size_t STACK_DEPTH{4};

/// Eight Jungian cognitive functions used in each person's 4-function stack.
enum class CognitiveFunction : std::uint8_t {
    Ti = 0,
    Te,
    Fi,
    Fe,
    Si,
    Se,
    Ni,
    Ne,
    Count
};

/// Sixteen 4-letter Jungian / MBTI cognitive archetypes (1 byte cold storage per person).
enum class CognitiveType : std::uint8_t {
    INTJ = 0,
    INTP,
    ENTJ,
    ENTP,
    INFJ,
    INFP,
    ENFJ,
    ENFP,
    ISTJ,
    ISFJ,
    ESTJ,
    ESFJ,
    ISTP,
    ISFP,
    ESTP,
    ESFP,
    Count
};

/// Sixteen hot SoA behavioral trait columns (-1.0f to +1.0f).
/// Order matches columns of FUNCTION_TRAIT_WEIGHTS and TRAIT_ACTION_WEIGHTS.
enum class TraitId : std::uint8_t {
    Aggression = 0,
    Boldness,
    Altruism,
    Conformity,
    Paranoia,
    Sociability,
    Deference,
    Vengefulness,
    Industriousness,
    Frugality,
    Patience,
    Curiosity,
    Honesty,
    Pragmatism,
    Empathy,
    Ambition,
    Count
};

/// Unpacked 4-axis preference representation for inheritance blending.
struct CognitiveAxes {
    bool extraverted{false};
    bool intuitive{false};
    bool thinking{false};
    bool judging{false};
};

[[nodiscard]] constexpr std::size_t to_index(CognitiveFunction fn) noexcept {
    return static_cast<std::size_t>(fn);
}

[[nodiscard]] constexpr std::size_t to_index(CognitiveType type) noexcept {
    return static_cast<std::size_t>(type);
}

[[nodiscard]] constexpr std::size_t to_index(TraitId trait) noexcept {
    return static_cast<std::size_t>(trait);
}

/// Dominance weights for [Dominant, Auxiliary, Tertiary, Inferior] stack positions.
inline constexpr std::array<float, STACK_DEPTH> STACK_WEIGHTS{1.0f, 0.6f, 0.3f, 0.1f};

/// Four-function Jungian stack [Dom, Aux, Tert, Inf] for each of the 16 CognitiveTypes.
inline constexpr std::array<std::array<CognitiveFunction, STACK_DEPTH>, COGNITIVE_TYPE_COUNT>
    TYPE_STACKS{{
        {CognitiveFunction::Ni, CognitiveFunction::Te, CognitiveFunction::Fi,
         CognitiveFunction::Se}, // INTJ
        {CognitiveFunction::Ti, CognitiveFunction::Ne, CognitiveFunction::Si,
         CognitiveFunction::Fe}, // INTP
        {CognitiveFunction::Te, CognitiveFunction::Ni, CognitiveFunction::Se,
         CognitiveFunction::Fi}, // ENTJ
        {CognitiveFunction::Ne, CognitiveFunction::Ti, CognitiveFunction::Fe,
         CognitiveFunction::Si}, // ENTP
        {CognitiveFunction::Ni, CognitiveFunction::Fe, CognitiveFunction::Ti,
         CognitiveFunction::Se}, // INFJ
        {CognitiveFunction::Fi, CognitiveFunction::Ne, CognitiveFunction::Si,
         CognitiveFunction::Te}, // INFP
        {CognitiveFunction::Fe, CognitiveFunction::Ni, CognitiveFunction::Se,
         CognitiveFunction::Ti}, // ENFJ
        {CognitiveFunction::Ne, CognitiveFunction::Fi, CognitiveFunction::Te,
         CognitiveFunction::Si}, // ENFP
        {CognitiveFunction::Si, CognitiveFunction::Te, CognitiveFunction::Fi,
         CognitiveFunction::Ne}, // ISTJ
        {CognitiveFunction::Si, CognitiveFunction::Fe, CognitiveFunction::Ti,
         CognitiveFunction::Ne}, // ISFJ
        {CognitiveFunction::Te, CognitiveFunction::Si, CognitiveFunction::Ne,
         CognitiveFunction::Fi}, // ESTJ
        {CognitiveFunction::Fe, CognitiveFunction::Si, CognitiveFunction::Ne,
         CognitiveFunction::Ti}, // ESFJ
        {CognitiveFunction::Ti, CognitiveFunction::Se, CognitiveFunction::Ni,
         CognitiveFunction::Fe}, // ISTP
        {CognitiveFunction::Fi, CognitiveFunction::Se, CognitiveFunction::Ni,
         CognitiveFunction::Te}, // ISFP
        {CognitiveFunction::Se, CognitiveFunction::Ti, CognitiveFunction::Fe,
         CognitiveFunction::Ni}, // ESTP
        {CognitiveFunction::Se, CognitiveFunction::Fi, CognitiveFunction::Te,
         CognitiveFunction::Ni}  // ESFP
    }};

/// Baseline behavioral trait deltas contributed by each CognitiveFunction (512 bytes).
/// Columns: Agg, Bold, Alt, Conf, Para, Soc, Def, Veng, Ind, Frug, Pat, Cur, Hon, Prag, Emp, Amb.
inline constexpr std::array<std::array<float, TRAIT_COUNT>, COGNITIVE_FUNCTION_COUNT>
    FUNCTION_TRAIT_WEIGHTS{{
        // Ti: curiosity, -conformity, paranoia, pragmatism, -sociability
        {0.0f, 0.0f, 0.0f, -0.35f, 0.25f, -0.15f, -0.10f, 0.0f, 0.0f, 0.0f, 0.10f, 0.45f, 0.10f,
         0.15f, -0.10f, 0.0f},
        // Te: industriousness, ambition, pragmatism, deference(rule order)
        {0.10f, 0.10f, 0.0f, 0.10f, 0.0f, 0.0f, 0.15f, 0.0f, 0.45f, 0.10f, 0.0f, 0.0f, 0.0f,
         0.40f, -0.10f, 0.40f},
        // Fi: honesty, -pragmatism(dogmatism), empathy, -conformity, vengefulness(personal loyalty)
        {0.0f, 0.0f, 0.15f, -0.20f, 0.0f, -0.10f, -0.10f, 0.15f, 0.0f, 0.0f, 0.0f, 0.0f, 0.45f,
         -0.35f, 0.40f, 0.0f},
        // Fe: conformity, sociability, altruism, empathy, deference
        {-0.15f, 0.0f, 0.40f, 0.40f, -0.15f, 0.45f, 0.15f, -0.10f, 0.0f, 0.0f, 0.10f, 0.0f, 0.10f,
         0.0f, 0.25f, 0.0f},
        // Si: -curiosity(traditionalism), frugality, patience, conformity, deference
        {-0.10f, -0.15f, 0.0f, 0.20f, 0.10f, 0.0f, 0.20f, 0.0f, 0.15f, 0.45f, 0.35f, -0.35f,
         0.10f, 0.10f, 0.0f, -0.10f},
        // Se: boldness, -patience(impulsivity), aggression, -frugality, sociability
        {0.30f, 0.45f, 0.0f, -0.10f, -0.15f, 0.15f, -0.15f, 0.10f, 0.0f, -0.15f, -0.40f, 0.10f,
         0.0f, 0.15f, 0.0f, 0.15f},
        // Ni: patience, ambition, paranoia, curiosity, -sociability
        {0.0f, -0.10f, 0.0f, 0.0f, 0.30f, -0.15f, 0.0f, 0.0f, 0.10f, 0.10f, 0.35f, 0.15f, 0.0f,
         0.10f, 0.0f, 0.35f},
        // Ne: curiosity, -frugality, -conformity, boldness, -patience
        {0.0f, 0.20f, 0.10f, -0.30f, -0.10f, 0.15f, -0.15f, 0.0f, -0.10f, -0.30f, -0.20f, 0.50f,
         0.0f, 0.0f, 0.10f, 0.10f}
    }};

static_assert(sizeof(FUNCTION_TRAIT_WEIGHTS) == 512,
              "FUNCTION_TRAIT_WEIGHTS must remain exactly 512 bytes.");

namespace detail {

[[nodiscard]] consteval std::array<std::array<float, TRAIT_COUNT>, COGNITIVE_TYPE_COUNT>
make_inferior_grip_deltas() noexcept {
    std::array<std::array<float, TRAIT_COUNT>, COGNITIVE_TYPE_COUNT> deltas{};
    for (std::size_t type_idx{0}; type_idx < COGNITIVE_TYPE_COUNT; ++type_idx) {
        const std::size_t dom_idx{to_index(TYPE_STACKS[type_idx][0])};
        const std::size_t inf_idx{to_index(TYPE_STACKS[type_idx][3])};
        for (std::size_t trait_idx{0}; trait_idx < TRAIT_COUNT; ++trait_idx) {
            // Under Inferior Grip, the 4th function surges while the Dominant function is
            // suppressed, producing recognizable stress-inversion behavior.
            const float raw_delta{(0.75f * FUNCTION_TRAIT_WEIGHTS[inf_idx][trait_idx]) -
                                  (0.45f * FUNCTION_TRAIT_WEIGHTS[dom_idx][trait_idx])};
            deltas[type_idx][trait_idx] = clamp_trait(raw_delta);
        }
    }
    return deltas;
}

} // namespace detail

/// Precomputed trait offsets applied while PersonFlag::InInferiorGrip is active.
inline constexpr std::array<std::array<float, TRAIT_COUNT>, COGNITIVE_TYPE_COUNT>
    INFERIOR_GRIP_DELTAS{detail::make_inferior_grip_deltas()};

/// Computes the deterministic baseline 16 traits for a CognitiveType before jitter.
[[nodiscard]] constexpr std::array<float, TRAIT_COUNT>
compute_base_traits(CognitiveType type) noexcept {
    std::array<float, TRAIT_COUNT> traits{};
    const auto& stack{TYPE_STACKS[to_index(type)]};
    for (std::size_t depth{0}; depth < STACK_DEPTH; ++depth) {
        const std::size_t fn_idx{to_index(stack[depth])};
        const float weight{STACK_WEIGHTS[depth]};
        for (std::size_t trait_idx{0}; trait_idx < TRAIT_COUNT; ++trait_idx) {
            traits[trait_idx] += weight * FUNCTION_TRAIT_WEIGHTS[fn_idx][trait_idx];
        }
    }
    for (std::size_t trait_idx{0}; trait_idx < TRAIT_COUNT; ++trait_idx) {
        traits[trait_idx] = clamp_trait(traits[trait_idx]);
    }
    return traits;
}

/// Returns the 4-letter display code (e.g., "INTP", "ENTJ") for inspector UI and logs.
[[nodiscard]] constexpr std::string_view cognitive_type_name(CognitiveType type) noexcept {
    switch (type) {
    case CognitiveType::INTJ:
        return "INTJ";
    case CognitiveType::INTP:
        return "INTP";
    case CognitiveType::ENTJ:
        return "ENTJ";
    case CognitiveType::ENTP:
        return "ENTP";
    case CognitiveType::INFJ:
        return "INFJ";
    case CognitiveType::INFP:
        return "INFP";
    case CognitiveType::ENFJ:
        return "ENFJ";
    case CognitiveType::ENFP:
        return "ENFP";
    case CognitiveType::ISTJ:
        return "ISTJ";
    case CognitiveType::ISFJ:
        return "ISFJ";
    case CognitiveType::ESTJ:
        return "ESTJ";
    case CognitiveType::ESFJ:
        return "ESFJ";
    case CognitiveType::ISTP:
        return "ISTP";
    case CognitiveType::ISFP:
        return "ISFP";
    case CognitiveType::ESTP:
        return "ESTP";
    case CognitiveType::ESFP:
        return "ESFP";
    case CognitiveType::Count:
        break;
    }
    return "UNKNOWN";
}

/// Returns the 2-letter display code for a CognitiveFunction.
[[nodiscard]] constexpr std::string_view cognitive_function_name(CognitiveFunction fn) noexcept {
    switch (fn) {
    case CognitiveFunction::Ti:
        return "Ti";
    case CognitiveFunction::Te:
        return "Te";
    case CognitiveFunction::Fi:
        return "Fi";
    case CognitiveFunction::Fe:
        return "Fe";
    case CognitiveFunction::Si:
        return "Si";
    case CognitiveFunction::Se:
        return "Se";
    case CognitiveFunction::Ni:
        return "Ni";
    case CognitiveFunction::Ne:
        return "Ne";
    case CognitiveFunction::Count:
        break;
    }
    return "??";
}

/// Returns the human-readable name of a TraitId axis.
[[nodiscard]] constexpr std::string_view trait_name(TraitId trait) noexcept {
    switch (trait) {
    case TraitId::Aggression:
        return "Aggression";
    case TraitId::Boldness:
        return "Boldness";
    case TraitId::Altruism:
        return "Altruism";
    case TraitId::Conformity:
        return "Conformity";
    case TraitId::Paranoia:
        return "Paranoia";
    case TraitId::Sociability:
        return "Sociability";
    case TraitId::Deference:
        return "Deference";
    case TraitId::Vengefulness:
        return "Vengefulness";
    case TraitId::Industriousness:
        return "Industriousness";
    case TraitId::Frugality:
        return "Frugality";
    case TraitId::Patience:
        return "Patience";
    case TraitId::Curiosity:
        return "Curiosity";
    case TraitId::Honesty:
        return "Honesty";
    case TraitId::Pragmatism:
        return "Pragmatism";
    case TraitId::Empathy:
        return "Empathy";
    case TraitId::Ambition:
        return "Ambition";
    case TraitId::Count:
        break;
    }
    return "Unknown";
}

/// Extracts the 4 binary Jungian axes from a CognitiveType.
[[nodiscard]] constexpr CognitiveAxes cognitive_axes(CognitiveType type) noexcept {
    switch (type) {
    case CognitiveType::INTJ:
        return {false, true, true, true};
    case CognitiveType::INTP:
        return {false, true, true, false};
    case CognitiveType::ENTJ:
        return {true, true, true, true};
    case CognitiveType::ENTP:
        return {true, true, true, false};
    case CognitiveType::INFJ:
        return {false, true, false, true};
    case CognitiveType::INFP:
        return {false, true, false, false};
    case CognitiveType::ENFJ:
        return {true, true, false, true};
    case CognitiveType::ENFP:
        return {true, true, false, false};
    case CognitiveType::ISTJ:
        return {false, false, true, true};
    case CognitiveType::ISFJ:
        return {false, false, false, true};
    case CognitiveType::ESTJ:
        return {true, false, true, true};
    case CognitiveType::ESFJ:
        return {true, false, false, true};
    case CognitiveType::ISTP:
        return {false, false, true, false};
    case CognitiveType::ISFP:
        return {false, false, false, false};
    case CognitiveType::ESTP:
        return {true, false, true, false};
    case CognitiveType::ESFP:
        return {true, false, false, false};
    case CognitiveType::Count:
        break;
    }
    return {};
}

/// Converts 4 binary Jungian axes back into the corresponding CognitiveType.
[[nodiscard]] constexpr CognitiveType cognitive_type_from_axes(CognitiveAxes axes) noexcept {
    if (axes.intuitive) {
        if (axes.thinking) {
            if (axes.extraverted) {
                return axes.judging ? CognitiveType::ENTJ : CognitiveType::ENTP;
            }
            return axes.judging ? CognitiveType::INTJ : CognitiveType::INTP;
        }
        if (axes.extraverted) {
            return axes.judging ? CognitiveType::ENFJ : CognitiveType::ENFP;
        }
        return axes.judging ? CognitiveType::INFJ : CognitiveType::INFP;
    }
    if (axes.thinking) {
        if (axes.extraverted) {
            return axes.judging ? CognitiveType::ESTJ : CognitiveType::ESTP;
        }
        return axes.judging ? CognitiveType::ISTJ : CognitiveType::ISTP;
    }
    if (axes.extraverted) {
        return axes.judging ? CognitiveType::ESFJ : CognitiveType::ESFP;
    }
    return axes.judging ? CognitiveType::ISFJ : CognitiveType::ISFP;
}

} // namespace sim
