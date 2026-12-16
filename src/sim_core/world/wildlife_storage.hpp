#pragma once

#include "sim_core/core/column_capacity.hpp"
#include "sim_core/core/engine_key.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/core/slot_map.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace sim {

/// Broad ecological guild for Phase 1 wildlife entities.
enum class WildlifeKind : std::uint8_t {
    Prey = 0,
    Predator = 1
};

inline constexpr std::size_t WILDLIFE_KIND_COUNT{2u};

/// Parameters used to spawn a wildlife entity into WildlifeStorage.
struct WildlifeSpawnDesc {
    TileCoord position{0, 0};
    WildlifeKind kind{WildlifeKind::Prey};
    float health{1.0f};
    float aggression{0.6f};
};

/// Contiguous swap-and-pop SoA storage for wildlife (prey herds & predators).
class WildlifeStorage final {
public:
    static constexpr float HUNGER_PER_HOUR{0.025f};
    static constexpr std::uint16_t PREDATOR_ATTACK_COOLDOWN_TICKS{6u};

    void reserve(std::size_t capacity);

    [[nodiscard]] WildlifeId spawn(const WildlifeSpawnDesc& desc);
    bool despawn(WildlifeId id) noexcept;

    [[nodiscard]] bool is_alive(WildlifeId id) const noexcept { return m_slots.is_alive(id); }

    [[nodiscard]] std::optional<std::size_t> dense_index(WildlifeId id) const noexcept {
        return m_slots.dense_index(id);
    }

    [[nodiscard]] std::size_t size() const noexcept { return m_ids.size(); }
    [[nodiscard]] bool empty() const noexcept { return m_ids.empty(); }

    /// Live animals of one kind, kept up to date by spawn and despawn: O(1), no column scan.
    [[nodiscard]] std::size_t count(WildlifeKind kind) const noexcept {
        return m_kind_counts[static_cast<std::size_t>(kind)];
    }

    void clear() noexcept;

    /// Advances wildlife hunger and decrements attack cooldowns for every live animal. A zero,
    /// negative or NaN delta_hours changes nothing.
    void advance_state(float delta_hours) noexcept;

    /// Structural: SimEngine only, because WildlifeChunkGrid must follow the position.
    bool set_position(EngineKey key, WildlifeId id, TileCoord pos) noexcept;
    bool apply_damage(WildlifeId id, float amount) noexcept;
    bool set_attack_cooldown(WildlifeId id, std::uint16_t ticks) noexcept;

    [[nodiscard]] std::span<const WildlifeId> ids() const noexcept { return m_ids; }
    [[nodiscard]] std::span<const TileCoord> positions() const noexcept { return m_positions; }
    [[nodiscard]] std::span<const WildlifeKind> kinds() const noexcept { return m_kinds; }
    [[nodiscard]] std::span<const float> health() const noexcept { return m_health; }
    [[nodiscard]] std::span<const float> hunger() const noexcept { return m_hunger; }
    [[nodiscard]] std::span<const float> aggression() const noexcept { return m_aggression; }
    [[nodiscard]] std::span<const std::uint16_t> attack_cooldowns() const noexcept {
        return m_attack_cooldowns;
    }

private:
    DenseSlotTable<WildlifeId> m_slots{};
    ColumnCapacity m_capacity{};
    std::vector<WildlifeId> m_ids{};
    std::vector<TileCoord> m_positions{};
    std::vector<WildlifeKind> m_kinds{};
    std::vector<float> m_health{};
    std::vector<float> m_hunger{};
    std::vector<float> m_aggression{};
    std::vector<std::uint16_t> m_attack_cooldowns{};
    std::array<std::size_t, WILDLIFE_KIND_COUNT> m_kind_counts{}; // indexed by WildlifeKind
};

} // namespace sim
