#include "sim_core/sim_engine.hpp"
#include "sim_core/sim_scenario.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>
#include <string_view>

namespace {

constexpr int EXIT_CHECK_FAILED{1};
constexpr int EXIT_BAD_ARGS{2};
constexpr std::uint64_t INVARIANT_CHECK_INTERVAL_TICKS{100u};
/// Largest world side --world accepts; the smallest is one chunk.
constexpr std::uint64_t MAX_WORLD_SIDE_TILES{16384u};

constexpr std::string_view USAGE{
    "usage: sim_cli [--seed N] [--ticks N] [--pop N] [--prey N] [--predators N]\n"
    "               [--preset basic|zero] [--world WIDTHxHEIGHT] [--wrap]\n"
    "               [--hash] [--expect-hash N] [--check-invariants]\n"
    "Every N is an unsigned decimal integer. Exit codes: 0 ok, 1 a check failed, 2 bad args.\n"};

struct CliOptions {
    sim::SimConfig config{};
    sim::SoakScenario scenario{};
    std::uint64_t ticks{1000u};
    bool print_hash{false};
    bool validate{false};
    std::optional<std::uint64_t> expected_hash{};
};

/// Parses a full decimal u64; rejects empty input, signs, trailing junk and overflow.
[[nodiscard]] std::optional<std::uint64_t> parse_u64(std::string_view text) {
    if (text.empty() || text.front() < '0' || text.front() > '9') {
        return std::nullopt;
    }
    const std::string owned{text};
    errno = 0;
    char* end{nullptr};
    const unsigned long long value{std::strtoull(owned.c_str(), &end, 10)};
    if (errno == ERANGE || end != owned.c_str() + owned.size()) {
        return std::nullopt;
    }
    return static_cast<std::uint64_t>(value);
}

[[nodiscard]] std::optional<std::int32_t> parse_world_side(std::string_view text) {
    const auto value{parse_u64(text)};
    if (!value.has_value() || *value < static_cast<std::uint64_t>(sim::ChunkGrid::CHUNK_SIZE) ||
        *value > MAX_WORLD_SIDE_TILES) {
        return std::nullopt;
    }
    return static_cast<std::int32_t>(*value);
}

/// Parses "WIDTHxHEIGHT" into config's world size.
[[nodiscard]] bool parse_world(std::string_view text, sim::SimConfig& config) {
    const std::size_t sep{text.find('x')};
    if (sep == std::string_view::npos) {
        return false;
    }
    const auto width{parse_world_side(text.substr(0u, sep))};
    const auto height{parse_world_side(text.substr(sep + 1u))};
    if (!width.has_value() || !height.has_value()) {
        return false;
    }
    config.world_width_tiles = *width;
    config.world_height_tiles = *height;
    return true;
}

[[nodiscard]] std::optional<sim::KnowledgePreset> parse_preset(std::string_view text) {
    if (text == "basic") {
        return sim::KnowledgePreset::BasicInstincts;
    }
    if (text == "zero") {
        return sim::KnowledgePreset::ZeroKnowledge;
    }
    return std::nullopt;
}

/// Applies one option that takes a value. Returns false if `flag` is unknown or `value` is
/// invalid for it.
[[nodiscard]] bool apply_valued(std::string_view flag, std::string_view value, CliOptions& opt) {
    if (flag == "--world") {
        return parse_world(value, opt.config);
    }
    if (flag == "--preset") {
        const auto preset{parse_preset(value)};
        opt.config.knowledge_preset = preset.value_or(opt.config.knowledge_preset);
        return preset.has_value();
    }
    const auto number{parse_u64(value)};
    if (!number.has_value()) {
        return false;
    }
    if (flag == "--seed") {
        opt.config.seed = *number;
    } else if (flag == "--ticks") {
        opt.ticks = *number;
    } else if (flag == "--pop") {
        opt.scenario.population = static_cast<std::size_t>(*number);
    } else if (flag == "--prey") {
        opt.scenario.prey = static_cast<std::size_t>(*number);
    } else if (flag == "--predators") {
        opt.scenario.predators = static_cast<std::size_t>(*number);
    } else if (flag == "--expect-hash") {
        opt.expected_hash = *number;
    } else {
        return false;
    }
    return true;
}

[[nodiscard]] bool apply_switch(std::string_view flag, CliOptions& opt) {
    if (flag == "--hash") {
        opt.print_hash = true;
    } else if (flag == "--check-invariants") {
        opt.validate = true;
    } else if (flag == "--wrap") {
        opt.config.wrap_x = true;
    } else {
        return false;
    }
    return true;
}

/// Parses argv. Prints the offending argument and returns nullopt on any error: an unknown
/// flag, a missing value or a value that does not parse.
[[nodiscard]] std::optional<CliOptions> parse_args(int argc, char** argv) {
    CliOptions opt{};
    for (int i{1}; i < argc; ++i) {
        const std::string_view flag{argv[i]};
        if (apply_switch(flag, opt)) {
            continue;
        }
        if ((i + 1) >= argc) {
            std::cerr << "sim_cli: unknown option or missing value: " << flag << '\n' << USAGE;
            return std::nullopt;
        }
        const std::string_view value{argv[++i]};
        if (!apply_valued(flag, value, opt)) {
            std::cerr << "sim_cli: bad argument: " << flag << ' ' << value << '\n' << USAGE;
            return std::nullopt;
        }
    }
    return opt;
}

[[nodiscard]] bool check_invariants(const sim::SimEngine& engine) {
    const sim::InvariantReport report{engine.validate_invariants()};
    if (report.ok()) {
        return true;
    }
    std::cerr << "sim_cli: tick " << engine.tick() << ": " << sim::describe(report) << '\n';
    return false;
}

/// Steps engine opt.ticks ticks, validating every INVARIANT_CHECK_INTERVAL_TICKS if asked.
[[nodiscard]] bool run(sim::SimEngine& engine, const CliOptions& opt) {
    if (opt.validate && !check_invariants(engine)) {
        return false;
    }
    // step(1) x N and step(N) are bitwise identical (tests/test_determinism.cpp), so stepping
    // in chunks to validate along the way does not change the trajectory.
    std::uint64_t remaining{opt.ticks};
    while (remaining > 0u) {
        const std::uint64_t chunk{
            opt.validate ? std::min(remaining, INVARIANT_CHECK_INTERVAL_TICKS) : remaining};
        engine.step(chunk);
        remaining -= chunk;
        if (opt.validate && !check_invariants(engine)) {
            return false;
        }
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    const std::optional<CliOptions> parsed{parse_args(argc, argv)};
    if (!parsed.has_value()) {
        return EXIT_BAD_ARGS;
    }
    const CliOptions& opt{*parsed};

    sim::SimEngine engine{opt.config};
    sim::populate_soak_scenario(engine, opt.scenario);
    if (!run(engine, opt)) {
        return EXIT_CHECK_FAILED;
    }

    std::cout << "sim_cli completed " << engine.tick() << " ticks (population="
              << engine.people().size() << ", wildlife=" << engine.wildlife().size()
              << ", bands=" << engine.bands().size()
              << ", settlements=" << engine.settlements().size()
              << ", chunk_occupants=" << engine.chunk_grid().total_occupants() << ")\n";

    const std::uint64_t hash{engine.state_hash()};
    if (opt.print_hash || opt.expected_hash.has_value()) {
        std::cout << "state_hash=" << hash << '\n';
    }
    if (opt.validate) {
        std::cout << "invariants=ok\n";
    }
    if (opt.expected_hash.has_value() && *opt.expected_hash != hash) {
        std::cerr << "sim_cli: state_hash mismatch: expected " << *opt.expected_hash << ", got "
                  << hash << '\n';
        return EXIT_CHECK_FAILED;
    }
    return 0;
}
