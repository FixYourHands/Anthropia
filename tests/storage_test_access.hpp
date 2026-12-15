#pragma once

#include "sim_core/core/engine_key.hpp"
#include "sim_core/sim_engine.hpp"

#include <random>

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
    /// A copy of the engine's PRNG, to check that something did not draw from it.
    [[nodiscard]] static std::mt19937_64 rng(const SimEngine& engine) { return engine.m_rng; }
};

} // namespace sim
