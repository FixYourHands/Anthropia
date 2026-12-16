#pragma once

#include <cstdint>

namespace sim::client {

/// Semantic zoom tiers matching Anthropia's Micro / Meso / Macro visual hierarchy.
enum class SemanticZoomTier : std::uint8_t {
    Micro = 0,
    Meso,
    Macro
};

/// How much detail one person or animal gets on screen.
enum class EntityDetail : std::uint8_t {
    Marker = 0, ///< Flat dot or square (Macro).
    Silhouette, ///< Lightweight Meso silhouette.
    Sprite      ///< Full GBA/DS-style sprite (Micro, and close Meso).
};

/// Everything the client draws differently by zoom, decided in one place.
struct LodState {
    SemanticZoomTier tier{SemanticZoomTier::Micro};
    EntityDetail entity_detail{EntityDetail::Sprite};

    friend constexpr bool operator==(const LodState&, const LodState&) noexcept = default;
};

/// The single semantic-zoom policy (audit P2-Q). Its output depends on the camera zoom alone,
/// never on screen size, visible chunk count or population, so a fixed zoom shows the same
/// tier on every display and mid-pan. Each boundary has an enter and an exit threshold, so a
/// zoom resting between them keeps whatever tier it came from.
class LodPolicy final {
public:
    static constexpr float MICRO_ENTER_ZOOM{2.30f};
    static constexpr float MICRO_EXIT_ZOOM{2.10f};
    static constexpr float SPRITE_ENTER_ZOOM{0.85f};
    static constexpr float SPRITE_EXIT_ZOOM{0.78f};
    static constexpr float MESO_ENTER_ZOOM{0.55f};
    static constexpr float MESO_EXIT_ZOOM{0.50f};

    /// Starts in the tier a fresh camera at `zoom` would show, with no history.
    explicit constexpr LodPolicy(float zoom = 2.35f) noexcept : m_state{initial_state(zoom)} {}

    /// Moves to the tier for `zoom`, crossing a boundary only past its threshold for the
    /// direction of travel. Returns the new state.
    constexpr const LodState& update(float zoom) noexcept {
        m_state.tier = next_tier(m_state.tier, zoom);
        m_state.entity_detail = next_detail(m_state, zoom);
        return m_state;
    }

    [[nodiscard]] constexpr const LodState& state() const noexcept { return m_state; }

private:
    [[nodiscard]] static constexpr LodState initial_state(float zoom) noexcept {
        if (zoom >= MICRO_ENTER_ZOOM) {
            return LodState{SemanticZoomTier::Micro, EntityDetail::Sprite};
        }
        if (zoom < MESO_EXIT_ZOOM) {
            return LodState{SemanticZoomTier::Macro, EntityDetail::Marker};
        }
        return LodState{SemanticZoomTier::Meso, zoom >= SPRITE_ENTER_ZOOM
                                                    ? EntityDetail::Sprite
                                                    : EntityDetail::Silhouette};
    }

    [[nodiscard]] static constexpr SemanticZoomTier next_tier(SemanticZoomTier current,
                                                              float zoom) noexcept {
        switch (current) {
        case SemanticZoomTier::Micro:
            if (zoom >= MICRO_EXIT_ZOOM) {
                return SemanticZoomTier::Micro;
            }
            return zoom < MESO_EXIT_ZOOM ? SemanticZoomTier::Macro : SemanticZoomTier::Meso;
        case SemanticZoomTier::Meso:
            if (zoom >= MICRO_ENTER_ZOOM) {
                return SemanticZoomTier::Micro;
            }
            return zoom < MESO_EXIT_ZOOM ? SemanticZoomTier::Macro : SemanticZoomTier::Meso;
        case SemanticZoomTier::Macro:
            if (zoom >= MICRO_ENTER_ZOOM) {
                return SemanticZoomTier::Micro;
            }
            return zoom >= MESO_ENTER_ZOOM ? SemanticZoomTier::Meso : SemanticZoomTier::Macro;
        }
        return current;
    }

    [[nodiscard]] static constexpr EntityDetail next_detail(const LodState& state,
                                                            float zoom) noexcept {
        switch (state.tier) {
        case SemanticZoomTier::Micro:
            return EntityDetail::Sprite;
        case SemanticZoomTier::Macro:
            return EntityDetail::Marker;
        case SemanticZoomTier::Meso:
            break;
        }
        const bool was_sprite{state.entity_detail == EntityDetail::Sprite};
        const float threshold{was_sprite ? SPRITE_EXIT_ZOOM : SPRITE_ENTER_ZOOM};
        return zoom >= threshold ? EntityDetail::Sprite : EntityDetail::Silhouette;
    }

    LodState m_state;
};

} // namespace sim::client
