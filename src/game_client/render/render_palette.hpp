#pragma once

#include "game_client/render/render_backend.hpp"
#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/world/world_grid.hpp"

#include <array>
#include <cstdint>

/// Colors shared by the world renderer and the minimap (audit B22a). One table per palette, so
/// the minimap and the terrain agree on what a biome looks like.
namespace sim::client {

[[nodiscard]] constexpr std::uint8_t clamp_channel(int val) noexcept {
    if (val < 0) {
        return 0u;
    }
    if (val > 255) {
        return 255u;
    }
    return static_cast<std::uint8_t>(val);
}

/// Adds `delta` to each RGB channel, clamped; alpha is kept.
[[nodiscard]] constexpr ColorRgba shade_color(ColorRgba base, int delta) noexcept {
    return ColorRgba{
        clamp_channel(static_cast<int>(base.r) + delta),
        clamp_channel(static_cast<int>(base.g) + delta),
        clamp_channel(static_cast<int>(base.b) + delta),
        base.a
    };
}

/// Linear blend from `a` (t = 0) to `b` (t = 1), t clamped to [0, 1]; alpha blends too.
[[nodiscard]] constexpr ColorRgba lerp_color(ColorRgba a, ColorRgba b, float t) noexcept {
    const float c{clamp_unit(t)};
    const auto mix{[c](std::uint8_t ca, std::uint8_t cb) -> std::uint8_t {
        const float fa{static_cast<float>(ca)};
        const float fb{static_cast<float>(cb)};
        return static_cast<std::uint8_t>(fa + ((fb - fa) * c));
    }};
    return ColorRgba{mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b), mix(a.a, b.a)};
}

[[nodiscard]] constexpr ColorRgba base_biome_color(BiomeType biome) noexcept {
    switch (biome) {
    case BiomeType::Ocean:
        return ColorRgba{38u, 86u, 144u, 255u};
    case BiomeType::River:
        return ColorRgba{64u, 142u, 198u, 255u};
    case BiomeType::Grassland:
        return ColorRgba{106u, 166u, 82u, 255u};
    case BiomeType::Forest:
        return ColorRgba{66u, 124u, 66u, 255u};
    case BiomeType::Savanna:
        return ColorRgba{168u, 160u, 84u, 255u};
    case BiomeType::Desert:
        return ColorRgba{208u, 180u, 118u, 255u};
    case BiomeType::Mountain:
        return ColorRgba{134u, 130u, 136u, 255u};
    case BiomeType::Tundra:
        return ColorRgba{192u, 206u, 212u, 255u};
    case BiomeType::Count:
        break;
    }
    return ColorRgba{120u, 120u, 120u, 255u};
}

[[nodiscard]] constexpr ColorRgba skirt_base_color(BiomeType biome) noexcept {
    switch (biome) {
    case BiomeType::Mountain:
        return ColorRgba{96u, 94u, 102u, 255u};
    case BiomeType::Desert:
        return ColorRgba{162u, 134u, 84u, 255u};
    case BiomeType::Tundra:
        return ColorRgba{136u, 148u, 158u, 255u};
    default:
        return ColorRgba{112u, 86u, 62u, 255u};
    }
}

[[nodiscard]] constexpr ColorRgba tunic_color_for_type(CognitiveType type) noexcept {
    switch (type) {
    case CognitiveType::INTJ:
    case CognitiveType::INTP:
    case CognitiveType::ENTJ:
    case CognitiveType::ENTP:
        return ColorRgba{84u, 116u, 192u, 255u};
    case CognitiveType::INFJ:
    case CognitiveType::INFP:
    case CognitiveType::ENFJ:
    case CognitiveType::ENFP:
        return ColorRgba{74u, 166u, 118u, 255u};
    case CognitiveType::ISTJ:
    case CognitiveType::ISFJ:
    case CognitiveType::ESTJ:
    case CognitiveType::ESFJ:
        return ColorRgba{182u, 136u, 74u, 255u};
    case CognitiveType::ISTP:
    case CognitiveType::ISFP:
    case CognitiveType::ESTP:
    case CognitiveType::ESFP:
        return ColorRgba{198u, 94u, 72u, 255u};
    case CognitiveType::Count:
        break;
    }
    return ColorRgba{150u, 150u, 150u, 255u};
}

[[nodiscard]] constexpr ColorRgba badge_color_for_action(ActionId action) noexcept {
    switch (action) {
    case ActionId::Drink:
        return ColorRgba{76u, 196u, 255u, 255u};
    case ActionId::Forage:
    case ActionId::Farm:
        return ColorRgba{110u, 224u, 96u, 255u};
    case ActionId::Hunt:
        return ColorRgba{236u, 156u, 64u, 255u};
    case ActionId::Flee:
        return ColorRgba{250u, 220u, 72u, 255u};
    case ActionId::Defend:
    case ActionId::Attack:
    case ActionId::ProtectDependant:
        return ColorRgba{235u, 78u, 78u, 255u};
    case ActionId::Rally:
    case ActionId::Socialize:
    case ActionId::ShareFood:
    case ActionId::Teach:
        return ColorRgba{196u, 128u, 240u, 255u};
    case ActionId::Rest:
    case ActionId::SeekShelter:
        return ColorRgba{160u, 176u, 210u, 255u};
    case ActionId::Experiment:
    case ActionId::Build:
    case ActionId::Craft:
    case ActionId::GatherMaterial:
    case ActionId::Migrate:
        return ColorRgba{220u, 200u, 140u, 255u};
    case ActionId::Count:
        break;
    }
    return ColorRgba{200u, 200u, 200u, 255u};
}

[[nodiscard]] constexpr ColorRgba color_for_mineral(ResourceKind mineral) noexcept {
    switch (mineral) {
    case ResourceKind::Flint:
        return ColorRgba{68u, 68u, 76u, 255u};
    case ResourceKind::Stone:
        return ColorRgba{164u, 166u, 172u, 255u};
    case ResourceKind::Clay:
        return ColorRgba{184u, 108u, 72u, 255u};
    case ResourceKind::Copper:
        return ColorRgba{216u, 124u, 62u, 255u};
    case ResourceKind::Tin:
        return ColorRgba{194u, 204u, 214u, 255u};
    case ResourceKind::Iron:
        return ColorRgba{118u, 130u, 148u, 255u};
    case ResourceKind::Coal:
        return ColorRgba{38u, 40u, 46u, 255u};
    case ResourceKind::Oil:
        return ColorRgba{28u, 24u, 36u, 255u};
    case ResourceKind::None:
    case ResourceKind::Count:
        break;
    }
    return ColorRgba{0u, 0u, 0u, 0u};
}

inline constexpr std::array<ColorRgba, 8> SETTLEMENT_PALETTE{{
    ColorRgba{236u, 194u, 72u, 255u},
    ColorRgba{74u, 206u, 194u, 255u},
    ColorRgba{224u, 108u, 88u, 255u},
    ColorRgba{132u, 212u, 96u, 255u},
    ColorRgba{126u, 168u, 242u, 255u},
    ColorRgba{216u, 134u, 224u, 255u},
    ColorRgba{244u, 152u, 66u, 255u},
    ColorRgba{188u, 214u, 128u, 255u}
}};

inline constexpr std::array<ColorRgba, 8> BAND_PALETTE{{
    ColorRgba{78u, 174u, 224u, 255u},
    ColorRgba{224u, 128u, 74u, 255u},
    ColorRgba{112u, 204u, 118u, 255u},
    ColorRgba{216u, 184u, 68u, 255u},
    ColorRgba{188u, 116u, 222u, 255u},
    ColorRgba{224u, 88u, 112u, 255u},
    ColorRgba{86u, 206u, 184u, 255u},
    ColorRgba{168u, 184u, 212u, 255u}
}};

[[nodiscard]] constexpr ColorRgba settlement_color(std::uint8_t color_idx) noexcept {
    return SETTLEMENT_PALETTE[color_idx % SETTLEMENT_PALETTE.size()];
}

[[nodiscard]] constexpr ColorRgba band_banner_color(std::uint8_t color_idx) noexcept {
    return BAND_PALETTE[color_idx % BAND_PALETTE.size()];
}

} // namespace sim::client
