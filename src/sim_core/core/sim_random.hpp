#pragma once

#include "sim_core/core/rng_stream.hpp"

#include <cstdint>

namespace sim {

// Project-owned distributions over RngStream (audit P2-E, batch B14). Every result is defined by
// integer operations and one exact int-to-float conversion, so the same key gives the same value
// on every compiler and standard library. std::uniform_*_distribution and
// std::bernoulli_distribution are implementation-defined and must not be used in sim_core.

/// Uniform integer in [0, bound), unbiased, by Lemire's multiply-shift with rejection ("Fast
/// Random Integer Generation in an Interval", 2019). Each try uses the high 32 bits of one
/// next_u64(). Returns 0 without drawing when bound is 0.
[[nodiscard]] constexpr std::uint32_t uniform_below(RngStream& rng, std::uint32_t bound) noexcept {
    if (bound == 0u) {
        return 0u;
    }
    const auto bound64{static_cast<std::uint64_t>(bound)};
    std::uint64_t product{(rng.next_u64() >> 32u) * bound64};
    auto low{static_cast<std::uint32_t>(product)};
    if (low < bound) {
        // 2^32 mod bound: the low values that would make some results more likely.
        const std::uint32_t threshold{static_cast<std::uint32_t>(0u - bound) % bound};
        while (low < threshold) {
            product = (rng.next_u64() >> 32u) * bound64;
            low = static_cast<std::uint32_t>(product);
        }
    }
    return static_cast<std::uint32_t>(product >> 32u);
}

/// Uniform float in [0, 1) with 24 bits of precision: the top 24 bits of one next_u64(), scaled
/// by 2^-24. Every value is exactly representable, so no rounding mode is involved.
[[nodiscard]] constexpr float uniform_unit(RngStream& rng) noexcept {
    constexpr float INV_2_POW_24{1.0f / 16777216.0f};
    return static_cast<float>(rng.next_u64() >> 40u) * INV_2_POW_24;
}

/// Uniform float in [lo, hi) (lo when hi <= lo); one draw.
[[nodiscard]] constexpr float uniform_range(RngStream& rng, float lo, float hi) noexcept {
    const float unit{uniform_unit(rng)};
    return hi > lo ? lo + ((hi - lo) * unit) : lo;
}

/// True with probability p (clamped to [0, 1] by construction); one draw.
[[nodiscard]] constexpr bool bernoulli(RngStream& rng, float p) noexcept {
    return uniform_unit(rng) < p;
}

} // namespace sim
