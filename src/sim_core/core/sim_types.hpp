#pragma once

#include <cstdint>

namespace sim {

/// Generational handle referencing an entity stored in a SlotMap or SoA container.
/// Generation 0 is reserved as the invalid/null sentinel.
template <typename Tag>
struct SlotHandle {
    static constexpr std::uint32_t INVALID_INDEX{0xFFFFFFFFu};
    static constexpr std::uint32_t INVALID_GENERATION{0u};

    std::uint32_t index{INVALID_INDEX};
    std::uint32_t generation{INVALID_GENERATION};

    [[nodiscard]] constexpr bool is_valid() const noexcept {
        return generation != INVALID_GENERATION && index != INVALID_INDEX;
    }

    [[nodiscard]] constexpr explicit operator bool() const noexcept { return is_valid(); }

    [[nodiscard]] friend constexpr bool operator==(SlotHandle a, SlotHandle b) noexcept = default;
};

struct PersonTag {};
struct BandTag {};
struct SettlementTag {};
struct PolityTag {};
struct WildlifeTag {};

using PersonId = SlotHandle<PersonTag>;
using BandId = SlotHandle<BandTag>;
using SettlementId = SlotHandle<SettlementTag>;
using PolityId = SlotHandle<PolityTag>;
using WildlifeId = SlotHandle<WildlifeTag>;

/// A handle's index and generation packed into one u64, e.g. as the id of a keyed random stream
/// (core/rng_stream.hpp). Depends only on the handle, never on dense array order (audit P2-J).
template <typename Tag>
[[nodiscard]] constexpr std::uint64_t handle_bits(SlotHandle<Tag> id) noexcept {
    return (static_cast<std::uint64_t>(id.generation) << 32u) | id.index;
}

/// Biological sex used for demographic pairing, reproduction, and cultural naming pools.
enum class BiologicalSex : std::uint8_t {
    Female = 0,
    Male = 1
};

/// Resource types stored in Tier 2 Settlement stockpiles.
enum class SettlementResource : std::uint8_t {
    Food = 0,
    Timber,
    Stone,
    Flint,
    Clay,
    Count
};

/// Permanent and early-era settlement structures placed on WorldGrid tiles.
enum class StructureKind : std::uint8_t {
    None = 0,
    Hearth,
    Hut,
    Granary,
    CropPlot,
    Workshop,
    Count
};

/// Discrete 2D world tile coordinate.
struct TileCoord {
    std::int32_t x{0};
    std::int32_t y{0};

    [[nodiscard]] friend constexpr bool operator==(TileCoord a, TileCoord b) noexcept = default;
};

/// Discrete 2D spatial chunk coordinate (each chunk spans 32x32 tiles).
struct ChunkCoord {
    std::int32_t x{0};
    std::int32_t y{0};

    [[nodiscard]] friend constexpr bool operator==(ChunkCoord a, ChunkCoord b) noexcept = default;
};

/// Clamps a float value to the closed range [min_val, max_val]. NaN maps to min_val, so a bad
/// input can't pass through as NaN, which fails every comparison (audit P2-A).
[[nodiscard]] constexpr float clamp_range(float value, float min_val, float max_val) noexcept {
    if (!(value >= min_val)) {
        return min_val;
    }
    if (value > max_val) {
        return max_val;
    }
    return value;
}

/// Clamps a dynamic need or emotion scalar to [0.0f, 1.0f].
[[nodiscard]] constexpr float clamp_unit(float value) noexcept {
    return clamp_range(value, 0.0f, 1.0f);
}

/// Clamps a personality trait scalar to [-1.0f, 1.0f].
[[nodiscard]] constexpr float clamp_trait(float value) noexcept {
    return clamp_range(value, -1.0f, 1.0f);
}

} // namespace sim
