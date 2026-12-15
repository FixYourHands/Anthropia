#include <doctest/doctest.h>

#include "sim_core/agents/utility_ai_tables.hpp"

#include <array>

TEST_CASE("Utility AI matrix size and quadratic urgency curve") {
    // Sized from the enum (audit P2-3), so a new ActionId cannot leave the matrix short.
    CHECK(sim::ACTION_COUNT == sim::to_index(sim::ActionId::Count));
    CHECK(sizeof(sim::TRAIT_ACTION_WEIGHTS) ==
          sim::ACTION_COUNT * sim::TRAIT_COUNT * sizeof(float));
    CHECK(sim::action_name(sim::ActionId::Farm) == "Farm");
    CHECK(sim::action_name(sim::ActionId::GatherMaterial) == "GatherMaterial");
    CHECK(sim::quadratic_urgency(0.1f) == doctest::Approx(0.01f));
    CHECK(sim::quadratic_urgency(0.9f) == doctest::Approx(0.81f));
    CHECK(sim::quadratic_urgency(1.5f) == doctest::Approx(1.0f));
    CHECK(sim::quadratic_urgency(-0.5f) == doctest::Approx(0.0f));
}

TEST_CASE("compute_trait_multiplier maps bias via exp2 clamped to [0.25, 4.0]") {
    std::array<float, sim::TRAIT_COUNT> neutral{};
    CHECK(sim::compute_trait_multiplier(sim::ActionId::Forage, neutral) == doctest::Approx(1.0f));

    std::array<float, sim::TRAIT_COUNT> extreme_agg{};
    extreme_agg.fill(-1.0f);
    extreme_agg[sim::to_index(sim::TraitId::Aggression)] = 1.0f;
    extreme_agg[sim::to_index(sim::TraitId::Boldness)] = 1.0f;
    extreme_agg[sim::to_index(sim::TraitId::Vengefulness)] = 1.0f;
    extreme_agg[sim::to_index(sim::TraitId::Empathy)] = -1.0f;
    extreme_agg[sim::to_index(sim::TraitId::Conformity)] = -1.0f;

    const float mult_attack{sim::compute_trait_multiplier(sim::ActionId::Attack, extreme_agg)};
    CHECK(mult_attack <= 4.0f);
    CHECK(mult_attack >= 0.25f);
    CHECK(mult_attack > 2.0f);

    // Check exact +1.0 bias -> 2.0x (Flee has -0.8 Boldness + 0.5 Paranoia => set Bold=-1, Para=+0.4 => bias=+1.0).
    std::array<float, sim::TRAIT_COUNT> unit_bias{};
    unit_bias[sim::to_index(sim::TraitId::Boldness)] = -1.0f;
    unit_bias[sim::to_index(sim::TraitId::Paranoia)] = 0.4f;
    CHECK(sim::compute_trait_multiplier(sim::ActionId::Flee, unit_bias) == doctest::Approx(2.0f));
}

TEST_CASE("Utility AI early exits, momentum, and appraisal lens") {
    std::array<float, sim::TRAIT_COUNT> neutral{};

    // Early exit on zero urgency, context, or knowledge gate.
    CHECK(sim::score_utility_action(sim::ActionId::Forage, 0.001f, neutral,
                                    sim::CognitiveType::INTP, false, 1.0f, 1.0f, false) == 0.0f);
    CHECK(sim::score_utility_action(sim::ActionId::Forage, 0.8f, neutral,
                                    sim::CognitiveType::INTP, false, 0.0f, 1.0f, false) == 0.0f);
    CHECK(sim::score_utility_action(sim::ActionId::Forage, 0.8f, neutral,
                                    sim::CognitiveType::INTP, false, 1.0f, 0.0f, false) == 0.0f);

    // Momentum applies 1.15x boost to current action.
    const float base_score{sim::score_utility_action(
        sim::ActionId::Forage, 0.5f, neutral, sim::CognitiveType::ISTJ, false, 1.0f, 1.0f, false)};
    const float active_score{sim::score_utility_action(
        sim::ActionId::Forage, 0.5f, neutral, sim::CognitiveType::ISTJ, false, 1.0f, 1.0f, true)};
    CHECK(active_score == doctest::Approx(base_score * sim::ACTIVE_ACTION_MOMENTUM));

    // AppraisalLens stays bounded [0.6, 1.5] and ENTP (Ne dom) prefers Novel over ISTJ (Si dom).
    const float entp_novel{sim::compute_appraisal_lens(sim::CognitiveType::ENTP,
                                                       sim::ActionTag::Novel, false)};
    const float istj_novel{sim::compute_appraisal_lens(sim::CognitiveType::ISTJ,
                                                       sim::ActionTag::Novel, false)};
    CHECK(entp_novel > istj_novel);
    CHECK(entp_novel <= sim::MAX_APPRAISAL_LENS);
    CHECK(istj_novel >= sim::MIN_APPRAISAL_LENS);
}
