#include "sim_core/world/wildlife_storage.hpp"

#include <utility>

namespace sim {

namespace {

template <typename Vec>
void swap_and_pop_at(Vec& vec, std::size_t removed_idx, std::size_t last_idx) noexcept {
    if (removed_idx != last_idx) {
        vec[removed_idx] = std::move(vec[last_idx]);
    }
    vec.pop_back();
}

} // namespace

void WildlifeStorage::reserve(std::size_t capacity) {
    m_slots.reserve(capacity);
    m_ids.reserve(capacity);
    m_positions.reserve(capacity);
    m_kinds.reserve(capacity);
    m_health.reserve(capacity);
    m_hunger.reserve(capacity);
    m_aggression.reserve(capacity);
    m_attack_cooldowns.reserve(capacity);
    m_capacity.note_reserved(capacity);
}

WildlifeId WildlifeStorage::spawn(const WildlifeSpawnDesc& desc) {
    // Grow every column first so a failed allocation leaves them the same length (audit B24).
    if (!m_capacity.has_room_after(m_ids.size())) {
        reserve(ColumnCapacity::grown(m_ids.size()));
    }
    const WildlifeId id{m_slots.allocate_dense()};
    m_ids.push_back(id);
    m_positions.push_back(desc.position);
    m_kinds.push_back(desc.kind);
    m_health.push_back(clamp_unit(desc.health));
    m_hunger.push_back(0.0f);
    m_aggression.push_back(clamp_unit(desc.aggression));
    m_attack_cooldowns.push_back(0u);
    ++m_kind_counts[static_cast<std::size_t>(desc.kind)];
    return id;
}

bool WildlifeStorage::despawn(WildlifeId id) noexcept {
    const auto res{m_slots.erase(id)};
    if (!res.erased) {
        return false;
    }

    const std::size_t r{res.removed_dense};
    const std::size_t s{res.swapped_from_dense};
    --m_kind_counts[static_cast<std::size_t>(m_kinds[r])];
    swap_and_pop_at(m_ids, r, s);
    swap_and_pop_at(m_positions, r, s);
    swap_and_pop_at(m_kinds, r, s);
    swap_and_pop_at(m_health, r, s);
    swap_and_pop_at(m_hunger, r, s);
    swap_and_pop_at(m_aggression, r, s);
    swap_and_pop_at(m_attack_cooldowns, r, s);
    return true;
}

void WildlifeStorage::clear() noexcept {
    m_slots.clear();
    m_ids.clear();
    m_positions.clear();
    m_kinds.clear();
    m_health.clear();
    m_hunger.clear();
    m_aggression.clear();
    m_attack_cooldowns.clear();
    m_kind_counts = {};
}

void WildlifeStorage::advance_state(float delta_hours) noexcept {
    // Written as !(dt > 0) so a NaN delta is a no-op too, not a hunger reset (audit P4-D).
    if (!(delta_hours > 0.0f)) {
        return;
    }

    const std::size_t count{m_ids.size()};
    for (std::size_t i{0}; i < count; ++i) {
        m_hunger[i] = clamp_unit(m_hunger[i] + (HUNGER_PER_HOUR * delta_hours));
        if (m_attack_cooldowns[i] > 0u) {
            --m_attack_cooldowns[i];
        }
    }
}

bool WildlifeStorage::set_position(EngineKey /*key*/, WildlifeId id, TileCoord pos) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    m_positions[*idx] = pos;
    return true;
}

bool WildlifeStorage::apply_damage(WildlifeId id, float amount) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value() || amount <= 0.0f) {
        return false;
    }
    m_health[*idx] = clamp_unit(m_health[*idx] - amount);
    return true;
}

bool WildlifeStorage::set_attack_cooldown(WildlifeId id, std::uint16_t ticks) noexcept {
    const auto idx{dense_index(id)};
    if (!idx.has_value()) {
        return false;
    }
    m_attack_cooldowns[*idx] = ticks;
    return true;
}

} // namespace sim
