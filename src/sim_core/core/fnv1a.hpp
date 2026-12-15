#pragma once

#include "sim_core/core/sim_types.hpp"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace sim {

/// Incremental 64-bit FNV-1a hasher with a fixed little-endian byte order, so the same values
/// hash identically on every platform. Used for deterministic regression state hashes.
class Fnv1aHasher final {
public:
    static constexpr std::uint64_t OFFSET_BASIS{0xCBF29CE484222325ull};
    static constexpr std::uint64_t PRIME{0x00000100000001B3ull};

    constexpr void add_byte(std::uint8_t byte) noexcept {
        m_state = (m_state ^ static_cast<std::uint64_t>(byte)) * PRIME;
    }

    constexpr void add_u64(std::uint64_t value) noexcept {
        for (std::uint32_t shift{0u}; shift < 64u; shift += 8u) {
            add_byte(static_cast<std::uint8_t>((value >> shift) & 0xFFu));
        }
    }

    constexpr void add_u32(std::uint32_t value) noexcept {
        for (std::uint32_t shift{0u}; shift < 32u; shift += 8u) {
            add_byte(static_cast<std::uint8_t>((value >> shift) & 0xFFu));
        }
    }

    constexpr void add_i32(std::int32_t value) noexcept {
        add_u32(static_cast<std::uint32_t>(value));
    }

    constexpr void add_f32(float value) noexcept { add_u32(std::bit_cast<std::uint32_t>(value)); }

    constexpr void add_bool(bool value) noexcept { add_byte(value ? 1u : 0u); }

    constexpr void add_size(std::size_t value) noexcept {
        add_u64(static_cast<std::uint64_t>(value));
    }

    template <typename Enum>
        requires std::is_enum_v<Enum>
    constexpr void add_enum(Enum value) noexcept {
        add_u64(static_cast<std::uint64_t>(static_cast<std::underlying_type_t<Enum>>(value)));
    }

    template <typename Tag>
    constexpr void add_handle(SlotHandle<Tag> handle) noexcept {
        add_u32(handle.index);
        add_u32(handle.generation);
    }

    constexpr void add_coord(TileCoord coord) noexcept {
        add_i32(coord.x);
        add_i32(coord.y);
    }

    [[nodiscard]] constexpr std::uint64_t value() const noexcept { return m_state; }

private:
    std::uint64_t m_state{OFFSET_BASIS};
};

} // namespace sim
