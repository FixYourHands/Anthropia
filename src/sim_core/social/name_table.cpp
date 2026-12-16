#include "sim_core/social/name_table.hpp"

#include "sim_core/core/sim_random.hpp"

#include <array>
#include <cstdio>

namespace sim {

namespace {

constexpr std::array<std::string_view, 28> FEMALE_SEED_NAMES{{
    "Mara", "Sera", "Lyra", "Talia", "Nera", "Kira", "Freya", "Mira",
    "Elara", "Yara", "Bryn", "Sylva", "Asha", "Daria", "Rhea", "Vesper",
    "Kaelen", "Nadia", "Faye", "Edda", "Lina", "Cora", "Iona", "Zara",
    "Anja", "Tova", "Sana", "Vela"
}};

constexpr std::array<std::string_view, 28> MALE_SEED_NAMES{{
    "Kael", "Tor", "Bram", "Dorian", "Rowan", "Orin", "Cael", "Alden",
    "Soren", "Garrick", "Fen", "Eryk", "Talon", "Corin", "Merek", "Vance",
    "Dain", "Lorn", "Beren", "Hakon", "Ronan", "Joren", "Theron", "Kieran",
    "Aran", "Drav", "Tarek", "Voren"
}};

constexpr std::array<std::string_view, 28> FAMILY_ROOT_NAMES{{
    "Stone", "River", "Wolf", "Oak", "Ash", "Flint", "Sun", "Moss",
    "Ridge", "Hawk", "Brook", "Briar", "Cedar", "Frost", "Reed", "Crag",
    "Vale", "Spark", "Thorne", "Amber", "Lark", "Pine", "Slate", "Gale",
    "Birch", "Cinder", "Fen", "Oakhaven"
}};

constexpr std::array<std::string_view, 4> BAND_SUFFIXES{{
    "Band", "Clan", "Kin", "Hearth"
}};

constexpr std::array<std::string_view, 8> SETTLEMENT_SUFFIXES{{
    "ford", "stead", "haven", "vale", "hollow", "crossing", "hold", "field"
}};

constexpr std::array<std::string_view, 6> EPITHET_SEEDS{{
    "the Swift", "the Bold", "the Wise", "the Red", "Stonehand", "Pathfinder"
}};

void append_roman_numeral(std::uint8_t numeral, std::string& out) {
    if (numeral <= 1u) {
        return;
    }
    static constexpr std::array<std::string_view, 11> ROMAN{{
        "", "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X"
    }};
    out.push_back(' ');
    if (numeral < ROMAN.size()) {
        out.append(ROMAN[numeral]);
        return;
    }
    char buf[16]{};
    std::snprintf(buf, sizeof(buf), "%u", static_cast<unsigned>(numeral));
    out.append(buf);
}

} // namespace

std::size_t NameTable::StringHash::operator()(std::string_view sv) const noexcept {
    // FNV-1a 64-bit hash for transparent string_view lookups without allocations.
    std::size_t h{14695981039346656037ULL};
    for (const char ch : sv) {
        h ^= static_cast<std::size_t>(static_cast<unsigned char>(ch));
        h *= 1099511628211ULL;
    }
    return h;
}

NameTable::NameTable() {
    m_tokens.emplace_back("");
    m_rules.reserve(8u);
    m_rules.push_back(NamingRule{
        NameStructure::Mononym, NameOrder::GivenFirst, FamilyNameSource::None,
        MiddleNameSource::None});
    m_rules.push_back(NamingRule{
        NameStructure::TwoPart, NameOrder::GivenFirst, FamilyNameSource::Patrilineal,
        MiddleNameSource::None});
    m_rules.push_back(NamingRule{
        NameStructure::TwoPart, NameOrder::GivenFirst, FamilyNameSource::Matrilineal,
        MiddleNameSource::None});
    m_rules.push_back(NamingRule{
        NameStructure::TwoPart, NameOrder::FamilyFirst, FamilyNameSource::Patrilineal,
        MiddleNameSource::None});
    m_rules.push_back(NamingRule{
        NameStructure::TwoPart, NameOrder::GivenFirst, FamilyNameSource::Patronymic,
        MiddleNameSource::None});
    m_rules.push_back(NamingRule{
        NameStructure::ThreePart, NameOrder::GivenFirst, FamilyNameSource::Patrilineal,
        MiddleNameSource::OtherParentClan});
    m_rules.push_back(NamingRule{
        NameStructure::TwoPart, NameOrder::GivenFirst, FamilyNameSource::Toponymic,
        MiddleNameSource::None});

    seed_default_pools();
}

void NameTable::seed_default_pools() {
    m_female_given_ids.reserve(FEMALE_SEED_NAMES.size());
    for (const std::string_view s : FEMALE_SEED_NAMES) {
        m_female_given_ids.push_back(intern(s));
    }

    m_male_given_ids.reserve(MALE_SEED_NAMES.size());
    for (const std::string_view s : MALE_SEED_NAMES) {
        m_male_given_ids.push_back(intern(s));
    }

    m_family_root_ids.reserve(FAMILY_ROOT_NAMES.size());
    for (const std::string_view s : FAMILY_ROOT_NAMES) {
        m_family_root_ids.push_back(intern(s));
    }

    m_band_suffix_ids.reserve(BAND_SUFFIXES.size());
    for (const std::string_view s : BAND_SUFFIXES) {
        m_band_suffix_ids.push_back(intern(s));
    }

    m_settlement_suffix_ids.reserve(SETTLEMENT_SUFFIXES.size());
    for (const std::string_view s : SETTLEMENT_SUFFIXES) {
        m_settlement_suffix_ids.push_back(intern(s));
    }

    for (const std::string_view s : EPITHET_SEEDS) {
        (void)intern(s);
    }
}

std::uint32_t NameTable::intern(std::string_view text) {
    if (text.empty()) {
        return EMPTY_TOKEN_ID;
    }
    if (const auto it{m_lookup.find(text)}; it != m_lookup.end()) {
        return it->second;
    }
    const std::uint32_t new_id{static_cast<std::uint32_t>(m_tokens.size())};
    m_tokens.emplace_back(text);
    m_lookup.emplace(m_tokens.back(), new_id);
    return new_id;
}

std::string_view NameTable::resolve(std::uint32_t token_id) const noexcept {
    if (token_id == EMPTY_TOKEN_ID || token_id >= m_tokens.size()) {
        return {};
    }
    return m_tokens[token_id];
}

std::optional<std::uint8_t> NameTable::register_rule(const NamingRule& rule) {
    if (m_rules.size() >= MAX_RULES) {
        return std::nullopt;
    }
    const std::uint8_t id{static_cast<std::uint8_t>(m_rules.size())};
    m_rules.push_back(rule);
    return id;
}

NamingRule NameTable::rule(std::uint8_t rule_id) const noexcept {
    if (rule_id >= m_rules.size()) {
        return m_rules[RULE_MONONYM];
    }
    return m_rules[rule_id];
}

std::uint32_t NameTable::pick_given_name(BiologicalSex sex, RngStream& rng) const {
    const auto& pool{sex == BiologicalSex::Female ? m_female_given_ids : m_male_given_ids};
    return pool[uniform_below(rng, static_cast<std::uint32_t>(pool.size()))];
}

std::uint32_t NameTable::pick_family_root(RngStream& rng) const {
    return m_family_root_ids[uniform_below(
        rng, static_cast<std::uint32_t>(m_family_root_ids.size()))];
}

std::uint32_t NameTable::make_patronymic(std::uint32_t parent_given_id, BiologicalSex child_sex) {
    const std::string_view root{resolve(parent_given_id)};
    if (root.empty()) {
        return EMPTY_TOKEN_ID;
    }
    m_compound_scratch.assign(root);
    m_compound_scratch.append(child_sex == BiologicalSex::Female ? "sdottir" : "son");
    return intern(m_compound_scratch);
}

NameTokens NameTable::generate_person_names(BiologicalSex sex, std::uint8_t naming_rule_id,
                                            RngStream& rng) {
    const std::uint8_t clamped_rule{
        naming_rule_id < m_rules.size() ? naming_rule_id : RULE_MONONYM};
    const NamingRule active_rule{m_rules[clamped_rule]};

    NameTokens tokens{};
    tokens.naming_rule_id = clamped_rule;
    tokens.given_name_id = pick_given_name(sex, rng);

    if (active_rule.structure == NameStructure::TwoPart ||
        active_rule.structure == NameStructure::ThreePart) {
        tokens.family_name_id = pick_family_root(rng);
    }

    if (active_rule.structure == NameStructure::ThreePart &&
        active_rule.middle_source != MiddleNameSource::None) {
        tokens.middle_name_id = pick_family_root(rng);
        if (tokens.middle_name_id == tokens.family_name_id && m_family_root_ids.size() > 1u) {
            tokens.middle_name_id = pick_given_name(sex, rng);
        }
    }

    return tokens;
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
NameTokens NameTable::inherit_offspring_names(
    const NameTokens& parent_a, BiologicalSex sex_a, float status_a, const NameTokens& parent_b,
    BiologicalSex sex_b, float status_b, BiologicalSex child_sex, std::uint8_t household_rule_id,
    RngStream& rng, std::uint32_t settlement_name_id) {
    const std::uint8_t clamped_rule{
        household_rule_id < m_rules.size() ? household_rule_id : RULE_MONONYM};
    const NamingRule active_rule{m_rules[clamped_rule]};

    NameTokens child{};
    child.naming_rule_id = clamped_rule;
    child.given_name_id = pick_given_name(child_sex, rng);
    // Avoid immediate duplicate given name with either parent when pool permits.
    if (child.given_name_id == parent_a.given_name_id ||
        child.given_name_id == parent_b.given_name_id) {
        child.given_name_id = pick_given_name(child_sex, rng);
    }

    if (active_rule.structure == NameStructure::Mononym) {
        return child;
    }

    const NameTokens* father{
        sex_a == BiologicalSex::Male ? &parent_a
                                     : (sex_b == BiologicalSex::Male ? &parent_b : &parent_a)};
    const NameTokens* mother{sex_a == BiologicalSex::Female ? &parent_a : &parent_b};

    const auto fallback_family{[this, &rng](std::uint32_t candidate,
                                            std::uint32_t alt) -> std::uint32_t {
        if (candidate != EMPTY_TOKEN_ID) {
            return candidate;
        }
        if (alt != EMPTY_TOKEN_ID) {
            return alt;
        }
        return pick_family_root(rng);
    }};

    switch (active_rule.family_source) {
    case FamilyNameSource::None:
        child.family_name_id = EMPTY_TOKEN_ID;
        break;
    case FamilyNameSource::Patrilineal:
        child.family_name_id = fallback_family(father->family_name_id, mother->family_name_id);
        break;
    case FamilyNameSource::Matrilineal:
        child.family_name_id = fallback_family(mother->family_name_id, father->family_name_id);
        break;
    case FamilyNameSource::HigherStatusParent:
        if (status_a >= status_b) {
            child.family_name_id =
                fallback_family(parent_a.family_name_id, parent_b.family_name_id);
        } else {
            child.family_name_id =
                fallback_family(parent_b.family_name_id, parent_a.family_name_id);
        }
        break;
    case FamilyNameSource::Patronymic:
        child.family_name_id = make_patronymic(father->given_name_id, child_sex);
        break;
    case FamilyNameSource::Matronymic:
        child.family_name_id = make_patronymic(mother->given_name_id, child_sex);
        break;
    case FamilyNameSource::Bilateral: {
        const std::uint32_t fam_a{fallback_family(father->family_name_id, mother->family_name_id)};
        const std::uint32_t fam_b{fallback_family(mother->family_name_id, father->family_name_id)};
        if (fam_a == fam_b) {
            child.family_name_id = fam_a;
        } else {
            m_compound_scratch.assign(resolve(fam_a));
            m_compound_scratch.push_back('-');
            m_compound_scratch.append(resolve(fam_b));
            child.family_name_id = intern(m_compound_scratch);
        }
        break;
    }
    case FamilyNameSource::Toponymic:
        if (settlement_name_id != EMPTY_TOKEN_ID) {
            child.family_name_id = make_toponymic_surname(settlement_name_id);
        } else {
            child.family_name_id = fallback_family(father->family_name_id, mother->family_name_id);
        }
        break;
    }

    if (active_rule.structure == NameStructure::ThreePart) {
        switch (active_rule.middle_source) {
        case MiddleNameSource::None:
            child.middle_name_id = EMPTY_TOKEN_ID;
            break;
        case MiddleNameSource::RandomPool:
            child.middle_name_id = pick_given_name(child_sex, rng);
            break;
        case MiddleNameSource::OtherParentClan: {
            const std::uint32_t other_clan{
                child.family_name_id == father->family_name_id ? mother->family_name_id
                                                               : father->family_name_id};
            child.middle_name_id = other_clan != EMPTY_TOKEN_ID ? other_clan : pick_family_root(rng);
            break;
        }
        case MiddleNameSource::Patronymic:
            child.middle_name_id = make_patronymic(father->given_name_id, child_sex);
            break;
        }
    }

    return child;
}

std::uint32_t NameTable::generate_band_name(std::uint32_t founder_family_id,
                                            std::uint32_t founder_given_id,
                                            RngStream& rng) {
    std::string_view root{resolve(founder_family_id)};
    if (root.empty()) {
        root = resolve(founder_given_id);
    }
    if (root.empty()) {
        root = resolve(pick_family_root(rng));
    }

    const std::string_view suffix{resolve(m_band_suffix_ids[uniform_below(
        rng, static_cast<std::uint32_t>(m_band_suffix_ids.size()))])};

    m_compound_scratch.assign(root);
    m_compound_scratch.push_back(' ');
    m_compound_scratch.append(suffix);
    return intern(m_compound_scratch);
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
std::uint32_t NameTable::generate_settlement_name(std::uint32_t founder_family_id,
                                                  std::uint32_t founder_given_id, BiomeType biome,
                                                  bool near_river, RngStream& rng) {
    std::string_view root{};
    if (near_river) {
        root = "River";
    } else {
        switch (biome) {
        case BiomeType::Forest:
            root = "Oak";
            break;
        case BiomeType::Grassland:
            root = "Meadow";
            break;
        case BiomeType::Savanna:
            root = "Sun";
            break;
        case BiomeType::Tundra:
            root = "Frost";
            break;
        case BiomeType::Mountain:
            root = "Crag";
            break;
        case BiomeType::Desert:
            root = "Amber";
            break;
        case BiomeType::River:
            root = "Brook";
            break;
        case BiomeType::Ocean:
        case BiomeType::Count:
            root = "Haven";
            break;
        }
    }

    // Mix founder clan/given roots ~40% of the time for lineage-flavored place names.
    if (uniform_below(rng, 10u) < 4u) {
        const std::string_view fam_root{resolve(founder_family_id)};
        const std::string_view given_root{resolve(founder_given_id)};
        if (!fam_root.empty()) {
            root = fam_root;
        } else if (!given_root.empty()) {
            root = given_root;
        }
    }

    const std::string_view suffix{resolve(m_settlement_suffix_ids[uniform_below(
        rng, static_cast<std::uint32_t>(m_settlement_suffix_ids.size()))])};

    m_compound_scratch.assign(root);
    m_compound_scratch.append(suffix);
    return intern(m_compound_scratch);
}

std::uint32_t NameTable::make_toponymic_surname(std::uint32_t settlement_name_id) {
    const std::string_view place{resolve(settlement_name_id)};
    if (place.empty()) {
        return EMPTY_TOKEN_ID;
    }
    m_compound_scratch.assign("of ");
    m_compound_scratch.append(place);
    return intern(m_compound_scratch);
}

void NameTable::format_name(const NameTokens& tokens, std::string& out) const {
    out.clear();

    const NamingRule active_rule{rule(tokens.naming_rule_id)};
    const std::string_view given{resolve(tokens.given_name_id)};
    const std::string_view middle{resolve(tokens.middle_name_id)};
    const std::string_view family{resolve(tokens.family_name_id)};
    const std::string_view epithet{resolve(tokens.alias_or_epithet_id)};

    auto append_part{[&out](std::string_view part) {
        if (part.empty()) {
            return;
        }
        if (!out.empty()) {
            out.push_back(' ');
        }
        out.append(part);
    }};

    if (active_rule.structure == NameStructure::Mononym) {
        append_part(given);
        append_roman_numeral(tokens.regnal_numeral, out);
    } else if (active_rule.order == NameOrder::FamilyFirst) {
        append_part(family);
        if (active_rule.structure == NameStructure::ThreePart) {
            append_part(middle);
        }
        append_part(given);
        append_roman_numeral(tokens.regnal_numeral, out);
    } else {
        append_part(given);
        append_roman_numeral(tokens.regnal_numeral, out);
        if (active_rule.structure == NameStructure::ThreePart) {
            append_part(middle);
        }
        append_part(family);
    }

    if (!epithet.empty()) {
        append_part(epithet);
    }

    if (out.empty()) {
        out.assign("Unnamed");
    }
}

} // namespace sim
