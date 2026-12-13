#include <doctest/doctest.h>

#include "sim_core/agents/cognitive_tables.hpp"

#include <set>

TEST_CASE("Cognitive tables have expected compact byte sizes and valid stacks") {
    CHECK(sizeof(sim::FUNCTION_TRAIT_WEIGHTS) == 512);
    CHECK(sizeof(sim::INFERIOR_GRIP_DELTAS) == 16 * 16 * sizeof(float));

    std::set<std::string_view> seen_names{};
    for (std::size_t i{0}; i < sim::COGNITIVE_TYPE_COUNT; ++i) {
        const auto type{static_cast<sim::CognitiveType>(i)};
        const auto& stack{sim::TYPE_STACKS[i]};

        // All 4 functions in each stack must be distinct.
        std::set<sim::CognitiveFunction> unique_fns(stack.begin(), stack.end());
        CHECK(unique_fns.size() == 4);

        const std::string_view name{sim::cognitive_type_name(type)};
        CHECK(name.size() == 4);
        seen_names.insert(name);
    }
    CHECK(seen_names.size() == sim::COGNITIVE_TYPE_COUNT);
}

TEST_CASE("Cognitive axes round-trip cleanly for all 16 types") {
    for (std::size_t i{0}; i < sim::COGNITIVE_TYPE_COUNT; ++i) {
        const auto type{static_cast<sim::CognitiveType>(i)};
        const sim::CognitiveAxes axes{sim::cognitive_axes(type)};
        CHECK(sim::cognitive_type_from_axes(axes) == type);
    }
}

TEST_CASE("Base traits remain in [-1, 1] and reflect Jungian function weights") {
    const auto intp_traits{sim::compute_base_traits(sim::CognitiveType::INTP)};
    const auto esfj_traits{sim::compute_base_traits(sim::CognitiveType::ESFJ)};

    for (float trait_val : intp_traits) {
        CHECK(trait_val >= -1.0f);
        CHECK(trait_val <= 1.0f);
    }

    // INTP (Ti-Ne) should have higher curiosity and lower conformity than ESFJ (Fe-Si).
    CHECK(intp_traits[sim::to_index(sim::TraitId::Curiosity)] >
          esfj_traits[sim::to_index(sim::TraitId::Curiosity)]);
    CHECK(intp_traits[sim::to_index(sim::TraitId::Conformity)] <
          esfj_traits[sim::to_index(sim::TraitId::Conformity)]);

    // Under INTP Inferior Grip (Fe surge, Ti suppression), conformity/sociability delta is > 0.
    const auto& intp_grip{sim::INFERIOR_GRIP_DELTAS[sim::to_index(sim::CognitiveType::INTP)]};
    CHECK(intp_grip[sim::to_index(sim::TraitId::Conformity)] > 0.0f);
    CHECK(intp_grip[sim::to_index(sim::TraitId::Sociability)] > 0.0f);
    CHECK(intp_grip[sim::to_index(sim::TraitId::Curiosity)] < 0.0f);
}
