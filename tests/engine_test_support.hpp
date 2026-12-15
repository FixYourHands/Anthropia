#pragma once

#include <doctest/doctest.h>

#include "sim_core/sim_engine.hpp"

namespace sim_test {

/// Asserts that every SimEngine cross-structure invariant holds, printing the violations if not.
inline void check_invariants(const sim::SimEngine& engine) {
    const sim::InvariantReport report{engine.validate_invariants()};
    CHECK_MESSAGE(report.ok(), sim::describe(report));
}

} // namespace sim_test
