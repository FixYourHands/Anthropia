#include "engine_test_support.hpp"
#include "sim_core/core/rng_stream.hpp"
#include "sim_core/core/sim_random.hpp"
#include "sim_core/sim_engine.hpp"

#include <doctest/doctest.h>

#include <cstdint>

namespace {

// Audit P0-1 / batch B1: nothing outside SimEngine may draw from the engine's generator. This
// replaces a grep for `.rng()` in src/game_client and tests: any such call no longer compiles.
template <typename Engine>
concept ExposesEngineRng = requires(Engine& engine) { engine.rng(); };
static_assert(!ExposesEngineRng<sim::SimEngine>, "SimEngine must not expose its generator");

constexpr std::uint64_t SEED{99u};
constexpr std::uint64_t TICK{1234u};
constexpr std::uint64_t ID{7u};

// Compile-time evaluation works.
static_assert(sim::splitmix64(0u) == 0xE220A8397B1DCDAFull, "SplitMix64 reference value");
static_assert(sim::stream_key(SEED, TICK, ID, sim::RngPurpose::DirectorSpawn) ==
              sim::stream_key(SEED, TICK, ID, sim::RngPurpose::DirectorSpawn));

[[nodiscard]] constexpr std::uint64_t key_of(sim::RngPurpose purpose) noexcept {
    return sim::stream_key(SEED, TICK, ID, purpose);
}

} // namespace

TEST_CASE("splitmix64 matches the reference SplitMix64 sequence") {
    // First outputs of the reference SplitMix64 generator seeded with 0 (Vigna's splitmix64.c).
    sim::RngStream stream{0u};
    CHECK(stream.next_u64() == 0xE220A8397B1DCDAFull);
    CHECK(stream.next_u64() == 0x6E789E6AA1B965F4ull);
    CHECK(stream.next_u64() == 0x06C45D188009454Full);
}

TEST_CASE("stream_key is stable for the same inputs and changes with each input") {
    const std::uint64_t base{key_of(sim::RngPurpose::DirectorSpawn)};
    CHECK(base == key_of(sim::RngPurpose::DirectorSpawn));

    CHECK(base != key_of(sim::RngPurpose::LodHydrate));
    CHECK(base != key_of(sim::RngPurpose::LodDehydrate));
    CHECK(base != sim::stream_key(SEED + 1u, TICK, ID, sim::RngPurpose::DirectorSpawn));
    CHECK(base != sim::stream_key(SEED, TICK + 1u, ID, sim::RngPurpose::DirectorSpawn));
    CHECK(base != sim::stream_key(SEED, TICK, ID + 1u, sim::RngPurpose::DirectorSpawn));

    // Swapping tick and id must not collide (each input is mixed in its own round).
    CHECK(sim::stream_key(SEED, 3u, 5u, sim::RngPurpose::DirectorSpawn) !=
          sim::stream_key(SEED, 5u, 3u, sim::RngPurpose::DirectorSpawn));
}

TEST_CASE("RngStream is reproducible and uniform_below stays in range") {
    const std::uint64_t key{key_of(sim::RngPurpose::DirectorSpawn)};
    sim::RngStream a{key};
    sim::RngStream b{key};
    for (std::uint32_t i{0u}; i < 1000u; ++i) {
        const std::uint32_t va{sim::uniform_below(a, 256u)};
        CHECK(va == sim::uniform_below(b, 256u));
        CHECK(va < 256u);
    }

    sim::RngStream zero_bound{key};
    CHECK(sim::uniform_below(zero_bound, 0u) == 0u);
}

TEST_CASE("Keyed draws leave the engine's random sequence untouched") {
    // Two engines with the same seed; one has keyed values drawn alongside it. Their state
    // hashes must still match, since keyed streams never touch the engine's generator.
    sim::SimEngine plain{sim_test::make_config(SEED, 64)};
    sim::SimEngine with_draws{sim_test::make_config(SEED, 64)};

    sim::RngStream director{sim::stream_key(SEED, with_draws.tick(), 0u,
                                            sim::RngPurpose::DirectorSpawn)};
    std::uint64_t sink{0u};
    for (std::uint32_t i{0u}; i < 64u; ++i) {
        sink ^= director.next_u64();
    }
    CHECK(sink != 0u);

    plain.step(20u);
    with_draws.step(20u);
    CHECK(plain.state_hash() == with_draws.state_hash());
}
