#pragma once

#include "game_client/ui/director_toolbar.hpp"
#include "sim_core/core/sim_types.hpp"

#include <imgui.h>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace sim {
class KnowledgeMap;
class KnowledgeRegistry;
class NameTable;
class SimEngine;
} // namespace sim

namespace sim::client {

/// The selection an Inspector view may change this frame. Selecting a person through
/// select_and_focus_person also asks the camera to focus on them.
struct InspectorSelection {
    DirectorState& director;
    std::optional<PersonId>& person;
    std::optional<SettlementId>& settlement;
};

/// What a draw_person_list row shows after the name button.
enum class PersonListRow : std::uint8_t {
    LeaderTag,       ///< "[Leader]" on the leader's row only
    ActionAndLeader  ///< the current action on every row, plus " [Leader]"
};

/// Calls ImGui::SameLine() only when the next item of that width fits on the current line.
void same_line_if_fits(float next_item_width);

/// Selects target (if alive), clears the settlement selection and focuses the camera on it.
void select_and_focus_person(const SimEngine& engine, InspectorSelection& selection,
                             PersonId target);

/// A Band or Settlement's display name, or fallback when the name is empty. Format the result
/// with "%.*s" and its size: a precision of size() never prints past the view.
[[nodiscard]] std::string_view civic_label(const NameTable& names, std::uint32_t name_id,
                                           std::string_view fallback) noexcept;

/// ImGui::SmallButton for a label that is not NUL-terminated (labels are copied, and cut at
/// 127 bytes).
[[nodiscard]] bool small_button(std::string_view label);

/// Draws an "Inspect Leader"-style button on the current line when it fits. On click, selects
/// target and returns true: the caller stops drawing the old selection for this frame.
[[nodiscard]] bool inspect_person_button(const SimEngine& engine, InspectorSelection& selection,
                                         PersonId target, float width);

/// A clipped list of name buttons (audit P2-S: only the rows on screen are formatted). Dead ids
/// show as "Deceased". Returns the person whose button was clicked this frame, if any.
[[nodiscard]] std::optional<PersonId> draw_person_list(const SimEngine& engine,
                                                       std::span<const PersonId> ids,
                                                       PersonId leader, PersonListRow row,
                                                       std::string& name_scratch);

/// One mastery bar per known domain, all in one color.
void draw_knowledge_entries(const KnowledgeRegistry& registry, const KnowledgeMap& knowledge,
                            ImVec4 color);

[[nodiscard]] const char* structure_kind_name(StructureKind kind) noexcept;

/// Biome, mineral, flora, climate, owner and structure of a tile.
void draw_tile_details(const SimEngine& engine, TileCoord tile);

} // namespace sim::client
