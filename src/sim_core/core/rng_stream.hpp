#pragma once

#include <cstdint>

namespace sim {

/// Identifies who is drawing from a keyed random stream. Each purpose gets its own salt, so two
/// subsystems that use the same (seed, tick, id) still get unrelated values. Append new values
/// only at the end: reordering changes every key derived from a later purpose.
enum class RngPurpose : std::uint8_t {
    DirectorSpawn,
    LodHydrate,
    LodDehydrate,
    /// SimEngine's bounded neighbor scans: where in each crowded chunk a scan starts.
    NeighborSample,
    /// SimEngine::spawn_person, keyed on the engine's spawn serial (audit B14 / P2-K).
    PersonSpawn,
    /// A birth's traits, type, sex and names, keyed on the first parent's handle.
    Offspring,
    /// Old-age mortality roll, keyed on the person's handle.
    Mortality,
    /// SimEngine::populate_wildlife positions, keyed on the engine's spawn serial.
    WildlifePopulate,
    /// Direction of an animal's idle wander step, keyed on its handle.
    WildlifeWander,
    /// Direction of a SeekShelter wander step, keyed on the person's handle.
    PersonWander,
    /// A partnered couple's birth roll, keyed on the first partner's handle.
    BirthChance,
    /// Name of a band founded by two unbanded people, keyed on the founder's handle.
    BandFoundName,
    /// Name of a band split off a parent band, keyed on the parent band's handle.
    BandSplitName,
    /// Name of a settlement founded from a band, keyed on the band's handle.
    SettlementName,
};

/// Golden-ratio increment from SplitMix64 (Steele, Lea & Flood 2014).
inline constexpr std::uint64_t SPLITMIX64_GAMMA{0x9E3779B97F4A7C15ull};

/// Pure SplitMix64 step: adds the golden-ratio increment and applies the finalizer. Output is
/// fully specified by the bit operations below, so it is identical on every compiler and
/// standard library (unlike std::mt19937_64 combined with std::uniform_*_distribution).
[[nodiscard]] constexpr std::uint64_t splitmix64(std::uint64_t value) noexcept {
    std::uint64_t z{value + SPLITMIX64_GAMMA};
    z = (z ^ (z >> 30u)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27u)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31u);
}

/// Derives a counter-based stream key from (seed, tick, id, purpose). Each input is mixed in a
/// separate SplitMix64 round, so swapping inputs or XOR-cancelling them can't collide keys.
/// Draws made from such a key never touch SimEngine's sequential generator, so code outside the
/// engine (the client director, LOD Hydrate/Dehydrate) can't shift the engine's random stream.
[[nodiscard]] constexpr std::uint64_t stream_key(std::uint64_t seed, std::uint64_t tick,
                                                 std::uint64_t id, RngPurpose purpose) noexcept {
    std::uint64_t key{splitmix64(seed ^ static_cast<std::uint64_t>(purpose))};
    key = splitmix64(key ^ tick);
    return splitmix64(key ^ id);
}

/// Small sequential generator over a stream key: the standard SplitMix64 sequence seeded with
/// `key`. Value type, no heap, constexpr. Use it when one keyed draw site needs several values.
/// Bounded integers, floats and Bernoulli trials over it live in core/sim_random.hpp.
class RngStream final {
public:
    constexpr explicit RngStream(std::uint64_t key) noexcept : m_state{key} {}

    [[nodiscard]] constexpr std::uint64_t next_u64() noexcept {
        const std::uint64_t value{splitmix64(m_state)};
        m_state += SPLITMIX64_GAMMA;
        return value;
    }

private:
    std::uint64_t m_state;
};

} // namespace sim
