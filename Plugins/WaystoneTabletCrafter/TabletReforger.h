// File: Plugins/WaystoneTabletCrafter/TabletReforger.h
//
// Saved keep profiles for every tablet type, the cycle that reforges the rest at the Forgemaster's Bench, and
// the Tablet Crafter's run through the whole stash tab. The cycle itself is in reforge/ (from POEFixer's
// TabletReforge, GPL-3.0); this file has the profiles, both settings pages and what the stash bar needs.

#pragma once

#include "CardUi.h"
#include "CraftLog.h"
#include "LoopCrafter.h"
#include "OrbChoice.h"
#include "TabletCrafter.h"

#include "reforge/TabletReforgeController.h"
#include "reforge/lang_en.generated.h"
#include <plugin_sdk/PluginInfoWindow.h>

#include "lib/nlohmann/json.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace TabletReforgeText {
inline const char* EnglishText(const char* key) {
    if (!key) return "";
    // kPluginLangEn is sorted by key.
    const auto* it = std::lower_bound(std::begin(kPluginLangEn), std::end(kPluginLangEn), key,
        [](const PluginSDK::I18n::Entry& e, const char* k) { return std::strcmp(e.key, k) < 0; });
    return (it != std::end(kPluginLangEn) && std::strcmp(it->key, key) == 0) ? it->text : key;
}
} // namespace TabletReforgeText

namespace TabletReforger {

using TabletCrafter::Fate;
using TabletCrafter::kTabletProfileCount;
using TabletHelperConfig::KeepMod;
using TabletHelperConfig::KeepProfile;

constexpr int   kNameLimit = 40;
constexpr int   kMaxCraftMatched = 3;
constexpr int   kMaxLeaveOrbs    = 999;
constexpr int   kMaxStopAfter    = 60;
constexpr float kTickGap   = 4.f;    // between the tick box of a profile and its name

// The cycle's key of each tablet type, in the order of the crafter's types.
inline constexpr std::array<const char*, kTabletProfileCount> kTypeKeys = {
    "Ritual", "Breach", "Delirium", "Expedition", "Irradiated", "Overseer", "Abyss", "Temple"
};

inline int TypeIndex(const std::string& key) {
    for (int i = 0; i < kTabletProfileCount; ++i) {
        if (key == kTypeKeys[i]) return i;
    }
    return -1;
}

// The Tablet Crafter's settings. The profiles, the orbs' stash tab, the Tablets page and the stash speed are
// the Reforger's.
struct CraftConfig {
    bool     Whole    = true;     // the whole Tablets page in batches, else what is open now
    int      Kinds    = 7;        // bits by rarity: normal, magic, rare that is not full
    bool     Identify = true;
    OrbRules Orbs{ true, true, true, 1, true, true, true, false };
    int      LeaveOrbs = 0;
    int      StopAfter = 20;
    std::string GoodTab;          // empty: they stay in the inventory
    std::string MissTab;          // empty: back to the Tablets page
    bool     Imported = false;    // the checklists of version 1.3 were looked at
};

struct Config {
    CraftConfig Craft;
    std::array<std::vector<KeepProfile>, kTabletProfileCount> Profiles;
    bool Magic       = true;
    bool Rare        = true;
    int  MinUses     = 1;
    int  Speed       = 15;       // of the bench clicks, 0 the slowest, 50 the fastest
    int  StashSpeed  = 35;       // of taking tablets from the stash and returning them, the same range
    int  EditType    = 0;
    std::string StashTab;        // empty: found by its name
    bool Loop        = false;    // identify and craft the results, reforge the others again
    OrbRules Orbs;
    int  LeaveOrbs   = 0;        // of each orb
    bool StashOrbs   = true;     // orbs from the stash, not from the inventory
    std::string OrbTab;          // the stash tab with the orbs; empty: OrbTabSeen, else one named like Currency
    std::string OrbTabSeen;      // where the most Regal and Exalted Orbs were last seen
    int  OrbsSeen    = 0;
    int  StopAfter   = 10;       // good tablets
    std::string ResultsTab;      // the stash tab for the results; empty: none
    std::vector<std::string> TabNames;   // of the stash when it was last open, for the lists

    uint8_t RarityMask() const { return static_cast<uint8_t>((Magic ? 2 : 0) | (Rare ? 4 : 0)); }
    bool HasProfile(int type) const {
        return std::any_of(Profiles[type].begin(), Profiles[type].end(),
                           [](const KeepProfile& p) { return p.Usable(); });
    }
};

inline nlohmann::json ToJson(const Config& cfg) {
    nlohmann::json root{ { "Version", 1 },           { "Magic", cfg.Magic }, { "Rare", cfg.Rare },
                         { "MinUses", cfg.MinUses }, { "Speed", cfg.Speed }, { "StashSpeed", cfg.StashSpeed }, { "EditType", cfg.EditType },
                         { "StashTab", cfg.StashTab },
                         { "Loop", cfg.Loop },               { "Augment", cfg.Orbs.Augment },
                         { "Regal", cfg.Orbs.Regal },        { "Exalt", cfg.Orbs.Exalt },
                         { "CraftMinMatched", cfg.Orbs.MinMatched },
                         { "StashOrbs", cfg.StashOrbs },     { "OrbTab", cfg.OrbTab },
                         { "OrbTabSeen", cfg.OrbTabSeen },   { "OrbsSeen", cfg.OrbsSeen },
                         { "LeaveOrbs", cfg.LeaveOrbs },     { "StopAfter", cfg.StopAfter },
                         { "ResultsTab", cfg.ResultsTab },   { "TabNames", cfg.TabNames } };
    const auto& craft = cfg.Craft;
    root["Craft"] = { { "Whole", craft.Whole },         { "Kinds", craft.Kinds },         { "Identify", craft.Identify },
                      { "Transmute", craft.Orbs.Transmute }, { "Augment", craft.Orbs.Augment }, { "Alchemy", craft.Orbs.Alchemy },
                      { "Regal", craft.Orbs.Regal },    { "Exalt", craft.Orbs.Exalt },
                      { "MagicFirst", craft.Orbs.MagicFirst }, { "FillUp", craft.Orbs.FillUp },
                      { "LeaveOrbs", craft.LeaveOrbs }, { "StopAfter", craft.StopAfter },
                      { "GoodTab", craft.GoodTab },     { "MissTab", craft.MissTab },     { "Imported", craft.Imported } };
    root["Profiles"] = nlohmann::json::object();
    for (int i = 0; i < kTabletProfileCount; ++i) {
        auto list = nlohmann::json::array();
        for (const auto& p : cfg.Profiles[i]) {
            auto mods = nlohmann::json::array();
            for (const auto& m : p.mods) mods.push_back({ { "Id", m.id }, { "Must", m.must }, { "MinRoll", m.minRoll } });
            list.push_back({ { "Name", p.name }, { "On", p.on }, { "MinMatched", p.minMatched }, { "Mods", mods } });
        }
        root["Profiles"][kTypeKeys[i]] = list;
    }
    return root;
}

// False when the text is not a settings file. A damaged value keeps its default.
inline bool FromJson(const std::string& text, Config& out) {
    const auto root = nlohmann::json::parse(text, nullptr, false);
    if (!root.is_object()) return false;
    auto readInt = [](const nlohmann::json& j, const char* key, int lo, int hi, int fallback) {
        const auto it = j.find(key);
        return it != j.end() && it->is_number_integer()
            ? static_cast<int>(std::clamp<long long>(it->get<long long>(), lo, hi)) : fallback;
    };
    auto readBool = [](const nlohmann::json& j, const char* key, bool fallback) {
        const auto it = j.find(key);
        return it != j.end() && it->is_boolean() ? it->get<bool>() : fallback;
    };
    auto readText = [](const nlohmann::json& j, const char* key) {
        const auto it = j.find(key);
        return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
    };
    Config cfg;
    cfg.Magic    = readBool(root, "Magic", cfg.Magic);
    cfg.Rare     = readBool(root, "Rare", cfg.Rare);
    cfg.MinUses  = readInt(root, "MinUses", 1, 10, cfg.MinUses);
    cfg.Speed    = readInt(root, "Speed", 0, 50, cfg.Speed);
    cfg.StashSpeed = readInt(root, "StashSpeed", 0, 50, cfg.StashSpeed);
    cfg.EditType = readInt(root, "EditType", 0, kTabletProfileCount - 1, cfg.EditType);
    cfg.StashTab = readText(root, "StashTab");
    cfg.Loop            = readBool(root, "Loop", cfg.Loop);
    cfg.Orbs.Augment    = readBool(root, "Augment", cfg.Orbs.Augment);
    cfg.Orbs.Regal      = readBool(root, "Regal", cfg.Orbs.Regal);
    cfg.Orbs.Exalt      = readBool(root, "Exalt", cfg.Orbs.Exalt);
    cfg.Orbs.MinMatched = readInt(root, "CraftMinMatched", 0, kMaxCraftMatched, cfg.Orbs.MinMatched);
    cfg.StashOrbs       = readBool(root, "StashOrbs", cfg.StashOrbs);
    cfg.OrbTab          = readText(root, "OrbTab");
    cfg.OrbTabSeen      = readText(root, "OrbTabSeen");
    cfg.OrbsSeen        = readInt(root, "OrbsSeen", 0, 1000000, 0);
    cfg.LeaveOrbs       = readInt(root, "LeaveOrbs", 0, kMaxLeaveOrbs, cfg.LeaveOrbs);
    cfg.StopAfter       = readInt(root, "StopAfter", 1, kMaxStopAfter, cfg.StopAfter);
    cfg.ResultsTab      = readText(root, "ResultsTab");
    if (const auto j = root.find("Craft"); j != root.end() && j->is_object()) {
        auto& craft = cfg.Craft;
        craft.Whole           = readBool(*j, "Whole", craft.Whole);
        craft.Kinds           = readInt(*j, "Kinds", 0, 7, craft.Kinds);
        craft.Identify        = readBool(*j, "Identify", craft.Identify);
        craft.Orbs.Transmute  = readBool(*j, "Transmute", craft.Orbs.Transmute);
        craft.Orbs.Augment    = readBool(*j, "Augment", craft.Orbs.Augment);
        craft.Orbs.Alchemy    = readBool(*j, "Alchemy", craft.Orbs.Alchemy);
        craft.Orbs.Regal      = readBool(*j, "Regal", craft.Orbs.Regal);
        craft.Orbs.Exalt      = readBool(*j, "Exalt", craft.Orbs.Exalt);
        craft.Orbs.MagicFirst = readBool(*j, "MagicFirst", craft.Orbs.MagicFirst);
        craft.Orbs.FillUp     = readBool(*j, "FillUp", craft.Orbs.FillUp);
        craft.LeaveOrbs       = readInt(*j, "LeaveOrbs", 0, kMaxLeaveOrbs, craft.LeaveOrbs);
        craft.StopAfter       = readInt(*j, "StopAfter", 1, kMaxStopAfter, craft.StopAfter);
        craft.GoodTab         = readText(*j, "GoodTab");
        craft.MissTab         = readText(*j, "MissTab");
        craft.Imported        = readBool(*j, "Imported", craft.Imported);
    }
    if (const auto names = root.find("TabNames"); names != root.end() && names->is_array()) {
        for (const auto& n : *names) if (n.is_string()) cfg.TabNames.push_back(n.get<std::string>());
    }
    const auto profiles = root.find("Profiles");
    if (profiles != root.end() && profiles->is_object()) {
        for (int i = 0; i < kTabletProfileCount; ++i) {
            const auto list = profiles->find(kTypeKeys[i]);
            if (list == profiles->end() || !list->is_array()) continue;
            for (const auto& e : *list) {
                if (!e.is_object()) continue;
                KeepProfile p;
                p.name       = readText(e, "Name");
                p.on         = readBool(e, "On", true);
                p.minMatched = readInt(e, "MinMatched", 1, TabletHelperConfig::kMinMatchedMax, 1);
                const auto mods = e.find("Mods");
                if (mods != e.end() && mods->is_array()) {
                    for (const auto& m : *mods) {
                        if (!m.is_object()) continue;
                        KeepMod mod;
                        mod.id      = TabletHelper::CurrentBonusId(readText(m, "Id"));
                        mod.must    = readBool(m, "Must", false);
                        mod.minRoll = readInt(m, "MinRoll", 0, TabletHelperConfig::kValueFieldLimit, 0);
                        const bool known = std::any_of(p.mods.begin(), p.mods.end(),
                                                       [&](const KeepMod& o) { return o.id == mod.id; });
                        if (!mod.id.empty() && !known) p.mods.push_back(std::move(mod));
                    }
                }
                cfg.Profiles[i].push_back(std::move(p));
            }
        }
    }
    out = std::move(cfg);
    return true;
}

// One line of the mod list of a tablet type.
struct ListMod {
    std::string Id;
    std::string Text;
    int         Affix   = 0;     // 1 prefix, 2 suffix, 0 not known
    int         RollMin = 0;
    int         RollMax = 0;
    bool        Percent = false;
    bool        Old     = false; // new tablets no longer roll it
};

// The mods a tablet type can roll. The names come from the cycle's catalog, the affix and the rolls from
// POE2Fixer's Tablet.json.
inline std::vector<ListMod> BuildModList(int type, const std::vector<TabletCrafter::ModDef>& defs) {
    using namespace TabletHelper;
    std::vector<ListMod> out;
    for (const auto& bonus : GetBonusesFor(kTypeKeys[type])) {
        if (std::strcmp(bonus.CategoryKey, "category_unique") == 0) continue;
        const auto same = [&](std::string_view id) {
            const std::string norm = NormalizeIdentifier(id);
            return norm == bonus.NormId || StripTrailingDigits(norm) == bonus.NormId;
        };
        ListMod m;
        m.Id   = bonus.Id;
        m.Text = TabletReforgeText::EnglishText(bonus.LabelKey.c_str());
        const auto& live = TabletReforge::GameTextData::kLiveTabletAffixes;
        m.Old = std::none_of(live.begin(), live.end(), [&](const auto& affix) {
            return same(affix.mod) && std::strcmp(ClassifyFromText(affix.base, ""), kTypeKeys[type]) == 0;
        });
        for (const auto& def : defs) {
            if (!same(def.Id)) continue;
            m.Affix   = def.IsPrefix ? 1 : 2;
            m.RollMin = def.RollMin;
            m.RollMax = def.RollMax;
            m.Percent = def.Text.find("#%") != std::string::npos;
            break;
        }
        out.push_back(std::move(m));
    }
    std::stable_sort(out.begin(), out.end(), [](const ListMod& a, const ListMod& b) {
        const auto rank = [](const ListMod& m) { return m.Old ? 9 : m.Affix == 0 ? 3 : m.Affix; };
        return rank(a) < rank(b);
    });
    return out;
}

// How many of a profile's mods fit on one tablet: a rare tablet holds 2 prefixes and 2 suffixes, a magic
// one 1 and 1.
struct Reach {
    int  Magic = 0, Rare = 0;
    bool MustFit = true;      // the must-have mods fit together on a rare tablet
    bool Known   = true;      // false: the affix of a mod is not known
};

inline Reach ReachOf(const KeepProfile& p, const std::vector<ListMod>& list) {
    int count[3]{}, must[3]{};
    for (const auto& mod : p.mods) {
        const auto it = std::find_if(list.begin(), list.end(), [&](const ListMod& m) { return m.Id == mod.id; });
        const int affix = it == list.end() ? 0 : it->Affix;
        ++count[affix];
        if (mod.must) ++must[affix];
    }
    Reach r;
    r.Known   = count[0] == 0;
    r.Magic   = (std::min)(count[1], 1) + (std::min)(count[2], 1);
    r.Rare    = (std::min)(count[1], 2) + (std::min)(count[2], 2);
    r.MustFit = must[1] <= 2 && must[2] <= 2;
    return r;
}

class Reforger {
    using Clock = std::chrono::steady_clock;

public:
    Config& Settings() { return m_cfg; }

    bool Busy() const { return m_cycle.Busy() || m_cycle.StashCycleActive(); }
    std::string Status() const {
        auto text = TabletReforgeText::Render(m_cycle.Status(), TabletReforgeText::EnglishText);
        if (const auto pages = Busy() ? std::string() : m_cycle.SkippedPages(); !pages.empty())
            text += " Skipped, could not be read: page " + pages + " (see config/craft_log.txt).";
        return text;
    }

    // The next orb for one identified tablet.
    Orb NextOrbFor(const PluginSDK::InventoryItem& item, const PluginSDK::ItemMods& mods, const OrbRules& rules) const {
        const int type = TypeIndex(TabletHelper::ClassifyFromText(item.Path, item.BaseTypeName));
        if (type < 0 || !mods.Valid || !mods.IsIdentified || mods.IsCorrupted) return Orb::None;
        const auto parsed = TabletReforge::ParseTabletMods(item.Path, item.BaseTypeName, mods);
        return NextOrb(parsed, mods.Rarity, kTypeKeys[type], m_cfg.Profiles[type], Sides(type), rules);
    }

    // The same for the Tablet Crafter, which also works on normal tablets.
    Orb NextCraftOrbFor(const PluginSDK::InventoryItem& item, const PluginSDK::ItemMods& mods, const OrbRules& rules) const {
        const int type = TypeIndex(TabletHelper::ClassifyFromText(item.Path, item.BaseTypeName));
        if (type < 0 || !mods.Valid || (!mods.IsIdentified && mods.Rarity != 0) || mods.IsCorrupted) return Orb::None;
        const auto parsed = TabletReforge::ParseTabletMods(item.Path, item.BaseTypeName, mods);
        return NextCraftOrb(parsed, mods.Rarity, kTypeKeys[type], m_cfg.Profiles[type], Sides(type), rules);
    }

    // The orb's name for the run with what is open now. `started`: the run works on this tablet already.
    std::string CraftPlan(const PluginSDK::InventoryItem& item, const PluginSDK::ItemMods& mods, bool started) const {
        if (mods.Rarity < 0 || mods.Rarity > 2 || (!started && (m_cfg.Craft.Kinds & (1 << mods.Rarity)) == 0)) return {};
        return OrbName(NextCraftOrbFor(item, mods, m_cfg.Craft.Orbs));
    }

    // Why the crafter cannot start with this type filter; empty when it can.
    std::string CraftProblem(int type) const {
        bool profile = false;
        for (int i = 0; i < kTabletProfileCount; ++i) profile = profile || ((type == 0 || type - 1 == i) && m_cfg.HasProfile(i));
        if (!profile) return "Tick a profile with at least one mod for this tablet type below. Without one, no orb is used.";
        if (m_cfg.Craft.Kinds == 0) return "Tick Normal, Magic or Rare.";
        if (!m_cfg.Craft.Orbs.Any()) return "Switch on at least one orb.";
        return {};
    }

    // The checklists of version 1.3, one per type, become profiles that are switched off: a switched-on one
    // would also decide what gets reforged.
    void ImportChecklists(const TabletCrafter::Config& old) {
        if (m_cfg.Craft.Imported || !m_canSave) return;
        m_cfg.Craft.Imported = true;
        for (int i = 0; i < kTabletProfileCount; ++i) {
            const auto& from = old.Profiles[i];
            KeepProfile p;
            for (const auto& m : m_lists[i]) {
                const bool wanted = std::any_of(from.WantedModIds.begin(), from.WantedModIds.end(), [&](const std::string& id) {
                    const std::string norm = TabletHelper::NormalizeIdentifier(id), own = TabletHelper::NormalizeIdentifier(m.Id);
                    return norm == own || TabletHelper::StripTrailingDigits(norm) == own;
                });
                if (wanted) p.mods.push_back({ m.Id, false, 0 });
            }
            if (p.mods.empty()) continue;
            p.name       = "From Tablet Crafter";
            p.on         = false;
            p.minMatched = from.MinMatchedTargets;
            p.minMatched = p.Need();
            m_cfg.Profiles[i].push_back(std::move(p));
        }
        const auto& orbs = old.ActiveProfile();
        auto& now = m_cfg.Craft.Orbs;
        now.Transmute  = now.Augment = orbs.UseTransmuteAug;
        now.Alchemy    = orbs.UseAlch;
        now.Regal      = orbs.UseRegal;
        now.Exalt      = orbs.UseExalt;
        now.MagicFirst = orbs.SmartMagicFishing;
    }

    // `type`: the crafter's type filter, 0 = every type with a profile.
    bool CanStart(int type) const {
        if (m_cfg.RarityMask() == 0) return false;
        if (type > 0) return m_cfg.HasProfile(type - 1);
        for (int i = 0; i < kTabletProfileCount; ++i) {
            if (m_cfg.HasProfile(i)) return true;
        }
        return false;
    }

    void Load(const std::filesystem::path& dir) {
        m_dir = dir;
        m_defs = TabletCrafter::LoadTabletModCatalog(dir);
        for (int i = 0; i < kTabletProfileCount; ++i) m_lists[i] = BuildModList(i, m_defs);
        m_canSave = true;
        m_fileNote.clear();
        const auto path = SettingsPath();
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) return;
        std::ifstream in(path, std::ios::binary);
        if (!in.is_open()) {
            m_canSave  = false;
            m_fileNote = "The saved profiles could not be opened. Nothing is saved until the plugin is enabled again.";
            return;
        }
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        in.close();
        if (FromJson(text, m_cfg)) {
            m_saved = text;
            return;
        }
        // Damaged: kept beside the new file.
        std::filesystem::rename(path, dir / "config" / "tablet_reforge.damaged.json", ec);
        m_canSave  = !ec;
        m_fileNote = "The saved profiles were damaged. The old file is config\\tablet_reforge.damaged.json.";
    }

    void Save() {
        if (!m_canSave || m_dir.empty()) return;
        const std::string text = ToJson(m_cfg).dump(2, ' ', false, nlohmann::json::error_handler_t::replace);
        if (text == m_saved) return;
        // Written beside the file first, so that a crash cannot leave half of the profiles.
        const auto path = SettingsPath();
        auto temp = path;
        temp += ".tmp";
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            out << text;
            out.close();
            if (!out) return;
        }
        std::filesystem::rename(temp, path, ec);
        if (!ec) m_saved = text;
    }

    void Enable(const PluginSDK::Context* ctx) { m_cycle.Reset(ctx, false); }

    void Disable(const PluginSDK::Context* ctx) {
        UnsubscribeFrames(ctx);
        m_cycle.Reset(ctx, true);
    }

    void Start(const PluginSDK::Context* ctx, int type) {
        if (Busy() || !CanStart(type)) return;
        m_logged[0].clear();
        m_logged[1].clear();
        const auto timing = TabletReforgeDefaults::TimingForSpeed(m_cfg.Speed);
        const auto stash = TabletReforgeDefaults::StashTimingForSpeed(m_cfg.StashSpeed);
        m_cycle.SetStashTiming(stash.inputPulseMs, stash.pauseMs);
        m_cycle.RequestStashCycle(ctx, Rules(type), m_cfg.RarityMask(), timing.transferDelayMs,
                                  timing.inputPulseMs, m_cfg.StashTab, Loop());
        m_looping  = m_cfg.Loop;
        m_crafting = false;
        m_shown = true;
        m_lastActive = Clock::now();
        CraftLog::Line("--- Reforge cycle%s: %s", m_looping ? " with crafting" : "", Busy() ? TabletCrafter::kTabletTypeNames[type] : Status().c_str());
        if (Busy()) CraftLog::Line("cycle: bench speed %d, stash speed %d", m_cfg.Speed, m_cfg.StashSpeed);
    }

    // The Tablet Crafter through the whole Tablets page.
    void StartCraft(const PluginSDK::Context* ctx, int type) {
        if (Busy() || !CraftProblem(type).empty()) return;
        m_logged[0].clear();
        m_logged[1].clear();
        const auto stash = TabletReforgeDefaults::StashTimingForSpeed(m_cfg.StashSpeed);
        m_cycle.SetStashTiming(stash.inputPulseMs, stash.pauseMs);
        m_cycle.RequestStashCycle(ctx, Rules(type), static_cast<uint8_t>(m_cfg.Craft.Kinds), stash.pauseMs, stash.inputPulseMs,
                                  m_cfg.StashTab, CraftRun());
        m_looping  = false;
        m_crafting = true;
        m_shown = true;
        m_lastActive = Clock::now();
        CraftLog::Line("--- Craft the whole stash tab: %s", Busy() ? TabletCrafter::kTabletTypeNames[type] : Status().c_str());
    }

    void Stop() {
        if (!Busy()) return;
        CraftLog::Line("cycle: stopped by the Stop key or button");
        m_cycle.Stop(TabletReforgeText::TrF("stop_esc"));
    }

    // Every frame, also out of game: the cycle ends itself there.
    void Tick(const PluginSDK::Context* ctx) {
        const bool before = Busy();
        if (!before) NoteOrbTab(ctx);
        m_cycle.Tick(ctx, m_dir);
        if (before) LogStatus();
        if (m_cycle.Busy()) {
            m_drawing.Drawn(Clock::now());
            SubscribeFrames(ctx);
        } else {
            UnsubscribeFrames(ctx);
        }
        if (before && !Busy()) CraftLog::Line("--- %s ended: %s", m_crafting ? "Crafting" : "Reforge cycle", Status().c_str());
    }

    // What the cycle would do with one tablet, and why.
    TabletCrafter::Verdict Judge(const PluginSDK::InventoryItem& item, const PluginSDK::ItemMods& mods) const {
        using namespace TabletReforge;
        const int type = TypeIndex(TabletHelper::ClassifyFromText(item.Path, item.BaseTypeName));
        if (type < 0 || !m_cfg.HasProfile(type)) return { Fate::None, "No profile" };
        if (!mods.Valid)         return { Fate::Skip, "Not read yet" };
        if (!mods.IsIdentified)  return { Fate::Skip, "Skipped: not identified" };
        const auto parsed = ParseTabletMods(item.Path, item.BaseTypeName, mods);

        TabletCrafter::Verdict v;
        char text[96];
        const KeepProfile* keeps = nullptr;
        if (parsed.modsRead) {
            keeps = TabletHelperConfig::KeepingProfile(m_cfg.Profiles[type], parsed, kTypeKeys[type]);
            const KeepProfile* closest = keeps ? keeps : ClosestProfile(type, parsed);
            v.Fits    = keeps != nullptr;
            v.Matched = closest ? TabletHelperConfig::MatchedMods(*closest, parsed, kTypeKeys[type]) : 0;
            v.Of      = closest ? static_cast<int>(closest->mods.size()) : 0;
        }
        const auto is = [&](Fate fate, const char* why) { v.What = fate; v.Why = why; return v; };
        if (mods.IsCorrupted)    return is(Fate::Skip, "Skipped: corrupted");
        if (mods.Rarity != 1 && mods.Rarity != 2) return is(Fate::Skip, "Skipped: normal or unique");
        if (!parsed.modsRead || UnplacedExplicitMod(parsed, kTypeKeys[type])) {
            return is(Fate::Keep, "Keep: has a mod that is not in the list");
        }
        if (keeps) {
            std::snprintf(text, sizeof(text), "Keep: %s (%d of %d)", keeps->name.c_str(), v.Matched, v.Of);
            return is(Fate::Keep, text);
        }
        if ((m_cfg.RarityMask() & (1 << mods.Rarity)) == 0) {
            return is(Fate::Skip, mods.Rarity == 1 ? "Skipped: Magic is off" : "Skipped: Rare is off");
        }
        if (parsed.usesLeft < m_cfg.MinUses) {
            std::snprintf(text, sizeof(text), "Skipped: %d uses left", parsed.usesLeft);
            return is(Fate::Skip, text);
        }
        std::snprintf(text, sizeof(text), "Reforge (%d matched)", v.Matched);
        return is(Fate::Reforge, text);
    }

    // The cycle's status in the top-left corner. It never takes the mouse while the cycle clicks.
    void DrawStatus(const PluginSDK::Context* ctx, int bagKeep, int bagPartly) {
        const auto now = Clock::now();
        const bool active = Busy();
        if (active) { m_shown = true; m_lastActive = now; }
        const auto since = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_lastActive).count();
        if (!TabletReforgeGuards::StatusWindowVisible(active, m_shown, since)) return;
        if (!ctx->Game.IsInGame() || !ctx->Game.IsForeground()) return;
        PluginSDK::InfoWindowOptions o;
        o.id    = "reforge";
        o.flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                  ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings;
        if (active) o.flags |= ImGuiWindowFlags_NoMouseInputs;
        o.defaultPos = ImVec2(12.f, 12.f);
        PluginSDK::InfoWindow window(ctx->Overlay, o);
        if (!window) return;
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.f);
        ImGui::TextColored(CardUi::kAccentAmber, m_crafting ? "Tablet Crafter" : "Tablet Reforger");
        ImGui::TextUnformatted(Status().c_str());
        DrawTotals();
        if (active) {
            ImGui::TextColored(CardUi::kMutedText, "%s stops", Hotkeys::StopKeys().c_str());
        } else if (bagKeep + bagPartly > 0) {
            ImGui::TextColored(CardUi::kAccentGreen, "In your inventory: %d to keep, %d with some of your mods.",
                               bagKeep, bagPartly);
        }
        ImGui::PopTextWrapPos();
    }

    // `type` is the filter shared with the crafter and the stash bar. Returns true when Start was pressed.
    bool DrawSettings(const PluginSDK::Context* ctx, int& type, const std::vector<TabletCrafter::TabletInfo>& tablets, int startKey) {
        bool start = false;
        DrawCycleCard(type, startKey, start);
        ImGui::BeginDisabled(Busy());   // the cycle copied the profiles at its start
        DrawLoopCard(ctx);
        DrawProfilesCard();
        ImGui::EndDisabled();
        DrawPreviewCard(tablets);
        ImGui::TextColored(CardUi::kMutedText,
            "The bench cycle is from TabletReforge by v1sualxD, Omer Faruk ARPA and POEFixer (GPL-3.0).");
        SaveWhenIdle();
        return start;
    }

    enum class CraftAction { None, Start, Stop };

    // The Tablet Crafter's settings page.
    CraftAction DrawCraftSettings(const PluginSDK::Context* ctx, TabletCrafter::Crafter& open, int& type, int startKey) {
        auto& craft = m_cfg.Craft;
        CraftAction action = CraftAction::None;
        const bool running = Busy() || open.IsRunning();
        if (CardUi::BeginCard("##TabletCraft", "Tablet Craft",
                "Uses your orbs on tablets that can still fit one of your ticked profiles, one step at a time, and stops with "
                "a tablet as soon as it fits.")) {
            const std::string problem = CraftProblem(type);
            if (running) {
                if (CardUi::DangerButton(("STOP (" + Hotkeys::StopKeys() + ")").c_str())) action = CraftAction::Stop;
            } else {
                ImGui::BeginDisabled(!problem.empty());
                if (CardUi::PrimaryButton(Hotkeys::Label("Start Tablet Craft", startKey).c_str())) action = CraftAction::Start;
                ImGui::EndDisabled();
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(running);
            TypeCombo("##craftType", type);
            if (!problem.empty()) Wrapped(CardUi::kAccentAmber, problem.c_str());
            // Before the first run the cycle's own text is about the bench.
            const std::string status = !craft.Whole ? open.Status() : m_crafting || Busy() ? Status()
                : craft.Identify ? "Ready. Stand in your hideout with your stash and Doryani in view."
                                 : "Ready. Stand near your stash, with it in view.";
            Wrapped(ImGui::GetStyleColorVec4(ImGuiCol_Text), status.c_str());

            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Craft");
            ImGui::SameLine();
            if (CardUi::Chip("What is open now", !craft.Whole)) craft.Whole = false;
            ImGui::SameLine();
            if (CardUi::Chip("Whole stash tab, in batches", craft.Whole)) craft.Whole = true;
            CardUi::HelpMarker("Whole stash tab: fills your inventory with tablets from the Tablets page, crafts them, puts them "
                               "away and takes the next ones. Tablets that are in your inventory at the start stay there.\n"
                               "What is open now: crafts the tablets you see, where they are.");
            const char* kinds[] = { "Normal", "Magic", "Rare, not full" };
            for (int i = 0; i < 3; ++i) {
                if (i > 0) ImGui::SameLine();
                ImGui::CheckboxFlags(kinds[i], &craft.Kinds, 1 << i);
            }
            if (craft.Whole) {
                ImGui::SameLine();
                ImGui::Checkbox("Identify at Doryani first", &craft.Identify);
                CardUi::HelpMarker("Also takes unidentified tablets. Doryani has to be in view, beside your stash, and the game in "
                                   "English. He identifies everything in your inventory, also your own items.");
                CardUi::RowLabel("Take tablets from", 145.f, 220.f);
                TabCombo("##craftTab", "Automatic", m_cfg.StashTab);
                CardUi::HelpMarker("The Fragment stash tab that has the Tablets page, also for the Reforger. Automatic finds it "
                                   "by its name.");
                CardUi::RowLabel("Put good ones in", 145.f, 220.f);
                TabCombo("##craftGood", "Keep in inventory", craft.GoodTab);
                CardUi::HelpMarker("The tablets that fit a profile after the crafting. Tabs inside a folder are not listed.");
                CardUi::RowLabel("Put misses in", 145.f, 220.f);
                TabCombo("##craftMiss", "Back where they came from", craft.MissTab);
                CardUi::HelpMarker("The tablets that can no longer fit a profile. The Reforger takes tablets only from the Tablets "
                                   "page, so leave them there if you want them reforged.");
                CardUi::RowLabel("Stash speed", 145.f, 220.f);
                ImGui::SliderInt("##craftSpeed", &m_cfg.StashSpeed, 0, 50, "%d", ImGuiSliderFlags_AlwaysClamp);
                CardUi::HelpMarker("0 is the slowest, 50 the fastest, also for the Reforger. Lower it if the game misses clicks.");
            } else {
                open.DrawReach(ctx);
            }
            ImGui::EndDisabled();
            if (!m_fileNote.empty()) Wrapped(CardUi::kAccentAmber, m_fileNote.c_str());
        }
        CardUi::EndCard();

        ImGui::BeginDisabled(running);
        DrawCraftOrbsCard();
        DrawProfilesCard();
        ImGui::EndDisabled();
        open.DrawPreviewCard();
        SaveWhenIdle();
        return action;
    }

private:
    // The affix of each mod of a type, and whether new tablets still roll it.
    SideOf Sides(int type) const {
        return [&list = m_lists[type]](const std::string& id) {
            const auto it = std::find_if(list.begin(), list.end(), [&](const ListMod& m) { return m.Id == id; });
            return it == list.end() ? ModSide{} : ModSide{ it->Affix, !it->Old };
        };
    }

    static void TypeCombo(const char* id, int& type) {
        ImGui::SetNextItemWidth(230.f);
        if (!ImGui::BeginCombo(id, type == 0 ? "All types with a profile" : TabletCrafter::kTabletTypeNames[type])) return;
        for (int i = 0; i <= kTabletProfileCount; ++i) {
            if (ImGui::Selectable(i == 0 ? "All types with a profile" : TabletCrafter::kTabletTypeNames[i], i == type)) type = i;
        }
        ImGui::EndCombo();
    }

    // Where the orbs are, for both runs.
    void DrawOrbSource() {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Orbs from");
        ImGui::SameLine();
        if (CardUi::Chip("Stash##orbs", m_cfg.StashOrbs)) m_cfg.StashOrbs = true;
        ImGui::SameLine();
        if (CardUi::Chip("Inventory##orbs", !m_cfg.StashOrbs)) m_cfg.StashOrbs = false;
        if (m_cfg.StashOrbs) {
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Tab");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(220.f);
            const std::string hint = m_cfg.OrbTabSeen.empty() ? "Automatic" : "Automatic: " + m_cfg.OrbTabSeen;
            TabCombo("##orbTab", hint.c_str(), m_cfg.OrbTab);
            CardUi::HelpMarker("The stash tab with your orbs. With Automatic, open that tab once: "
                               "the plugin remembers it.");
        }
    }

    void DrawCraftOrbsCard() {
        auto& craft = m_cfg.Craft;
        if (CardUi::BeginCard("##TabletCraftOrbs", "Orbs", "For all tablet types.")) {
            if (craft.Whole) DrawOrbSource();
            else ImGui::TextColored(CardUi::kMutedText, "Orbs come from your inventory and the open stash tab.");
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Use");
            for (const Orb orb : kAllOrbs) {
                ImGui::SameLine();
                if (CardUi::Chip(ShortName(orb), craft.Orbs.On(orb))) craft.Orbs.On(orb) = !craft.Orbs.On(orb);
            }
            CardUi::HelpMarker("Regal Orbs work on tablets only with one of the two tablet passives of the Atlas tree, Orbs of "
                               "Alchemy and a 4th mod only with both. An orb that does nothing is left out.");
            ImGui::Checkbox("Magic first: Regal if a wanted mod is there, Alchemy if not", &craft.Orbs.MagicFirst);
            CardUi::HelpMarker("Off: an Orb of Alchemy goes on normal and magic tablets at once. It replaces their mods.");
            ImGui::Checkbox("Fill good tablets up to 4 mods", &craft.Orbs.FillUp);
            CardUi::HelpMarker("A tablet that fits a profile gets more mods. Off: it is left as it is.");
            Stepper("Leave at least", "craftLeave", craft.LeaveOrbs, 0, kMaxLeaveOrbs, "of each orb");
            Stepper("Stop after", "craftStop", craft.StopAfter, 1, kMaxStopAfter, "good tablets");
            Wrapped(CardUi::kMutedText, "No more orbs go on a tablet that can no longer fit any ticked profile.");
        }
        CardUi::EndCard();
    }

    // What a run of the Tablet Crafter gives the cycle.
    TabletReforge::LoopOptions CraftRun() {
        const auto& craft = m_cfg.Craft;
        auto run = StashMoves(craft.GoodTab);
        m_crafter.NewRun(craft.Orbs, craft.LeaveOrbs, m_cfg.StashOrbs,
            [this](const auto& item, const auto& mods, const OrbRules& rules) { return NextCraftOrbFor(item, mods, rules); },
            [this](const auto& item, const auto& mods) { return Judge(item, mods).Fits; });
        AddOrbs(run);
        run.craftOnly = true;
        run.identify  = craft.Identify;
        run.missesTab = craft.MissTab;
        run.stopAfter = craft.StopAfter;
        run.check     = [this](const PluginSDK::Inventory&) {
            return m_cfg.Craft.Orbs.Any() ? std::string() : std::string("switch on at least one orb");
        };
        run.begin     = [this](const std::vector<TabletReforge::BagCell>& cells) {
            m_crafter.Begin(cells, (std::max)(1, m_cfg.Craft.StopAfter - m_cycle.Totals().kept));
        };
        // By the orbs that still work in this run: a tablet that only a useless orb could help is done.
        run.needsOrb  = [this](const TabletReforge::ReforgeItem& item, const TabletHelper::ParsedTablet& parsed) {
            const int type = TypeIndex(TabletReforge::TabletCategory(item));
            return type >= 0 && NextCraftOrb(parsed, item.rarity, kTypeKeys[type], m_cfg.Profiles[type], Sides(type),
                                             m_crafter.Rules()) != Orb::None;
        };
        return run;
    }

    static TabletReforge::LoopOptions StashMoves(const std::string& resultsTab) {
        TabletReforge::LoopOptions loop;
        loop.resultsTab = resultsTab;
        loop.put        = [](HWND game, float x, float y) {
            // Shift keeps the game from sending the tablet to the tab with an affinity for tablets.
            return Humanizer::SendHumanClick(game, x, y, false, true, true);
        };
        loop.putting    = [] {
            Humanizer::Tick();
            return Humanizer::IsBusy();
        };
        loop.cancel     = [] { Humanizer::Cancel(); };
        return loop;
    }

    TabletReforge::LoopOptions Loop() {
        auto loop = StashMoves(m_cfg.ResultsTab);
        if (!m_cfg.Loop) return loop;
        m_crafter.NewRun(m_cfg.Orbs, m_cfg.LeaveOrbs, m_cfg.StashOrbs, [this](const auto& item, const auto& mods, const OrbRules& rules) {
            return NextOrbFor(item, mods, rules);
        });
        AddOrbs(loop);
        loop.stopAfter = m_cfg.StopAfter;
        loop.check     = [this](const PluginSDK::Inventory& bag) { return MissingOrb(bag); };
        return loop;
    }

    void AddOrbs(TabletReforge::LoopOptions& loop) {
        loop.on        = true;
        loop.stashOrbs = m_cfg.StashOrbs;
        loop.orbTab    = [this](const PluginSDK::StashTabList& tabs) { return OrbTabName(tabs); };
        loop.wants     = [this](const PluginSDK::Context* ctx, const std::vector<TabletReforge::BagCell>& cells) {
            return m_crafter.Wants(ctx, cells);
        };
        loop.begin     = [this](const std::vector<TabletReforge::BagCell>& cells) { m_crafter.Begin(cells); };
        loop.tick      = [this](const PluginSDK::Context* ctx, HWND game) { return m_crafter.Tick(ctx, game); };
        loop.doing     = [this] { return m_crafter.Doing(); };
    }

    // The stash tab the orbs are taken from, by the names the stash has now; empty when none is known.
    std::string OrbTabName(const PluginSDK::StashTabList& tabs) const {
        const auto same = [&](const std::string& name) -> std::string {
            const auto wanted = TabletReforge::GameText::FoldCase(TabletReforge::GameText::TrimSpaces(name));
            for (const auto& t : tabs.Tabs) {
                if (!wanted.empty() && TabletReforge::GameText::FoldCase(TabletReforge::GameText::TrimSpaces(t.Name)) == wanted) return t.Name;
            }
            return {};
        };
        if (!TabletReforge::GameText::TrimSpaces(m_cfg.OrbTab).empty()) return same(m_cfg.OrbTab);
        if (auto seen = same(m_cfg.OrbTabSeen); !seen.empty()) return seen;
        for (const auto& t : tabs.Tabs) {
            if (TabletReforge::GameText::FoldCase(t.Name).find("currency") != std::string::npos) return t.Name;
        }
        return {};
    }

    // Remembers the tab with the most Regal and Exalted Orbs while the player looks through the stash.
    void NoteOrbTab(const PluginSDK::Context* ctx) {
        const auto now = Clock::now();
        if (now < m_nextOrbLook || !ctx->Game.IsInGame()) return;
        m_nextOrbLook = now + std::chrono::seconds(1);
        const auto tabs = ctx->Game.EnumerateStashTabs(PluginSDK::StashDomain::Own);
        const auto open = std::find_if(tabs.Tabs.begin(), tabs.Tabs.end(), [](const auto& t) { return t.IsActive == 1; });
        if (tabs.IsOpen() && !tabs.Tabs.empty()) {
            m_cfg.TabNames.clear();
            for (const auto& t : tabs.Tabs) {
                if (!t.Name.empty() && std::find(m_cfg.TabNames.begin(), m_cfg.TabNames.end(), t.Name) == m_cfg.TabNames.end()) {
                    m_cfg.TabNames.push_back(t.Name);
                }
            }
        }
        std::string name = tabs.IsOpen() && open != tabs.Tabs.end() ? open->Name : std::string();
        // The first look at a tab can still show the items of the one before.
        const bool settled = !name.empty() && name == m_lastTab;
        m_lastTab = name;
        if (!settled) return;
        const int orbs = LoopCrafter::InOpenTab(ctx, Orb::Regal) + LoopCrafter::InOpenTab(ctx, Orb::Exalt);
        const bool known = std::any_of(tabs.Tabs.begin(), tabs.Tabs.end(), [&](const auto& t) { return t.Name == m_cfg.OrbTabSeen; });
        if (name == m_cfg.OrbTabSeen) {
            m_cfg.OrbsSeen = orbs;
        } else if (orbs > 0 && (!known || orbs > m_cfg.OrbsSeen)) {
            m_cfg.OrbTabSeen = name;
            m_cfg.OrbsSeen   = orbs;
        }
    }

    template <class Fn>
    static void ForEachOrb(const OrbRules& rules, Fn fn) {
        if (rules.Augment) fn(Orb::Augment);
        if (rules.Regal)   fn(Orb::Regal);
        if (rules.Exalt)   fn(Orb::Exalt);
    }

    // Why the loop cannot start; empty when it can.
    std::string MissingOrb(const PluginSDK::Inventory& bag) const {
        if (!m_cfg.Orbs.Augment && !m_cfg.Orbs.Regal && !m_cfg.Orbs.Exalt) {
            return "switch on at least one orb under \"Craft After The Reforge\"";
        }
        std::string text;
        if (m_cfg.StashOrbs) return text;   // they are counted when their tab is open
        ForEachOrb(m_cfg.Orbs, [&](Orb orb) {
            const int n = LoopCrafter::InBag(bag, orb);
            if (n > m_cfg.LeaveOrbs || !text.empty()) return;
            text = std::string(OrbName(orb)) + ": your inventory has " + std::to_string(n);
            if (m_cfg.LeaveOrbs > 0) text += ", and " + std::to_string(m_cfg.LeaveOrbs) + " stay unused";
            text += ". Add more or switch it off";
        });
        return text;
    }

    void DrawTotals() const {
        const auto& t = m_cycle.Totals();
        if (m_crafting) {
            if (t.round == 0) return;
            std::string text = "Batch " + std::to_string(t.round) + ": " + std::to_string(t.kept) + " of " +
                               std::to_string(m_cfg.Craft.StopAfter) + " good tablets";
            if (const auto used = UsedOrbs(); !used.empty()) text += ", used " + used;
            ImGui::TextUnformatted(text.c_str());
            return;
        }
        if (t.sets == 0) return;
        std::string text = std::to_string(t.sets) + (t.sets == 1 ? " set" : " sets") + " reforged";
        if (m_cfg.Loop && m_looping) {
            text = "Round " + std::to_string((std::max)(1, t.round)) + ": " + std::to_string(t.kept) + " of " +
                   std::to_string(m_cfg.StopAfter) + " kept, " + text;
            if (const auto used = UsedOrbs(); !used.empty()) text += ", used " + used;
        }
        ImGui::TextUnformatted(text.c_str());
    }

    std::string UsedOrbs() const {
        std::string used;
        for (const Orb orb : kAllOrbs) {
            if (const int n = m_crafter.Used(orb)) used += (used.empty() ? "" : ", ") + std::to_string(n) + " " + ShortName(orb);
        }
        return used;
    }

    static const char* ShortName(Orb orb) {
        switch (orb) {
            case Orb::Transmute: return "Transmutation";
            case Orb::Augment:   return "Augmentation";
            case Orb::Alchemy:   return "Alchemy";
            case Orb::Regal:     return "Regal";
            default:             return "Exalted";
        }
    }

    // The switched-on profile with the most matching mods.
    const KeepProfile* ClosestProfile(int type, const TabletHelper::ParsedTablet& parsed) const {
        const KeepProfile* best = nullptr;
        int most = 0;
        for (const auto& p : m_cfg.Profiles[type]) {
            const int matched = p.Usable() ? TabletHelperConfig::MatchedMods(p, parsed, kTypeKeys[type]) : 0;
            if (matched > most) { most = matched; best = &p; }
        }
        return best;
    }

    // Every new step of the cycle, for finding out why a run stopped. Two texts that take turns count once.
    void LogStatus() {
        const std::string status = Status();
        if (status == m_logged[0] || status == m_logged[1]) return;
        CraftLog::Line("cycle: %s", status.c_str());
        m_logged[1] = std::move(m_logged[0]);
        m_logged[0] = status;
    }

    std::filesystem::path SettingsPath() const { return m_dir / "config" / "tablet_reforge.json"; }

    std::vector<TabletHelperConfig::TypeConfig> Rules(int type) const {
        auto rules = TabletReforgeDefaults::NewInstallTypes();
        for (auto& rule : rules) {
            const int i = TypeIndex(rule.key);
            if (i < 0 || (type > 0 && type - 1 != i) || !m_cfg.HasProfile(i)) continue;
            rule.enabled      = true;
            rule.minUsesLeft  = m_cfg.MinUses;
            rule.keepProfiles = m_cfg.Profiles[i];
        }
        return rules;
    }

    void SubscribeFrames(const PluginSDK::Context* ctx) {
        if (m_frames.Valid()) return;
        m_frames = const_cast<PluginSDK::EventsService&>(ctx->Events).OnFrame([this] {
            if (!m_drawing.StoppedAtFrameEnd(Clock::now())) return;
            try { m_cycle.DrawingStopped(); } catch (...) {}
        });
    }

    void UnsubscribeFrames(const PluginSDK::Context* ctx) {
        if (!m_frames.Valid()) return;
        const_cast<PluginSDK::EventsService&>(ctx->Events).Unsubscribe(m_frames);
        m_frames = {};
    }

    void SaveWhenIdle() {
        if (!ImGui::IsAnyItemActive()) Save();
    }

    static void Wrapped(const ImVec4& color, const char* text) {
        ImGui::PushStyleColor(ImGuiCol_Text, color);
        ImGui::PushTextWrapPos(0.f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
    }

    static bool InputText(const char* id, const char* hint, std::string& value, int limit) {
        char buffer[128]{};
        std::snprintf(buffer, sizeof(buffer), "%s", value.c_str());
        if (!ImGui::InputTextWithHint(id, hint, buffer, static_cast<size_t>((std::min)(limit + 1, 128)))) return false;
        value = buffer;
        return true;
    }

    // A list of the stash's tabs. `none` is the first entry and stands for an empty value.
    void TabCombo(const char* id, const char* none, std::string& value) const {
        if (!ImGui::BeginCombo(id, value.empty() ? none : value.c_str())) return;
        if (ImGui::Selectable(none, value.empty())) value.clear();
        const auto& names = m_cfg.TabNames;
        if (names.empty()) {
            ImGui::TextColored(CardUi::kMutedText, "Open your stash once to see its tabs here.");
        }
        if (!value.empty() && std::find(names.begin(), names.end(), value) == names.end()) {
            ImGui::Selectable((value + " (not in your stash)").c_str(), true);
        }
        for (size_t i = 0; i < names.size(); ++i) {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable((names[i] + "###tab").c_str(), names[i] == value)) value = names[i];
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }

    void DrawCycleCard(int& type, int startKey, bool& start) {
        if (CardUi::BeginCard("##ReforgeCycle", "Reforge Cycle",
                "Takes the tablets that fit no profile out of your stash, reforges them three at a time at the "
                "Forgemaster's Bench, and puts the results back. A result is reforged again in the same run only with "
                "\"Craft After The Reforge\" below.")) {
            if (Busy()) {
                if (CardUi::DangerButton(("STOP (" + Hotkeys::StopKeys() + ")").c_str())) Stop();
            } else {
                ImGui::BeginDisabled(!CanStart(type));
                start = CardUi::PrimaryButton(Hotkeys::Label("Start Reforge Cycle", startKey).c_str());
                ImGui::EndDisabled();
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(Busy());
            TypeCombo("##rfType", type);
            if (!CanStart(type)) {
                Wrapped(CardUi::kAccentAmber, m_cfg.RarityMask() == 0
                    ? "Tick Magic or Rare below."
                    : "Add a profile with at least one mod for this tablet type. Without one, nothing is reforged.");
            }
            Wrapped(ImGui::GetStyleColorVec4(ImGuiCol_Text), Status().c_str());

            ImGui::Checkbox("Magic", &m_cfg.Magic);
            ImGui::SameLine();
            ImGui::Checkbox("Rare", &m_cfg.Rare);
            CardUi::RowLabel("Uses left at least", 145.f, 220.f);
            ImGui::SliderInt("##rfUses", &m_cfg.MinUses, 1, 10, "%d", ImGuiSliderFlags_AlwaysClamp);
            CardUi::RowLabel("Bench speed", 145.f, 220.f);
            ImGui::SliderInt("##rfSpeed", &m_cfg.Speed, 0, 50, "%d", ImGuiSliderFlags_AlwaysClamp);
            CardUi::HelpMarker("0 is the slowest, 50 the fastest. Lower it if the game misses a tablet.");
            CardUi::RowLabel("Stash speed", 145.f, 220.f);
            ImGui::SliderInt("##rfStashSpeed", &m_cfg.StashSpeed, 0, 50, "%d", ImGuiSliderFlags_AlwaysClamp);
            CardUi::HelpMarker("How fast tablets are taken out of the stash and returned, 0 the slowest, 50 the fastest. "
                               "Lower it if the game misses clicks. Each tablet is still checked, so there is a limit.");
            CardUi::RowLabel("Take tablets from", 145.f, 220.f);
            TabCombo("##rfTab", "Automatic", m_cfg.StashTab);
            CardUi::HelpMarker("The Fragment stash tab that has the Tablets page. Automatic finds it by its name.");
            CardUi::RowLabel("Put results in", 145.f, 220.f);
            TabCombo("##rfResults", "No special tab", m_cfg.ResultsTab);
            CardUi::HelpMarker("The stash tab for the new tablets after each round. With \"Craft After The Reforge\" only the "
                               "good ones go there and the others are reforged again. Without it, all new tablets go there. "
                               "Tabs inside a folder are not listed.");
            ImGui::EndDisabled();
            Wrapped(CardUi::kMutedText,
                "Stand in your hideout with your stash and the Forgemaster's Bench in view. Tablets in your "
                "inventory stay there and are not reforged. Without a tab for the results, good ones stay in the "
                "inventory too and the others go back to the stash.");
            Wrapped(CardUi::kAccentAmber, "Reforging cannot be undone. Check the list below before the first run.");
            if (!m_fileNote.empty()) Wrapped(CardUi::kAccentAmber, m_fileNote.c_str());
        }
        CardUi::EndCard();
    }

    static void Stepper(const char* before, const char* id, int& value, int lo, int hi, const char* after) {
        ImGui::PushID(id);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(before);
        ImGui::SameLine();
        ImGui::BeginDisabled(value <= lo);
        if (ImGui::Button("-")) --value;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextColored(CardUi::kAccentAmber, "%d", value);
        ImGui::SameLine();
        ImGui::BeginDisabled(value >= hi);
        if (ImGui::Button("+")) ++value;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextUnformatted(after);
        ImGui::PopID();
    }

    void DrawLoopCard(const PluginSDK::Context* ctx) {
        if (CardUi::BeginCard("##ReforgeLoop", "Craft After The Reforge",
                "Doryani identifies the new tablets, your orbs try to finish the ones that can still "
                "fit a profile, the good ones stay in your inventory or go into the tab chosen above, and the others are reforged again.")) {
            ImGui::Checkbox("Craft and reforge again until the stash is empty", &m_cfg.Loop);
            ImGui::BeginDisabled(!m_cfg.Loop);
            const auto bag = ctx->Inventory.Get(1);
            DrawOrbSource();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Use");
            const auto chip = [&](Orb orb, bool& on) {
                const std::string count = m_cfg.StashOrbs ? "" : " " + std::to_string(LoopCrafter::InBag(bag, orb));
                const std::string label = std::string(ShortName(orb)) + count + "###orb" + std::to_string(static_cast<int>(orb));
                ImGui::SameLine();
                if (CardUi::Chip(label.c_str(), on)) on = !on;
            };
            chip(Orb::Augment, m_cfg.Orbs.Augment);
            chip(Orb::Regal, m_cfg.Orbs.Regal);
            chip(Orb::Exalt, m_cfg.Orbs.Exalt);
            CardUi::HelpMarker("Regal and Exalted Orbs work on tablets only with "
                               "the tablet passives of the Atlas tree. An orb that does nothing is left out.");
            Stepper("Craft only with at least", "min", m_cfg.Orbs.MinMatched, 0, kMaxCraftMatched, "of a profile's mods");
            Stepper("Leave at least", "leave", m_cfg.LeaveOrbs, 0, kMaxLeaveOrbs, "of each orb");
            Stepper("Stop after", "stop", m_cfg.StopAfter, 1, kMaxStopAfter, "good tablets");
            ImGui::EndDisabled();
            Wrapped(CardUi::kMutedText,
                "Doryani has to be in view, beside your stash and the bench. He identifies everything in your "
                "inventory, also your own items. Keep the mouse still while it runs.");
        }
        CardUi::EndCard();
    }

    std::string FreeName(const std::string& base) const {
        const auto& profiles = m_cfg.Profiles[m_cfg.EditType];
        for (int n = 1;; ++n) {
            const std::string name = n == 1 ? base : base + " " + std::to_string(n);
            if (std::none_of(profiles.begin(), profiles.end(), [&](const KeepProfile& p) { return p.name == name; })) return name;
        }
    }

    void DrawProfilesCard() {
        if (CardUi::BeginCard("##ReforgeProfiles", "Profiles",
                "Shared by the Tablet Crafter and the Tablet Reforger. A tablet that fits any switched-on profile of its type "
                "is good: the crafter stops with it, and the reforger keeps it.")) {
            for (int i = 0; i < kTabletProfileCount; ++i) {
                char label[48];
                const int n = static_cast<int>(m_cfg.Profiles[i].size());
                if (n > 0) std::snprintf(label, sizeof(label), "%s %d###type%d", kTypeKeys[i], n, i);
                else       std::snprintf(label, sizeof(label), "%s###type%d", kTypeKeys[i], i);
                FlowItem(label, i == 0);
                if (CardUi::Chip(label, i == m_cfg.EditType)) { m_cfg.EditType = i; m_selected[i] = 0; m_view = View::All; }
            }
            ImGui::Separator();

            auto& profiles = m_cfg.Profiles[m_cfg.EditType];
            int& selected  = m_selected[m_cfg.EditType];
            if (!profiles.empty()) Wrapped(CardUi::kMutedText, "Ticked profiles are used. Click a name to edit that profile.");
            for (int i = 0; i < static_cast<int>(profiles.size()); ++i) {
                ImGui::PushID(i);
                const std::string label = profiles[i].name + "###profile";
                FlowItem(label.c_str(), i == 0, ImGui::GetFrameHeight() + kTickGap);
                ImGui::BeginGroup();
                ImGui::Checkbox("##on", &profiles[i].on);
                if (ImGui::IsItemHovered()) ImGui::SetTooltip(profiles[i].on ? "On: tablets that fit it are kept." : "Off: saved, but not used.");
                ImGui::SameLine(0.f, kTickGap);
                // Grey only when it is off: the highlight is the one being edited.
                const bool plain = profiles[i].on && i != selected;
                if (plain ? ImGui::Button(label.c_str()) : CardUi::Chip(label.c_str(), i == selected)) selected = i;
                ImGui::EndGroup();
                ImGui::PopID();
            }
            FlowItem("+ New", profiles.empty());
            if (ImGui::Button("+ New")) {
                KeepProfile p;
                p.name = FreeName("Profile");
                profiles.push_back(std::move(p));
                selected = static_cast<int>(profiles.size()) - 1;
                m_view = View::All;
            }
            if (profiles.empty()) {
                Wrapped(CardUi::kMutedText, "No profile yet. This tablet type is never crafted or reforged until it has one.");
            } else {
                selected = std::clamp(selected, 0, static_cast<int>(profiles.size()) - 1);
                DrawProfile(profiles, selected);
            }
        }
        CardUi::EndCard();
    }

    // On the same line while there is room.
    static void FlowItem(const char* label, bool first, float extra = 0.f) {
        if (first) return;
        const auto& style = ImGui::GetStyle();
        const float width = ImGui::CalcTextSize(label, nullptr, true).x + style.FramePadding.x * 2.f + extra;
        const float right = ImGui::GetWindowPos().x + ImGui::GetContentRegionMax().x;
        if (ImGui::GetItemRectMax().x + style.ItemSpacing.x + width < right) ImGui::SameLine();
    }

    void DrawProfile(std::vector<KeepProfile>& profiles, int& selected) {
        KeepProfile& p = profiles[selected];
        const auto& list = m_lists[m_cfg.EditType];

        ImGui::SetNextItemWidth(230.f);
        InputText("##rfName", "Profile name", p.name, kNameLimit);
        if (ImGui::IsItemDeactivatedAfterEdit() && p.name.find_first_not_of(' ') == std::string::npos) p.name = "Profile";
        ImGui::SameLine();
        if (ImGui::Button("Copy")) {
            KeepProfile copy = p;
            copy.name = FreeName(p.name + " copy");
            profiles.push_back(std::move(copy));
            selected = static_cast<int>(profiles.size()) - 1;
            return;   // `p` moved with the list
        }
        ImGui::SameLine();
        const bool sure = ImGui::GetIO().KeyCtrl;
        ImGui::BeginDisabled(!sure);
        const bool remove = ImGui::Button("Delete");
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("Hold Ctrl and click to delete.");
        if (remove) {
            profiles.erase(profiles.begin() + selected);
            selected = 0;
            return;
        }

        const int total = static_cast<int>(p.mods.size());
        if (total == 0) {
            Wrapped(CardUi::kAccentAmber, "Tick the mods you want to keep. An empty profile is ignored.");
        } else {
            p.minMatched = p.Need();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Keep when at least");
            ImGui::SameLine();
            ImGui::BeginDisabled(p.minMatched <= 1);
            if (ImGui::Button("-##rfLess")) --p.minMatched;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::TextColored(CardUi::kAccentAmber, "%d", p.minMatched);
            ImGui::SameLine();
            ImGui::BeginDisabled(p.minMatched >= (std::min)(total, TabletHelperConfig::kMinMatchedMax));
            if (ImGui::Button("+##rfMore")) ++p.minMatched;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::Text("of %d selected mods match", total);
            DrawReach(p, list);
        }
        DrawModList(p, list);
    }

    void DrawReach(const KeepProfile& p, const std::vector<ListMod>& list) const {
        const Reach r = ReachOf(p, list);
        if (!r.Known) return;
        char text[200];
        if (!r.MustFit) {
            Wrapped(CardUi::kAccentRed, "No tablet can have all your must-have mods: it holds at most 2 prefixes and 2 suffixes.");
        } else if (p.minMatched > r.Rare) {
            std::snprintf(text, sizeof(text), "No tablet can reach %d. The best possible with these mods is %d, so everything would be reforged.",
                          p.minMatched, r.Rare);
            Wrapped(CardUi::kAccentRed, text);
        } else if (p.minMatched > r.Magic && m_cfg.Magic) {
            std::snprintf(text, sizeof(text), "A magic tablet can match at most %d of these mods, so this profile keeps only rare ones.", r.Magic);
            Wrapped(CardUi::kAccentAmber, text);
        } else if (static_cast<int>(p.mods.size()) > r.Rare) {
            std::snprintf(text, sizeof(text), "Best possible: %d on a rare tablet, %d on a magic one.", r.Rare, r.Magic);
            Wrapped(CardUi::kMutedText, text);
        }
    }

    enum class View { All, Prefix, Suffix, Selected };

    static bool Shows(View view, const ListMod& m, bool on) {
        switch (view) {
        case View::Prefix:   return m.Affix == 1;
        case View::Suffix:   return m.Affix == 2;
        case View::Selected: return on;
        case View::All:      break;
        }
        return true;
    }

    void DrawModList(KeepProfile& p, const std::vector<ListMod>& list) {
        const auto find = [&](const std::string& id) {
            return std::find_if(p.mods.begin(), p.mods.end(), [&](const KeepMod& m) { return m.id == id; });
        };
        ImGui::SetNextItemWidth(220.f);
        ImGui::InputTextWithHint("##rfSearch", "Search mods...", m_search, sizeof(m_search));
        const struct { View What; const char* Name; } views[] = {
            { View::All, "All" }, { View::Prefix, "Prefix" }, { View::Suffix, "Suffix" }, { View::Selected, "Selected" }
        };
        for (const auto& v : views) {
            int n = v.What == View::Selected ? static_cast<int>(p.mods.size()) : 0;
            if (v.What != View::Selected) {
                n = static_cast<int>(std::count_if(list.begin(), list.end(), [&](const ListMod& m) { return Shows(v.What, m, false); }));
            }
            char label[40];
            std::snprintf(label, sizeof(label), "%s %d###view%s", v.Name, n, v.Name);
            FlowItem(label, false);
            if (CardUi::Chip(label, m_view == v.What)) m_view = v.What;
        }
        if (m_view == View::Selected && !p.mods.empty()) {
            FlowItem("Clear all", false);
            if (ImGui::Button("Clear all")) p.mods.clear();
        }

        const std::string needle = WaystoneCrafter::ToLowerAscii(m_search);
        std::string removeId;
        int shown = 0;
        if (ImGui::BeginChild("##rfMods", ImVec2(0.f, 300.f), ImGuiChildFlags_Borders) &&
            ImGui::BeginTable("##rfModTable", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("mod", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("range");
            ImGui::TableSetupColumn("min", ImGuiTableColumnFlags_WidthFixed, 118.f);
            ImGui::TableSetupColumn("must");
            for (const auto& m : list) {
                const auto it = find(m.Id);
                bool on = it != p.mods.end();
                if (!Shows(m_view, m, on)) continue;
                if (!needle.empty() && WaystoneCrafter::ToLowerAscii(m.Text + " " + m.Id).find(needle) == std::string::npos) continue;
                ++shown;
                ImGui::PushID(m.Id.c_str());
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (ImGui::Checkbox("##on", &on)) {
                    if (on) p.mods.push_back({ m.Id, false, 0 });
                    else    removeId = m.Id;
                }
                ImGui::SameLine();
                ImGui::TextColored(m.Affix == 1 ? CardUi::kAccentBlue : CardUi::kAccentAmber, "%s",
                                   m.Affix == 1 ? "Prefix" : m.Affix == 2 ? "Suffix" : "Mod");
                ImGui::SameLine();
                ImGui::PushTextWrapPos(0.f);
                ImGui::TextUnformatted(m.Old ? (m.Text + " (old tablets only)").c_str() : m.Text.c_str());
                ImGui::PopTextWrapPos();

                ImGui::TableNextColumn();
                if (m.RollMax > 0) {
                    if (m.RollMin == m.RollMax) ImGui::TextColored(CardUi::kMutedText, "%d%s", m.RollMax, m.Percent ? "%" : "");
                    else ImGui::TextColored(CardUi::kMutedText, "%d-%d%s", m.RollMin, m.RollMax, m.Percent ? "%" : "");
                }
                const auto mod = find(m.Id);
                if (mod != p.mods.end() && removeId != m.Id) {
                    ImGui::TableNextColumn();
                    if (m.RollMax > m.RollMin) {
                        // The lowest roll is the same as any roll.
                        int value = (std::max)(mod->minRoll, m.RollMin);
                        ImGui::SetNextItemWidth(-1.f);
                        const char* format = value <= m.RollMin ? "any roll" : m.Percent ? "min %d%%" : "min %d";
                        if (ImGui::SliderInt("##min", &value, m.RollMin, m.RollMax, format, ImGuiSliderFlags_AlwaysClamp)) {
                            mod->minRoll = value <= m.RollMin ? 0 : value;
                        }
                    }
                    ImGui::TableNextColumn();
                    if (CardUi::Chip("Must have", mod->must)) mod->must = !mod->must;
                    ImGui::SameLine();
                    if (ImGui::Button("x")) removeId = m.Id;
                }
                ImGui::PopID();
            }
            // Mods that this version does not list still count as present. Here they can be removed.
            for (const auto& mod : p.mods) {
                if (std::any_of(list.begin(), list.end(), [&](const ListMod& m) { return m.Id == mod.id; })) continue;
                ImGui::PushID(mod.id.c_str());
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextColored(CardUi::kAccentAmber, "Unknown mod: %s", mod.id.c_str());
                ImGui::TableNextColumn();
                ImGui::TableNextColumn();
                ImGui::TableNextColumn();
                if (ImGui::Button("x")) removeId = mod.id;
                ImGui::PopID();
                ++shown;
            }
            ImGui::EndTable();
            if (shown == 0) {
                ImGui::TextColored(CardUi::kMutedText, "%s", m_view == View::Selected && needle.empty()
                    ? "Nothing selected yet." : "No mod matches.");
            }
        }
        ImGui::EndChild();
        if (!removeId.empty()) std::erase_if(p.mods, [&](const KeepMod& m) { return m.id == removeId; });
    }

    static void DrawPreviewCard(const std::vector<TabletCrafter::TabletInfo>& tablets) {
        if (CardUi::BeginCard("##ReforgePreview", "Tablets in the Open Stash Tab",
                "What the cycle would do with each tablet you see now. Sanctified tablets are found only during the cycle, and they stay.")) {
            const int count = static_cast<int>(std::count_if(tablets.begin(), tablets.end(), [](const auto& t) { return t.InStash; }));
            if (count == 0) {
                ImGui::TextColored(CardUi::kMutedText, "Open a stash tab with tablets to see them here.");
            } else if (ImGui::BeginTable("##rfPreview", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                                         ImVec2(0.f, 160.f))) {
                ImGui::TableSetupColumn("Tablet");
                ImGui::TableSetupColumn("Rarity");
                ImGui::TableSetupColumn("Result");
                ImGui::TableHeadersRow();
                for (const auto& t : tablets) {
                    if (!t.InStash) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(t.BaseName.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(t.Rarity == 0 ? "Normal" : t.Rarity == 1 ? "Magic" : t.Rarity == 2 ? "Rare" : "Unique");
                    ImGui::TableNextColumn();
                    ImGui::TextColored(t.Reforge.What == Fate::Keep ? CardUi::kAccentGreen
                                       : t.Reforge.What == Fate::Reforge ? CardUi::kAccentRed : CardUi::kMutedText,
                                       "%s", t.Reforge.Why.c_str());
                }
                ImGui::EndTable();
            }
        }
        CardUi::EndCard();
    }

    Config                                          m_cfg;
    std::filesystem::path                           m_dir;
    std::string                                     m_saved;      // the text of the settings file
    std::string                                     m_fileNote;
    std::string                                     m_logged[2];   // the last two lines of LogStatus
    bool                                            m_canSave = false;
    std::vector<TabletCrafter::ModDef>              m_defs;
    std::array<std::vector<ListMod>, kTabletProfileCount> m_lists;
    std::array<int, kTabletProfileCount>            m_selected{};
    View                                            m_view = View::All;
    char                                            m_search[64] = "";
    LoopCrafter                                     m_crafter;
    TabletReforge::TabletReforgeController          m_cycle;
    Clock::time_point                               m_nextOrbLook{};
    std::string                                     m_lastTab;           // the open stash tab at the last look
    bool                                            m_crafting = false;  // the last run was the Tablet Crafter's
    bool                                            m_looping = false;   // the last run crafted its results
    PluginSDK::EventsService::Token                 m_frames;     // while a cycle runs
    TabletReforgeGuards::DrawingWatch               m_drawing;
    bool                                            m_shown = false;
    Clock::time_point                               m_lastActive{};
};

} // namespace TabletReforger
