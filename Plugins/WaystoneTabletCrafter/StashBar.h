// File: Plugins/WaystoneTabletCrafter/StashBar.h
//
// The clickable bar under the stash grid. It shows while the stash is open and the open tab holds
// waystones. The overlay takes the mouse only while the cursor is on the bar, and never while a
// crafter is sending a click, so the game gets every other click.

#pragma once

#include "WaystoneCrafter.h"

#include <Windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace StashBar {

// Default place: the free space under the stash panel. The game scales its panels with the window
// height, so the position is kept in 1/10000 of that height.
constexpr int kDefaultX = 240;
constexpr int kDefaultY = 7110;
constexpr int kMinScalePct = 60;
constexpr int kMaxScalePct = 250;

struct Config {
    bool Show       = true;
    bool Minimized  = false;
    bool Locked     = false;
    int  ScalePct   = 100;
    int  OpacityPct = 94;
    int  PosX       = kDefaultX;
    int  PosY       = kDefaultY;

    void ResetPlace() {
        PosX     = kDefaultX;
        PosY     = kDefaultY;
        ScalePct = 100;
    }
};

enum class Action { None, Craft, Take, Sort, Stop };

class Bar {
public:
    using Clock = std::chrono::steady_clock;

    Config& Settings() { return m_cfg; }

    // Decides for this frame whether the overlay should take the mouse. `running`: a crafter runs;
    // `startPending`: one starts as soon as the game has the mouse and the focus back.
    bool WantsInput(HWND game, bool running, bool startPending) {
        if (running && !m_wasRunning) m_leftSinceStart = false;
        m_wasRunning = running;

        const bool want = ComputeWant(game, running, startPending);
        if (m_wanted && !want) m_releasedAt = Clock::now();
        m_wanted = want;
        return want;
    }

    // False while the overlay holds the mouse, and shortly after: a click sent now would hit the
    // overlay in place of the game. The host applies the request from its own frame loop.
    bool GameHasMouse() const {
        return !m_wanted && Clock::now() - m_releasedAt >= std::chrono::milliseconds(80);
    }

    bool ShouldShow(const WaystoneCrafter::BarInfo& info, bool running) const {
        return m_cfg.Show && info.StashOpen && (running || info.StashMaps > 0);
    }

    void Hide() {
        m_visible = false;
        m_moving = m_resizing = m_pressed = false;
    }

    // Draws the bar and returns the button pressed. `changed` is set when a setting to save changed.
    Action Draw(const PluginSDK::Context* ctx, HWND game, WaystoneCrafter::Crafter& crafter,
                const WaystoneCrafter::BarInfo& info, bool& changed) {
        RECT client{};
        if (!game || !GetClientRect(game, &client) || client.bottom <= 0) {
            Hide();
            return Action::None;
        }
        const ImVec2 screen(static_cast<float>(client.right), static_cast<float>(client.bottom));
        const bool running = crafter.IsRunning();
        const float scale = static_cast<float>(m_cfg.ScalePct) / 100.f;

        ImVec2 pos(m_cfg.PosX * screen.y / 10000.f, m_cfg.PosY * screen.y / 10000.f);
        if (m_visible) {
            pos.x = (std::max)(0.f, (std::min)(pos.x, screen.x - m_size.x));
            pos.y = (std::max)(0.f, (std::min)(pos.y, screen.y - m_size.y));
        }
        ImGui::SetNextWindowPos(ImVec2(std::floor(pos.x), std::floor(pos.y)));
        ImGui::SetNextWindowBgAlpha(static_cast<float>(m_cfg.OpacityPct) / 100.f);

        CardUi::ScopedTheme theme;
        ImGui::PushStyleColor(ImGuiCol_WindowBg, CardUi::kCardBg);
        ImGui::PushStyleColor(ImGuiCol_Border, (running || info.ToCraft > 0) ? CardUi::kAccentAmber : CardUi::kAccentGreen);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 6.f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(8.f, 8.f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.f * scale, 8.f * scale));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(9.f * scale, 4.f * scale));
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(7.f * scale, 6.f * scale));

        Action action = Action::None;
        if (ImGui::Begin("##WtcStashBar", nullptr,
                         ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                         ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav)) {
            ImGui::SetWindowFontScale(scale);
            if (running)               action = DrawRunning(crafter, changed);
            else if (m_cfg.Minimized)  DrawMinimized(info, changed);
            else                       action = DrawFull(ctx, crafter, info, changed);
            m_pos  = ImGui::GetWindowPos();
            m_size = ImGui::GetWindowSize();
            HandleMoveAndResize(screen, running, changed);
        }
        ImGui::End();
        ImGui::PopStyleVar(6);
        ImGui::PopStyleColor(2);
        m_visible = true;
        return action;
    }

    // Once per finished click on the bar: the click may have moved the focus to the overlay.
    bool TakeClickFinished() {
        if (!m_pressed || ImGui::IsMouseDown(ImGuiMouseButton_Left)) return false;
        m_pressed = false;
        return true;
    }

private:
    bool ComputeWant(HWND game, bool running, bool startPending) {
        if (!m_visible || !game || startPending) return false;

        // Another program in front of the game must keep its own clicks.
        const HWND front = GetForegroundWindow();
        DWORD frontPid = 0;
        if (front) GetWindowThreadProcessId(front, &frontPid);
        if (front != game && frontPid != GetCurrentProcessId()) return false;

        POINT screenPos{};
        if (!GetCursorPos(&screenPos)) return false;
        POINT p = screenPos;
        if (!ScreenToClient(game, &p)) return false;
        const bool inside = p.x >= m_pos.x && p.x < m_pos.x + m_size.x &&
                            p.y >= m_pos.y && p.y < m_pos.y + m_size.y;
        if (!running) return inside || m_moving || m_resizing;

        if (!inside) m_leftSinceStart = true;
        if (!inside || !m_leftSinceStart || Humanizer::IsBusy()) return false;
        // The crafter's own last click can lie under the bar: only the user's mouse counts.
        const POINT last = Humanizer::ClickState().Dst;
        return std::abs(screenPos.x - last.x) > 3 || std::abs(screenPos.y - last.y) > 3;
    }

    Action DrawRunning(const WaystoneCrafter::Crafter& crafter, bool& changed) {
        Action action = Action::None;
        if (CardUi::DangerButton("STOP")) action = Action::Stop;
        if (!m_cfg.Minimized) {
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(crafter.Status().c_str());
        }
        MinimizeButton(changed);
        if (!m_cfg.Minimized) {
            ImGui::TextColored(CardUi::kMutedText, "%s also stops", Hotkeys::StopKeys().c_str());
        }
        return action;
    }

    void DrawMinimized(const WaystoneCrafter::BarInfo& info, bool& changed) {
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Maps %d", info.StashMaps);
        if (info.ToCraft > 0) {
            ImGui::SameLine();
            ImGui::TextColored(CardUi::kAccentAmber, "%d to craft", info.ToCraft);
        }
        MinimizeButton(changed);
    }

    Action DrawFull(const PluginSDK::Context* ctx, WaystoneCrafter::Crafter& crafter,
                    const WaystoneCrafter::BarInfo& info, bool& changed) {
        using namespace WaystoneCrafter;
        Action action = Action::None;
        char label[64];

        ImGui::BeginDisabled(info.ToCraft == 0);
        std::snprintf(label, sizeof(label), "Craft %d###craft", info.ToCraft);
        if (CardUi::PrimaryButton(label)) action = Action::Craft;
        ImGui::EndDisabled();

        ImGui::SameLine();
        ImGui::BeginDisabled(info.ToTake == 0);
        std::snprintf(label, sizeof(label), "Take %d###take", info.ToTake);
        if (ImGui::Button(label)) action = Action::Take;
        ImGui::EndDisabled();

        ImGui::SameLine();
        ImGui::BeginDisabled(info.ToSort == 0);
        if (ImGui::Button("Sort")) action = Action::Sort;
        ImGui::EndDisabled();

        ImGui::SameLine(0.f, ImGui::GetStyle().ItemSpacing.x * 2.5f);
        if (ImGui::ArrowButton("##prev", ImGuiDir_Left)) { crafter.StepLoadout(ctx, -1); changed = true; }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(ImVec4(0.31f, 0.90f, 1.f, 1.f), "%s", crafter.LoadoutLabel().c_str());
        ImGui::SameLine();
        if (ImGui::ArrowButton("##next", ImGuiDir_Right)) { crafter.StepLoadout(ctx, 1); changed = true; }
        MinimizeButton(changed);

        // Pick list: any mix of kinds, with the number of maps each one adds.
        const int kinds      = crafter.Settings().PickKinds;
        const int corruption = crafter.Settings().PickCorruption;
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(CardUi::kMutedText, "Take:");
        for (int i = 0; i < kPickKindCount; ++i) {
            ImGui::SameLine();
            std::snprintf(label, sizeof(label), "%s %d###kind%d", kPickKinds[i].Name, info.KindMatches[i], i);
            if (Chip(label, (kinds & kPickKinds[i].Mask) != 0)) {
                crafter.SetPickList(ctx, kinds ^ kPickKinds[i].Mask, corruption);
                changed = true;
            }
        }
        ImGui::SameLine();
        if (Chip("All", kinds == kPickAll)) {
            crafter.SetPickList(ctx, kinds == kPickAll ? 0 : kPickAll, corruption);
            changed = true;
        }
        ImGui::SameLine();
        if (Chip("Corrupted", corruption != 2)) {
            crafter.SetPickList(ctx, kinds, corruption == 2 ? 0 : 2);
            changed = true;
        }

        ImGui::TextColored(CardUi::kMutedText, "%d maps", info.StashMaps);
        ImGui::SameLine();
        ImGui::TextColored(CardUi::kAccentGreen, "%d ready", info.Ready);
        ImGui::SameLine();
        ImGui::TextColored(CardUi::kAccentRed, "%d corrupted", info.Corrupted);
        ImGui::SameLine();
        if (info.BagFree > 0) ImGui::TextColored(CardUi::kMutedText, "%d free inventory slots", info.BagFree);
        else                  ImGui::TextColored(CardUi::kAccentAmber, "inventory full");
        return action;
    }

    static bool Chip(const char* label, bool on) {
        if (on) {
            ImGui::PushStyleColor(ImGuiCol_Button,        ImVec4(0.12f, 0.36f, 0.46f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.44f, 0.56f, 1.f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive,  ImVec4(0.10f, 0.30f, 0.39f, 1.f));
        } else {
            ImGui::PushStyleColor(ImGuiCol_Text, CardUi::kMutedText);
        }
        const bool clicked = ImGui::Button(label);
        ImGui::PopStyleColor(on ? 3 : 1);
        return clicked;
    }

    void MinimizeButton(bool& changed) {
        ImGui::SameLine(0.f, ImGui::GetStyle().ItemSpacing.x * 2.5f);
        if (ImGui::Button(m_cfg.Minimized ? "+##size" : "-##size")) {
            m_cfg.Minimized = !m_cfg.Minimized;
            changed = true;
        }
    }

    // Drag an empty part of the bar to move it, the bottom-right corner to resize it.
    void HandleMoveAndResize(const ImVec2& screen, bool running, bool& changed) {
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const bool   clicked = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                               ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        if (clicked) m_pressed = true;
        if (m_cfg.Locked || running) {
            m_moving = m_resizing = false;
            return;
        }

        const ImVec2 corner(m_pos.x + m_size.x, m_pos.y + m_size.y);
        const float  grip     = 14.f * (std::max)(1.f, static_cast<float>(m_cfg.ScalePct) / 100.f);
        const bool   canResize = !m_cfg.Minimized;
        const bool   onGrip   = canResize && ImGui::IsWindowHovered() &&
                                (corner.x - mouse.x) + (corner.y - mouse.y) <= grip;
        if (canResize) {
            const float in = 3.f;
            ImGui::GetWindowDrawList()->AddTriangleFilled(
                ImVec2(corner.x - in, corner.y - grip), ImVec2(corner.x - in, corner.y - in),
                ImVec2(corner.x - grip, corner.y - in),
                ImGui::ColorConvertFloat4ToU32((onGrip || m_resizing) ? CardUi::kAccentBlue : CardUi::kMutedText));
        }

        if (clicked && onGrip) {
            m_resizing   = true;
            m_grab       = mouse;
            m_startScale = m_cfg.ScalePct;
            m_startWidth = (std::max)(1.f, m_size.x);
        } else if (clicked && !ImGui::IsAnyItemHovered()) {
            m_moving = true;
            m_grab   = ImVec2(mouse.x - m_pos.x, mouse.y - m_pos.y);
        }

        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            if (m_moving || m_resizing) changed = true;
            m_moving = m_resizing = false;
        } else if (m_resizing) {
            const float factor = (m_startWidth + mouse.x - m_grab.x) / m_startWidth;
            m_cfg.ScalePct = std::clamp(static_cast<int>(std::lround(m_startScale * factor)), kMinScalePct, kMaxScalePct);
        } else if (m_moving) {
            const float x = std::clamp(mouse.x - m_grab.x, 0.f, (std::max)(0.f, screen.x - m_size.x));
            const float y = std::clamp(mouse.y - m_grab.y, 0.f, (std::max)(0.f, screen.y - m_size.y));
            m_cfg.PosX = static_cast<int>(std::lround(x * 10000.f / screen.y));
            m_cfg.PosY = static_cast<int>(std::lround(y * 10000.f / screen.y));
        }
    }

    Config            m_cfg;
    ImVec2            m_pos{};
    ImVec2            m_size{};
    bool              m_visible        = false;
    bool              m_pressed        = false;
    bool              m_moving         = false;
    bool              m_resizing       = false;
    ImVec2            m_grab{};
    int               m_startScale     = 100;
    float             m_startWidth     = 1.f;
    bool              m_wanted         = false;
    bool              m_wasRunning     = false;
    bool              m_leftSinceStart = false;
    Clock::time_point m_releasedAt{};
};

} // namespace StashBar
