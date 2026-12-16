#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace sim::client {

/// Slot storage for backend GPU resources behind 32-bit handle ids (audit B25). An id packs a
/// slot index with that slot's generation, and releasing a slot bumps its generation, so a
/// stale id stops resolving instead of reaching whatever reuses the slot. Generations wrap
/// after GENERATION_LIMIT reuses of one slot. Id 0 is never issued: it stays "no handle".
template <typename Resource>
class BackendSlotPool final {
public:
    static constexpr std::uint32_t INDEX_BITS{20u};
    static constexpr std::uint32_t MAX_SLOTS{(1u << INDEX_BITS) - 1u};
    static constexpr std::uint32_t GENERATION_LIMIT{1u << (32u - INDEX_BITS)};

    /// Stores `resource` in a free slot and returns its id, or 0 when every slot is taken.
    [[nodiscard]] std::uint32_t insert(const Resource& resource) {
        std::size_t index{0u};
        while (index < m_slots.size() && m_slots[index].active) {
            ++index;
        }
        if (index == m_slots.size()) {
            if (m_slots.size() >= MAX_SLOTS) {
                return 0u;
            }
            m_slots.emplace_back();
        }
        Slot& slot{m_slots[index]};
        slot.resource = resource;
        slot.active = true;
        return pack(static_cast<std::uint32_t>(index), slot.generation);
    }

    /// The live resource `id` names, or nullptr for 0, a released id or a stale one.
    [[nodiscard]] Resource* find(std::uint32_t id) noexcept {
        Slot* slot{resolve(id)};
        return slot != nullptr ? &slot->resource : nullptr;
    }

    [[nodiscard]] const Resource* find(std::uint32_t id) const noexcept {
        const auto index{live_index(id)};
        return index.has_value() ? &m_slots[*index].resource : nullptr;
    }

    /// Frees the slot `id` names and returns its resource for the caller to unload. Stale or
    /// unknown ids return nullopt and change nothing.
    [[nodiscard]] std::optional<Resource> release(std::uint32_t id) noexcept {
        Slot* slot{resolve(id)};
        if (slot == nullptr) {
            return std::nullopt;
        }
        slot->active = false;
        slot->generation = (slot->generation + 1u) % GENERATION_LIMIT;
        return slot->resource;
    }

    /// Calls `unload(resource)` for every live slot and frees each; ids issued before stay
    /// stale afterwards.
    template <typename UnloadFn>
    void release_all(UnloadFn&& unload) {
        for (Slot& slot : m_slots) {
            if (slot.active) {
                unload(slot.resource);
                slot.active = false;
                slot.generation = (slot.generation + 1u) % GENERATION_LIMIT;
            }
        }
    }

    [[nodiscard]] std::size_t live_count() const noexcept {
        std::size_t count{0u};
        for (const Slot& slot : m_slots) {
            count += slot.active ? 1u : 0u;
        }
        return count;
    }

private:
    struct Slot {
        Resource resource{};
        std::uint32_t generation{0u};
        bool active{false};
    };

    [[nodiscard]] static constexpr std::uint32_t pack(std::uint32_t index,
                                                      std::uint32_t generation) noexcept {
        return (generation << INDEX_BITS) | (index + 1u);
    }

    [[nodiscard]] std::optional<std::size_t> live_index(std::uint32_t id) const noexcept {
        const std::uint32_t low{id & MAX_SLOTS};
        if (low == 0u) {
            return std::nullopt;
        }
        const std::size_t index{static_cast<std::size_t>(low - 1u)};
        if (index >= m_slots.size() || !m_slots[index].active ||
            m_slots[index].generation != (id >> INDEX_BITS)) {
            return std::nullopt;
        }
        return index;
    }

    [[nodiscard]] Slot* resolve(std::uint32_t id) noexcept {
        const auto index{live_index(id)};
        return index.has_value() ? &m_slots[*index] : nullptr;
    }

    std::vector<Slot> m_slots{};
};

} // namespace sim::client
