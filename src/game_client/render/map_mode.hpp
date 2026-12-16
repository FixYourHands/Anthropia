#pragma once

#include <cstdint>

namespace sim::client {

/// Available isometric world visualization overlays backed by live sim_core state.
enum class MapMode : std::uint8_t {
    Terrain = 0,
    Flora,
    Moisture,
    PopulationStress
};

/// Returns human-readable label for MapMode.
[[nodiscard]] constexpr const char* map_mode_name(MapMode mode) noexcept {
    switch (mode) {
    case MapMode::Terrain:
        return "Terrain";
    case MapMode::Flora:
        return "Flora & Food";
    case MapMode::Moisture:
        return "Moisture";
    case MapMode::PopulationStress:
        return "Pop & Stress";
    }
    return "Terrain";
}

} // namespace sim::client
