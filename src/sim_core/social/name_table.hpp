#pragma once

#include "sim_core/core/rng_stream.hpp"
#include "sim_core/core/sim_types.hpp"
#include "sim_core/world/world_grid.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace sim {

/// Cultural name structural composition.
enum class NameStructure : std::uint8_t {
    Mononym = 0,
    TwoPart,
    ThreePart
};

/// Cultural display order for given vs. family tokens.
enum class NameOrder : std::uint8_t {
    GivenFirst = 0,
    FamilyFirst
};

/// Rule governing how a child acquires a family/clan surname token.
enum class FamilyNameSource : std::uint8_t {
    None = 0,
    Patrilineal,
    Matrilineal,
    HigherStatusParent,
    Patronymic,
    Matronymic,
    Bilateral,
    Toponymic
};

/// Rule governing how a child acquires a middle name token.
enum class MiddleNameSource : std::uint8_t {
    None = 0,
    RandomPool,
    OtherParentClan,
    Patronymic
};

/// Compact POD cultural naming grammar rule.
struct NamingRule {
    NameStructure structure{NameStructure::TwoPart};
    NameOrder order{NameOrder::GivenFirst};
    FamilyNameSource family_source{FamilyNameSource::Patrilineal};
    MiddleNameSource middle_source{MiddleNameSource::None};
};

/// Zero-heap-string per-person name token tuple (16 bytes).
struct NameTokens {
    std::uint32_t given_name_id{0u};
    std::uint32_t middle_name_id{0u};
    std::uint32_t family_name_id{0u};
    std::uint16_t alias_or_epithet_id{0u};
    std::uint8_t regnal_numeral{0u};
    std::uint8_t naming_rule_id{0u};
};

static_assert(sizeof(NameTokens) == 16, "NameTokens must remain exactly 16 bytes.");

/// Central string interning pool and cultural naming rule registry.
/// Unique name tokens live once in contiguous storage; display names are formatted lazily.
class NameTable final {
public:
    static constexpr std::uint32_t EMPTY_TOKEN_ID{0u};
    /// Rule IDs are 8-bit, so at most 256 rules (built-ins included) can be registered.
    static constexpr std::size_t MAX_RULES{256u};
    static constexpr std::uint8_t RULE_MONONYM{0u};
    static constexpr std::uint8_t RULE_TWO_PART_PATRILINEAL{1u};
    static constexpr std::uint8_t RULE_TWO_PART_MATRILINEAL{2u};
    static constexpr std::uint8_t RULE_TWO_PART_FAMILY_FIRST{3u};
    static constexpr std::uint8_t RULE_TWO_PART_PATRONYMIC{4u};
    static constexpr std::uint8_t RULE_THREE_PART{5u};
    static constexpr std::uint8_t RULE_TWO_PART_TOPONYMIC{6u};

    NameTable();

    /// Interns a string token and returns its stable non-zero ID (0 if empty).
    [[nodiscard]] std::uint32_t intern(std::string_view text);

    /// Resolves an interned token ID back to a non-owning view ("" for 0 or out-of-range).
    [[nodiscard]] std::string_view resolve(std::uint32_t token_id) const noexcept;

    /// Registers a custom cultural NamingRule and returns its compact ID, or nullopt once
    /// MAX_RULES rules exist (an ID past 255 would wrap and alias an existing rule).
    [[nodiscard]] std::optional<std::uint8_t> register_rule(const NamingRule& rule);

    /// Returns the NamingRule for the given ID (falls back to RULE_MONONYM if out of range).
    [[nodiscard]] NamingRule rule(std::uint8_t rule_id) const noexcept;

    /// Generates an initial set of NameTokens for a founder/unparented individual.
    [[nodiscard]] NameTokens generate_person_names(BiologicalSex sex, std::uint8_t naming_rule_id,
                                                   RngStream& rng);

    /// Derives offspring NameTokens from two parents following household/cultural rules.
    [[nodiscard]] NameTokens inherit_offspring_names(
        const NameTokens& parent_a, BiologicalSex sex_a, float status_a,
        const NameTokens& parent_b, BiologicalSex sex_b, float status_b,
        BiologicalSex child_sex, std::uint8_t household_rule_id, RngStream& rng,
        std::uint32_t settlement_name_id = EMPTY_TOKEN_ID);

    /// Generates an interned Band name ID (e.g., "Stone Band") from a founder's roots.
    [[nodiscard]] std::uint32_t generate_band_name(std::uint32_t founder_family_id,
                                                   std::uint32_t founder_given_id,
                                                   RngStream& rng);

    /// Generates an interned Tier 2 Settlement name ID from geography, biome, and founder roots.
    [[nodiscard]] std::uint32_t generate_settlement_name(std::uint32_t founder_family_id,
                                                         std::uint32_t founder_given_id,
                                                         BiomeType biome, bool near_river,
                                                         RngStream& rng);

    /// Interns a toponymic surname (e.g., "of Riverford") from a Settlement name ID.
    [[nodiscard]] std::uint32_t make_toponymic_surname(std::uint32_t settlement_name_id);

    /// Formats a full display name lazily into out (reusing out's capacity).
    void format_name(const NameTokens& tokens, std::string& out) const;

    [[nodiscard]] std::size_t token_count() const noexcept { return m_tokens.size(); }
    [[nodiscard]] std::size_t rule_count() const noexcept { return m_rules.size(); }

private:
    struct StringHash {
        using is_transparent = void;

        [[nodiscard]] std::size_t operator()(std::string_view sv) const noexcept;
    };

    void seed_default_pools();
    [[nodiscard]] std::uint32_t pick_given_name(BiologicalSex sex, RngStream& rng) const;
    [[nodiscard]] std::uint32_t pick_family_root(RngStream& rng) const;
    [[nodiscard]] std::uint32_t make_patronymic(std::uint32_t parent_given_id,
                                                BiologicalSex child_sex);

    std::vector<std::string> m_tokens{};
    std::unordered_map<std::string, std::uint32_t, StringHash, std::equal_to<>> m_lookup{};
    std::vector<NamingRule> m_rules{};
    std::vector<std::uint32_t> m_female_given_ids{};
    std::vector<std::uint32_t> m_male_given_ids{};
    std::vector<std::uint32_t> m_family_root_ids{};
    std::vector<std::uint32_t> m_band_suffix_ids{};
    std::vector<std::uint32_t> m_settlement_suffix_ids{};
    std::string m_compound_scratch{};
};

} // namespace sim
