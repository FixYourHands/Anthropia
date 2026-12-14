#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/sim_engine.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    sim::SimConfig config{};
    std::uint64_t ticks{1000u};
    std::size_t initial_population{0u};
    std::size_t initial_prey{0u};
    std::size_t initial_predators{0u};

    for (int i{1}; i < argc; ++i) {
        const std::string_view arg{argv[i]};
        if (arg == "--ticks" && (i + 1) < argc) {
            ticks = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--pop" && (i + 1) < argc) {
            initial_population = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--prey" && (i + 1) < argc) {
            initial_prey = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--predators" && (i + 1) < argc) {
            initial_predators = std::strtoull(argv[++i], nullptr, 10);
        } else if (arg == "--seed" && (i + 1) < argc) {
            config.seed = std::strtoull(argv[++i], nullptr, 10);
        }
    }

    sim::SimEngine engine{config};
    if (initial_prey > 0u || initial_predators > 0u) {
        engine.populate_wildlife(initial_prey, initial_predators);
    }
    for (std::size_t p{0}; p < initial_population; ++p) {
        const std::int32_t coord_x{static_cast<std::int32_t>((p * 17u) % 256u)};
        const std::int32_t coord_y{static_cast<std::int32_t>((p * 31u) % 256u)};
        const sim::CognitiveType cog_type{
            static_cast<sim::CognitiveType>(p % sim::COGNITIVE_TYPE_COUNT)};
        (void)engine.spawn_person(sim::PersonSpawnDesc{
            sim::TileCoord{coord_x, coord_y},
            cog_type,
            (p % 2u == 0u) ? sim::BiologicalSex::Female : sim::BiologicalSex::Male,
            20.0f,
            sim::PersonStorage::DEFAULT_TRAIT_JITTER
        });
    }

    engine.step(ticks);

    std::cout << "sim_cli completed " << engine.tick() << " ticks (population="
              << engine.people().size() << ", wildlife=" << engine.wildlife().size()
              << ", bands=" << engine.bands().size()
              << ", settlements=" << engine.settlements().size()
              << ", chunk_occupants=" << engine.chunk_grid().total_occupants() << ")\n";
    return 0;
}
