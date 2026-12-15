#pragma once

#include "sim_core/core/sim_types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace sim {

class PersonStorage;

/// Directed relationship edge from one individual to another.
struct SocialLink {
    PersonId target{};
    float affection{0.0f};
    float trust{0.0f};
    float fear{0.0f};
    float respect{0.0f};
    std::uint64_t last_interaction_tick{0u};
};

/// Family and pair-bond metadata tracked per live PersonId slot.
struct KinshipRecord {
    PersonId parent_a{};
    PersonId parent_b{};
    PersonId partner{};
    std::vector<PersonId> children{};
    std::uint64_t next_fertile_tick{0u};
};

/// Sparse slot-indexed social graph storing directional relationships and kinship links.
class SocialGraph final {
public:
    static constexpr std::size_t MAX_EDGES_PER_PERSON{32u};
    static constexpr float PAIR_AFFECTION_THRESHOLD{0.30f};
    static constexpr float PAIR_TRUST_THRESHOLD{0.15f};
    static constexpr float MIN_ADULT_AGE_YEARS{18.0f};
    static constexpr float MAX_PAIR_AGE_YEARS{55.0f};
    static constexpr float MAX_FERTILE_AGE_YEARS{45.0f};
    static constexpr std::uint64_t REPRODUCTION_COOLDOWN_TICKS{480u};

    /// Ensures a live slot record exists for id. A handle newer than the slot's last owner
    /// recycles the slot (detaching the old owner first); a stale or removed handle is ignored.
    void ensure_person(PersonId id);

    /// Cleans up a despawned person's social slot: drops every link to and from them and
    /// unlinks a surviving partner. Later calls with the same handle are ignored.
    void remove_person(PersonId id) noexcept;

    /// Clears all social links and kinship records.
    void clear() noexcept;

    /// Adjusts directional link from -> to (clamping affection/trust/respect to [-1, 1], fear to [0, 1]).
    void adjust_link(PersonId from, PersonId to, float d_affection, float d_trust, float d_fear,
                     float d_respect, std::uint64_t tick);

    /// Adjusts mutual symmetric deltas on both directions (a -> b and b -> a).
    void adjust_mutual(PersonId a, PersonId b, float d_affection, float d_trust, float d_fear,
                       float d_respect, std::uint64_t tick);

    /// Returns the directed link from -> to if present.
    [[nodiscard]] std::optional<SocialLink> get_link(PersonId from, PersonId to) const noexcept;

    /// Returns all sparse outgoing links for id (empty span if stale/unregistered).
    [[nodiscard]] std::span<const SocialLink> links_for(PersonId id) const noexcept;

    /// Returns the KinshipRecord for id, or nullptr if stale/unregistered.
    [[nodiscard]] const KinshipRecord* kinship(PersonId id) const noexcept;

    /// Records parent/child kinship links when an offspring is born.
    void register_birth(PersonId child, PersonId parent_a, PersonId parent_b, std::uint64_t tick);

    /// Establishes a mutual partnership and boosts affection/trust.
    bool form_partnership(PersonId a, PersonId b, std::uint64_t tick);

    /// Returns true if a and b are parent/child or share a biological parent.
    [[nodiscard]] bool are_close_kin(PersonId a, PersonId b) const noexcept;

    /// Returns true if a and b are eligible and mutually bonded enough to pair.
    [[nodiscard]] bool can_pair(const PersonStorage& people, PersonId a, PersonId b) const noexcept;

    /// Returns true if partnered pair (a, b) satisfies age, health, need, and cooldown gates.
    [[nodiscard]] bool can_reproduce(const PersonStorage& people, PersonId a, PersonId b,
                                     std::uint64_t tick) const noexcept;

    /// Computes average respect received by candidate from the given member list.
    [[nodiscard]] float average_respect_from(PersonId candidate,
                                             std::span<const PersonId> members) const noexcept;

private:
    struct PersonSlot {
        std::uint32_t generation{0u};  ///< Generation of the last owner (0 = never used).
        bool alive{false};             ///< False once the owner is removed.
        std::vector<SocialLink> links{};
        std::vector<PersonId> inbound{};  ///< People holding an outgoing link to this owner.
        KinshipRecord kinship{};
    };

    [[nodiscard]] PersonSlot* slot_mut(PersonId id) noexcept;
    [[nodiscard]] const PersonSlot* slot_const(PersonId id) const noexcept;
    [[nodiscard]] bool is_kin_target(const KinshipRecord& kin, PersonId target) const noexcept;
    void detach_slot(PersonSlot& slot, PersonId owner) noexcept;
    void drop_inbound(PersonId target, PersonId source) noexcept;

    std::vector<PersonSlot> m_slots{};
};

} // namespace sim
