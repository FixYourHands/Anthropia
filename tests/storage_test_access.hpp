#pragma once

#include "sim_core/core/engine_key.hpp"
#include "sim_core/sim_engine.hpp"

namespace sim {

/// Test-only access to EngineKey and to SimEngine's storages. Production code has no way to
/// get either: tests use it to drive storages on their own and to corrupt engine state on
/// purpose when checking validate_invariants().
struct StorageTestAccess {
    [[nodiscard]] static EngineKey key() noexcept { return EngineKey{}; }

    [[nodiscard]] static PersonStorage& people(SimEngine& engine) noexcept {
        return engine.m_people;
    }
    [[nodiscard]] static WildlifeStorage& wildlife(SimEngine& engine) noexcept {
        return engine.m_wildlife;
    }
    [[nodiscard]] static BandStorage& bands(SimEngine& engine) noexcept {
        return engine.m_bands;
    }
    [[nodiscard]] static SettlementStorage& settlements(SimEngine& engine) noexcept {
        return engine.m_settlements;
    }
};

} // namespace sim
