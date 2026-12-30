// File: Plugins/WaystoneTabletCrafter/CardUi.h
//
// Shared dark card-based ImGui styling & layout helpers for the settings tab.

#pragma once

#include <imgui.h>

namespace CardUi {

inline constexpr ImVec4 kAccentGreen   = ImVec4(0.32f, 0.80f, 0.40f, 1.00f);
inline constexpr ImVec4 kAccentBlue    = ImVec4(0.34f, 0.64f, 0.98f, 1.00f);
inline constexpr ImVec4 kAccentAmber   = ImVec4(0.95f, 0.78f, 0.25f, 1.00f);
inline constexpr ImVec4 kAccentRed     = ImVec4(0.92f, 0.34f, 0.34f, 1.00f);
inline constexpr ImVec4 kMutedText     = ImVec4(0.58f, 0.62f, 0.68f, 1.00f);
inline constexpr ImVec4 kCardBg        = ImVec4(0.085f, 0.095f, 0.115f, 0.96f);
inline constexpr ImVec4 kCardBorder    = ImVec4(0.19f, 0.22f, 0.27f, 0.90f);

class ScopedTheme {
public:
    ScopedTheme() {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_GrabRounding,  3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_TabRounding,   5.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,   ImVec2(8.0f, 7.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,  ImVec2(8.0f, 4.0f));

        ImGui::PushStyleColor(ImGuiCol_Border,           kCardBorder);
        ImGui::PushStyleColor(ImGuiCol_FrameBg,          ImVec4(0.13f, 0.15f, 0.19f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered,   ImVec4(0.17f, 0.20f, 0.25f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive,    ImVec4(0.20f, 0.24f, 0.30f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_CheckMark,        kAccentGreen);
        ImGui::PushStyleColor(ImGuiCol_SliderGrab,       kAccentBlue);
        ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0.46f, 0.74f, 1.00f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_Button,           ImVec4(0.16f, 0.19f, 0.24f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered,    ImVec4(0.22f, 0.26f, 0.33f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,     ImVec4(0.27f, 0.32f, 0.40f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_Header,           ImVec4(0.15f, 0.18f, 0.23f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered,    ImVec4(0.20f, 0.24f, 0.31f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive,     ImVec4(0.24f, 0.29f, 0.37f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_Separator,        ImVec4(0.20f, 0.23f, 0.28f, 0.75f));
        ImGui::PushStyleColor(ImGuiCol_Tab,              ImVec4(0.11f, 0.13f, 0.16f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_TabHovered,       ImVec4(0.19f, 0.24f, 0.31f, 1.00f));
        ImGui::PushStyleColor(ImGuiCol_TabActive,        ImVec4(0.16f, 0.21f, 0.29f, 1.00f));
    }

    ~ScopedTheme() {
        ImGui::PopStyleColor(17);
        ImGui::PopStyleVar(6);
    }

    ScopedTheme(const ScopedTheme&) = delete;
    ScopedTheme& operator=(const ScopedTheme&) = delete;
};

inline void HelpMarker(const char* tip) {
    if (!tip || !*tip) return;
    ImGui::SameLine();
    ImGui::TextColored(kMutedText, "?");
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
        ImGui::TextUnformatted(tip);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

inline void Badge(const char* text, const ImVec4& col) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 sz = ImGui::CalcTextSize(text);
    const float padX = 7.0f;
    const float padY = 2.0f;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float h = sz.y + padY * 2.0f;
    const float w = sz.x + padX * 2.0f;
    const ImU32 fill   = ImGui::ColorConvertFloat4ToU32(ImVec4(col.x, col.y, col.z, 0.16f));
    const ImU32 border = ImGui::ColorConvertFloat4ToU32(ImVec4(col.x, col.y, col.z, 0.55f));
    const ImU32 txtCol = ImGui::ColorConvertFloat4ToU32(col);
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), fill, h * 0.5f);
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), border, h * 0.5f, 0, 1.0f);
    dl->AddText(ImVec2(pos.x + padX, pos.y + padY), txtCol, text);
    ImGui::Dummy(ImVec2(w, h));
}

inline bool BeginCard(const char* id, const char* title, const char* tooltip = nullptr,
                      const ImVec4& titleColor = kAccentGreen) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kCardBg);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
    const bool open = ImGui::BeginChild(
        id, ImVec2(0.0f, 0.0f),
        ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (title && *title) {
        ImGui::TextColored(titleColor, "%s", title);
        if (tooltip && *tooltip) HelpMarker(tooltip);
        ImGui::Separator();
        ImGui::Dummy(ImVec2(0.0f, 2.0f));
    }
    return open;
}

inline void EndCard() {
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
}

// Responsive two-column layout: 2 columns when >= 620px wide, 1 column when narrow.
class TwoColLayout {
public:
    explicit TwoColLayout(const char* id, float minTwoColWidth = 620.0f) {
        m_twoCol = (ImGui::GetContentRegionAvail().x >= minTwoColWidth);
        if (m_twoCol) {
            ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(6.0f, 0.0f));
            m_inTable = ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchSame);
            if (m_inTable) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
            }
        }
    }

    void NextColumn() {
        if (m_inTable) ImGui::TableSetColumnIndex(1);
    }

    ~TwoColLayout() {
        if (m_inTable) ImGui::EndTable();
        if (m_twoCol)  ImGui::PopStyleVar();
    }

    TwoColLayout(const TwoColLayout&) = delete;
    TwoColLayout& operator=(const TwoColLayout&) = delete;

private:
    bool m_twoCol  = false;
    bool m_inTable = false;
};

// Draws a left-aligned form label and positions the control cleanly on the right.
inline void RowLabel(const char* label, float labelWidth = 132.0f, float controlWidth = -1.0f) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine(labelWidth);
    ImGui::SetNextItemWidth(controlWidth);
}

inline bool DangerButton(const char* label) {
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.68f, 0.16f, 0.16f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.80f, 0.22f, 0.22f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.55f, 0.12f, 0.12f, 1.00f));
    const bool clicked = ImGui::Button(label);
    ImGui::PopStyleColor(3);
    return clicked;
}

inline bool PrimaryButton(const char* label) {
    ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.20f, 0.48f, 0.26f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.58f, 0.32f, 1.00f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.16f, 0.40f, 0.21f, 1.00f));
    const bool clicked = ImGui::Button(label);
    ImGui::PopStyleColor(3);
    return clicked;
}

// A button that shows whether it is on.
inline bool Chip(const char* label, bool on) {
    if (on) {
        ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.12f, 0.36f, 0.46f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.44f, 0.56f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.10f, 0.30f, 0.39f, 1.f));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Text, kMutedText);
    }
    const bool clicked = ImGui::Button(label);
    ImGui::PopStyleColor(on ? 3 : 1);
    return clicked;
}

} // namespace CardUi
