#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sim {

/// Category of cross-structure invariant broken in a SimEngine world.
enum class InvariantKind : std::uint8_t {
    PersonPositionOutOfBounds,
    WildlifePositionOutOfBounds,
    PersonGridMismatch,
    WildlifeGridMismatch,
    BandMembershipMismatch,
    SettlementResidencyMismatch,
    CivicExclusivity
};

[[nodiscard]] constexpr std::string_view to_string(InvariantKind kind) noexcept {
    switch (kind) {
    case InvariantKind::PersonPositionOutOfBounds:
        return "PersonPositionOutOfBounds";
    case InvariantKind::WildlifePositionOutOfBounds:
        return "WildlifePositionOutOfBounds";
    case InvariantKind::PersonGridMismatch:
        return "PersonGridMismatch";
    case InvariantKind::WildlifeGridMismatch:
        return "WildlifeGridMismatch";
    case InvariantKind::BandMembershipMismatch:
        return "BandMembershipMismatch";
    case InvariantKind::SettlementResidencyMismatch:
        return "SettlementResidencyMismatch";
    case InvariantKind::CivicExclusivity:
        return "CivicExclusivity";
    }
    return "Unknown";
}

/// One broken invariant: the slot index and generation of the entity it was found on.
struct InvariantViolation {
    InvariantKind kind{InvariantKind::PersonGridMismatch};
    std::uint32_t entity_index{0u};
    std::uint32_t entity_generation{0u};
};

/// Result of SimEngine::validate_invariants(). A value rather than an assert, so it also works
/// in Release builds, tests and sim_cli soak runs. Diagnostic only: never call it in hot loops.
struct InvariantReport {
    static constexpr std::size_t MAX_RECORDED{64u};

    std::vector<InvariantViolation> violations{};
    std::size_t total_violations{0u};

    [[nodiscard]] bool ok() const noexcept { return total_violations == 0u; }

    void add(InvariantKind kind, std::uint32_t entity_index, std::uint32_t entity_generation) {
        ++total_violations;
        if (violations.size() < MAX_RECORDED) {
            violations.push_back(InvariantViolation{kind, entity_index, entity_generation});
        }
    }

    [[nodiscard]] bool has(InvariantKind kind) const noexcept {
        for (const InvariantViolation& violation : violations) {
            if (violation.kind == kind) {
                return true;
            }
        }
        return false;
    }
};

/// Formats a report as one line per recorded violation, for test and CLI diagnostics.
[[nodiscard]] inline std::string describe(const InvariantReport& report) {
    std::string out{"invariant violations: "};
    out.append(std::to_string(report.total_violations));
    for (const InvariantViolation& violation : report.violations) {
        out.append("\n  ");
        out.append(to_string(violation.kind));
        out.append(" slot=");
        out.append(std::to_string(violation.entity_index));
        out.append(" gen=");
        out.append(std::to_string(violation.entity_generation));
    }
    if (report.total_violations > report.violations.size()) {
        out.append("\n  ...");
    }
    return out;
}

} // namespace sim
