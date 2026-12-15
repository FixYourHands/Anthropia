#pragma once

#include "sim_core/core/sim_types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace sim {

/// Records where each person sits in its civic container's member list (Band members or
/// Settlement residents), keyed by PersonId slot index, so membership lookups and duplicate
/// checks are O(1) instead of a linear scan (audit P1-10).
///
/// A person belongs to at most one container of a storage. An entry counts only while
/// `members[pos] == person`, so entries left behind by erased containers or reused person slots
/// are never trusted. Removal keeps member order: state_hash and the order of float sums in
/// refresh_metrics both depend on it, so an erase shifts the later members down.
template <typename ContainerId>
class MembershipIndex final {
public:
    /// Returns person's position in owner's members if this index records it there.
    [[nodiscard]] std::optional<std::size_t> find(ContainerId owner,
                                                  std::span<const PersonId> members,
                                                  PersonId person) const noexcept {
        const Entry* e{entry(person)};
        if (e == nullptr || e->owner != owner || e->pos >= members.size() ||
            members[e->pos] != person) {
            return std::nullopt;
        }
        return std::size_t{e->pos};
    }

    /// Like find, but falls back to a linear scan when the index has no record. Only a person
    /// who outlived its index entry (a dead member whose slot was reused) takes the slow path.
    [[nodiscard]] std::optional<std::size_t> find_or_scan(ContainerId owner,
                                                          std::span<const PersonId> members,
                                                          PersonId person) noexcept {
        if (const auto pos{find(owner, members, person)}; pos.has_value()) {
            return pos;
        }
        for (std::size_t i{0u}; i < members.size(); ++i) {
            ++m_scan_steps;
            if (members[i] == person) {
                return i;
            }
        }
        return std::nullopt;
    }

    /// Returns the container this index last recorded person in (unchecked; verify with find).
    [[nodiscard]] ContainerId recorded_owner(PersonId person) const noexcept {
        const Entry* e{entry(person)};
        return e != nullptr ? e->owner : ContainerId{};
    }

    /// Appends person to owner's members and records its position.
    void append(ContainerId owner, std::vector<PersonId>& members, PersonId person) {
        if (person.index >= m_entries.size()) {
            m_entries.resize(static_cast<std::size_t>(person.index) + 1u);
        }
        members.push_back(person);
        m_entries[person.index] = Entry{owner, static_cast<std::uint32_t>(members.size() - 1u)};
    }

    /// Erases members[pos] and shifts every later member's recorded position down by one.
    void erase_at(ContainerId owner, std::vector<PersonId>& members, std::size_t pos) noexcept {
        if (pos >= members.size()) {
            return;
        }
        forget(owner, members[pos], pos);
        for (std::size_t r{pos + 1u}; r < members.size(); ++r) {
            move_record(owner, members[r], r, r - 1u);
            members[r - 1u] = members[r];
        }
        members.pop_back();
    }

    /// Removes every member matching pred in one order-preserving pass and re-records the
    /// survivors' positions. O(n) however many are removed.
    template <typename Pred>
    void erase_if(ContainerId owner, std::vector<PersonId>& members, Pred pred) {
        std::size_t write{0u};
        for (std::size_t read{0u}; read < members.size(); ++read) {
            const PersonId person{members[read]};
            if (pred(person)) {
                forget(owner, person, read);
                continue;
            }
            move_record(owner, person, read, write);
            members[write] = person;
            ++write;
        }
        members.resize(write);
    }

    /// Members visited by find_or_scan's linear fallback since construction (diagnostic).
    [[nodiscard]] std::uint64_t scan_steps() const noexcept { return m_scan_steps; }

    void clear() noexcept { m_entries.clear(); }

private:
    struct Entry {
        ContainerId owner{};
        std::uint32_t pos{0u};
    };

    [[nodiscard]] const Entry* entry(PersonId person) const noexcept {
        return person.index < m_entries.size() ? &m_entries[person.index] : nullptr;
    }

    /// The entry for person's slot belongs to the member at `pos` only if it records exactly
    /// {owner, pos}; anything else belongs to another live person sharing the slot index.
    [[nodiscard]] Entry* owned_entry(ContainerId owner, PersonId person,
                                     std::size_t pos) noexcept {
        if (person.index >= m_entries.size()) {
            return nullptr;
        }
        Entry& e{m_entries[person.index]};
        return (e.owner == owner && e.pos == pos) ? &e : nullptr;
    }

    void forget(ContainerId owner, PersonId person, std::size_t pos) noexcept {
        if (Entry* e{owned_entry(owner, person, pos)}; e != nullptr) {
            *e = Entry{};
        }
    }

    void move_record(ContainerId owner, PersonId person, std::size_t from,
                     std::size_t to) noexcept {
        if (Entry* e{owned_entry(owner, person, from)}; e != nullptr) {
            e->pos = static_cast<std::uint32_t>(to);
        }
    }

    std::vector<Entry> m_entries{};
    std::uint64_t m_scan_steps{0u};
};

} // namespace sim
