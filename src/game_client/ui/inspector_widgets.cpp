#include "game_client/ui/inspector_widgets.hpp"

#include "game_client/ui/ui_theme.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/agents/utility_ai_tables.hpp"
#include "sim_core/knowledge/knowledge_registry.hpp"
#include "sim_core/sim_engine.hpp"
#include "sim_core/social/name_table.hpp"
#include "sim_core/social/settlement_storage.hpp"
#include "sim_core/world/world_grid.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>

namespace sim::client {

namespace {

[[nodiscard]] const char* resource_kind_name(ResourceKind kind) noexcept {
    switch (kind) {
    case ResourceKind::None:
        return "None";
    case ResourceKind::Flint:
        return "Flint";
    case ResourceKind::Stone:
        return "Stone";
    case ResourceKind::Clay:
        return "Clay";
    case ResourceKind::Copper:
        return "Copper";
    case ResourceKind::Tin:
        return "Tin";
    case ResourceKind::Iron:
        return "Iron";
    case ResourceKind::Coal:
        return "Coal";
    case ResourceKind::Oil:
        return "Oil";
    case ResourceKind::Count:
        break;
    }
    return "Unknown";
}

/// One draw_person_list row for a living person. Returns true when its button was clicked.
[[nodiscard]] bool draw_person_row(const SimEngine& engine, PersonId pid, std::size_t dense_idx,
                                   PersonId leader, PersonListRow row,
                                   std::string& name_scratch) {
    engine.resolve_person_name(pid, name_scratch);
    const bool clicked{ImGui::SmallButton(name_scratch.c_str())};
    if (row == PersonListRow::ActionAndLeader) {
        same_line_if_fits(140.0f);
        const std::string_view act{action_name(engine.people().current_actions()[dense_idx])};
        ImGui::TextDisabled("%.*s%s", static_cast<int>(act.size()), act.data(),
                            pid == leader ? " [Leader]" : "");
    } else if (pid == leader) {
        ImGui::SameLine();
        ImGui::TextDisabled("[Leader]");
    }
    return clicked;
}

} // namespace

void same_line_if_fits(float next_item_width) {
    if (ImGui::GetContentRegionAvail().x >= next_item_width) {
        ImGui::SameLine();
    }
}

void select_and_focus_person(const SimEngine& engine, InspectorSelection& selection,
                             PersonId target) {
    if (!target.is_valid()) {
        return;
    }
    const auto idx{engine.people().dense_index(target)};
    if (!idx.has_value()) {
        return;
    }
    selection.person = target;
    selection.settlement.reset();
    selection.director.request_focus_tile = engine.people().positions()[*idx];
}

std::string_view civic_label(const NameTable& names, std::uint32_t name_id,
                             std::string_view fallback) noexcept {
    const std::string_view name{names.resolve(name_id)};
    return name.empty() ? fallback : name;
}

bool small_button(std::string_view label) {
    std::array<char, 128> buf{};
    const std::size_t len{std::min(label.size(), buf.size() - 1u)};
    std::memcpy(buf.data(), label.data(), len);
    return ImGui::SmallButton(buf.data());
}

bool inspect_person_button(const SimEngine& engine, InspectorSelection& selection,
                           PersonId target, float width) {
    same_line_if_fits(width);
    if (!ImGui::SmallButton("Inspect Leader")) {
        return false;
    }
    select_and_focus_person(engine, selection, target);
    return true;
}

std::optional<PersonId> draw_person_list(const SimEngine& engine, std::span<const PersonId> ids,
                                         PersonId leader, PersonListRow row,
                                         std::string& name_scratch) {
    std::optional<PersonId> clicked{};
    // Scope row ids to this list so they never clash with other name buttons in the window.
    ImGui::PushID(static_cast<const void*>(ids.data()));
    ImGuiListClipper clipper{};
    clipper.Begin(static_cast<int>(ids.size()));
    while (clipper.Step()) {
        for (int i{clipper.DisplayStart}; i < clipper.DisplayEnd; ++i) {
            const PersonId pid{ids[static_cast<std::size_t>(i)]};
            const auto dense_idx{engine.people().dense_index(pid)};
            ImGui::PushID(i);
            if (!dense_idx.has_value()) {
                ImGui::TextDisabled("Deceased (#%u)", pid.index);
            } else if (draw_person_row(engine, pid, *dense_idx, leader, row, name_scratch)) {
                clicked = pid;
            }
            ImGui::PopID();
        }
    }
    ImGui::PopID();
    return clicked;
}

void draw_knowledge_entries(const KnowledgeRegistry& registry, const KnowledgeMap& knowledge,
                            ImVec4 color) {
    for (const KnowledgeEntry& entry : knowledge.entries()) {
        draw_skill_progress_bar(registry.domain_name(entry.domain),
                                mastery_level_from_xp(entry.xp), entry.xp, KNOWLEDGE_MAX_XP,
                                color);
    }
}

const char* structure_kind_name(StructureKind kind) noexcept {
    switch (kind) {
    case StructureKind::None:
        return "None";
    case StructureKind::Hearth:
        return "Hearth";
    case StructureKind::Hut:
        return "Hut";
    case StructureKind::Granary:
        return "Granary";
    case StructureKind::CropPlot:
        return "Crop Plot";
    case StructureKind::Workshop:
        return "Workshop";
    case StructureKind::Count:
        break;
    }
    return "Unknown";
}

void draw_tile_details(const SimEngine& engine, TileCoord tile) {
    const WorldGrid& world{engine.world()};
    const auto norm{world.normalize_coord(tile)};
    if (!norm.has_value()) {
        ImGui::TextDisabled("Selected tile out of bounds.");
        return;
    }

    const std::string_view b_name{biome_name(world.biome(*norm))};
    ImGui::TextColored(ImVec4{0.62f, 0.82f, 0.98f, 1.0f}, "Tile (%d, %d)", norm->x, norm->y);
    ImGui::TextWrapped("Biome: %.*s | Mineral: %s", static_cast<int>(b_name.size()), b_name.data(),
                       resource_kind_name(world.mineral(*norm)));
    ImGui::TextWrapped("Flora: %.2f / %.2f", static_cast<double>(world.flora(*norm)),
                       static_cast<double>(world.flora_max(*norm)));
    ImGui::TextWrapped("Elev: %.2f | Moist: %.2f | Temp: %.2f | Fert: %.2f",
                       static_cast<double>(world.elevation(*norm)),
                       static_cast<double>(world.moisture(*norm)),
                       static_cast<double>(world.temperature(*norm)),
                       static_cast<double>(world.fertility(*norm)));

    const SettlementId owner{world.settlement_owner(*norm)};
    const StructureKind tile_struct{world.tile_structure(*norm)};
    if (const SettlementData* s{engine.settlements().try_get(owner)}; s != nullptr) {
        const std::string_view label{civic_label(engine.name_table(), s->name_id, "Settlement")};
        ImGui::TextWrapped("Territory: %.*s | Structure: %s", static_cast<int>(label.size()),
                           label.data(), structure_kind_name(tile_struct));
    } else if (tile_struct != StructureKind::None) {
        ImGui::TextWrapped("Structure: %s", structure_kind_name(tile_struct));
    }
}

} // namespace sim::client
