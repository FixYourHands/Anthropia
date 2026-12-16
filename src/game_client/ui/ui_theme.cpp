#include "game_client/ui/ui_theme.hpp"

#include "game_client/render/visual_tracker.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace sim::client {

namespace {

[[nodiscard]] ImU32 rgba_to_imu32(ColorRgba c, std::uint8_t alpha_override = 255u) noexcept {
    return IM_COL32(c.r, c.g, c.b, alpha_override == 255u ? c.a : alpha_override);
}

[[nodiscard]] ImU32 vec4_to_imu32(ImVec4 v) noexcept {
    return ImGui::ColorConvertFloat4ToU32(v);
}

} // namespace

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
void apply_anthropia_theme() noexcept {
    ImGuiStyle& style{ImGui::GetStyle()};
    style.WindowPadding = ImVec2{12.0f, 10.0f};
    style.FramePadding = ImVec2{8.0f, 5.0f};
    style.ItemSpacing = ImVec2{8.0f, 6.0f};
    style.ItemInnerSpacing = ImVec2{6.0f, 4.0f};
    style.WindowRounding = 6.0f;
    style.ChildRounding = 5.0f;
    style.FrameRounding = 4.0f;
    style.PopupRounding = 5.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabRounding = 4.0f;
    style.TabRounding = 4.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 1.0f;

    ImVec4* colors{style.Colors};
    colors[ImGuiCol_Text] = ImVec4{0.89f, 0.92f, 0.95f, 1.00f};
    colors[ImGuiCol_TextDisabled] = ImVec4{0.52f, 0.59f, 0.67f, 1.00f};
    colors[ImGuiCol_WindowBg] = ImVec4{0.09f, 0.12f, 0.16f, 0.95f};
    colors[ImGuiCol_ChildBg] = ImVec4{0.12f, 0.16f, 0.21f, 0.92f};
    colors[ImGuiCol_PopupBg] = ImVec4{0.11f, 0.14f, 0.19f, 0.98f};
    colors[ImGuiCol_Border] = ImVec4{0.21f, 0.27f, 0.35f, 0.90f};
    colors[ImGuiCol_BorderShadow] = ImVec4{0.00f, 0.00f, 0.00f, 0.00f};

    colors[ImGuiCol_FrameBg] = ImVec4{0.08f, 0.10f, 0.14f, 1.00f};
    colors[ImGuiCol_FrameBgHovered] = ImVec4{0.15f, 0.20f, 0.27f, 1.00f};
    colors[ImGuiCol_FrameBgActive] = ImVec4{0.18f, 0.25f, 0.34f, 1.00f};

    colors[ImGuiCol_TitleBg] = ImVec4{0.08f, 0.11f, 0.15f, 1.00f};
    colors[ImGuiCol_TitleBgActive] = ImVec4{0.11f, 0.15f, 0.20f, 1.00f};
    colors[ImGuiCol_TitleBgCollapsed] = ImVec4{0.08f, 0.10f, 0.14f, 0.85f};

    colors[ImGuiCol_Button] = ImVec4{0.16f, 0.21f, 0.28f, 1.00f};
    colors[ImGuiCol_ButtonHovered] = ImVec4{0.22f, 0.30f, 0.40f, 1.00f};
    colors[ImGuiCol_ButtonActive] = ImVec4{0.22f, 0.56f, 0.66f, 1.00f};

    colors[ImGuiCol_Header] = ImVec4{0.17f, 0.24f, 0.32f, 1.00f};
    colors[ImGuiCol_HeaderHovered] = ImVec4{0.22f, 0.31f, 0.41f, 1.00f};
    colors[ImGuiCol_HeaderActive] = ImVec4{0.24f, 0.52f, 0.64f, 1.00f};

    colors[ImGuiCol_Tab] = ImVec4{0.11f, 0.15f, 0.20f, 1.00f};
    colors[ImGuiCol_TabHovered] = ImVec4{0.19f, 0.28f, 0.38f, 1.00f};
    colors[ImGuiCol_TabSelected] = ImVec4{0.17f, 0.31f, 0.40f, 1.00f};
    colors[ImGuiCol_TabSelectedOverline] = ImVec4{0.34f, 0.82f, 0.90f, 1.00f};

    colors[ImGuiCol_CheckMark] = ImVec4{0.34f, 0.82f, 0.90f, 1.00f};
    colors[ImGuiCol_SliderGrab] = ImVec4{0.30f, 0.72f, 0.82f, 1.00f};
    colors[ImGuiCol_SliderGrabActive] = ImVec4{0.40f, 0.86f, 0.94f, 1.00f};
    colors[ImGuiCol_Separator] = ImVec4{0.20f, 0.26f, 0.33f, 0.90f};
    colors[ImGuiCol_ScrollbarBg] = ImVec4{0.08f, 0.10f, 0.14f, 0.70f};
    colors[ImGuiCol_ScrollbarGrab] = ImVec4{0.22f, 0.28f, 0.36f, 0.90f};
    colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4{0.30f, 0.38f, 0.48f, 1.00f};
}

ImVec4 cognitive_badge_color(CognitiveType type) noexcept {
    switch (type) {
    case CognitiveType::INTJ:
    case CognitiveType::INTP:
    case CognitiveType::ENTJ:
    case CognitiveType::ENTP:
        return ImVec4{0.28f, 0.44f, 0.74f, 1.00f};
    case CognitiveType::INFJ:
    case CognitiveType::INFP:
    case CognitiveType::ENFJ:
    case CognitiveType::ENFP:
        return ImVec4{0.22f, 0.56f, 0.44f, 1.00f};
    case CognitiveType::ISTJ:
    case CognitiveType::ISFJ:
    case CognitiveType::ESTJ:
    case CognitiveType::ESFJ:
        return ImVec4{0.62f, 0.48f, 0.24f, 1.00f};
    case CognitiveType::ISTP:
    case CognitiveType::ISFP:
    case CognitiveType::ESTP:
    case CognitiveType::ESFP:
        return ImVec4{0.68f, 0.32f, 0.24f, 1.00f};
    case CognitiveType::Count:
        break;
    }
    return ImVec4{0.34f, 0.42f, 0.52f, 1.00f};
}

void draw_pill_badge(std::string_view text, ImU32 bg_col, ImU32 border_col, ImU32 text_col,
                     float min_width) {
    const char* begin{text.data()};
    const char* end{text.data() + text.size()};
    const ImVec2 text_sz{ImGui::CalcTextSize(begin, end)};
    const float pad_x{8.0f};
    const float pad_y{3.0f};
    const float w{std::max(min_width, text_sz.x + (pad_x * 2.0f))};
    const float h{text_sz.y + (pad_y * 2.0f)};

    const ImVec2 pos{ImGui::GetCursorScreenPos()};
    ImDrawList* dl{ImGui::GetWindowDrawList()};
    dl->AddRectFilled(pos, ImVec2{pos.x + w, pos.y + h}, bg_col, 4.0f);
    dl->AddRect(pos, ImVec2{pos.x + w, pos.y + h}, border_col, 4.0f, 0, 1.0f);

    const float text_x{pos.x + ((w - text_sz.x) * 0.5f)};
    const float text_y{pos.y + pad_y};
    dl->AddText(ImVec2{text_x, text_y}, text_col, begin, end);
    ImGui::Dummy(ImVec2{w, h});
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
void draw_procedural_portrait(PersonId id, BiologicalSex sex, CognitiveType type, bool gripped,
                              bool threatened, float size_px) {
    const ImVec2 p0{ImGui::GetCursorScreenPos()};
    const ImVec2 p1{p0.x + size_px, p0.y + size_px};
    ImDrawList* dl{ImGui::GetWindowDrawList()};

    const PersonAppearance appear{VisualTracker::person_appearance(id, sex)};
    const ImVec4 badge_v{cognitive_badge_color(type)};
    const ImU32 bg_top{IM_COL32(28, 38, 50, 255)};
    const ImU32 bg_bot{
        IM_COL32(static_cast<int>(badge_v.x * 75.0f), static_cast<int>(badge_v.y * 75.0f),
                 static_cast<int>(badge_v.z * 75.0f), 255)};
    dl->AddRectFilledMultiColor(p0, p1, bg_top, bg_top, bg_bot, bg_bot);

    const float s{size_px / 64.0f};
    const ImU32 outline{IM_COL32(18, 20, 24, 255)};
    const ImU32 tunic{IM_COL32(static_cast<int>(badge_v.x * 225.0f),
                               static_cast<int>(badge_v.y * 225.0f),
                               static_cast<int>(badge_v.z * 225.0f), 255)};
    const ImU32 fur_trim{IM_COL32(146, 122, 92, 255)};

    // Shoulders & tunic
    dl->AddRectFilled(ImVec2{p0.x + (10.0f * s), p0.y + (46.0f * s)},
                      ImVec2{p0.x + (54.0f * s), p0.y + (63.0f * s)}, tunic, 6.0f * s);
    dl->AddRect(ImVec2{p0.x + (10.0f * s), p0.y + (46.0f * s)},
                ImVec2{p0.x + (54.0f * s), p0.y + (63.0f * s)}, outline, 6.0f * s, 0, 1.5f);
    // Collar / mantle trim
    dl->AddRectFilled(ImVec2{p0.x + (14.0f * s), p0.y + (44.0f * s)},
                      ImVec2{p0.x + (50.0f * s), p0.y + (52.0f * s)}, fur_trim, 3.0f * s);

    // Neck
    dl->AddRectFilled(ImVec2{p0.x + (26.0f * s), p0.y + (37.0f * s)},
                      ImVec2{p0.x + (38.0f * s), p0.y + (47.0f * s)},
                      rgba_to_imu32(appear.skin_shadow));

    // Back hair for longer styles
    if (sex == BiologicalSex::Female || appear.hair_style == 1u) {
        dl->AddRectFilled(ImVec2{p0.x + (16.0f * s), p0.y + (16.0f * s)},
                          ImVec2{p0.x + (48.0f * s), p0.y + (47.0f * s)},
                          rgba_to_imu32(appear.hair), 6.0f * s);
    }

    // Face / head
    const ImVec2 head_min{p0.x + (19.0f * s), p0.y + (14.0f * s)};
    const ImVec2 head_max{p0.x + (45.0f * s), p0.y + (41.0f * s)};
    dl->AddRectFilled(head_min, head_max, rgba_to_imu32(appear.skin), 8.0f * s);
    dl->AddRect(head_min, head_max, outline, 8.0f * s, 0, 1.5f);

    // Hair crown & bangs
    dl->AddRectFilled(ImVec2{p0.x + (18.0f * s), p0.y + (10.0f * s)},
                      ImVec2{p0.x + (46.0f * s), p0.y + (22.0f * s)},
                      rgba_to_imu32(appear.hair), 6.0f * s);
    dl->AddTriangleFilled(ImVec2{p0.x + (20.0f * s), p0.y + (20.0f * s)},
                          ImVec2{p0.x + (29.0f * s), p0.y + (20.0f * s)},
                          ImVec2{p0.x + (23.0f * s), p0.y + (26.0f * s)},
                          rgba_to_imu32(appear.hair));

    // Eyes & eyebrows (amber tint / furrowed under Inferior Grip)
    const ImU32 eye_col{gripped ? IM_COL32(252, 182, 64, 255) : IM_COL32(34, 34, 42, 255)};
    dl->AddRectFilled(ImVec2{p0.x + (24.0f * s), p0.y + (27.0f * s)},
                      ImVec2{p0.x + (28.0f * s), p0.y + (30.0f * s)}, eye_col);
    dl->AddRectFilled(ImVec2{p0.x + (36.0f * s), p0.y + (27.0f * s)},
                      ImVec2{p0.x + (40.0f * s), p0.y + (30.0f * s)}, eye_col);

    const float brow_tilt{gripped || threatened ? 1.8f * s : 0.0f};
    dl->AddLine(ImVec2{p0.x + (23.0f * s), p0.y + (24.0f * s) - brow_tilt},
                ImVec2{p0.x + (29.0f * s), p0.y + (24.5f * s) + brow_tilt},
                rgba_to_imu32(appear.hair), 1.6f * s);
    dl->AddLine(ImVec2{p0.x + (35.0f * s), p0.y + (24.5f * s) + brow_tilt},
                ImVec2{p0.x + (41.0f * s), p0.y + (24.0f * s) - brow_tilt},
                rgba_to_imu32(appear.hair), 1.6f * s);

    // Mouth / jaw beard hint
    const ImU32 mouth_col{gripped ? IM_COL32(128, 72, 68, 255) : IM_COL32(146, 98, 86, 255)};
    dl->AddLine(ImVec2{p0.x + (28.0f * s), p0.y + (36.0f * s)},
                ImVec2{p0.x + (36.0f * s), p0.y + (36.0f * s)}, mouth_col, 1.5f * s);

    // Outer frame border (amber in Grip, red if Threatened, slate normal)
    const ImU32 frame_col{gripped ? IM_COL32(246, 166, 48, 255)
                                  : (threatened ? IM_COL32(236, 76, 76, 255)
                                                : IM_COL32(72, 92, 114, 255))};
    dl->AddRect(p0, p1, frame_col, 4.0f, 0, gripped || threatened ? 2.0f : 1.5f);
    ImGui::Dummy(ImVec2{size_px, size_px});
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
void draw_threshold_bar(const char* label, float value, ImVec4 fill_color, float threshold,
                        const char* threshold_label, bool highlight_critical) {
    const float clamped{clamp_unit(value)};
    ImGui::PushID(label);

    const float total_avail{ImGui::GetContentRegionAvail().x};
    const ImVec2 label_sz{ImGui::CalcTextSize(label)};
    const float label_col{
        std::max(std::clamp(total_avail * 0.24f, 76.0f, 130.0f), label_sz.x + 10.0f)};
    const bool stack_label{label_col > (total_avail * 0.48f) || total_avail < 190.0f};

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    if (!stack_label) {
        ImGui::SameLine(0.0f, std::max(8.0f, label_col - label_sz.x));
    }

    const float avail_w{ImGui::GetContentRegionAvail().x};
    const float readout_w{42.0f};
    const float bar_w{std::max(48.0f, avail_w - readout_w - 8.0f)};
    const float bar_h{11.0f};
    const ImVec2 cursor{ImGui::GetCursorScreenPos()};
    const ImVec2 bar_min{cursor.x, cursor.y + 4.0f};
    const ImVec2 bar_max{bar_min.x + bar_w, bar_min.y + bar_h};

    ImDrawList* dl{ImGui::GetWindowDrawList()};
    dl->AddRectFilled(bar_min, bar_max, IM_COL32(24, 31, 41, 255), 5.0f);
    dl->AddRect(bar_min, bar_max,
                highlight_critical ? IM_COL32(242, 154, 48, 180) : IM_COL32(46, 58, 74, 180), 5.0f);

    if (clamped > 0.005f) {
        const float fill_x{std::max(bar_min.x + 4.0f, bar_min.x + (bar_w * clamped))};
        dl->AddRectFilled(bar_min, ImVec2{fill_x, bar_max.y}, vec4_to_imu32(fill_color), 5.0f);
    }

    if (threshold >= 0.0f && threshold <= 1.0f) {
        const float tx{bar_min.x + (bar_w * threshold)};
        const ImU32 dash_col{IM_COL32(214, 224, 236, 210)};
        for (float dy{-3.0f}; dy < bar_h + 3.0f; dy += 4.0f) {
            const float y0{bar_min.y + dy};
            const float y1{std::min(bar_max.y + 3.0f, y0 + 2.0f)};
            dl->AddLine(ImVec2{tx, y0}, ImVec2{tx, y1}, dash_col, 1.2f);
        }
        if (threshold_label != nullptr) {
            const ImVec2 lbl_sz{ImGui::CalcTextSize(threshold_label)};
            const float lbl_x{std::max(bar_min.x + 2.0f, tx - lbl_sz.x - 4.0f)};
            dl->AddText(ImVec2{lbl_x, bar_min.y - 1.5f}, IM_COL32(214, 224, 236, 220),
                        threshold_label);
        }
    }

    ImGui::Dummy(ImVec2{bar_w, bar_h + 6.0f});
    ImGui::SameLine();
    char num_buf[16]{};
    std::snprintf(num_buf, sizeof(num_buf), "%.2f", static_cast<double>(clamped));
    if (highlight_critical) {
        ImGui::TextColored(ImVec4{0.98f, 0.65f, 0.24f, 1.0f}, "%s", num_buf);
    } else {
        ImGui::Text("%s", num_buf);
    }

    ImGui::PopID();
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
void draw_skill_progress_bar(std::string_view skill_name, std::uint8_t level, float xp,
                             float max_xp, ImVec4 fill_color) {
    const float ratio{max_xp > 0.0f ? clamp_unit(xp / max_xp) : 0.0f};
    ImGui::PushID(skill_name.data(), skill_name.data() + skill_name.size());

    char right_buf[32]{};
    std::snprintf(right_buf, sizeof(right_buf), "Lv %u  |  %.1f / %.0f",
                  static_cast<unsigned>(level), static_cast<double>(xp),
                  static_cast<double>(max_xp));
    const ImVec2 right_sz{ImGui::CalcTextSize(right_buf)};
    const float avail_w{ImGui::GetContentRegionAvail().x};
    const ImVec2 name_sz{
        ImGui::CalcTextSize(skill_name.data(), skill_name.data() + skill_name.size())};

    ImGui::TextUnformatted(skill_name.data(), skill_name.data() + skill_name.size());
    if (name_sz.x + right_sz.x + 12.0f <= avail_w) {
        ImGui::SameLine(ImGui::GetCursorPosX() + (avail_w - right_sz.x));
    }
    ImGui::TextColored(level >= 3u   ? ImVec4{0.96f, 0.78f, 0.32f, 1.0f}
                       : level == 2u ? ImVec4{0.44f, 0.88f, 0.56f, 1.0f}
                                     : ImVec4{0.46f, 0.82f, 0.54f, 1.0f},
                       "%s", right_buf);

    const float bar_w{std::max(60.0f, ImGui::GetContentRegionAvail().x)};
    const float bar_h{9.0f};
    const ImVec2 cursor{ImGui::GetCursorScreenPos()};
    const ImVec2 bar_min{cursor.x, cursor.y};
    const ImVec2 bar_max{bar_min.x + bar_w, bar_min.y + bar_h};

    ImDrawList* dl{ImGui::GetWindowDrawList()};
    dl->AddRectFilled(bar_min, bar_max, IM_COL32(22, 29, 39, 255), 4.0f);
    dl->AddRect(bar_min, bar_max, IM_COL32(46, 58, 74, 185), 4.0f);

    if (ratio > 0.005f) {
        const float fill_x{std::max(bar_min.x + 4.0f, bar_min.x + (bar_w * ratio))};
        dl->AddRectFilled(bar_min, ImVec2{fill_x, bar_max.y}, vec4_to_imu32(fill_color), 4.0f);
    }

    // Subtle Lv 1 (10%), Lv 2 (35%), Lv 3 (75%) mastery threshold ticks
    for (const float tick_ratio : {0.10f, 0.35f, 0.75f}) {
        const float tx{bar_min.x + (bar_w * tick_ratio)};
        dl->AddLine(ImVec2{tx, bar_min.y + 1.0f}, ImVec2{tx, bar_max.y - 1.0f},
                    IM_COL32(210, 224, 240, 125), 1.0f);
    }

    ImGui::Dummy(ImVec2{bar_w, bar_h + 4.0f});
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("%.*s — Level %u (%.1f / %.0f XP)\nThresholds: Lv1 10 | Lv2 35 | Lv3 75",
                          static_cast<int>(skill_name.size()), skill_name.data(),
                          static_cast<unsigned>(level), static_cast<double>(xp),
                          static_cast<double>(max_xp));
    }

    ImGui::PopID();
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
void draw_bipolar_trait_bar(const char* negative_label, std::string_view positive_label,
                            float value, std::optional<float> base_value) {
    const float clamped{clamp_trait(value)};
    ImGui::PushID(negative_label);

    const float total_w{ImGui::GetContentRegionAvail().x};
    const float side_col{std::clamp(total_w * 0.24f, 76.0f, 138.0f)};
    const float m_neg_w{ImGui::CalcTextSize("-1.0").x};
    const float m_pos_w{ImGui::CalcTextSize("+1.0").x};
    const float item_sp{ImGui::GetStyle().ItemSpacing.x};
    const float bar_w{
        std::max(54.0f, total_w - (side_col * 2.0f) - m_neg_w - m_pos_w - (item_sp * 4.0f))};

    const float start_x{ImGui::GetCursorPosX()};
    ImGui::TextUnformatted(negative_label);
    ImGui::SameLine(start_x + side_col);
    ImGui::TextDisabled("-1.0");
    ImGui::SameLine();

    const float bar_h{10.0f};
    const ImVec2 cursor{ImGui::GetCursorScreenPos()};
    const ImVec2 bar_min{cursor.x, cursor.y + 3.0f};
    const ImVec2 bar_max{bar_min.x + bar_w, bar_min.y + bar_h};
    const float mid_x{bar_min.x + (bar_w * 0.5f)};

    ImDrawList* dl{ImGui::GetWindowDrawList()};
    dl->AddRectFilled(bar_min, bar_max, IM_COL32(24, 31, 41, 255), 4.0f);
    dl->AddRect(bar_min, bar_max, IM_COL32(46, 58, 74, 160), 4.0f);
    dl->AddLine(ImVec2{mid_x, bar_min.y - 2.0f}, ImVec2{mid_x, bar_max.y + 2.0f},
                IM_COL32(178, 192, 208, 220), 1.2f);

    const float fill_px{std::abs(clamped) * (bar_w * 0.5f)};
    if (fill_px > 0.5f) {
        if (clamped >= 0.0f) {
            dl->AddRectFilled(ImVec2{mid_x, bar_min.y + 1.5f},
                              ImVec2{mid_x + fill_px, bar_max.y - 1.5f},
                              IM_COL32(76, 212, 222, 255), 2.5f);
        } else {
            dl->AddRectFilled(ImVec2{mid_x - fill_px, bar_min.y + 1.5f},
                              ImVec2{mid_x, bar_max.y - 1.5f}, IM_COL32(240, 174, 62, 255), 2.5f);
        }
    }

    ImGui::Dummy(ImVec2{bar_w, bar_h + 4.0f});
    if (ImGui::IsItemHovered()) {
        if (base_value.has_value() && std::abs(*base_value - clamped) > 0.005f) {
            ImGui::SetTooltip("%s (-1) <-> %.*s (+1)\nEffective: %+.2f (Base: %+.2f, Grip: %+.2f)",
                              negative_label, static_cast<int>(positive_label.size()),
                              positive_label.data(), static_cast<double>(clamped),
                              static_cast<double>(*base_value),
                              static_cast<double>(clamped - *base_value));
        } else {
            ImGui::SetTooltip("%s (-1) <-> %.*s (+1): %+.2f", negative_label,
                              static_cast<int>(positive_label.size()), positive_label.data(),
                              static_cast<double>(clamped));
        }
    }

    ImGui::SameLine();
    ImGui::TextDisabled("+1.0");
    ImGui::SameLine();
    ImGui::Text("%.*s", static_cast<int>(positive_label.size()), positive_label.data());

    ImGui::PopID();
}

// NOLINTNEXTLINE(readability-function-size): pre-B23 size debt, split when next touched
void prepare_responsive_window(ViewportLayoutState& state, ImVec2 default_pos,
                               ImVec2 default_size, ImVec2 min_size, ImVec2 max_size) {
    const ImGuiViewport* vp{ImGui::GetMainViewport()};
    const ImVec2 cur_vp_pos{vp->WorkPos};
    const ImVec2 cur_vp_sz{vp->WorkSize};

    ImGui::SetNextWindowSizeConstraints(min_size, max_size);

    if (cur_vp_sz.x < 100.0f || cur_vp_sz.y < 100.0f) {
        return;
    }

    const float max_avail_w{std::max(min_size.x, cur_vp_sz.x - 16.0f)};
    const float max_avail_h{std::max(min_size.y, cur_vp_sz.y - 16.0f)};

    if (!state.has_rect) {
        const float w{std::clamp(default_size.x, min_size.x, std::min(max_size.x, max_avail_w))};
        const float h{std::clamp(default_size.y, min_size.y, std::min(max_size.y, max_avail_h))};
        const float x{std::clamp(default_pos.x, cur_vp_pos.x + 4.0f,
                                 cur_vp_pos.x + std::max(4.0f, cur_vp_sz.x - w - 4.0f))};
        const float y{std::clamp(default_pos.y, cur_vp_pos.y + 4.0f,
                                 cur_vp_pos.y + std::max(4.0f, cur_vp_sz.y - h - 4.0f))};
        ImGui::SetNextWindowPos(ImVec2{x, y}, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2{w, h}, ImGuiCond_Always);
        return;
    }

    const bool vp_changed{
        std::abs(cur_vp_sz.x - state.last_viewport_size.x) > 0.5f ||
        std::abs(cur_vp_sz.y - state.last_viewport_size.y) > 0.5f ||
        std::abs(cur_vp_pos.x - state.last_viewport_pos.x) > 0.5f ||
        std::abs(cur_vp_pos.y - state.last_viewport_pos.y) > 0.5f};
    if (!vp_changed) {
        return;
    }

    const float prev_w{std::max(1.0f, state.last_viewport_size.x)};
    const float prev_h{std::max(1.0f, state.last_viewport_size.y)};
    const float sx{cur_vp_sz.x / prev_w};
    const float sy{cur_vp_sz.y / prev_h};

    const float prev_left_gap{state.last_window_pos.x - state.last_viewport_pos.x};
    const float prev_right_gap{(state.last_viewport_pos.x + prev_w) -
                               (state.last_window_pos.x + state.last_window_size.x)};
    const float prev_top_gap{state.last_window_pos.y - state.last_viewport_pos.y};
    const float prev_bot_gap{(state.last_viewport_pos.y + prev_h) -
                             (state.last_window_pos.y + state.last_window_size.y)};

    float new_w{std::clamp(state.last_window_size.x * sx, min_size.x,
                           std::min(max_size.x, max_avail_w))};
    float new_h{std::clamp(state.last_window_size.y * sy, min_size.y,
                           std::min(max_size.y, max_avail_h))};

    float new_x{cur_vp_pos.x + 12.0f};
    if (prev_right_gap < prev_left_gap) {
        const float right_gap{prev_right_gap <= 24.0f ? std::max(4.0f, prev_right_gap)
                                                      : prev_right_gap * sx};
        new_x = cur_vp_pos.x + cur_vp_sz.x - right_gap - new_w;
    } else {
        const float left_gap{prev_left_gap <= 24.0f ? std::max(4.0f, prev_left_gap)
                                                    : prev_left_gap * sx};
        new_x = cur_vp_pos.x + left_gap;
    }

    float new_y{cur_vp_pos.y + 12.0f};
    if (prev_top_gap <= 24.0f && prev_bot_gap <= 24.0f) {
        const float top_gap{std::max(4.0f, prev_top_gap)};
        const float bot_gap{std::max(4.0f, prev_bot_gap)};
        new_y = cur_vp_pos.y + top_gap;
        new_h = std::clamp(cur_vp_sz.y - top_gap - bot_gap, min_size.y,
                           std::min(max_size.y, cur_vp_sz.y - top_gap - 4.0f));
    } else if (prev_bot_gap < prev_top_gap) {
        const float bot_gap{prev_bot_gap <= 24.0f ? std::max(4.0f, prev_bot_gap)
                                                  : prev_bot_gap * sy};
        new_y = cur_vp_pos.y + cur_vp_sz.y - bot_gap - new_h;
    } else {
        const float top_gap{prev_top_gap <= 24.0f ? std::max(4.0f, prev_top_gap)
                                                  : prev_top_gap * sy};
        new_y = cur_vp_pos.y + top_gap;
    }

    new_x = std::clamp(new_x, cur_vp_pos.x + 4.0f,
                       cur_vp_pos.x + std::max(4.0f, cur_vp_sz.x - new_w - 4.0f));
    new_y = std::clamp(new_y, cur_vp_pos.y + 4.0f,
                       cur_vp_pos.y + std::max(4.0f, cur_vp_sz.y - new_h - 4.0f));

    ImGui::SetNextWindowPos(ImVec2{new_x, new_y}, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2{new_w, new_h}, ImGuiCond_Always);
}

void record_responsive_window(ViewportLayoutState& state) {
    const ImGuiViewport* vp{ImGui::GetMainViewport()};
    if (vp->WorkSize.x < 100.0f || vp->WorkSize.y < 100.0f) {
        return;
    }
    state.last_viewport_pos = vp->WorkPos;
    state.last_viewport_size = vp->WorkSize;
    state.last_window_pos = ImGui::GetWindowPos();
    if (!ImGui::IsWindowCollapsed() || !state.has_rect) {
        state.last_window_size = ImGui::GetWindowSize();
    }
    state.has_rect = true;
}

} // namespace sim::client
