// Waystone & Tablet Crafter (POEFixer SDK v6)
//   - Waystone Crafter: crafting, Map Picker and Stash Tab Sorter
//   - Tablet Crafter: crafts tablets until they fit a saved profile, also through a whole stash tab
//   - Tablet Reforger: keep profiles, and the reforge cycle at the Forgemaster's Bench
//   - Hotkeys and the stash bar start and stop them

#include <plugin_sdk/PluginSDK.h>
#include <imgui.h>

#include "CardUi.h"
#include "Hotkeys.h"
#include "InputHumanizer.h"
#include "WaystoneCrafter.h"
#include "TabletCrafter.h"
#include "TabletReforger.h"
#include "StashBar.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

// config/settings.json: module switches, hotkeys, the stash bar and the input timing shared by both
// crafters.
// The key names are MeMyself's, so its settings.json can be copied over as it is.
struct CrafterSettings {
    bool EnableWaystoneCrafter = true;
    bool EnableTabletCrafter   = true;
    bool EnableTabletReforger  = true;

    void Save(const std::filesystem::path& dir, const StashBar::Config& bar) const {
        const auto p = dir / "config" / "settings.json";
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream out(p, std::ios::trunc);
        if (!out.is_open()) return;
        const auto& hc = Humanizer::Get();
        const auto& hk = Hotkeys::Get();
        out << "{\n";
        out << "  \"KeyPick\": "                << hk.Pick << ",\n";
        out << "  \"KeyCraft\": "               << hk.Craft << ",\n";
        out << "  \"KeySort\": "                << hk.Sort << ",\n";
        out << "  \"KeyTablet\": "              << hk.Tablet << ",\n";
        out << "  \"KeyReforge\": "             << hk.Reforge << ",\n";
        out << "  \"KeyStop\": "                << hk.Stop << ",\n";
        out << "  \"StashBarShow\": "           << (bar.Show ? "true" : "false") << ",\n";
        out << "  \"StashBarMinimized\": "      << (bar.Minimized ? "true" : "false") << ",\n";
        out << "  \"StashBarLocked\": "         << (bar.Locked ? "true" : "false") << ",\n";
        out << "  \"StashBarTablets\": "        << (bar.Tablets ? "true" : "false") << ",\n";
        out << "  \"StashBarReforge\": "        << (bar.Reforge ? "true" : "false") << ",\n";
        out << "  \"StashBarScalePct\": "       << bar.ScalePct << ",\n";
        out << "  \"StashBarOpacityPct\": "     << bar.OpacityPct << ",\n";
        out << "  \"StashBarPosX\": "           << bar.PosX << ",\n";
        out << "  \"StashBarPosY\": "           << bar.PosY << ",\n";
        out << "  \"EnableWaystoneCrafter\": "  << (EnableWaystoneCrafter ? "true" : "false") << ",\n";
        out << "  \"EnableTabletCrafter\": "    << (EnableTabletCrafter   ? "true" : "false") << ",\n";
        out << "  \"EnableTabletReforger\": "   << (EnableTabletReforger  ? "true" : "false") << ",\n";
        out << "  \"HumanizerEnabled\": "       << (hc.Enabled ? "true" : "false") << ",\n";
        out << "  \"HumanizerBaseDelayMs\": "   << hc.BaseDelayMs << ",\n";
        out << "  \"HumanizerJitterPct\": "     << hc.DelayJitterPct << ",\n";
        out << "  \"HumanizerCursorMoveMs\": "  << hc.CursorMoveMs << ",\n";
        out << "  \"HumanizerClickJitterPx\": " << hc.ClickJitterPx << ",\n";
        out << "  \"HumanizerHoldSettleMs\": "  << hc.HoldSettleMs << ",\n";
        out << "  \"HumanizerMicroPausePct\": " << hc.MicroPausePct << "\n";
        out << "}\n";
    }

    void Load(const std::filesystem::path& dir, StashBar::Config& bar) {
        std::ifstream in(dir / "config" / "settings.json");
        if (!in.is_open()) return;
        const std::string content((std::istreambuf_iterator<char>(in)),
                                  std::istreambuf_iterator<char>());
        auto valueAt = [&](const char* key) -> size_t {
            const size_t pos = content.find(std::string("\"") + key + "\"");
            if (pos == std::string::npos) return std::string::npos;
            const size_t colon = content.find(':', pos);
            return (colon == std::string::npos) ? colon : content.find_first_not_of(" \t\r\n", colon + 1);
        };
        auto readBool = [&](const char* key, bool& dst) {
            const size_t v = valueAt(key);
            if (v == std::string::npos) return;
            if (content.compare(v, 4, "true") == 0)       dst = true;
            else if (content.compare(v, 5, "false") == 0) dst = false;
        };
        auto readInt = [&](const char* key, int lo, int hi, int& dst) {
            const size_t v = valueAt(key);
            if (v == std::string::npos) return;
            const int n = std::atoi(content.c_str() + v);
            if (n >= lo && n <= hi) dst = n;
        };
        auto readKey = [&](const char* key, bool canClear, int& dst) {
            int vk = dst;
            readInt(key, 0, 0xFE, vk);
            if (Hotkeys::IsAllowed(vk) || (vk == 0 && canClear)) dst = vk;
        };
        auto& hk = Hotkeys::Get();
        readKey("KeyPick",   true,  hk.Pick);
        readKey("KeyCraft",  true,  hk.Craft);
        readKey("KeySort",   true,  hk.Sort);
        readKey("KeyTablet", true,  hk.Tablet);
        readKey("KeyReforge", true, hk.Reforge);
        readKey("KeyStop",   false, hk.Stop);
        readBool("StashBarShow",      bar.Show);
        readBool("StashBarMinimized", bar.Minimized);
        readBool("StashBarLocked",    bar.Locked);
        readBool("StashBarTablets",   bar.Tablets);
        readBool("StashBarReforge",   bar.Reforge);
        readInt("StashBarScalePct",   StashBar::kMinScalePct, StashBar::kMaxScalePct, bar.ScalePct);
        readInt("StashBarOpacityPct", 30, 100,   bar.OpacityPct);
        readInt("StashBarPosX",       0,  60000, bar.PosX);
        readInt("StashBarPosY",       0,  10000, bar.PosY);
        auto& hc = Humanizer::Get();
        readBool("EnableWaystoneCrafter", EnableWaystoneCrafter);
        readBool("EnableTabletCrafter",   EnableTabletCrafter);
        readBool("EnableTabletReforger",  EnableTabletReforger);
        readBool("HumanizerEnabled",      hc.Enabled);
        readInt("HumanizerBaseDelayMs",   100, 600, hc.BaseDelayMs);
        readInt("HumanizerJitterPct",     0,   50,  hc.DelayJitterPct);
        readInt("HumanizerCursorMoveMs",  0,   250, hc.CursorMoveMs);
        readInt("HumanizerClickJitterPx", 0,   10,  hc.ClickJitterPx);
        readInt("HumanizerHoldSettleMs",  12,  60,  hc.HoldSettleMs);
        readInt("HumanizerMicroPausePct", 0,   15,  hc.MicroPausePct);
    }
};

class WaystoneTabletCrafterPlugin : public PluginSDK::Plugin {
public:
    const char* GetName() const override { return "Waystone & Tablet Crafter"; }
    bool        WantsOverlay() const override { return true; }

    void OnEnable(bool /*isGameAttached*/) override {
        BindImGui();
        CraftLog::Open(DirectoryPath());
        m_s.Load(DirectoryPath(), m_bar.Settings());
        m_waystone.Load(DirectoryPath());
        m_tablet.Load(DirectoryPath());
        m_reforger.Load(DirectoryPath());
        m_reforger.ImportChecklists(m_tablet.Settings());
        m_reforger.Enable(ctx());
        m_tablet.SetJudge([this](const PluginSDK::InventoryItem& item, const PluginSDK::ItemMods& mods) {
            auto verdict = m_reforger.Judge(item, mods);
            if (!m_s.EnableTabletReforger) verdict.What = TabletCrafter::Fate::None;
            return verdict;
        });
        m_tablet.SetPlan([this](const PluginSDK::InventoryItem& item, const PluginSDK::ItemMods& mods, bool started) {
            return m_reforger.CraftPlan(item, mods, started);
        });
        ctx()->Log.Info("WaystoneTabletCrafter enabled");
    }

    void OnDisable() override {
        ctx()->Overlay.SetWantsOverlayInput(false);
        m_waystone.Stop();
        m_tablet.Stop();
        SaveSettings();
        m_reforger.Disable(ctx());
        ctx()->Log.Info("WaystoneTabletCrafter disabled");
    }

    void SaveSettings() override {
        m_s.Save(DirectoryPath(), m_bar.Settings());
        m_waystone.Save(DirectoryPath());
        m_tablet.Save(DirectoryPath());
        m_reforger.Save();
    }

    void DrawSettings() override {
        BindImGui();
        CardUi::ScopedTheme theme;

        if (ImGui::BeginTabBar("##CrafterTabs")) {
            if (m_s.EnableWaystoneCrafter && ImGui::BeginTabItem("Waystone Crafter")) {
                m_waystone.DrawSettings(ctx());
                ImGui::EndTabItem();
            }
            if (m_s.EnableTabletCrafter && ImGui::BeginTabItem("Tablet Crafter")) {
                DrawTabletCrafter();
                ImGui::EndTabItem();
            }
            if (UsesReforger() && ImGui::BeginTabItem("Tablet Reforger")) {
                const int before = m_tablet.Settings().TabletTypeFilter;
                int type = before;
                if (m_reforger.DrawSettings(ctx(), type, m_tablet.Tablets(), Hotkeys::Get().Reforge)) {
                    StopAll("Stopped: the reforge cycle starts.");
                    m_reforger.Start(ctx(), type);
                }
                if (type != before) m_tablet.SetType(ctx(), type);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("General")) {
                DrawGeneralSettings();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }

    void DrawUI() override {
        // The cycle opens and closes the stash and sends its own clicks and scans, so nothing else of the
        // plugin runs beside it.
        BindImGui();
        m_reforger.Tick(ctx());
        const auto bag = m_tablet.GetBarInfo();
        m_reforger.DrawStatus(ctx(), bag.BagKeep, bag.BagPartly);
        if (m_reforger.Busy()) {
            m_pending = Start::None;
            m_bar.Hide();
            ctx()->Overlay.SetWantsOverlayInput(false);
            if (!PluginUi::IsCapturingHotkey() && Hotkeys::IsDown(Hotkeys::Get().Stop)) m_reforger.Stop();
            return;
        }
        if (!ctx()->Game.IsInGame()) {
            if (IsRunning()) StopAll("Stopped: not in game.");
            m_pending = Start::None;
            m_bar.Hide();
            ctx()->Overlay.SetWantsOverlayInput(false);
            return;
        }

        const HWND game = ctx()->Game.GetGameWindow();
        HandleHotkeys(game);
        ctx()->Overlay.SetWantsOverlayInput(
            m_bar.WantsInput(game, IsRunning(), m_pending != Start::None));
        RunPendingStart(game);

        Humanizer::Tick();
        // A run pauses while the user's mouse is on the bar, so that Stop can be clicked.
        const bool paused = IsRunning() && !m_bar.GameHasMouse();
        if (m_s.EnableWaystoneCrafter && !paused) m_waystone.Tick(ctx());
        if (m_s.EnableTabletCrafter && !paused)   m_tablet.Tick(ctx());

        const bool barShown = DrawStashBar(game);
        if (m_s.EnableWaystoneCrafter) m_waystone.DrawOverlay(ctx(), !barShown);
        if (m_s.EnableTabletCrafter)   m_tablet.DrawOverlay(ctx(), !barShown, m_bar.Settings().Reforge && UsesReforger());
    }

private:
    void DrawTabletCrafter() {
        const int before = m_tablet.Settings().TabletTypeFilter;
        int type = before;
        const auto action = m_reforger.DrawCraftSettings(ctx(), m_tablet, type, Hotkeys::Get().Tablet);
        if (type != before) m_tablet.SetType(ctx(), type);
        if (action == TabletReforger::Reforger::CraftAction::Stop) {
            StopAll("Stopped by button.");
            m_reforger.Stop();
        } else if (action == TabletReforger::Reforger::CraftAction::Start) {
            StopAll("Stopped: the tablet crafting starts.");
            // The cycle of the whole stash tab waits for the game window itself.
            if (m_reforger.Settings().Craft.Whole) StartTabletCraft();
            else                                   RequestStart(Start::Tablet);
        }
    }

    void StartTabletCraft() {
        const auto& craft = m_reforger.Settings().Craft;
        const int type = m_tablet.Settings().TabletTypeFilter;
        const std::string problem = m_reforger.CraftProblem(type);
        if (!problem.empty()) m_tablet.SetStatus("Not started. " + problem);
        else if (craft.Whole) m_reforger.StartCraft(ctx(), type);
        else                  m_tablet.Start(craft.LeaveOrbs, craft.StopAfter);
    }

    // The host can hand over a different ImGui context for the menu and the overlay.
    void BindImGui() const {
        if (ctx()->ImGuiContext) {
            ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
        }
    }

    enum class Start { None, Pick, Craft, Sort, Tablet, TabletTake, Reforge, ReforgePick };

    // The reforger shares the tablet list and the type filter with the crafter.
    bool UsesReforger() const { return m_s.EnableTabletCrafter && m_s.EnableTabletReforger; }

    bool IsRunning() const { return m_waystone.IsRunning() || m_tablet.IsRunning(); }

    void StopAll(const char* reason) {
        if (m_waystone.IsRunning()) m_waystone.Stop(reason);
        if (m_tablet.IsRunning())   m_tablet.Stop(reason);
        m_pending = Start::None;
    }

    void HandleHotkeys(HWND game) {
        const auto& hk = Hotkeys::Get();
        const bool capturing = PluginUi::IsCapturingHotkey();
        const bool stopDown  = Hotkeys::IsDown(VK_ESCAPE) || (!capturing && Hotkeys::IsDown(hk.Stop));
        if (stopDown && (IsRunning() || m_pending != Start::None)) StopAll("Emergency stop (hotkey).");

        struct Binding { int Vk; Start What; bool Enabled; };
        const Binding bindings[kBindings] = {
            { hk.Pick,   Start::Pick,   m_s.EnableWaystoneCrafter },
            { hk.Craft,  Start::Craft,  m_s.EnableWaystoneCrafter },
            { hk.Sort,   Start::Sort,   m_s.EnableWaystoneCrafter },
            { hk.Tablet, Start::Tablet, m_s.EnableTabletCrafter },
            { hk.Reforge, Start::Reforge, UsesReforger() },
        };
        const bool canStart = !capturing && !stopDown && !IsRunning() && m_pending == Start::None &&
                              game && GetForegroundWindow() == game;
        for (int i = 0; i < kBindings; ++i) {
            const bool down = Hotkeys::IsDown(bindings[i].Vk);
            if (down && !m_keyWasDown[i] && canStart && bindings[i].Enabled && m_pending == Start::None) {
                RequestStart(bindings[i].What);
            }
            m_keyWasDown[i] = down;
        }
    }

    void RequestStart(Start what) {
        m_pending         = what;
        m_pendingDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2000);
    }

    // A click on the bar can leave the focus on the overlay, and a run stops when the game is not in
    // front. So a run starts only once the button is up and the game has the focus and the mouse.
    void RunPendingStart(HWND game) {
        if (m_pending == Start::None) return;
        const bool gameInFront = game && GetForegroundWindow() == game;
        if (!gameInFront || Hotkeys::IsDown(VK_LBUTTON) || !m_bar.GameHasMouse()) {
            if (std::chrono::steady_clock::now() > m_pendingDeadline) {
                const bool tablets = m_pending != Start::Pick && m_pending != Start::Craft && m_pending != Start::Sort;
                const char* text = "Not started: the game window did not get the focus back.";
                m_pending = Start::None;
                if (tablets) m_tablet.SetStatus(text);
                else         m_waystone.SetStatus(text);
            } else if (game && !gameInFront) {
                SetForegroundWindow(game);
            }
            return;
        }
        const Start what = m_pending;
        m_pending = Start::None;
        switch (what) {
        case Start::Pick:       m_waystone.StartPick(); break;
        case Start::Craft:      m_waystone.Start();     break;
        case Start::Sort:       m_waystone.StartSort(); break;
        case Start::Tablet:     StartTabletCraft();     break;
        case Start::TabletTake: m_tablet.StartTake();   break;
        case Start::ReforgePick: m_tablet.StartPickReforge(ctx()); break;
        case Start::Reforge:    m_reforger.Start(ctx(), m_tablet.Settings().TabletTypeFilter); break;
        case Start::None:       break;
        }
    }

    bool DrawStashBar(HWND game) {
        StashBar::Source src{ m_waystone, m_tablet, {}, {} };
        if (m_s.EnableWaystoneCrafter) src.MapInfo    = m_waystone.GetBarInfo();
        if (m_s.EnableTabletCrafter)   src.TabletInfo = m_tablet.GetBarInfo();
        src.Profiles = &m_reforger;
        if (UsesReforger())            src.Reforger   = &m_reforger;
        const auto mode = m_bar.ChooseMode(src);
        if (mode == StashBar::Mode::Hidden) {
            m_bar.Hide();
            return false;
        }
        const bool tablets = mode == StashBar::Mode::Tablets;
        bool changed = false;
        switch (m_bar.Draw(ctx(), game, mode, src, changed)) {
        case StashBar::Action::Craft: RequestStart(tablets ? Start::Tablet : Start::Craft);    break;
        case StashBar::Action::Take:  RequestStart(tablets ? Start::TabletTake : Start::Pick); break;
        case StashBar::Action::Sort:  RequestStart(Start::Sort);  break;
        case StashBar::Action::Reforge:     RequestStart(Start::Reforge);     break;
        case StashBar::Action::PickReforge: RequestStart(Start::ReforgePick); break;
        case StashBar::Action::Stop:  StopAll("Stopped by button."); break;
        case StashBar::Action::None:  break;
        }
        if (changed) SaveSettings();
        if (m_bar.TakeClickFinished() && !ctx()->Game.IsMenuVisible() && GetForegroundWindow() != game) {
            SetForegroundWindow(game);
        }
        return true;
    }

    void DrawHotkeyRow(const char* label, const char* id, int& vk, bool canClear) {
        CardUi::RowLabel(label, 125.f);
        const int before = vk;
        if (PluginUi::HotkeyCapture(id, &vk, nullptr, canClear)) {
            if (vk != 0 && !Hotkeys::IsAllowed(vk)) {
                vk = before;
                m_keyRejected = true;
            } else {
                m_keyRejected = false;
                SaveSettings();
            }
        }
    }

    void DrawHotkeyCard() {
        auto& hk = Hotkeys::Get();
        if (CardUi::BeginCard("##HotkeyCard", "Hotkeys",
                "Click a field, then press a key or a mouse button. Avoid letters: they also trigger while you type in chat.")) {
            DrawHotkeyRow("Pick maps",       "##hkPick",   hk.Pick,   true);
            DrawHotkeyRow("Craft waystones", "##hkCraft",  hk.Craft,  true);
            DrawHotkeyRow("Sort tab",        "##hkSort",   hk.Sort,   true);
            DrawHotkeyRow("Craft tablets",   "##hkTablet", hk.Tablet, true);
            DrawHotkeyRow("Reforge tablets", "##hkReforge", hk.Reforge, true);
            DrawHotkeyRow("Stop",            "##hkStop",   hk.Stop,   false);
            ImGui::SameLine();
            ImGui::TextColored(CardUi::kMutedText, "+ Esc, always");

            const int keys[] = { hk.Pick, hk.Craft, hk.Sort, hk.Tablet, hk.Reforge, hk.Stop };
            bool shared = false;
            for (int i = 0; i < 6; ++i) {
                for (int j = i + 1; j < 6; ++j) shared = shared || (keys[i] != 0 && keys[i] == keys[j]);
            }
            if (shared) ImGui::TextColored(CardUi::kAccentAmber, "Two actions share a key. Only the upper one starts.");
            if (m_keyRejected) {
                ImGui::TextColored(CardUi::kAccentAmber, "Shift, Ctrl and the left and right mouse buttons are used by the crafter itself.");
            }
            ImGui::TextColored(CardUi::kMutedText, "Hotkeys work only while the game is in front.");
        }
        CardUi::EndCard();
    }

    void DrawStashBarCard() {
        auto& bar = m_bar.Settings();
        if (CardUi::BeginCard("##StashBarCard", "Stash Bar",
                "Buttons under the stash grid. The bar shows while the stash is open and the open tab has maps or tablets, and on a currency tab when the inventory has some to craft.")) {
            ImGui::Checkbox("Show the bar", &bar.Show);
            ImGui::Checkbox("Minimized", &bar.Minimized);
            ImGui::Checkbox("Lock position and size", &bar.Locked);
            CardUi::RowLabel("Size", 85.f);
            ImGui::SliderInt("##barScale", &bar.ScalePct, StashBar::kMinScalePct, StashBar::kMaxScalePct, "%d%%",
                             ImGuiSliderFlags_AlwaysClamp);
            CardUi::RowLabel("Opacity", 85.f);
            ImGui::SliderInt("##barOpacity", &bar.OpacityPct, 30, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp);
            if (ImGui::Button("Reset position and size")) bar.ResetPlace();
            ImGui::TextColored(CardUi::kMutedText, "In game: drag the bar to move it, its corner to resize.");
        }
        CardUi::EndCard();
    }

    void DrawGeneralSettings() {
        {
            CardUi::TwoColLayout cols("##GeneralCols");
            DrawHotkeyCard();
            cols.NextColumn();
            DrawStashBarCard();
        }

        if (CardUi::BeginCard("##ModulesCard", "Modules",
                "A disabled module hides its tab, its overlay and its hotkeys.")) {
            if (ImGui::Checkbox("Waystone Crafter", &m_s.EnableWaystoneCrafter) && !m_s.EnableWaystoneCrafter) {
                m_waystone.Stop();
            }
            if (ImGui::Checkbox("Tablet Crafter", &m_s.EnableTabletCrafter) && !m_s.EnableTabletCrafter) {
                m_tablet.Stop();
                m_reforger.Stop();
            }
            ImGui::BeginDisabled(!m_s.EnableTabletCrafter);
            if (ImGui::Checkbox("Tablet Reforger", &m_s.EnableTabletReforger) && !m_s.EnableTabletReforger) {
                m_reforger.Stop();
            }
            ImGui::EndDisabled();
        }
        CardUi::EndCard();

        if (CardUi::BeginCard("##HumanCard", "Global Input Humanizer",
                "Applies natural timing, cursor glide, and click jitter across Waystone, Tablet, Picker, and Sorter.")) {
            auto& hc = Humanizer::Get();
            ImGui::Checkbox("Enable Global Humanizer", &hc.Enabled);
            ImGui::BeginDisabled(!hc.Enabled);
            CardUi::RowLabel("Base delay", 115.f);
            ImGui::SliderInt("##hBase", &hc.BaseDelayMs, 100, 600, "%d ms");
            CardUi::RowLabel("Delay jitter", 115.f);
            ImGui::SliderInt("##hJit", &hc.DelayJitterPct, 0, 50, "+/- %d%%");
            CardUi::RowLabel("Cursor glide", 115.f);
            ImGui::SliderInt("##hGlide", &hc.CursorMoveMs, 0, 250, hc.CursorMoveMs == 0 ? "Instant" : "%d ms");
            CardUi::RowLabel("Click jitter", 115.f);
            ImGui::SliderInt("##hClick", &hc.ClickJitterPx, 0, 10, "+/- %d px");
            CardUi::RowLabel("Hold settle", 115.f);
            ImGui::SliderInt("##hSettle", &hc.HoldSettleMs, 12, 60, "%d ms");
            CardUi::RowLabel("Micro-pause", 115.f);
            ImGui::SliderInt("##hPause", &hc.MicroPausePct, 0, 15, "%d%% chance");
            ImGui::EndDisabled();
        }
        CardUi::EndCard();
    }

    CrafterSettings          m_s;
    WaystoneCrafter::Crafter m_waystone;
    static constexpr int     kBindings = 5;
    TabletCrafter::Crafter   m_tablet;
    TabletReforger::Reforger m_reforger;
    StashBar::Bar            m_bar;
    Start                    m_pending = Start::None;
    std::chrono::steady_clock::time_point m_pendingDeadline{};
    bool                     m_keyWasDown[kBindings]{};
    bool                     m_keyRejected = false;
};

extern "C" PLUGIN_API PluginSDK::Plugin* CreatePlugin() {
    return new WaystoneTabletCrafterPlugin();
}

extern "C" PLUGIN_API void DestroyPlugin(PluginSDK::Plugin* p) {
    delete p;
}

POEFIXER_PLUGIN_INFO(
    "WaystoneTabletCrafter",
    "Waystone & Tablet Crafter",
    "1.3.0",
    "satriop271",
    "Crafts waystones and precursor tablets, reforges the tablets you do not keep, picks maps from the stash and sorts waystones into tabs.")
