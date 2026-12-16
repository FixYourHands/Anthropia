#pragma once

#include <algorithm>
#include <cstddef>
#include <utility>

namespace sim {

/// Row count that every column of a SoA storage is known to hold without reallocating.
/// A storage grows all columns through its reserve() before it appends a row, so a failed
/// allocation throws before any column changes and the columns never differ in length.
///
/// A copy starts at 0, because a copied std::vector only guarantees capacity() >= size().
/// A move carries the count with the moved buffers and leaves the source at 0.
class ColumnCapacity final {
public:
    ColumnCapacity() noexcept = default;
    ColumnCapacity(const ColumnCapacity& /*other*/) noexcept {}
    ColumnCapacity(ColumnCapacity&& other) noexcept : m_rows{std::exchange(other.m_rows, 0u)} {}
    ~ColumnCapacity() = default;

    ColumnCapacity& operator=(const ColumnCapacity& other) noexcept {
        if (this != &other) {
            m_rows = 0u;
        }
        return *this;
    }
    ColumnCapacity& operator=(ColumnCapacity&& other) noexcept {
        if (this != &other) {
            m_rows = std::exchange(other.m_rows, 0u);
        }
        return *this;
    }

    /// True when one more row fits after `size` rows without reallocating any column.
    [[nodiscard]] bool has_room_after(std::size_t size) const noexcept { return size < m_rows; }

    /// Records that every column now holds at least `rows` rows.
    void note_reserved(std::size_t rows) noexcept { m_rows = std::max(m_rows, rows); }

    /// Returns a row capacity at least one past `size`, growing geometrically.
    [[nodiscard]] static constexpr std::size_t grown(std::size_t size) noexcept {
        return size < 8u ? 8u : size * 2u;
    }

private:
    std::size_t m_rows{0u};
};

} // namespace sim
