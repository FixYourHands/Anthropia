#include "sim_core/social/social_graph.hpp"

#include "sim_core/agents/person_storage.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace sim {

namespace {

[[nodiscard]] float link_salience(const SocialLink& link) noexcept {
    return std::abs(link.affection) + std::abs(link.trust) + link.fear + std::abs(link.respect);
}

/// Serial-number comparison so generation wrap-around still orders handles correctly.
[[nodiscard]] constexpr bool is_newer_generation(std::uint32_t candidate,
                                                 std::uint32_t current) noexcept {
    return static_cast<std::int32_t>(candidate - current) > 0;
}

} // namespace

void SocialGraph::ensure_person(PersonId id) {
    if (!id.is_valid()) {
        return;
    }
    if (id.index >= m_slots.size()) {
        m_slots.resize(static_cast<std::size_t>(id.index) + 1u);
    }
    PersonSlot& slot{m_slots[id.index]};
    if (slot.alive && slot.generation == id.generation) {
        return;
    }
    if (slot.generation != 0u && !is_newer_generation(id.generation, slot.generation)) {
        // Stale handle, or the same owner after remove_person(): never resurrect or wipe.
        return;
    }
    if (slot.alive) {
        // The previous owner was never removed; detach it so no link points at the new owner.
        detach_slot(slot, PersonId{id.index, slot.generation});
    }
    slot.generation = id.generation;
    slot.alive = true;
    slot.links.clear();
    slot.inbound.clear();
    slot.kinship = KinshipRecord{};
}

void SocialGraph::remove_person(PersonId id) noexcept {
    if (PersonSlot* slot{slot_mut(id)}; slot != nullptr) {
        detach_slot(*slot, id);
    }
}

void SocialGraph::detach_slot(PersonSlot& slot, PersonId owner) noexcept {
    const PersonId partner{slot.kinship.partner};
    if (PersonSlot* partner_slot{slot_mut(partner)}; partner_slot != nullptr) {
        if (partner_slot->kinship.partner == owner) {
            partner_slot->kinship.partner = PersonId{};
        }
    }

    // Drop every link that points at the owner, one-way links included.
    for (const PersonId source : slot.inbound) {
        if (PersonSlot* other{slot_mut(source)}; other != nullptr) {
            auto& other_links{other->links};
            other_links.erase(
                std::remove_if(other_links.begin(), other_links.end(),
                               [owner](const SocialLink& l) noexcept { return l.target == owner; }),
                other_links.end());
        }
    }
    for (const SocialLink& edge : slot.links) {
        drop_inbound(edge.target, owner);
    }

    // Keep the generation so a stale handle to this owner can never recreate the slot.
    slot.alive = false;
    slot.links.clear();
    slot.inbound.clear();
    slot.kinship = KinshipRecord{};
}

void SocialGraph::drop_inbound(PersonId target, PersonId source) noexcept {
    PersonSlot* slot{slot_mut(target)};
    if (slot == nullptr) {
        return;
    }
    auto& inbound{slot->inbound};
    for (std::size_t i{0u}; i < inbound.size(); ++i) {
        if (inbound[i] == source) {
            inbound[i] = inbound.back();
            inbound.pop_back();
            return;
        }
    }
}

void SocialGraph::clear() noexcept {
    m_slots.clear();
}

SocialGraph::PersonSlot* SocialGraph::slot_mut(PersonId id) noexcept {
    if (!id.is_valid() || id.index >= m_slots.size()) {
        return nullptr;
    }
    PersonSlot& slot{m_slots[id.index]};
    return (slot.alive && slot.generation == id.generation) ? &slot : nullptr;
}

const SocialGraph::PersonSlot* SocialGraph::slot_const(PersonId id) const noexcept {
    if (!id.is_valid() || id.index >= m_slots.size()) {
        return nullptr;
    }
    const PersonSlot& slot{m_slots[id.index]};
    return (slot.alive && slot.generation == id.generation) ? &slot : nullptr;
}

bool SocialGraph::is_kin_target(const KinshipRecord& kin, PersonId target) const noexcept {
    if (!target.is_valid()) {
        return false;
    }
    if (kin.partner == target || kin.parent_a == target || kin.parent_b == target) {
        return true;
    }
    for (const PersonId child : kin.children) {
        if (child == target) {
            return true;
        }
    }
    return false;
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
void SocialGraph::adjust_link(PersonId from, PersonId to, float d_affection, float d_trust,
                              float d_fear, float d_respect, std::uint64_t tick) {
    if (!from.is_valid() || !to.is_valid() || from == to) {
        return;
    }
    ensure_person(from);
    ensure_person(to);

    PersonSlot* slot{slot_mut(from)};
    PersonSlot* target_slot{slot_mut(to)};
    if (slot == nullptr || target_slot == nullptr) {
        return;
    }

    for (SocialLink& link : slot->links) {
        if (link.target == to) {
            link.affection = clamp_trait(link.affection + d_affection);
            link.trust = clamp_trait(link.trust + d_trust);
            link.fear = clamp_unit(link.fear + d_fear);
            link.respect = clamp_trait(link.respect + d_respect);
            link.last_interaction_tick = tick;
            return;
        }
    }

    if (slot->links.size() >= MAX_EDGES_PER_PERSON) {
        std::size_t evict_idx{slot->links.size()};
        float min_salience{1e9f};
        for (std::size_t i{0u}; i < slot->links.size(); ++i) {
            if (is_kin_target(slot->kinship, slot->links[i].target)) {
                continue;
            }
            const float sal{link_salience(slot->links[i])};
            if (sal < min_salience) {
                min_salience = sal;
                evict_idx = i;
            }
        }
        if (evict_idx >= slot->links.size()) {
            return;
        }
        drop_inbound(slot->links[evict_idx].target, from);
        slot->links[evict_idx] = slot->links.back();
        slot->links.pop_back();
    }

    slot->links.push_back(SocialLink{
        to,
        clamp_trait(d_affection),
        clamp_trait(d_trust),
        clamp_unit(d_fear),
        clamp_trait(d_respect),
        tick
    });
    target_slot->inbound.push_back(from);
}

void SocialGraph::adjust_mutual(PersonId a, PersonId b, float d_affection, float d_trust,
                                float d_fear, float d_respect, std::uint64_t tick) {
    adjust_link(a, b, d_affection, d_trust, d_fear, d_respect, tick);
    adjust_link(b, a, d_affection, d_trust, d_fear, d_respect, tick);
}

std::optional<SocialLink> SocialGraph::get_link(PersonId from, PersonId to) const noexcept {
    const PersonSlot* slot{slot_const(from)};
    if (slot == nullptr) {
        return std::nullopt;
    }
    for (const SocialLink& link : slot->links) {
        if (link.target == to) {
            return link;
        }
    }
    return std::nullopt;
}

std::span<const SocialLink> SocialGraph::links_for(PersonId id) const noexcept {
    const PersonSlot* slot{slot_const(id)};
    if (slot == nullptr) {
        return {};
    }
    return slot->links;
}

const KinshipRecord* SocialGraph::kinship(PersonId id) const noexcept {
    const PersonSlot* slot{slot_const(id)};
    return slot != nullptr ? &slot->kinship : nullptr;
}

void SocialGraph::register_birth(PersonId child, PersonId parent_a, PersonId parent_b,
                                 std::uint64_t tick) {
    if (!child.is_valid()) {
        return;
    }
    ensure_person(child);
    PersonSlot* child_slot{slot_mut(child)};
    if (child_slot != nullptr) {
        child_slot->kinship.parent_a = parent_a;
        child_slot->kinship.parent_b = parent_b;
    }

    auto wire_parent{[this, child, tick](PersonId parent) {
        if (!parent.is_valid()) {
            return;
        }
        ensure_person(parent);
        if (PersonSlot* p_slot{slot_mut(parent)}; p_slot != nullptr) {
            p_slot->kinship.children.push_back(child);
            p_slot->kinship.next_fertile_tick = tick + REPRODUCTION_COOLDOWN_TICKS;
        }
        adjust_link(parent, child, 0.70f, 0.55f, 0.0f, 0.15f, tick);
        adjust_link(child, parent, 0.70f, 0.65f, 0.0f, 0.45f, tick);
    }};

    wire_parent(parent_a);
    if (parent_b != parent_a) {
        wire_parent(parent_b);
    }
}

bool SocialGraph::form_partnership(PersonId a, PersonId b, std::uint64_t tick) {
    if (!a.is_valid() || !b.is_valid() || a == b) {
        return false;
    }
    ensure_person(a);
    ensure_person(b);

    PersonSlot* slot_a{slot_mut(a)};
    PersonSlot* slot_b{slot_mut(b)};
    if (slot_a == nullptr || slot_b == nullptr) {
        return false;
    }
    if (slot_a->kinship.partner.is_valid() || slot_b->kinship.partner.is_valid()) {
        return false;
    }

    slot_a->kinship.partner = b;
    slot_b->kinship.partner = a;
    slot_a->kinship.next_fertile_tick = tick + REPRODUCTION_COOLDOWN_TICKS;
    slot_b->kinship.next_fertile_tick = tick + REPRODUCTION_COOLDOWN_TICKS;
    adjust_mutual(a, b, 0.25f, 0.20f, 0.0f, 0.15f, tick);
    return true;
}

bool SocialGraph::are_close_kin(PersonId a, PersonId b) const noexcept {
    if (!a.is_valid() || !b.is_valid() || a == b) {
        return a == b;
    }
    const PersonSlot* sa{slot_const(a)};
    const PersonSlot* sb{slot_const(b)};
    if (sa == nullptr || sb == nullptr) {
        return false;
    }
    const KinshipRecord& ka{sa->kinship};
    const KinshipRecord& kb{sb->kinship};

    if (ka.parent_a == b || ka.parent_b == b || kb.parent_a == a || kb.parent_b == a) {
        return true;
    }
    if (ka.parent_a.is_valid() && (ka.parent_a == kb.parent_a || ka.parent_a == kb.parent_b)) {
        return true;
    }
    if (ka.parent_b.is_valid() && (ka.parent_b == kb.parent_a || ka.parent_b == kb.parent_b)) {
        return true;
    }
    return false;
}

bool SocialGraph::can_pair(const PersonStorage& people, PersonId a, PersonId b) const noexcept {
    if (a == b) {
        return false;
    }
    const auto idx_a{people.dense_index(a)};
    const auto idx_b{people.dense_index(b)};
    if (!idx_a.has_value() || !idx_b.has_value()) {
        return false;
    }
    // Defense in depth for audit P1-H: a corpse still awaiting the prune is never a partner.
    if (people.health()[*idx_a] <= 0.0f || people.health()[*idx_b] <= 0.0f) {
        return false;
    }
    if (people.sexes()[*idx_a] == people.sexes()[*idx_b]) {
        return false;
    }
    const float age_a{people.ages()[*idx_a]};
    const float age_b{people.ages()[*idx_b]};
    if (age_a < MIN_ADULT_AGE_YEARS || age_a > MAX_PAIR_AGE_YEARS ||
        age_b < MIN_ADULT_AGE_YEARS || age_b > MAX_PAIR_AGE_YEARS) {
        return false;
    }
    if (are_close_kin(a, b)) {
        return false;
    }

    const KinshipRecord* ka{kinship(a)};
    const KinshipRecord* kb{kinship(b)};
    if (ka != nullptr && ka->partner.is_valid() && people.is_alive(ka->partner)) {
        return false;
    }
    if (kb != nullptr && kb->partner.is_valid() && people.is_alive(kb->partner)) {
        return false;
    }

    const auto ab{get_link(a, b)};
    const auto ba{get_link(b, a)};
    if (!ab.has_value() || !ba.has_value()) {
        return false;
    }
    return ab->affection >= PAIR_AFFECTION_THRESHOLD && ba->affection >= PAIR_AFFECTION_THRESHOLD &&
           ab->trust >= PAIR_TRUST_THRESHOLD && ba->trust >= PAIR_TRUST_THRESHOLD;
}

bool SocialGraph::can_reproduce(const PersonStorage& people, PersonId a, PersonId b,
                                std::uint64_t tick) const noexcept {
    if (a == b) {
        return false;
    }
    const auto idx_a{people.dense_index(a)};
    const auto idx_b{people.dense_index(b)};
    if (!idx_a.has_value() || !idx_b.has_value()) {
        return false;
    }
    if (people.sexes()[*idx_a] == people.sexes()[*idx_b]) {
        return false;
    }

    const KinshipRecord* ka{kinship(a)};
    const KinshipRecord* kb{kinship(b)};
    if (ka == nullptr || kb == nullptr || ka->partner != b || kb->partner != a) {
        return false;
    }
    if (tick < ka->next_fertile_tick || tick < kb->next_fertile_tick) {
        return false;
    }

    const std::size_t fem_idx{people.sexes()[*idx_a] == BiologicalSex::Female ? *idx_a : *idx_b};
    const std::size_t mal_idx{fem_idx == *idx_a ? *idx_b : *idx_a};
    if (people.ages()[fem_idx] < MIN_ADULT_AGE_YEARS ||
        people.ages()[fem_idx] > MAX_FERTILE_AGE_YEARS ||
        people.ages()[mal_idx] < MIN_ADULT_AGE_YEARS) {
        return false;
    }

    auto fit{[&people](std::size_t i) noexcept -> bool {
        return people.health()[i] >= 0.55f && people.hunger()[i] < 0.65f &&
               people.thirst()[i] < 0.65f && people.fear()[i] < 0.30f;
    }};
    return fit(*idx_a) && fit(*idx_b);
}

float SocialGraph::average_respect_from(PersonId candidate,
                                        std::span<const PersonId> members) const noexcept {
    if (!candidate.is_valid() || members.empty()) {
        return 0.0f;
    }
    float total{0.0f};
    std::size_t voters{0u};
    for (const PersonId m : members) {
        if (m == candidate) {
            continue;
        }
        if (const auto link{get_link(m, candidate)}; link.has_value()) {
            total += link->respect;
        }
        ++voters;
    }
    return voters > 0u ? (total / static_cast<float>(voters)) : 0.0f;
}

} // namespace sim
