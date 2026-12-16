#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace sim {

/// Manages sparse-to-dense generational handle indirection for swap-and-pop storage.
/// Allows both AoS SlotMap<T, IdType> and SoA containers (like PersonStorage) to share
/// identical generational handle validation and O(1) slot recycling.
template <typename IdType>
class DenseSlotTable final {
public:
    static constexpr std::uint32_t FREE_SENTINEL{0xFFFFFFFFu};

    /// Pre-allocates sparse slot and reverse-ID capacity.
    void reserve(std::size_t capacity) {
        m_slots.reserve(capacity);
        m_dense_to_slot.reserve(capacity);
    }

    /// Returns a capacity at least one past `size`, growing geometrically.
    [[nodiscard]] static constexpr std::size_t grown_capacity(std::size_t size) noexcept {
        return size < 8u ? 8u : size * 2u;
    }

    /// Makes room for one more allocate_dense() without reallocating. On failure the table is
    /// unchanged, so callers can reserve here before they touch their own payload.
    void reserve_one_more() {
        if (m_free_head == FREE_SENTINEL && m_slots.size() == m_slots.capacity()) {
            m_slots.reserve(grown_capacity(m_slots.size()));
        }
        if (m_dense_to_slot.size() == m_dense_to_slot.capacity()) {
            m_dense_to_slot.reserve(grown_capacity(m_dense_to_slot.size()));
        }
    }

    /// Allocates a new handle pointing to the next dense index (equal to current size()).
    /// Caller must append its corresponding dense payload immediately afterward. All growth
    /// happens before any state changes, so a failed allocation leaves no live slot behind.
    [[nodiscard]] IdType allocate_dense() {
        reserve_one_more();
        const std::uint32_t dense_index{static_cast<std::uint32_t>(m_dense_to_slot.size())};
        std::uint32_t slot_index{0u};

        if (m_free_head != FREE_SENTINEL) {
            slot_index = m_free_head;
            Slot& recycled{m_slots[slot_index]};
            m_free_head = recycled.next_free;
            recycled.dense_index = dense_index;
            recycled.alive = true;
        } else {
            slot_index = static_cast<std::uint32_t>(m_slots.size());
            m_slots.push_back(Slot{dense_index, FREE_SENTINEL, 1u, true});
        }

        m_dense_to_slot.push_back(slot_index);
        return IdType{slot_index, m_slots[slot_index].generation};
    }

    /// Returns true if the handle refers to a currently alive entity.
    [[nodiscard]] bool is_alive(IdType id) const noexcept {
        if (!id.is_valid() || id.index >= m_slots.size()) {
            return false;
        }
        const Slot& slot{m_slots[id.index]};
        return slot.alive && slot.generation == id.generation;
    }

    /// Returns the dense array index for a live handle, or std::nullopt if stale/invalid.
    [[nodiscard]] std::optional<std::size_t> dense_index(IdType id) const noexcept {
        if (!is_alive(id)) {
            return std::nullopt;
        }
        return static_cast<std::size_t>(m_slots[id.index].dense_index);
    }

    /// Returns the live handle currently stored at a given dense index.
    [[nodiscard]] IdType handle_at_dense(std::size_t dense_idx) const noexcept {
        assert(dense_idx < m_dense_to_slot.size());
        const std::uint32_t slot_index{m_dense_to_slot[dense_idx]};
        return IdType{slot_index, m_slots[slot_index].generation};
    }

    /// Marks the entity dead, updates dense-swap metadata, and returns the dense index
    /// that was removed along with the previous last dense index so the caller can
    /// swap-and-pop its parallel data arrays identically.
    struct EraseSwapResult {
        std::size_t removed_dense{0};
        std::size_t swapped_from_dense{0};
        bool erased{false};
    };

    [[nodiscard]] EraseSwapResult erase(IdType id) noexcept {
        if (!is_alive(id)) {
            return EraseSwapResult{0, 0, false};
        }

        Slot& removed_slot{m_slots[id.index]};
        const std::uint32_t removed_dense{removed_slot.dense_index};
        const std::uint32_t last_dense{static_cast<std::uint32_t>(m_dense_to_slot.size() - 1u)};

        if (removed_dense != last_dense) {
            const std::uint32_t moved_slot_index{m_dense_to_slot[last_dense]};
            m_dense_to_slot[removed_dense] = moved_slot_index;
            m_slots[moved_slot_index].dense_index = removed_dense;
        }

        m_dense_to_slot.pop_back();
        removed_slot.alive = false;
        removed_slot.generation = next_generation(removed_slot.generation);
        removed_slot.next_free = m_free_head;
        m_free_head = id.index;

        return EraseSwapResult{
            static_cast<std::size_t>(removed_dense),
            static_cast<std::size_t>(last_dense),
            true
        };
    }

    /// Kills every live entity while keeping each slot, so every handle issued before clear()
    /// stays stale forever. Live slots get a bumped generation; the free list is rebuilt in
    /// ascending slot order so slot 0 is recycled first.
    void clear() noexcept {
        for (Slot& slot : m_slots) {
            if (slot.alive) {
                slot.alive = false;
                slot.generation = next_generation(slot.generation);
            }
        }
        m_free_head = FREE_SENTINEL;
        for (std::size_t i{m_slots.size()}; i > 0u; --i) {
            m_slots[i - 1u].next_free = m_free_head;
            m_free_head = static_cast<std::uint32_t>(i - 1u);
        }
        m_dense_to_slot.clear();
    }

    [[nodiscard]] std::size_t size() const noexcept { return m_dense_to_slot.size(); }
    [[nodiscard]] bool empty() const noexcept { return m_dense_to_slot.empty(); }

private:
    struct Slot {
        std::uint32_t dense_index{0u};
        std::uint32_t next_free{FREE_SENTINEL};
        std::uint32_t generation{1u};
        bool alive{false};
    };

    [[nodiscard]] static constexpr std::uint32_t next_generation(std::uint32_t gen) noexcept {
        // Generation 0 is reserved for invalid handles; skip 0 on wrap-around.
        const std::uint32_t next{gen + 1u};
        return next == IdType::INVALID_GENERATION ? 1u : next;
    }

    std::vector<Slot> m_slots{};
    std::vector<std::uint32_t> m_dense_to_slot{};
    std::uint32_t m_free_head{FREE_SENTINEL};
};

/// Contiguous swap-and-pop generational container indexed by typed SlotHandle IDs.
template <typename T, typename IdType>
class SlotMap final {
public:
    /// Pre-allocates storage for expected entity count.
    void reserve(std::size_t capacity) {
        m_table.reserve(capacity);
        m_data.reserve(capacity);
    }

    /// Constructs a new element in-place and returns its generational handle. If the
    /// element's construction or any allocation throws, the map is left unchanged.
    template <typename... Args>
    [[nodiscard]] IdType emplace(Args&&... args) {
        m_table.reserve_one_more();
        m_data.emplace_back(std::forward<Args>(args)...);
        // Cannot throw: reserve_one_more() already made room.
        return m_table.allocate_dense();
    }

    /// Inserts an element by copy or move and returns its generational handle.
    [[nodiscard]] IdType insert(T value) {
        return emplace(std::move(value));
    }

    /// Removes the element referenced by id using O(1) swap-and-pop.
    /// Returns false if id is stale or invalid.
    bool erase(IdType id) noexcept {
        const auto result{m_table.erase(id)};
        if (!result.erased) {
            return false;
        }
        if (result.removed_dense != result.swapped_from_dense) {
            m_data[result.removed_dense] = std::move(m_data[result.swapped_from_dense]);
        }
        m_data.pop_back();
        return true;
    }

    [[nodiscard]] bool is_alive(IdType id) const noexcept { return m_table.is_alive(id); }

    /// Returns a non-owning pointer to the live element, or nullptr if stale/invalid.
    [[nodiscard]] T* try_get(IdType id) noexcept {
        const auto idx{m_table.dense_index(id)};
        if (!idx.has_value()) {
            return nullptr;
        }
        return &m_data[*idx];
    }

    /// Returns a const non-owning pointer to the live element, or nullptr if stale/invalid.
    [[nodiscard]] const T* try_get(IdType id) const noexcept {
        const auto idx{m_table.dense_index(id)};
        if (!idx.has_value()) {
            return nullptr;
        }
        return &m_data[*idx];
    }

    /// Returns a contiguous read-only view over dense values for cache-friendly iteration.
    [[nodiscard]] std::span<const T> values() const noexcept { return m_data; }

    /// Returns a contiguous mutable view over dense values for cache-friendly iteration.
    [[nodiscard]] std::span<T> values() noexcept { return m_data; }

    /// Returns the generational handle corresponding to a dense index in values().
    [[nodiscard]] IdType handle_at(std::size_t dense_idx) const noexcept {
        return m_table.handle_at_dense(dense_idx);
    }

    void clear() noexcept {
        m_table.clear();
        m_data.clear();
    }

    [[nodiscard]] std::size_t size() const noexcept { return m_data.size(); }
    [[nodiscard]] bool empty() const noexcept { return m_data.empty(); }

private:
    DenseSlotTable<IdType> m_table{};
    std::vector<T> m_data{};
};

} // namespace sim
