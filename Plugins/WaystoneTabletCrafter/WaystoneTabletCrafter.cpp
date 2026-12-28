// Waystone & Tablet Crafter (POEFixer SDK v6)
//   - Waystone Crafter: crafting, Map Picker and Stash Tab Sorter
//   - Tablet Crafter: per-tablet-type profiles with a target mod checklist

#include <plugin_sdk/PluginSDK.h>
#include <imgui.h>

#include "CardUi.h"
#include "InputHumanizer.h"
#include "WaystoneCrafter.h"
#include "TabletCrafter.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

// config/settings.json: module switches and the input timing shared by both crafters.
// The key names are MeMyself's, so its settings.json can be copied over as it is.
struct CrafterSettings {
    bool EnableWaystoneCrafter = true;
    bool EnableTabletCrafter   = true;

    void Save(const std::filesystem::path& dir) const {
        const auto p = dir / "config" / "settings.json";
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream out(p, std::ios::trunc);
        if (!out.is_open()) return;
        const auto& hc = Humanizer::Get();
        out << "{\n";
        out << "  \"EnableWaystoneCrafter\": "  << (EnableWaystoneCrafter ? "true" : "false") << ",\n";
        out << "  \"EnableTabletCrafter\": "    << (EnableTabletCrafter   ? "true" : "false") << ",\n";
        out << "  \"HumanizerEnabled\": "       << (hc.Enabled ? "true" : "false") << ",\n";
        out << "  \"HumanizerBaseDelayMs\": "   << hc.BaseDelayMs << ",\n";
        out << "  \"HumanizerJitterPct\": "     << hc.DelayJitterPct << ",\n";
        out << "  \"HumanizerCursorMoveMs\": "  << hc.CursorMoveMs << ",\n";
        out << "  \"HumanizerClickJitterPx\": " << hc.ClickJitterPx << ",\n";
        out << "  \"HumanizerHoldSettleMs\": "  << hc.HoldSettleMs << ",\n";
        out << "  \"HumanizerMicroPausePct\": " << hc.MicroPausePct << "\n";
        out << "}\n";
    }

    void Load(const std::filesystem::path& dir) {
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
        auto& hc = Humanizer::Get();
        readBool("EnableWaystoneCrafter", EnableWaystoneCrafter);
        readBool("EnableTabletCrafter",   EnableTabletCrafter);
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
        m_s.Load(DirectoryPath());
        m_waystone.Load(DirectoryPath());
        m_tablet.Load(DirectoryPath());
        ctx()->Log.Info("WaystoneTabletCrafter enabled");
    }

    void OnDisable() override {
        m_waystone.Stop();
        m_tablet.Stop();
        SaveSettings();
        ctx()->Log.Info("WaystoneTabletCrafter disabled");
    }

    void SaveSettings() override {
        m_s.Save(DirectoryPath());
        m_waystone.Save(DirectoryPath());
        m_tablet.Save(DirectoryPath());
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
                m_tablet.DrawSettings(ctx());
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
        if (!ctx()->Game.IsInGame()) return;
        BindImGui();

        Humanizer::Tick();
        if (m_s.EnableWaystoneCrafter) {
            m_waystone.Tick(ctx());
            m_waystone.DrawOverlay(ctx());
        }
        if (m_s.EnableTabletCrafter) {
            m_tablet.Tick(ctx());
            m_tablet.DrawOverlay(ctx());
        }
    }

private:
    // The host can hand over a different ImGui context for the menu and the overlay.
    void BindImGui() const {
        if (ctx()->ImGuiContext) {
            ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
        }
    }

    void DrawGeneralSettings() {
        if (CardUi::BeginCard("##ModulesCard", "Modules",
                "A disabled module hides its tab, its overlay and its hotkeys.")) {
            if (ImGui::Checkbox("Waystone Crafter", &m_s.EnableWaystoneCrafter) && !m_s.EnableWaystoneCrafter) {
                m_waystone.Stop();
            }
            if (ImGui::Checkbox("Tablet Crafter", &m_s.EnableTabletCrafter) && !m_s.EnableTabletCrafter) {
                m_tablet.Stop();
            }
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
    TabletCrafter::Crafter   m_tablet;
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
    "1.0.0",
    "satriop271",
    "Crafts waystones and precursor tablets, picks maps from the stash and sorts waystones into tabs.")
