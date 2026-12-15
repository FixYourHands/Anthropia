#include <doctest/doctest.h>

#include "sim_core/core/sim_calendar.hpp"
#include "engine_test_support.hpp"
#include "sim_core/sim_engine.hpp"

#include <string>

TEST_CASE("SimCalendar starts at January 1, Year 1 (World Day 1) and rolls months/years") {
    const sim::CalendarDate start{sim::calendar_date_from_tick(0u, 0.25f)};
    CHECK(start.year == 1);
    CHECK(start.month == 1u);
    CHECK(start.day == 1u);
    CHECK(start.hour == 0u);
    CHECK(start.minute == 0u);
    CHECK(start.day_of_year == 1u);
    CHECK(start.world_day == 1u);

    std::string formatted{};
    sim::format_calendar_date(start, formatted);
    CHECK(formatted == "January 1, Year 1");

    // 96 ticks * 0.25h = 24 hours -> January 2, Year 1 (Day 2)
    const sim::CalendarDate day2{sim::calendar_date_from_tick(96u, 0.25f)};
    CHECK(day2.year == 1);
    CHECK(day2.month == 1u);
    CHECK(day2.day == 2u);
    CHECK(day2.world_day == 2u);

    // 31 full days -> February 1, Year 1 (Day 32)
    const sim::CalendarDate feb1{sim::calendar_date_from_hours(31.0 * 24.0)};
    CHECK(feb1.year == 1);
    CHECK(feb1.month == 2u);
    CHECK(feb1.day == 1u);
    CHECK(feb1.world_day == 32u);

    // 365 full days -> January 1, Year 2 (Day 366)
    const sim::CalendarDate yr2{sim::calendar_date_from_hours(365.0 * 24.0)};
    CHECK(yr2.year == 2);
    CHECK(yr2.month == 1u);
    CHECK(yr2.day == 1u);
    CHECK(yr2.day_of_year == 1u);
    CHECK(yr2.world_day == 366u);
}

TEST_CASE("PersonStorage and SimEngine record birth/entry ticks and NativeBorn flag") {
    sim::SimEngine engine{sim::SimConfig{901u, 64, 64, false, 0.25f}};
    for (std::int32_t y{0}; y < 64; ++y) {
        for (std::int32_t x{0}; x < 64; ++x) {
            (void)engine.world_mut().set_biome(sim::TileCoord{x, y}, sim::BiomeType::Forest);
        }
    }

    const sim::PersonId mom{engine.spawn_person(sim::PersonSpawnDesc{
        sim::TileCoord{20, 20}, sim::CognitiveType::INFJ, sim::BiologicalSex::Female, 24.0f, 0.0f})};
    const sim::PersonId dad{engine.spawn_person(sim::PersonSpawnDesc{
        sim::TileCoord{21, 20}, sim::CognitiveType::ISTJ, sim::BiologicalSex::Male, 25.0f, 0.0f})};

    CHECK(engine.people().entry_ticks()[*engine.people().dense_index(mom)] == 0u);
    CHECK_FALSE(sim::has_flag(engine.people().flags()[*engine.people().dense_index(mom)],
                              sim::PersonFlag::NativeBorn));

    engine.step(96u); // Advance 1 full day -> Day 2 (tick 96)
    sim_test::check_invariants(engine);

    const sim::PersonId child{engine.spawn_offspring(mom, dad, sim::TileCoord{20, 20})};
    const std::size_t child_idx{*engine.people().dense_index(child)};
    CHECK(engine.people().entry_ticks()[child_idx] == 96u);
    CHECK(sim::has_flag(engine.people().flags()[child_idx], sim::PersonFlag::NativeBorn));

    const sim::CalendarDate child_birth{
        sim::calendar_date_from_tick(engine.people().entry_ticks()[child_idx], engine.delta_hours())};
    CHECK(child_birth.world_day == 2u);
    CHECK(child_birth.month == 1u);
    CHECK(child_birth.day == 2u);
    CHECK(child_birth.year == 1);

    // Swap-and-pop despawn of mom preserves child's entry_tick and NativeBorn flag.
    CHECK(engine.despawn_person(mom));
    const std::size_t new_child_idx{*engine.people().dense_index(child)};
    CHECK(engine.people().entry_ticks()[new_child_idx] == 96u);
    CHECK(sim::has_flag(engine.people().flags()[new_child_idx], sim::PersonFlag::NativeBorn));
}
