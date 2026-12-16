#pragma once

#include "game_client/render/render_backend.hpp"
#include "game_client/render/visible_chunks.hpp"
#include "sim_core/core/sim_types.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace sim {
class BandStorage;
class NameTable;
class SettlementStorage;
} // namespace sim

namespace sim::client {

/// Look of a text pill: banners and nameplates differ only in these values.
struct PillStyle {
    float font_size{10.0f};
    float pad_x{6.0f};
    float height{14.0f};
    float text_dy{2.0f};
    ColorRgba fill{};
    ColorRgba text{};
    float outline_width{1.0f};
    ColorRgba outline{};
};

/// A thin progress bar under a pill (band cohesion, settlement stability).
struct PillBar {
    float ratio{0.0f}; // filled fraction, clamped to [0, 1]
    float height{3.0f};
    ColorRgba background{};
    ColorRgba fill{};
};

/// Draws `label` in a pill whose top edge is centered on `top_center`, with an optional bar.
void draw_label_pill(IRenderBackend& backend, std::string_view label, Vec2f top_center,
                     const PillStyle& style, const std::optional<PillBar>& bar);

/// Settlement footprints: one disc per settlement at Macro, claimed tiles with outer edges
/// elsewhere.
void draw_settlement_territories(IRenderBackend& backend, const FrameView& view,
                                 const SettlementStorage& settlements,
                                 const VisibleChunks& chunks,
                                 std::optional<SettlementId> selected_settlement);

/// Band camp poles with name and cohesion pills (Meso and Macro). `scratch` keeps its capacity.
void draw_band_banners(IRenderBackend& backend, const FrameView& view, const BandStorage& bands,
                       const NameTable& name_table, std::string& scratch);

/// Settlement crest posts with name and stability pills (Meso and Macro).
void draw_settlement_banners(IRenderBackend& backend, const FrameView& view,
                             const SettlementStorage& settlements, const NameTable& name_table,
                             std::optional<SettlementId> selected_settlement,
                             std::string& scratch);

} // namespace sim::client
