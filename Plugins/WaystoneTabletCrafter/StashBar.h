// File: Plugins/WaystoneTabletCrafter/StashBar.h
//
// The clickable bar under the stash grid. It shows while the stash is open and the open tab holds
// waystones or tablets, or while the tab holds craft currency and the inventory has something to craft.
// With both waystones and tablets, a switch chooses which of them the bar is for. The overlay takes the mouse only while the cursor is on the bar, and never while a
// crafter is sending a click, so the game gets every other click.

#pragma once

#include "TabletCrafter.h"
#include "TabletReforger.h"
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
    bool Tablets    = false;   // the side of the Maps / Tablets switch
    bool Reforge    = false;   // the side of the Craft / Reforge switch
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

enum class Action { None, Craft, Take, Sort, Reforge, PickReforge, Stop };
enum class Mode { Hidden, Maps, Tablets };

// The crafters and their counts for this frame. A disabled crafter keeps empty counts.
struct Source {
    WaystoneCrafter::Crafter& Maps;
    TabletCrafter::Crafter&   Tablets;
    WaystoneCrafter::BarInfo  MapInfo;
    TabletCrafter::BarInfo    TabletInfo;
    TabletReforger::Reforger* Reforger = nullptr;   // null: switched off
    TabletReforger::Reforger* Profiles = nullptr;   // the same, always there: the tablet crafter's settings

    bool HasMaps() const    { return MapInfo.StashOpen && MapInfo.StashMaps > 0; }
    bool HasTablets() const { return TabletInfo.StashOpen && TabletInfo.AllTablets > 0; }

    // A tab with currency only: the bar crafts what is in the inventory.
    bool CurrencyTab() const {
        return !HasMaps() && !HasTablets() && (MapInfo.Orbs.InStash || TabletInfo.Orbs.InStash);
    }
    bool OfferMaps() const {
        return HasMaps() || (CurrencyTab() && MapInfo.StashOpen && MapInfo.BagToCraft > 0);
    }
    bool OfferTablets() const {
        return HasTablets() || (CurrencyTab() && TabletInfo.StashOpen && TabletInfo.AllBagToCraft > 0);
    }
};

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

    // A running crafter keeps the bar while the stash is open. Otherwise the open tab decides.
    Mode ChooseMode(const Source& src) const {
        if (!m_cfg.Show) return Mode::Hidden;
        if (src.Maps.IsRunning())    return src.MapInfo.StashOpen ? Mode::Maps : Mode::Hidden;
        if (src.Tablets.IsRunning()) return src.TabletInfo.StashOpen ? Mode::Tablets : Mode::Hidden;
        if (src.OfferMaps() && src.OfferTablets()) return m_cfg.Tablets ? Mode::Tablets : Mode::Maps;
        if (src.OfferTablets()) return Mode::Tablets;
        return src.OfferMaps() ? Mode::Maps : Mode::Hidden;
    }

    void Hide() {
        m_visible = false;
        m_moving = m_resizing = m_pressed = false;
    }

    // Draws the bar and returns the button pressed. `changed` is set when a setting to save changed.
    Action Draw(const PluginSDK::Context* ctx, HWND game, Mode mode, Source& src, bool& changed) {
        RECT client{};
        if (!game || !GetClientRect(game, &client) || client.bottom <= 0) {
            Hide();
            return Action::None;
        }
        const ImVec2 screen(static_cast<float>(client.right), static_cast<float>(client.bottom));
        const bool tablets = mode == Mode::Tablets;
        const bool running = src.Maps.IsRunning() || src.Tablets.IsRunning();
        const int  toCraft = tablets ? src.TabletInfo.ToCraft : src.MapInfo.ToCraft;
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
        ImGui::PushStyleColor(ImGuiCol_Border, (running || toCraft > 0) ? CardUi::kAccentAmber : CardUi::kAccentGreen);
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
            if (running)               action = DrawRunning(tablets ? src.Tablets.Status() : src.Maps.Status(), changed);
            else if (m_cfg.Minimized)  DrawMinimized(tablets, src, changed);
            else if (src.CurrencyTab()) action = DrawCurrencyTab(ctx, tablets, src, changed);
            else if (tablets)          action = DrawTablets(ctx, src, changed);
            else                       action = DrawMaps(ctx, src, changed);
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

    Action DrawRunning(const std::string& status, bool& changed) {
        Action action = Action::None;
        if (CardUi::DangerButton("STOP")) action = Action::Stop;
        if (!m_cfg.Minimized) {
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(status.c_str());
        }
        MinimizeButton(changed);
        if (!m_cfg.Minimized) {
            ImGui::TextColored(CardUi::kMutedText, "%s also stops", Hotkeys::StopKeys().c_str());
        }
        return action;
    }

    void DrawMinimized(bool tablets, const Source& src, bool& changed) {
        const int toCraft = tablets ? src.TabletInfo.ToCraft : src.MapInfo.ToCraft;
        ImGui::AlignTextToFramePadding();
        if (src.CurrencyTab()) ImGui::TextUnformatted(tablets ? "Tablets in inventory" : "Maps in inventory");
        else if (tablets)      ImGui::Text("Tablets %d", src.TabletInfo.Tablets);
        else                   ImGui::Text("Maps %d", src.MapInfo.StashMaps);
        if (toCraft > 0) {
            ImGui::SameLine();
            ImGui::TextColored(CardUi::kAccentAmber, "%d to craft", toCraft);
        }
        if (tablets && src.TabletInfo.Hits > 0) {
            ImGui::SameLine();
            ImGui::TextColored(CardUi::kAccentGreen, "%d hits", src.TabletInfo.Hits);
        }
        MinimizeButton(changed);
    }

    // Only when there are both.
    void DrawSwitch(const Source& src, bool& changed) {
        if (!src.OfferMaps() || !src.OfferTablets()) return;
        char label[64];
        const bool bag = src.CurrencyTab();
        const bool tablets = m_cfg.Tablets;
        std::snprintf(label, sizeof(label), "Maps %d###maps", bag ? src.MapInfo.BagToCraft : src.MapInfo.StashMaps);
        if (Chip(label, !tablets) && tablets) { m_cfg.Tablets = false; changed = true; }
        ImGui::SameLine(0.f, 2.f);
        std::snprintf(label, sizeof(label), "Tablets %d###tablets",
                      bag ? src.TabletInfo.AllBagToCraft : src.TabletInfo.AllTablets);
        if (Chip(label, tablets) && !tablets) { m_cfg.Tablets = true; changed = true; }
        ImGui::SameLine(0.f, ImGui::GetStyle().ItemSpacing.x * 2.5f);
    }

    // The Craft button and what it works on. A currency tab has nothing to craft in it, so it offers
    // the inventory alone.
    // `batches`: the tablet crafter's settings, where the whole stash tab can be chosen instead.
    template <class CrafterT, class InfoT>
    static bool CraftButton(const PluginSDK::Context* ctx, CrafterT& crafter, const InfoT& info,
                            bool currencyTab, bool& changed, TabletReforger::Reforger* batches = nullptr, int type = 0) {
        char label[64];
        const bool whole = batches && batches->Settings().Craft.Whole;
        ImGui::BeginDisabled(whole ? !batches->CraftProblem(type).empty() : info.ToCraft == 0);
        if (whole) std::snprintf(label, sizeof(label), "Craft all###craft");
        else       std::snprintf(label, sizeof(label), "Craft %d###craft", info.ToCraft);
        const bool clicked = CardUi::PrimaryButton(label);
        ImGui::EndDisabled();
        if (whole && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
            const std::string problem = batches->CraftProblem(type);
            ImGui::SetTooltip("%s", problem.empty() ? "Takes the tablets of the Tablets page in batches, crafts them and puts them away."
                                                    : problem.c_str());
        }

        const bool bag   = !whole && crafter.Settings().CraftInventory;
        const bool stash = !whole && crafter.Settings().CraftOpenStash;
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(CardUi::kMutedText, "from");
        ImGui::SameLine();
        std::snprintf(label, sizeof(label), "Inventory %d###bag", info.BagToCraft);
        if (Chip(label, bag)) {
            crafter.SetCraftFrom(ctx, !bag, stash);
            if (batches) batches->Settings().Craft.Whole = false;
            changed = true;
        }
        if (!currencyTab) {
            ImGui::SameLine();
            std::snprintf(label, sizeof(label), "Stash tab %d###stash", info.StashToCraft);
            if (Chip(label, stash)) {
                crafter.SetCraftFrom(ctx, bag, !stash);
                if (batches) batches->Settings().Craft.Whole = false;
                changed = true;
            }
        }
        if (batches) {
            ImGui::SameLine();
            if (Chip("Whole stash tab###whole", whole) && !whole) {
                batches->Settings().Craft.Whole = true;
                changed = true;
            }
        }
        return clicked;
    }

    static bool TakeButton(int toTake) {
        char label[64];
        ImGui::SameLine(0.f, ImGui::GetStyle().ItemSpacing.x * 2.5f);
        ImGui::BeginDisabled(toTake == 0);
        std::snprintf(label, sizeof(label), "Take %d###take", toTake);
        const bool clicked = ImGui::Button(label);
        ImGui::EndDisabled();
        return clicked;
    }

    // Arrows around the tablet type. Returns the step to take after the bar is drawn.
    static int TypeSelector(int type) {
        // The name keeps the width of the longest one, so that the arrows stay under the mouse.
        float nameWidth = 0.f;
        for (const char* name : TabletCrafter::kTabletTypeNames) {
            nameWidth = (std::max)(nameWidth, ImGui::CalcTextSize(name).x);
        }
        int step = 0;
        ImGui::SameLine(0.f, ImGui::GetStyle().ItemSpacing.x * 2.5f);
        if (ImGui::ArrowButton("##prev", ImGuiDir_Left)) step = -1;
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        const float nameX = ImGui::GetCursorPosX();
        ImGui::TextColored(ImVec4(0.31f, 0.90f, 1.f, 1.f), "%s", TabletCrafter::kTabletTypeNames[type]);
        ImGui::SameLine(nameX + nameWidth + ImGui::GetStyle().ItemSpacing.x);
        if (ImGui::ArrowButton("##next", ImGuiDir_Right)) step = 1;
        return step;
    }

    static int TabletType(const TabletCrafter::Crafter& crafter) {
        return std::clamp(crafter.Settings().TabletTypeFilter, 0, TabletCrafter::kTabletProfileCount);
    }

    // The currency in reach. An orb that the next step needs and that is missing shows in amber.
    static void OrbText(const WaystoneCrafter::OrbStock& orbs, bool tablets) {
        ImGui::TextColored(CardUi::kMutedText, "Currency:");
        for (int i = 0; i < WaystoneCrafter::kCraftOrbCount; ++i) {
            const auto& orb = WaystoneCrafter::kCraftOrbs[i];
            const bool missing = orbs.Count[i] == 0 && orbs.Needed[i];
            if ((tablets && !orb.ForTablets) || (orbs.Count[i] == 0 && !missing)) continue;
            ImGui::SameLine();
            if (missing) ImGui::TextColored(CardUi::kAccentAmber, "no %s", orb.Short);
            else         ImGui::Text("%s %d", orb.Short, orbs.Count[i]);
        }
    }

    Action DrawCurrencyTab(const PluginSDK::Context* ctx, bool tablets, Source& src, bool& changed) {
        bool craft = false;
        int  step  = 0;
        DrawSwitch(src, changed);
        if (tablets) {
            craft = CraftButton(ctx, src.Tablets, src.TabletInfo, true, changed, src.Profiles, TabletType(src.Tablets));
            step  = TypeSelector(TabletType(src.Tablets));
        } else {
            craft = CraftButton(ctx, src.Maps, src.MapInfo, true, changed);
            if (!src.OfferTablets()) {
                ImGui::SameLine(0.f, ImGui::GetStyle().ItemSpacing.x * 2.5f);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted("Maps");
            }
        }
        MinimizeButton(changed);
        OrbText(tablets ? src.TabletInfo.Orbs : src.MapInfo.Orbs, tablets);
        if (step != 0) {
            src.Tablets.StepType(ctx, step);
            changed = true;
        }
        return craft ? Action::Craft : Action::None;
    }

    static void InventoryText(int bagFree) {
        ImGui::SameLine();
        if (bagFree > 0) ImGui::TextColored(CardUi::kMutedText, "%d free inventory slots", bagFree);
        else             ImGui::TextColored(CardUi::kAccentAmber, "inventory full");
    }

    Action DrawMaps(const PluginSDK::Context* ctx, Source& src, bool& changed) {
        using namespace WaystoneCrafter;
        Crafter& crafter = src.Maps;
        const WaystoneCrafter::BarInfo& info = src.MapInfo;
        char label[64];

        DrawSwitch(src, changed);
        Action action = Action::None;
        if (CraftButton(ctx, crafter, info, false, changed)) action = Action::Craft;
        if (TakeButton(info.ToTake)) action = Action::Take;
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
        InventoryText(info.BagFree);
        return action;
    }

    Action DrawTablets(const PluginSDK::Context* ctx, Source& src, bool& changed) {
        using namespace WaystoneCrafter;
        TabletCrafter::Crafter& crafter = src.Tablets;
        const TabletCrafter::BarInfo& info = src.TabletInfo;
        char label[64];

        DrawSwitch(src, changed);
        if (src.Reforger) {
            if (Chip("Craft###sideCraft", !m_cfg.Reforge) && m_cfg.Reforge)    { m_cfg.Reforge = false; changed = true; }
            ImGui::SameLine(0.f, 2.f);
            if (Chip("Reforge###sideReforge", m_cfg.Reforge) && !m_cfg.Reforge) { m_cfg.Reforge = true;  changed = true; }
            ImGui::SameLine(0.f, ImGui::GetStyle().ItemSpacing.x * 2.5f);
            if (m_cfg.Reforge) return DrawReforge(ctx, src, changed);
        }
        Action action = Action::None;
        if (CraftButton(ctx, crafter, info, false, changed, src.Profiles, TabletType(crafter))) action = Action::Craft;
        if (TakeButton(info.ToTake)) action = Action::Take;
        const int type = TabletType(crafter);
        const int step = TypeSelector(type);
        MinimizeButton(changed);

        // Take list: any mix of kinds, with the number of tablets of each.
        const int  kinds     = crafter.Settings().TakeKinds;
        const bool corrupted = crafter.Settings().TakeCorrupted;
        const bool onlyHits  = crafter.Settings().TakeOnlyHits;
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(CardUi::kMutedText, "Take:");
        for (int i = 0; i < kPickKindCount; ++i) {
            ImGui::SameLine();
            std::snprintf(label, sizeof(label), "%s %d###kind%d", kPickKinds[i].Name, info.KindMatches[i], i);
            if (Chip(label, (kinds & kPickKinds[i].Mask) != 0)) {
                crafter.SetTakeList(kinds ^ kPickKinds[i].Mask, corrupted, onlyHits);
                changed = true;
            }
        }
        ImGui::SameLine();
        if (Chip("All", kinds == kPickAll)) {
            crafter.SetTakeList(kinds == kPickAll ? 0 : kPickAll, corrupted, onlyHits);
            changed = true;
        }
        ImGui::SameLine();
        if (Chip("Corrupted", corrupted)) {
            crafter.SetTakeList(kinds, !corrupted, onlyHits);
            changed = true;
        }
        ImGui::SameLine();
        std::snprintf(label, sizeof(label), "Only hits %d###hits", info.HitMatches);
        if (Chip(label, onlyHits)) {
            crafter.SetTakeList(kinds, corrupted, !onlyHits);
            changed = true;
        }

        if (type == 0) ImGui::TextColored(CardUi::kMutedText, "%d tablets", info.Tablets);
        else           ImGui::TextColored(CardUi::kMutedText, "%d %s tablets", info.Tablets, TabletCrafter::kTabletTypeNames[type]);
        ImGui::SameLine();
        ImGui::TextColored(CardUi::kAccentGreen, "%d hits", info.Hits);
        ImGui::SameLine();
        ImGui::TextColored(CardUi::kAccentRed, "%d corrupted", info.Corrupted);
        InventoryText(info.BagFree);

        if (step != 0) {
            crafter.StepType(ctx, step);
            changed = true;
        }
        return action;
    }

    Action DrawReforge(const PluginSDK::Context* ctx, Source& src, bool& changed) {
        TabletCrafter::Crafter& crafter = src.Tablets;
        const TabletCrafter::BarInfo& info = src.TabletInfo;
        auto& cfg = src.Reforger->Settings();
        const int type = TabletType(crafter);
        const bool ready = src.Reforger->CanStart(type);
        char label[64];

        Action action = Action::None;
        ImGui::BeginDisabled(!ready);
        if (CardUi::PrimaryButton("Start cycle###cycle")) action = Action::Reforge;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(info.ToPick == 0);
        std::snprintf(label, sizeof(label), "Pick %d###pick", info.ToPick);
        if (ImGui::Button(label)) action = Action::PickReforge;
        ImGui::EndDisabled();
        const int step = TypeSelector(type);
        MinimizeButton(changed);

        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(CardUi::kMutedText, "Reforge:");
        ImGui::SameLine();
        std::snprintf(label, sizeof(label), "Magic %d###magic", info.Reforge[0]);
        if (Chip(label, cfg.Magic)) { cfg.Magic = !cfg.Magic; changed = true; }
        ImGui::SameLine();
        std::snprintf(label, sizeof(label), "Rare %d###rare", info.Reforge[1]);
        if (Chip(label, cfg.Rare)) { cfg.Rare = !cfg.Rare; changed = true; }
        ImGui::SameLine();
        ImGui::TextColored(CardUi::kMutedText, "Uses left at least");
        ImGui::SameLine();
        if (ImGui::Button("-##uses") && cfg.MinUses > 1)  { --cfg.MinUses; changed = true; }
        ImGui::SameLine();
        ImGui::Text("%d", cfg.MinUses);
        ImGui::SameLine();
        if (ImGui::Button("+##uses") && cfg.MinUses < 10) { ++cfg.MinUses; changed = true; }

        ImGui::TextColored(CardUi::kMutedText, "This tab:");
        ImGui::SameLine();
        ImGui::TextColored(CardUi::kAccentGreen, "%d keep", info.Keep);
        ImGui::SameLine();
        ImGui::TextColored(CardUi::kAccentRed, "%d reforge", info.Reforge[0] + info.Reforge[1]);
        if (info.NoProfile > 0) {
            ImGui::SameLine();
            ImGui::TextColored(CardUi::kMutedText, "%d without a profile", info.NoProfile);
        }
        InventoryText(info.BagFree);
        if (info.BagKeep + info.BagPartly > 0) {
            ImGui::TextColored(CardUi::kMutedText, "Inventory:");
            ImGui::SameLine();
            ImGui::TextColored(CardUi::kAccentGreen, "%d keep", info.BagKeep);
            ImGui::SameLine();
            ImGui::TextColored(CardUi::kAccentAmber, "%d with some of your mods", info.BagPartly);
        }
        if (!ready) {
            ImGui::TextColored(CardUi::kAccentAmber, cfg.RarityMask() == 0
                ? "Choose Magic or Rare." : "No keep profile yet: add one in the plugin's Tablet Reforger tab.");
        }

        if (step != 0) {
            crafter.StepType(ctx, step);
            changed = true;
        }
        return action;
    }

    static bool Chip(const char* label, bool on) { return CardUi::Chip(label, on); }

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
