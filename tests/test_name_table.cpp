#include <doctest/doctest.h>

#include "sim_core/core/rng_stream.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/social/name_table.hpp"

#include <string>

TEST_CASE("NameTable interns unique tokens and formats Mononym, TwoPart, and ThreePart") {
    sim::NameTable names{};

    CHECK(names.intern("") == sim::NameTable::EMPTY_TOKEN_ID);
    CHECK(names.resolve(sim::NameTable::EMPTY_TOKEN_ID).empty());

    const std::uint32_t id1{names.intern("Ironhaven")};
    const std::uint32_t id2{names.intern("Ironhaven")};
    CHECK(id1 != 0u);
    CHECK(id1 == id2);
    CHECK(names.resolve(id1) == "Ironhaven");

    std::string out{};
    const std::uint32_t given{names.intern("Kael")};
    const std::uint32_t mid{names.intern("River")};
    const std::uint32_t fam{names.intern("Stone")};
    const std::uint16_t epi{static_cast<std::uint16_t>(names.intern("the Bold"))};

    // Mononym
    names.format_name(sim::NameTokens{given, mid, fam, 0u, 0u, sim::NameTable::RULE_MONONYM}, out);
    CHECK(out == "Kael");

    // TwoPart GivenFirst + regnal numeral + epithet
    names.format_name(
        sim::NameTokens{given, 0u, fam, epi, 3u, sim::NameTable::RULE_TWO_PART_PATRILINEAL}, out);
    CHECK(out == "Kael III Stone the Bold");

    // TwoPart FamilyFirst
    names.format_name(
        sim::NameTokens{given, 0u, fam, 0u, 0u, sim::NameTable::RULE_TWO_PART_FAMILY_FIRST}, out);
    CHECK(out == "Stone Kael");

    // ThreePart
    names.format_name(sim::NameTokens{given, mid, fam, 0u, 0u, sim::NameTable::RULE_THREE_PART},
                      out);
    CHECK(out == "Kael River Stone");
}

TEST_CASE("NameTable offspring inheritance follows Patrilineal, Matrilineal, Patronymic, and Bilateral rules") {
    sim::NameTable names{};
    sim::RngStream rng{123u};

    const sim::NameTokens father{
        names.intern("Tor"), 0u, names.intern("Wolf"), 0u, 0u,
        sim::NameTable::RULE_TWO_PART_PATRILINEAL};
    const sim::NameTokens mother{
        names.intern("Mara"), 0u, names.intern("River"), 0u, 0u,
        sim::NameTable::RULE_TWO_PART_MATRILINEAL};

    const sim::NameTokens pat_child{names.inherit_offspring_names(
        father, sim::BiologicalSex::Male, 0.2f, mother, sim::BiologicalSex::Female, 0.8f,
        sim::BiologicalSex::Female, sim::NameTable::RULE_TWO_PART_PATRILINEAL, rng)};
    CHECK(names.resolve(pat_child.family_name_id) == "Wolf");

    const sim::NameTokens mat_child{names.inherit_offspring_names(
        father, sim::BiologicalSex::Male, 0.8f, mother, sim::BiologicalSex::Female, 0.2f,
        sim::BiologicalSex::Male, sim::NameTable::RULE_TWO_PART_MATRILINEAL, rng)};
    CHECK(names.resolve(mat_child.family_name_id) == "River");

    const sim::NameTokens patronym_girl{names.inherit_offspring_names(
        father, sim::BiologicalSex::Male, 0.5f, mother, sim::BiologicalSex::Female, 0.5f,
        sim::BiologicalSex::Female, sim::NameTable::RULE_TWO_PART_PATRONYMIC, rng)};
    CHECK(names.resolve(patronym_girl.family_name_id) == "Torsdottir");

    const sim::NameTokens patronym_boy{names.inherit_offspring_names(
        father, sim::BiologicalSex::Male, 0.5f, mother, sim::BiologicalSex::Female, 0.5f,
        sim::BiologicalSex::Male, sim::NameTable::RULE_TWO_PART_PATRONYMIC, rng)};
    CHECK(names.resolve(patronym_boy.family_name_id) == "Torson");

    const auto bilat_rule{names.register_rule(sim::NamingRule{
        sim::NameStructure::TwoPart, sim::NameOrder::GivenFirst,
        sim::FamilyNameSource::Bilateral, sim::MiddleNameSource::None})};
    REQUIRE(bilat_rule.has_value());
    const sim::NameTokens bilat_child{names.inherit_offspring_names(
        father, sim::BiologicalSex::Male, 0.5f, mother, sim::BiologicalSex::Female, 0.5f,
        sim::BiologicalSex::Male, *bilat_rule, rng)};
    CHECK(names.resolve(bilat_child.family_name_id) == "Wolf-River");
}

TEST_CASE("PersonStorage wires NameTokens deterministically across spawn and offspring") {
    sim::NameTable names_a{};
    sim::NameTable names_b{};
    sim::RngStream rng_a{555u};
    sim::RngStream rng_b{555u};

    sim::PersonStorage store_a{};
    sim::PersonStorage store_b{};

    const sim::PersonSpawnDesc mom_desc{
        sim::TileCoord{4, 4}, sim::CognitiveType::INFJ, sim::BiologicalSex::Female, 22.0f, 0.1f,
        sim::NameTable::RULE_TWO_PART_PATRILINEAL};
    const sim::PersonSpawnDesc dad_desc{
        sim::TileCoord{5, 4}, sim::CognitiveType::ESTJ, sim::BiologicalSex::Male, 24.0f, 0.1f,
        sim::NameTable::RULE_TWO_PART_PATRILINEAL};

    const sim::PersonId mom_a{store_a.spawn(mom_desc, rng_a, &names_a)};
    const sim::PersonId dad_a{store_a.spawn(dad_desc, rng_a, &names_a)};
    const sim::PersonId kid_a{store_a.spawn_offspring(mom_a, dad_a, sim::TileCoord{4, 4}, rng_a,
                                                      &names_a, 0.2f, 0.9f)};

    const sim::PersonId mom_b{store_b.spawn(mom_desc, rng_b, &names_b)};
    const sim::PersonId dad_b{store_b.spawn(dad_desc, rng_b, &names_b)};
    const sim::PersonId kid_b{store_b.spawn_offspring(mom_b, dad_b, sim::TileCoord{4, 4}, rng_b,
                                                      &names_b, 0.2f, 0.9f)};

    std::string str_a{};
    std::string str_b{};
    names_a.format_name(store_a.name_tokens(*store_a.dense_index(kid_a)), str_a);
    names_b.format_name(store_b.name_tokens(*store_b.dense_index(kid_b)), str_b);
    CHECK(str_a == str_b);
    CHECK(store_a.family_name_ids()[*store_a.dense_index(kid_a)] ==
          store_a.family_name_ids()[*store_a.dense_index(dad_a)]);
}

TEST_CASE("NameTable generates deterministic settlement names and Toponymic surnames") {
    sim::NameTable names_a{};
    sim::NameTable names_b{};
    sim::RngStream rng_a{707u};
    sim::RngStream rng_b{707u};

    const std::uint32_t fam{names_a.intern("Oak")};
    const std::uint32_t giv{names_a.intern("Kael")};
    (void)names_b.intern("Oak");
    (void)names_b.intern("Kael");

    const std::uint32_t place_a{
        names_a.generate_settlement_name(fam, giv, sim::BiomeType::Forest, true, rng_a)};
    const std::uint32_t place_b{
        names_b.generate_settlement_name(fam, giv, sim::BiomeType::Forest, true, rng_b)};
    CHECK(place_a != sim::NameTable::EMPTY_TOKEN_ID);
    CHECK(names_a.resolve(place_a) == names_b.resolve(place_b));

    const sim::NameTokens parent_a{
        giv, 0u, fam, 0u, 0u, sim::NameTable::RULE_TWO_PART_TOPONYMIC};
    const sim::NameTokens parent_b{
        names_a.intern("Mara"), 0u, fam, 0u, 0u, sim::NameTable::RULE_TWO_PART_TOPONYMIC};

    const sim::NameTokens child{names_a.inherit_offspring_names(
        parent_a, sim::BiologicalSex::Male, 0.5f, parent_b, sim::BiologicalSex::Female, 0.5f,
        sim::BiologicalSex::Female, sim::NameTable::RULE_TWO_PART_TOPONYMIC, rng_a, place_a)};

    std::string expected{"of "};
    expected.append(names_a.resolve(place_a));
    CHECK(names_a.resolve(child.family_name_id) == expected);
}

TEST_CASE("NameTable refuses naming rules past the 8-bit id range") {
    sim::NameTable names{};
    const sim::NamingRule rule{sim::NameStructure::TwoPart, sim::NameOrder::GivenFirst,
                               sim::FamilyNameSource::Bilateral, sim::MiddleNameSource::None};
    while (names.rule_count() < sim::NameTable::MAX_RULES) {
        const auto id{names.register_rule(rule)};
        REQUIRE(id.has_value());
        CHECK(static_cast<std::size_t>(*id) + 1u == names.rule_count());
    }

    // Rule 257 used to wrap around to id 0 and alias the Mononym rule.
    CHECK_FALSE(names.register_rule(rule).has_value());
    CHECK(names.rule_count() == sim::NameTable::MAX_RULES);
    CHECK(names.rule(sim::NameTable::RULE_MONONYM).structure == sim::NameStructure::Mononym);
}
