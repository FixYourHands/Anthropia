#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace sim {

/// Knowledge domains spanning Root Tier 0 survival and early Phase 2 branches.
enum class KnowledgeDomain : std::uint16_t {
    // Root Tier 0: Basic Instincts starter nodes
    DangerAvoidance = 0,
    WaterSeeking,
    Foraging,
    NaturalShelter,
    BasicSignaling,
    Firecraft,
    Toolmaking,

    // Early unlockable / teachable DAG children
    SpokenLanguage,
    Botany,
    Agriculture,
    Herbalism,
    FirstAid,
    HuntingCombat,
    PrimitiveConstruction,
    Pottery,
    Storytelling,
    Teaching,
    Counting,
    KinshipCustom,

    Count
};

inline constexpr std::size_t KNOWLEDGE_DOMAIN_COUNT{static_cast<std::size_t>(KnowledgeDomain::Count)};

[[nodiscard]] constexpr std::size_t to_index(KnowledgeDomain domain) noexcept {
    return static_cast<std::size_t>(domain);
}

/// Starting knowledge preset controlling whether Root Tier 0 begins at Lv 1 or 0.0 XP.
enum class KnowledgePreset : std::uint8_t {
    BasicInstincts = 0,
    ZeroKnowledge
};

/// Single prerequisite edge `(domain, min_xp)` in the Knowledge DAG.
struct KnowledgePrerequisite {
    KnowledgeDomain domain{KnowledgeDomain::DangerAvoidance};
    float min_xp{0.0f};
};

/// Metadata describing one node in the Knowledge DAG.
struct KnowledgeNodeDesc {
    static constexpr std::size_t MAX_PREREQS{3u};

    KnowledgeDomain id{KnowledgeDomain::DangerAvoidance};
    std::string_view name{};
    std::string_view branch{};
    bool starter_basic_instinct{false};
    std::array<KnowledgePrerequisite, MAX_PREREQS> prereqs{};
    std::uint8_t prereq_count{0u};
};

/// Sparse entry inside a Person's KnowledgeMap (0 bytes for undiscovered domains).
struct KnowledgeEntry {
    KnowledgeDomain domain{KnowledgeDomain::DangerAvoidance};
    float xp{0.0f};
};

/// Mastery XP thresholds in [0.0f, 100.0f].
inline constexpr float KNOWLEDGE_MAX_XP{100.0f};
inline constexpr float KNOWLEDGE_LV1_XP{10.0f};
inline constexpr float KNOWLEDGE_LV2_XP{35.0f};
inline constexpr float KNOWLEDGE_LV3_XP{75.0f};

/// Computes discrete mastery level (0..3) from continuous XP in [0.0f, 100.0f].
[[nodiscard]] constexpr std::uint8_t mastery_level_from_xp(float xp) noexcept {
    if (xp >= KNOWLEDGE_LV3_XP) {
        return 3u;
    }
    if (xp >= KNOWLEDGE_LV2_XP) {
        return 2u;
    }
    if (xp >= KNOWLEDGE_LV1_XP) {
        return 1u;
    }
    return 0u;
}

/// Sparse per-person mastery XP storage sorted by KnowledgeDomain.
class KnowledgeMap final {
public:
    /// Returns current XP for domain in [0.0f, 100.0f], or 0.0f if undiscovered.
    [[nodiscard]] float xp(KnowledgeDomain domain) const noexcept;

    /// Returns discrete mastery level (0..3) for domain.
    [[nodiscard]] std::uint8_t level(KnowledgeDomain domain) const noexcept {
        return mastery_level_from_xp(xp(domain));
    }

    /// Sets exact XP for domain (clamped to [0.0f, 100.0f]); removes entry if <= 0.0f.
    void set_xp(KnowledgeDomain domain, float value);

    /// Adds delta_xp (if > 0) and returns true if a new mastery level threshold was crossed.
    bool add_xp(KnowledgeDomain domain, float delta_xp);

    /// Merges max(this, other) XP per domain (used for Tier 1 Band knowledge unions).
    void merge_max_from(const KnowledgeMap& other);

    /// Clears all discovered entries.
    void clear() noexcept { m_entries.clear(); }

    [[nodiscard]] std::span<const KnowledgeEntry> entries() const noexcept { return m_entries; }
    [[nodiscard]] std::size_t size() const noexcept { return m_entries.size(); }
    [[nodiscard]] bool empty() const noexcept { return m_entries.empty(); }

private:
    std::vector<KnowledgeEntry> m_entries{};
};

/// Registry owning the Knowledge prerequisite DAG, cycle validation, and starter presets.
class KnowledgeRegistry final {
public:
    KnowledgeRegistry();

    /// Registers or replaces a node descriptor (used by data loaders and cycle tests).
    void set_node(const KnowledgeNodeDesc& desc);

    /// Validates that the prerequisite graph is an acyclic DAG (returns false on any cycle).
    [[nodiscard]] bool validate_dag() const noexcept;

    /// Returns the descriptor for a given domain.
    [[nodiscard]] const KnowledgeNodeDesc& node(KnowledgeDomain domain) const noexcept;

    /// Returns all registered node descriptors.
    [[nodiscard]] std::span<const KnowledgeNodeDesc> nodes() const noexcept { return m_nodes; }

    /// Returns true if learner satisfies all prerequisites (personally or via optional mentor).
    [[nodiscard]] bool can_learn(const KnowledgeMap& learner, KnowledgeDomain domain,
                                 const KnowledgeMap* mentor = nullptr) const noexcept;

    /// Populates a KnowledgeMap according to the chosen starting preset.
    void apply_preset(KnowledgeMap& map, KnowledgePreset preset) const;

    /// Returns human-readable name for a KnowledgeDomain.
    [[nodiscard]] std::string_view domain_name(KnowledgeDomain domain) const noexcept;

private:
    void seed_default_dag();

    std::array<KnowledgeNodeDesc, KNOWLEDGE_DOMAIN_COUNT> m_nodes{};
};

} // namespace sim
