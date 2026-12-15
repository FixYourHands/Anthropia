#include <doctest/doctest.h>

#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/core/rng_stream.hpp"
#include "sim_core/core/sim_random.hpp"

#include <array>
#include <cmath>
#include <cstdint>

// Audit B14 (P2-E, P2-L): the project-owned distributions and exp2 give fixed values on every
// standard library. The golden values below come from an independent reference implementation
// (SplitMix64 + Lemire + 24-bit float), not from this code, so any library-dependent drift fails.

namespace {

constexpr std::uint64_t KEY{0x0123456789ABCDEFull};

} // namespace

TEST_CASE("B14: uniform_below matches the reference Lemire sequence") {
    sim::RngStream small{KEY};
    constexpr std::array<std::uint32_t, 8> EXPECTED_SMALL{0u, 5u, 1u, 4u, 0u, 0u, 5u, 3u};
    for (const std::uint32_t expected : EXPECTED_SMALL) {
        CHECK(sim::uniform_below(small, 7u) == expected);
    }

    // A bound above 2^31 rejects often, so this also pins the rejection loop.
    sim::RngStream large{KEY};
    constexpr std::array<std::uint32_t, 4> EXPECTED_LARGE{557405801u, 1908146595u, 242996566u,
                                                          2167801927u};
    for (const std::uint32_t expected : EXPECTED_LARGE) {
        CHECK(sim::uniform_below(large, 3'000'000'000u) == expected);
    }
}

TEST_CASE("B14: uniform_unit is the top 24 bits scaled by 2^-24") {
    sim::RngStream rng{KEY};
    constexpr std::array<std::uint32_t, 4> EXPECTED_BITS{1407544u, 13988690u, 3117239u,
                                                         10671129u};
    for (const std::uint32_t bits : EXPECTED_BITS) {
        const float expected{static_cast<float>(bits) / 16777216.0f};
        CHECK(sim::uniform_unit(rng) == expected);
    }

    sim::RngStream range{KEY};
    const float value{sim::uniform_range(range, -0.5f, 0.5f)};
    CHECK(value == -0.5f + (static_cast<float>(1407544u) / 16777216.0f));
    sim::RngStream empty{KEY};
    CHECK(sim::uniform_range(empty, 0.3f, 0.3f) == 0.3f);
}

TEST_CASE("B14: bernoulli matches the reference sequence and respects 0 and 1") {
    sim::RngStream rng{KEY};
    constexpr std::array<bool, 12> EXPECTED{true,  false, true,  false, true,  true,
                                            false, false, false, true,  false, false};
    for (const bool expected : EXPECTED) {
        CHECK(sim::bernoulli(rng, 0.3f) == expected);
    }

    sim::RngStream edge{KEY};
    for (std::uint32_t i{0u}; i < 256u; ++i) {
        CHECK_FALSE(sim::bernoulli(edge, 0.0f));
        CHECK(sim::bernoulli(edge, 1.0f));
    }
}

TEST_CASE("B14: uniform_below is unbiased enough over a small bound") {
    sim::RngStream rng{sim::stream_key(7u, 0u, 0u, sim::RngPurpose::PersonSpawn)};
    std::array<std::uint32_t, 6> counts{};
    constexpr std::uint32_t DRAWS{60'000u};
    for (std::uint32_t i{0u}; i < DRAWS; ++i) {
        ++counts[sim::uniform_below(rng, 6u)];
    }
    for (const std::uint32_t count : counts) {
        CHECK(count > 9'500u);
        CHECK(count < 10'500u);
    }
}

TEST_CASE("B14: trait_exp2 is within 1e-6 of std::exp2 over [-2, 2]") {
    static_assert(sim::trait_exp2(0.0f) == 1.0f);
    static_assert(sim::trait_exp2(-2.0f) == 0.25f);
    static_assert(sim::trait_exp2(2.0f) == 4.0f);
    static_assert(sim::trait_exp2(1.0f) == 2.0f);
    static_assert(sim::trait_exp2(-1.0f) == 0.5f);

    constexpr std::int32_t STEPS{40'000};
    double worst{0.0};
    for (std::int32_t i{0}; i <= STEPS; ++i) {
        const float x{-2.0f + (4.0f * static_cast<float>(i) / static_cast<float>(STEPS))};
        const double error{std::abs(static_cast<double>(sim::trait_exp2(x)) -
                                    std::exp2(static_cast<double>(x)))};
        worst = error > worst ? error : worst;
    }
    CHECK_MESSAGE(worst < 1e-6, "worst error " << worst);

    // Clamped outside the trait-bias range.
    CHECK(sim::trait_exp2(-9.0f) == 0.25f);
    CHECK(sim::trait_exp2(9.0f) == 4.0f);
}
