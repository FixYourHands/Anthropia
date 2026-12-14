#pragma once

#include "sim_core/agents/cognitive_tables.hpp"
#include "sim_core/agents/person_storage.hpp"
#include "sim_core/core/sim_types.hpp"

#include <imgui.h>

#include <optional>
#include <string_view>

namespace sim::client {

/// Applies Anthropia's dark-slate Dear ImGui visual theme matching the concept mockups.
void apply_anthropia_theme() noexcept;

/// Returns a display color for a CognitiveType temperament badge.
[[nodiscard]] ImVec4 cognitive_badge_color(CognitiveType type) noexcept;

/// Draws a rounded pill badge with optional minimum width.
void draw_pill_badge(std::string_view text, ImU32 bg_col, ImU32 border_col, ImU32 text_col,
                     float min_width = 0.0f);

/// Draws a procedural GBA/DS-inspired pixel/vector portrait inside the current ImGui window.
void draw_procedural_portrait(PersonId id, BiologicalSex sex, CognitiveType type, bool gripped,
                              bool threatened, float size_px = 64.0f);

/// Draws a slim rounded vital/emotion bar with right-aligned readout and optional vertical dashed
/// threshold line (e.g., 0.85 Grip on the Stress bar).
void draw_threshold_bar(const char* label, float value, ImVec4 fill_color,
                        float threshold = -1.0f, const char* threshold_label = nullptr,
                        bool highlight_critical = false);

/// Draws a bipolar [-1.0 .. +1.0] trait bar aligned to TraitId polarity.
void draw_bipolar_trait_bar(const char* negative_label, std::string_view positive_label,
                            float value, std::optional<float> base_value = std::nullopt);

} // namespace sim::client
