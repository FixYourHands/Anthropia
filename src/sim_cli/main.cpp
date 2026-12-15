#include "sim_core/sim_engine.hpp"
#include "sim_core/sim_scenario.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string_view>

namespace {

constexpr int EXIT_CHECK_FAILED{1};
constexpr int EXIT_BAD_ARGS{2};
constexpr std::uint64_t INVARIANT_CHECK_INTERVAL_TICKS{100u};

/// Parses a full decimal u64; rejects empty input, signs, trailing junk and overflow.
[[nodiscard]] std::optional<std::uint64_t> parse_u64(const char* text) {
    if (text == nullptr || *text < '0' || *text > '9') {
        return std::nullopt;
    }
    errno = 0;
    char* end{nullptr};
    const unsigned long long value{std::strtoull(text, &end, 10)};
    if (errno == ERANGE || end == text || *end != '\0') {
        return std::nullopt;
    }
    return static_cast<std::uint64_t>(value);
}

[[nodiscard]] bool check_invariants(const sim::SimEngine& engine) {
    const sim::InvariantReport report{engine.validate_invariants()};
    if (report.ok()) {
        return true;
    }
    std::cerr << "sim_cli: tick " << engine.tick() << ": " << sim::describe(report) << '\n';
    return false;
}

} // namespace

int main(int argc, char** argv) {
    sim::SimConfig config{};
    std::uint64_t ticks{1000u};
    sim::SoakScenario scenario{};
    bool print_hash{false};
    bool validate{false};
    std::optional<std::uint64_t> expected_hash{};

    for (int i{1}; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        if (arg == "--ticks" && (i + 1) < argc) {
            ticks = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--pop" && (i + 1) < argc) {
            scenario.population = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--prey" && (i + 1) < argc) {
            scenario.prey = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--predators" && (i + 1) < argc) {
            scenario.predators = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--seed" && (i + 1) < argc) {
            config.seed = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--hash") {
            print_hash = true;
        } else if (arg == "--check-invariants") {
            validate = true;
        } else if (arg == "--expect-hash") {
            expected_hash = ((i + 1) < argc) ? parse_u64(argv[++i]) : std::nullopt;
            if (!expected_hash.has_value()) {
                std::cerr << "sim_cli: --expect-hash needs an unsigned decimal value\n";
                return EXIT_BAD_ARGS;
            }
        }
    }

    sim::SimEngine engine{config};
    sim::populate_soak_scenario(engine, scenario);

    if (validate && !check_invariants(engine)) {
        return EXIT_CHECK_FAILED;
    }
    // step(1) x N and step(N) are bitwise identical (tests/test_determinism.cpp), so stepping
    // in chunks to validate along the way does not change the trajectory.
    std::uint64_t remaining{ticks};
    while (remaining > 0u) {
        const std::uint64_t chunk{validate ? std::min(remaining, INVARIANT_CHECK_INTERVAL_TICKS)
                                           : remaining};
        engine.step(chunk);
        remaining -= chunk;
        if (validate && !check_invariants(engine)) {
            return EXIT_CHECK_FAILED;
        }
    }

    std::cout << "sim_cli completed " << engine.tick() << " ticks (population="
              << engine.people().size() << ", wildlife=" << engine.wildlife().size()
              << ", bands=" << engine.bands().size()
              << ", settlements=" << engine.settlements().size()
              << ", chunk_occupants=" << engine.chunk_grid().total_occupants() << ")\n";

    const std::uint64_t hash{engine.state_hash()};
    if (print_hash || expected_hash.has_value()) {
        std::cout << "state_hash=" << hash << '\n';
    }
    if (validate) {
        std::cout << "invariants=ok\n";
    }
    if (expected_hash.has_value() && *expected_hash != hash) {
        std::cerr << "sim_cli: state_hash mismatch: expected " << *expected_hash << ", got "
                  << hash << '\n';
        return EXIT_CHECK_FAILED;
    }
    return 0;
}
