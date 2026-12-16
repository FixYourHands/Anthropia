#include "sim_core/knowledge/knowledge_registry.hpp"

#include "sim_core/core/sim_types.hpp"

#include <algorithm>

namespace sim {

float KnowledgeMap::xp(KnowledgeDomain domain) const noexcept {
    for (const KnowledgeEntry& entry : m_entries) {
        if (entry.domain == domain) {
            return entry.xp;
        }
        if (static_cast<std::uint16_t>(entry.domain) > static_cast<std::uint16_t>(domain)) {
            break;
        }
    }
    return 0.0f;
}

void KnowledgeMap::set_xp(KnowledgeDomain domain, float value) {
    const float clamped{clamp_range(value, 0.0f, KNOWLEDGE_MAX_XP)};
    const std::uint16_t target_key{static_cast<std::uint16_t>(domain)};

    auto it{m_entries.begin()};
    while (it != m_entries.end() && static_cast<std::uint16_t>(it->domain) < target_key) {
        ++it;
    }

    if (it != m_entries.end() && it->domain == domain) {
        if (clamped <= 0.0f) {
            m_entries.erase(it);
        } else {
            it->xp = clamped;
        }
        return;
    }

    if (clamped > 0.0f) {
        m_entries.insert(it, KnowledgeEntry{domain, clamped});
    }
}

bool KnowledgeMap::add_xp(KnowledgeDomain domain, float delta_xp) {
    if (delta_xp <= 0.0f) {
        return false;
    }
    const float prev_xp{xp(domain)};
    const std::uint8_t prev_lv{mastery_level_from_xp(prev_xp)};
    const float next_xp{clamp_range(prev_xp + delta_xp, 0.0f, KNOWLEDGE_MAX_XP)};
    set_xp(domain, next_xp);
    return mastery_level_from_xp(next_xp) > prev_lv;
}

void KnowledgeMap::merge_max_from(const KnowledgeMap& other) {
    for (const KnowledgeEntry& entry : other.m_entries) {
        if (entry.xp > xp(entry.domain)) {
            set_xp(entry.domain, entry.xp);
        }
    }
}

KnowledgeRegistry::KnowledgeRegistry() {
    seed_default_dag();
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
void KnowledgeRegistry::seed_default_dag() {
    auto make_node{[](KnowledgeDomain id, std::string_view name, std::string_view branch,
                      bool starter, std::initializer_list<KnowledgePrerequisite> prereqs) {
        KnowledgeNodeDesc desc{};
        desc.id = id;
        desc.name = name;
        desc.branch = branch;
        desc.starter_basic_instinct = starter;
        std::size_t idx{0u};
        for (const KnowledgePrerequisite& p : prereqs) {
            if (idx >= KnowledgeNodeDesc::MAX_PREREQS) {
                break;
            }
            desc.prereqs[idx++] = p;
        }
        desc.prereq_count = static_cast<std::uint8_t>(idx);
        return desc;
    }};

    set_node(make_node(KnowledgeDomain::DangerAvoidance, "Danger Avoidance", "Survival", true, {}));
    set_node(make_node(KnowledgeDomain::WaterSeeking, "Water Seeking", "Survival", true, {}));
    set_node(make_node(KnowledgeDomain::Foraging, "Foraging & Flora", "Survival", true, {}));
    set_node(make_node(KnowledgeDomain::NaturalShelter, "Natural Shelter", "Survival", true, {}));
    set_node(make_node(KnowledgeDomain::BasicSignaling, "Basic Signaling", "Survival", true, {}));
    set_node(make_node(KnowledgeDomain::Firecraft, "Firecraft", "Manipulation", true, {}));
    set_node(make_node(KnowledgeDomain::Toolmaking, "Lithic Toolmaking", "Manipulation", true, {}));

    set_node(make_node(KnowledgeDomain::SpokenLanguage, "Spoken Language", "Humanities", false,
                       {{KnowledgeDomain::BasicSignaling, KNOWLEDGE_LV1_XP}}));
    set_node(make_node(KnowledgeDomain::Botany, "Botany & Plant Lore", "Biological", false,
                       {{KnowledgeDomain::Foraging, 18.0f}}));
    set_node(make_node(KnowledgeDomain::Agriculture, "Agriculture", "Biological", false,
                       {{KnowledgeDomain::Botany, 15.0f}}));
    set_node(make_node(KnowledgeDomain::Herbalism, "Herbalism & Poultices", "Medical", false,
                       {{KnowledgeDomain::Foraging, 15.0f}}));
    set_node(make_node(KnowledgeDomain::FirstAid, "First Aid & Trauma", "Medical", false,
                       {{KnowledgeDomain::DangerAvoidance, KNOWLEDGE_LV1_XP}}));
    set_node(make_node(KnowledgeDomain::HuntingCombat, "Hunting & Combat", "Military", false,
                       {{KnowledgeDomain::Toolmaking, 15.0f},
                        {KnowledgeDomain::DangerAvoidance, KNOWLEDGE_LV1_XP}}));
    set_node(make_node(KnowledgeDomain::PrimitiveConstruction, "Primitive Construction",
                       "Engineering", false,
                       {{KnowledgeDomain::Toolmaking, KNOWLEDGE_LV1_XP},
                        {KnowledgeDomain::NaturalShelter, KNOWLEDGE_LV1_XP}}));
    set_node(make_node(KnowledgeDomain::Pottery, "Pottery & Ceramics", "Engineering", false,
                       {{KnowledgeDomain::Firecraft, 18.0f}}));
    set_node(make_node(KnowledgeDomain::Storytelling, "Oral Storytelling", "Humanities", false,
                       {{KnowledgeDomain::SpokenLanguage, 15.0f}}));
    set_node(make_node(KnowledgeDomain::Teaching, "Pedagogy & Teaching", "Social", false,
                       {{KnowledgeDomain::SpokenLanguage, KNOWLEDGE_LV1_XP}}));
    set_node(make_node(KnowledgeDomain::Counting, "Counting & Tallying", "Mathematics", false,
                       {{KnowledgeDomain::SpokenLanguage, 18.0f}}));
    set_node(make_node(KnowledgeDomain::KinshipCustom, "Kinship & Custom", "Social", false,
                       {{KnowledgeDomain::SpokenLanguage, KNOWLEDGE_LV1_XP}}));
}

void KnowledgeRegistry::set_node(const KnowledgeNodeDesc& desc) {
    const std::size_t idx{to_index(desc.id)};
    if (idx < KNOWLEDGE_DOMAIN_COUNT) {
        m_nodes[idx] = desc;
    }
}

bool KnowledgeRegistry::validate_dag() const noexcept {
    enum class VisitState : std::uint8_t { Unvisited = 0, Visiting, Visited };
    std::array<VisitState, KNOWLEDGE_DOMAIN_COUNT> state{};

    auto dfs{[this, &state](auto& self, std::size_t idx) noexcept -> bool {
        if (idx >= KNOWLEDGE_DOMAIN_COUNT) {
            return false;
        }
        if (state[idx] == VisitState::Visiting) {
            return false; // Cycle detected.
        }
        if (state[idx] == VisitState::Visited) {
            return true;
        }
        state[idx] = VisitState::Visiting;
        const KnowledgeNodeDesc& desc{m_nodes[idx]};
        for (std::uint8_t p{0u}; p < desc.prereq_count; ++p) {
            if (!self(self, to_index(desc.prereqs[p].domain))) {
                return false;
            }
        }
        state[idx] = VisitState::Visited;
        return true;
    }};

    for (std::size_t i{0u}; i < KNOWLEDGE_DOMAIN_COUNT; ++i) {
        if (state[i] == VisitState::Unvisited && !dfs(dfs, i)) {
            return false;
        }
    }
    return true;
}

const KnowledgeNodeDesc& KnowledgeRegistry::node(KnowledgeDomain domain) const noexcept {
    const std::size_t idx{to_index(domain)};
    if (idx >= KNOWLEDGE_DOMAIN_COUNT) {
        return m_nodes[0];
    }
    return m_nodes[idx];
}

bool KnowledgeRegistry::can_learn(const KnowledgeMap& learner, KnowledgeDomain domain,
                                  const KnowledgeMap* mentor) const noexcept {
    const KnowledgeNodeDesc& desc{node(domain)};
    for (std::uint8_t p{0u}; p < desc.prereq_count; ++p) {
        const KnowledgePrerequisite& req{desc.prereqs[p]};
        const bool self_met{learner.xp(req.domain) >= req.min_xp};
        const bool mentor_met{mentor != nullptr && mentor->xp(req.domain) >= req.min_xp};
        if (!self_met && !mentor_met) {
            return false;
        }
    }
    return true;
}

void KnowledgeRegistry::apply_preset(KnowledgeMap& map, KnowledgePreset preset) const {
    map.clear();
    if (preset == KnowledgePreset::ZeroKnowledge) {
        return;
    }
    for (const KnowledgeNodeDesc& desc : m_nodes) {
        if (desc.starter_basic_instinct) {
            map.set_xp(desc.id, KNOWLEDGE_LV1_XP);
        }
    }
}

std::string_view KnowledgeRegistry::domain_name(KnowledgeDomain domain) const noexcept {
    return node(domain).name;
}

} // namespace sim
