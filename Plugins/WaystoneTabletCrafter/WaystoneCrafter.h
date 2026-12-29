// File: Plugins/WaystoneTabletCrafter/WaystoneCrafter.h
//
// In-game Waystone Crafter module (POEFixer SDK v6).
// Reads visible waystones & currency via InventoryService, evaluates affixes
// and map-stat totals (8102-8106), and applies currency via Win32 SendInput
// using a non-blocking state machine. The plugin starts and stops it (hotkeys and stash bar).

#pragma once

#include <plugin_sdk/PluginSDK.h>
#include "CraftLog.h"
#include "InputHumanizer.h"
#include "ItemRect.h"
#include "OrbUse.h"
#include "CardUi.h"
#include "Hotkeys.h"

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace WaystoneCrafter {

// PoE 2 aggregated map-stat keys (matching WaystoneHelper/config/settings.json release_defaults).
constexpr int kStatItemRarity          = 8103;
constexpr int kStatPackSize            = 8104;
constexpr int kStatMonsterRarity       = 8105;
constexpr int kStatMonsterEff          = 8106;
constexpr int kStatWaystoneDropChance  = 8107;

// What the Map Picker may take, as a combinable mask. A rare waystone holds 6 mods before corruption.
constexpr int kFullRareAffixes = 6;
constexpr int kPickNormal      = 1;
constexpr int kPickMagic       = 2;
constexpr int kPickRareOpen    = 4;   // rare with room for more mods
constexpr int kPickRareFull    = 8;
constexpr int kPickRare        = kPickRareOpen | kPickRareFull;
constexpr int kPickAll         = kPickNormal | kPickMagic | kPickRare;

struct PickKind {
    int         Mask;
    const char* Name;
};
inline constexpr PickKind kPickKinds[] = {
    { kPickNormal,   "Normal" },
    { kPickMagic,    "Magic" },
    { kPickRareOpen, "Rare not full" },
    { kPickRareFull, "Rare full" },
};
constexpr int kPickKindCount = 4;

// The currency the crafters use, in the order the waystone crafter works through it.
struct CraftOrb {
    const char* Name;
    const char* Short;
    bool        ForTablets;
};
inline constexpr CraftOrb kCraftOrbs[] = {
    { "Scroll of Wisdom",     "Wisdom",        false },
    { "Orb of Alchemy",       "Alchemy",       true },
    { "Orb of Transmutation", "Transmutation", true },
    { "Orb of Augmentation",  "Augmentation",  true },
    { "Regal Orb",            "Regal",         true },
    { "Exalted Orb",          "Exalted",       true },
    { "Chaos Orb",            "Chaos",         false },
    { "Vaal Orb",             "Vaal",          false },
};
constexpr int kCraftOrbCount = 8;

inline int CraftOrbIndex(const std::string& name) {
    for (int i = 0; i < kCraftOrbCount; ++i) {
        if (name == kCraftOrbs[i].Name) return i;
    }
    return -1;
}

// Craft currency in the inventory and the open stash tab.
struct OrbStock {
    int  Count[kCraftOrbCount]{};
    bool Needed[kCraftOrbCount]{};  // the next step of an item to craft
    bool InStash = false;           // the open tab holds some

    void Need(const std::string& action) {
        const int i = CraftOrbIndex(action);
        if (i >= 0) Needed[i] = true;
    }
};

struct PickPreset {
    std::string Name             = "Default";
    int         PickCount        = 0;   // 0 = no limit: until the inventory is full
    int         MinTier          = 15;
    int         MaxTier          = 0;   // 0 = any
    int         MinAffixes       = 6;
    int         MaxAffixes       = 0;   // 0 = any
    int         Kinds            = kPickRare; // kPick* mask
    int         Corruption       = 0;   // 0=Any, 1=Corrupted only, 2=Not corrupted
    int         SortBy           = 0;   // 0=Item Rarity, 1=Pack Size, 2=Monster Eff, 3=Waystone Drop, 4=Slot order
    bool        SortAscending    = false; // false = Highest first, true = Lowest first
    int         MinItemRarity    = 0;
    int         MaxItemRarity    = 0;
    int         MinPackSize      = 0;
    int         MaxPackSize      = 0;
    int         MinMonsterRarity = 0;
    int         MaxMonsterRarity = 0;
    int         MinMonsterEff    = 0;
    int         MaxMonsterEff    = 0;
    int         MinWaystoneDrop  = 0;
    int         MaxWaystoneDrop  = 0;
    std::string SkipMods         = "Temporal Chains, Recovery Rate";
};

struct SortRule {
    bool        Enabled          = true;
    std::string Label            = "New Rule";
    std::string TargetFolder;        // optional: click this folder tab first, then TargetTab
    std::string TargetTab;           // top-level tab, folder child tab, OR Map Stash sub-tab (e.g. "8Mod")
    int         MinTier          = 15;
    int         MaxTier          = 0;   // 0 = any (e.g. 14 catches T14 Vaal bricks)
    int         MinAffixes       = 0;
    int         MaxAffixes       = 0;   // 0 = any
    int         RarityFilter     = 0;   // 0=Any, 1=Normal, 2=Magic, 3=Rare
    int         Corruption       = 0;   // 0=Any, 1=Corrupted only, 2=Not corrupted
    int         MinItemRarity    = 0;
    int         MaxItemRarity    = 0;
    int         MinPackSize      = 0;
    int         MaxPackSize      = 0;
    int         MinMonsterRarity = 0;
    int         MaxMonsterRarity = 0;
    int         MinMonsterEff    = 0;
    int         MaxMonsterEff    = 0;
    int         MinWaystoneDrop  = 0;
    int         MaxWaystoneDrop  = 0;
    int         BadModFilter     = 0;   // 0=Any, 1=Skip bad mods, 2=ONLY bad mods
    std::string BadModKeywords;         // optional per-rule CSV; blank = use Map Picker's Bad-Mod Skip list
};

struct Config {
    bool ShowOverlay       = true;
    bool CraftInventory    = true;
    bool CraftOpenStash    = true;
    int  MinTier           = 15;
    int  TargetAffixes     = 6;

    // Step 1: Identify, upgrade & fill affixes
    bool AutoIdentify      = true;
    bool UseAlch           = true;
    bool UseTransmuteAug   = false;
    bool UseRegal          = true;
    bool UseExalt          = true;

    // Step 2: Map-stat thresholds (0 = ignore) + Chaos reroll
    int  MinItemRarity     = 0;
    int  MinPackSize       = 0;
    int  MinMonsterRarity  = 0;
    int  MinMonsterEff     = 0;
    int  MinWaystoneDrop   = 0;
    bool UseChaosReroll    = false;
    int  MaxChaosPerMap    = 5;

    // Step 3: Finish step
    bool UseOmenBeforeChaos = false;
    bool UseOmenBeforeVaal  = false;
    bool UseVaalFinish      = false;
    bool AutoSortAfterCraft = false;
    std::string ChaosOmenName = "Omen of Chaotic";
    std::string VaalOmenName  = "Omen of Corruption";

    // Timing (ms)
    int  ActionDelayMs     = 140;

    // Map Picker (Stash -> Inventory)
    bool PickHighlight        = true;
    int  PickCount            = 0;   // 0 = no limit: until the inventory is full
    int  PickMinTier          = 15;
    int  PickMaxTier          = 0;
    int  PickMinAffixes       = 6;
    int  PickMaxAffixes       = 0;
    int  PickKinds            = kPickRare; // kPick* mask
    int  PickCorruption       = 0;   // 0=Any, 1=Corrupted only, 2=Not corrupted
    int  PickSortBy           = 0;   // 0=Item Rarity, 1=Pack Size, 2=Monster Eff, 3=Waystone Drop, 4=Slot order
    bool PickSortAscending    = false; // false=Highest first, true=Lowest first
    int  PickMinItemRarity    = 0;
    int  PickMaxItemRarity    = 0;
    int  PickMinPackSize      = 0;
    int  PickMaxPackSize      = 0;
    int  PickMinMonsterRarity = 0;
    int  PickMaxMonsterRarity = 0;
    int  PickMinMonsterEff    = 0;
    int  PickMaxMonsterEff    = 0;
    int  PickMinWaystoneDrop  = 0;
    int  PickMaxWaystoneDrop  = 0;
    std::string PickSkipMods  = "Temporal Chains, Recovery Rate";

    // Customizable Map Picker Loadouts / Presets
    int ActivePickPreset = 0;
    std::vector<PickPreset> PickPresets = {
        { "Chill 6-Mod",  0, 15, 0, 6, 6, kPickRare, 2, 0, true,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "Temporal Chains, Recovery Rate" },
        { "Juiced 8-Mod", 0, 15, 0, 8, 0, kPickRare, 0, 0, false, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "" },
        CraftingPreset("Normal",        kPickNormal),
        CraftingPreset("Magic",         kPickMagic),
        CraftingPreset("Rare not full", kPickRareOpen),
        CraftingPreset("Rare full",     kPickRareFull),
        CraftingPreset("All uncorrupted", kPickAll),
    };

    // A loadout that takes uncorrupted waystones of the given kinds, in slot order.
    static PickPreset CraftingPreset(const char* name, int kinds) {
        PickPreset p;
        p.Name       = name;
        p.Kinds      = kinds;
        p.MinAffixes = 0;
        p.Corruption = 2;
        p.SortBy     = 4;
        p.SkipMods.clear();
        return p;
    }

    // Settings from before 1.1.0: they had a pick limit and a rarity filter in place of the kinds.
    static int KindsFromRarityFilter(int rarityFilter, int minAffixes) {
        return (rarityFilter == 1 || minAffixes > 2) ? kPickRare : kPickAll;
    }

    void AddMissingCraftingPresets() {
        for (const auto& def : Config{}.PickPresets) {
            if (def.SortBy != 4 || PickPresets.size() >= 32) continue;
            const bool exists = std::any_of(PickPresets.begin(), PickPresets.end(),
                                            [&](const PickPreset& p) { return p.Name == def.Name; });
            if (!exists) PickPresets.push_back(def);
        }
    }

    void ApplyPickPreset(int idx) {
        if (idx < 0 || static_cast<size_t>(idx) >= PickPresets.size()) return;
        ActivePickPreset = idx;
        const auto& p = PickPresets[static_cast<size_t>(idx)];
        PickCount            = p.PickCount;
        PickMinTier          = p.MinTier;
        PickMaxTier          = p.MaxTier;
        PickMinAffixes       = p.MinAffixes;
        PickMaxAffixes       = p.MaxAffixes;
        PickKinds            = p.Kinds;
        PickCorruption       = p.Corruption;
        PickSortBy           = p.SortBy;
        PickSortAscending    = p.SortAscending;
        PickMinItemRarity    = p.MinItemRarity;
        PickMaxItemRarity    = p.MaxItemRarity;
        PickMinPackSize      = p.MinPackSize;
        PickMaxPackSize      = p.MaxPackSize;
        PickMinMonsterRarity = p.MinMonsterRarity;
        PickMaxMonsterRarity = p.MaxMonsterRarity;
        PickMinMonsterEff    = p.MinMonsterEff;
        PickMaxMonsterEff    = p.MaxMonsterEff;
        PickMinWaystoneDrop  = p.MinWaystoneDrop;
        PickMaxWaystoneDrop  = p.MaxWaystoneDrop;
        PickSkipMods         = p.SkipMods;
    }

    PickPreset CapturePickPreset(const std::string& name) const {
        PickPreset p;
        p.Name             = name.empty() ? "Loadout" : name;
        p.PickCount        = PickCount;
        p.MinTier          = PickMinTier;
        p.MaxTier          = PickMaxTier;
        p.MinAffixes       = PickMinAffixes;
        p.MaxAffixes       = PickMaxAffixes;
        p.Kinds            = PickKinds;
        p.Corruption       = PickCorruption;
        p.SortBy           = PickSortBy;
        p.SortAscending    = PickSortAscending;
        p.MinItemRarity    = PickMinItemRarity;
        p.MaxItemRarity    = PickMaxItemRarity;
        p.MinPackSize      = PickMinPackSize;
        p.MaxPackSize      = PickMaxPackSize;
        p.MinMonsterRarity = PickMinMonsterRarity;
        p.MaxMonsterRarity = PickMaxMonsterRarity;
        p.MinMonsterEff    = PickMinMonsterEff;
        p.MaxMonsterEff    = PickMaxMonsterEff;
        p.MinWaystoneDrop  = PickMinWaystoneDrop;
        p.MaxWaystoneDrop  = PickMaxWaystoneDrop;
        p.SkipMods         = PickSkipMods;
        return p;
    }

    // Dynamic Stash Tab Sorter rules (top-to-bottom priority, first matching enabled rule wins)
    bool SortFromInventory = false; // false = Current Stash Tab, true = Player Inventory
    std::vector<SortRule> SortRules = {
        { true,  "8-Mod / Mega Juice", "", "", 15, 0, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, "" },
        { false, "Brick / Bad Mods",   "", "", 1,  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, "" },
    };

    void Save(const std::filesystem::path& dir) const {
        const auto p = dir / "config" / "waystone_crafter.json";
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream out(p, std::ios::trunc);
        if (!out.is_open()) return;
        auto esc = [](const std::string& s) {
            std::string r;
            for (char c : s) {
                if (c == '\\' || c == '"') r.push_back('\\');
                if (c >= 32) r.push_back(c);
            }
            return r;
        };
        out << "{\n";
        out << "  \"ShowOverlay\": "          << (ShowOverlay          ? "true" : "false") << ",\n";
        out << "  \"CraftInventory\": "       << (CraftInventory       ? "true" : "false") << ",\n";
        out << "  \"CraftOpenStash\": "       << (CraftOpenStash       ? "true" : "false") << ",\n";
        out << "  \"MinTier\": "              << MinTier << ",\n";
        out << "  \"TargetAffixes\": "        << TargetAffixes << ",\n";
        out << "  \"AutoIdentify\": "         << (AutoIdentify         ? "true" : "false") << ",\n";
        out << "  \"UseAlch\": "              << (UseAlch              ? "true" : "false") << ",\n";
        out << "  \"UseTransmuteAug\": "      << (UseTransmuteAug      ? "true" : "false") << ",\n";
        out << "  \"UseRegal\": "             << (UseRegal             ? "true" : "false") << ",\n";
        out << "  \"UseExalt\": "             << (UseExalt             ? "true" : "false") << ",\n";
        out << "  \"MinItemRarity\": "        << MinItemRarity << ",\n";
        out << "  \"MinPackSize\": "          << MinPackSize << ",\n";
        out << "  \"MinMonsterRarity\": "     << MinMonsterRarity << ",\n";
        out << "  \"MinMonsterEff\": "        << MinMonsterEff << ",\n";
        out << "  \"MinWaystoneDrop\": "      << MinWaystoneDrop << ",\n";
        out << "  \"UseChaosReroll\": "       << (UseChaosReroll       ? "true" : "false") << ",\n";
        out << "  \"MaxChaosPerMap\": "       << MaxChaosPerMap << ",\n";
        out << "  \"UseOmenBeforeChaos\": "   << (UseOmenBeforeChaos   ? "true" : "false") << ",\n";
        out << "  \"UseOmenBeforeVaal\": "    << (UseOmenBeforeVaal    ? "true" : "false") << ",\n";
        out << "  \"UseVaalFinish\": "        << (UseVaalFinish        ? "true" : "false") << ",\n";
        out << "  \"AutoSortAfterCraft\": "   << (AutoSortAfterCraft   ? "true" : "false") << ",\n";
        out << "  \"ActionDelayMs\": "        << ActionDelayMs << ",\n";
        out << "  \"PickHighlight\": "        << (PickHighlight        ? "true" : "false") << ",\n";
        out << "  \"PickCount\": "            << PickCount << ",\n";
        out << "  \"PickMinTier\": "          << PickMinTier << ",\n";
        out << "  \"PickMaxTier\": "          << PickMaxTier << ",\n";
        out << "  \"PickMinAffixes\": "       << PickMinAffixes << ",\n";
        out << "  \"PickMaxAffixes\": "       << PickMaxAffixes << ",\n";
        out << "  \"PickKinds\": "            << PickKinds << ",\n";
        out << "  \"PickCorruption\": "       << PickCorruption << ",\n";
        out << "  \"PickSortBy\": "           << PickSortBy << ",\n";
        out << "  \"PickSortAscending\": "    << (PickSortAscending ? "true" : "false") << ",\n";
        out << "  \"PickMinItemRarity\": "    << PickMinItemRarity << ",\n";
        out << "  \"PickMaxItemRarity\": "    << PickMaxItemRarity << ",\n";
        out << "  \"PickMinPackSize\": "      << PickMinPackSize << ",\n";
        out << "  \"PickMaxPackSize\": "      << PickMaxPackSize << ",\n";
        out << "  \"PickMinMonsterRarity\": " << PickMinMonsterRarity << ",\n";
        out << "  \"PickMaxMonsterRarity\": " << PickMaxMonsterRarity << ",\n";
        out << "  \"PickMinMonsterEff\": "    << PickMinMonsterEff << ",\n";
        out << "  \"PickMaxMonsterEff\": "    << PickMaxMonsterEff << ",\n";
        out << "  \"PickMinWaystoneDrop\": "  << PickMinWaystoneDrop << ",\n";
        out << "  \"PickMaxWaystoneDrop\": "  << PickMaxWaystoneDrop << ",\n";
        out << "  \"PickSkipMods\": \""       << esc(PickSkipMods) << "\",\n";
        out << "  \"ActivePickPreset\": "     << ActivePickPreset << ",\n";
        out << "  \"PickPresetCount\": "      << PickPresets.size() << ",\n";
        for (size_t i = 0; i < PickPresets.size(); ++i) {
            const auto& p = PickPresets[i];
            const std::string pfx = "PickPreset" + std::to_string(i) + "_";
            out << "  \"" << pfx << "Name\": \""          << esc(p.Name) << "\",\n";
            out << "  \"" << pfx << "PickCount\": "       << p.PickCount << ",\n";
            out << "  \"" << pfx << "MinTier\": "         << p.MinTier << ",\n";
            out << "  \"" << pfx << "MaxTier\": "         << p.MaxTier << ",\n";
            out << "  \"" << pfx << "MinAffixes\": "      << p.MinAffixes << ",\n";
            out << "  \"" << pfx << "MaxAffixes\": "      << p.MaxAffixes << ",\n";
            out << "  \"" << pfx << "Kinds\": "           << p.Kinds << ",\n";
            out << "  \"" << pfx << "Corruption\": "      << p.Corruption << ",\n";
            out << "  \"" << pfx << "SortBy\": "          << p.SortBy << ",\n";
            out << "  \"" << pfx << "SortAscending\": "   << (p.SortAscending ? "true" : "false") << ",\n";
            out << "  \"" << pfx << "MinRarity\": "       << p.MinItemRarity << ",\n";
            out << "  \"" << pfx << "MaxRarity\": "       << p.MaxItemRarity << ",\n";
            out << "  \"" << pfx << "MinPack\": "         << p.MinPackSize << ",\n";
            out << "  \"" << pfx << "MaxPack\": "         << p.MaxPackSize << ",\n";
            out << "  \"" << pfx << "MinMonsterRarity\": "<< p.MinMonsterRarity << ",\n";
            out << "  \"" << pfx << "MaxMonsterRarity\": "<< p.MaxMonsterRarity << ",\n";
            out << "  \"" << pfx << "MinEff\": "          << p.MinMonsterEff << ",\n";
            out << "  \"" << pfx << "MaxEff\": "          << p.MaxMonsterEff << ",\n";
            out << "  \"" << pfx << "MinDrop\": "         << p.MinWaystoneDrop << ",\n";
            out << "  \"" << pfx << "MaxDrop\": "         << p.MaxWaystoneDrop << ",\n";
            out << "  \"" << pfx << "SkipMods\": \""      << esc(p.SkipMods) << "\",\n";
        }
        out << "  \"SortFromInventory\": "    << (SortFromInventory ? "true" : "false") << ",\n";
        out << "  \"SortRuleCount\": "        << SortRules.size() << (SortRules.empty() ? "\n" : ",\n");
        for (size_t i = 0; i < SortRules.size(); ++i) {
            const auto& r = SortRules[i];
            const std::string pfx = "Sort" + std::to_string(i) + "_";
            out << "  \"" << pfx << "Enabled\": "         << (r.Enabled ? "true" : "false") << ",\n";
            out << "  \"" << pfx << "Label\": \""         << esc(r.Label) << "\",\n";
            out << "  \"" << pfx << "TargetFolder\": \""  << esc(r.TargetFolder) << "\",\n";
            out << "  \"" << pfx << "TargetTab\": \""     << esc(r.TargetTab) << "\",\n";
            out << "  \"" << pfx << "MinTier\": "         << r.MinTier << ",\n";
            out << "  \"" << pfx << "MaxTier\": "         << r.MaxTier << ",\n";
            out << "  \"" << pfx << "MinAffixes\": "      << r.MinAffixes << ",\n";
            out << "  \"" << pfx << "MaxAffixes\": "      << r.MaxAffixes << ",\n";
            out << "  \"" << pfx << "RarityFilter\": "    << r.RarityFilter << ",\n";
            out << "  \"" << pfx << "Corruption\": "      << r.Corruption << ",\n";
            out << "  \"" << pfx << "MinRarity\": "       << r.MinItemRarity << ",\n";
            out << "  \"" << pfx << "MaxRarity\": "       << r.MaxItemRarity << ",\n";
            out << "  \"" << pfx << "MinPack\": "         << r.MinPackSize << ",\n";
            out << "  \"" << pfx << "MaxPack\": "         << r.MaxPackSize << ",\n";
            out << "  \"" << pfx << "MinMonsterRarity\": "<< r.MinMonsterRarity << ",\n";
            out << "  \"" << pfx << "MaxMonsterRarity\": "<< r.MaxMonsterRarity << ",\n";
            out << "  \"" << pfx << "MinEff\": "          << r.MinMonsterEff << ",\n";
            out << "  \"" << pfx << "MaxEff\": "          << r.MaxMonsterEff << ",\n";
            out << "  \"" << pfx << "MinDrop\": "         << r.MinWaystoneDrop << ",\n";
            out << "  \"" << pfx << "MaxDrop\": "         << r.MaxWaystoneDrop << ",\n";
            out << "  \"" << pfx << "BadModFilter\": "    << r.BadModFilter << ",\n";
            out << "  \"" << pfx << "BadModKeywords\": \""<< esc(r.BadModKeywords) << "\""
                << (i + 1 < SortRules.size() ? ",\n" : "\n");
        }
        out << "}\n";
    }

    void Load(const std::filesystem::path& dir) {
        const auto p = dir / "config" / "waystone_crafter.json";
        std::ifstream in(p);
        if (!in.is_open()) {
            ApplyPickPreset(static_cast<int>(PickPresets.size()) - 1); // first start: "All uncorrupted"
            return;
        }
        const std::string c((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        auto readBool = [&](const char* k, bool fb) -> bool {
            const size_t pos = c.find(std::string("\"") + k + "\"");
            if (pos == std::string::npos) return fb;
            const size_t col = c.find(':', pos);
            if (col == std::string::npos) return fb;
            const size_t t = c.find("true", col);
            const size_t f = c.find("false", col);
            if (t != std::string::npos && (f == std::string::npos || t < f)) return true;
            if (f != std::string::npos) return false;
            return fb;
        };
        auto readInt = [&](const char* k, int lo, int hi, int& dst) {
            const size_t pos = c.find(std::string("\"") + k + "\"");
            if (pos == std::string::npos) return;
            const size_t col = c.find(':', pos);
            if (col == std::string::npos) return;
            const int v = std::atoi(c.c_str() + col + 1);
            if (v >= lo && v <= hi) dst = v;
        };
        auto readStr = [&](const char* k, std::string& dst) {
            const size_t pos = c.find(std::string("\"") + k + "\"");
            if (pos == std::string::npos) return;
            const size_t col = c.find(':', pos);
            const size_t q1 = (col != std::string::npos) ? c.find('"', col + 1) : std::string::npos;
            if (q1 == std::string::npos) return;
            std::string val;
            for (size_t i = q1 + 1; i < c.size() && c[i] != '"'; ++i) {
                if (c[i] == '\\' && i + 1 < c.size()) ++i;
                val.push_back(c[i]);
            }
            dst = std::move(val);
        };
        ShowOverlay        = readBool("ShowOverlay", ShowOverlay);
        CraftInventory     = readBool("CraftInventory", CraftInventory);
        CraftOpenStash     = readBool("CraftOpenStash", CraftOpenStash);
        AutoIdentify       = readBool("AutoIdentify", AutoIdentify);
        UseAlch            = readBool("UseAlch", UseAlch);
        UseTransmuteAug    = readBool("UseTransmuteAug", UseTransmuteAug);
        UseRegal           = readBool("UseRegal", UseRegal);
        UseExalt           = readBool("UseExalt", UseExalt);
        UseChaosReroll     = readBool("UseChaosReroll", UseChaosReroll);
        UseOmenBeforeChaos = readBool("UseOmenBeforeChaos", UseOmenBeforeChaos);
        UseOmenBeforeVaal  = readBool("UseOmenBeforeVaal", UseOmenBeforeVaal);
        UseVaalFinish      = readBool("UseVaalFinish", UseVaalFinish);
        AutoSortAfterCraft = readBool("AutoSortAfterCraft", AutoSortAfterCraft);
        PickHighlight      = readBool("PickHighlight", PickHighlight);
        readInt("MinTier",              1,  16,  MinTier);
        readInt("TargetAffixes",        3,  6,   TargetAffixes);
        readInt("MinItemRarity",        0,  300, MinItemRarity);
        readInt("MinPackSize",          0,  200, MinPackSize);
        readInt("MinMonsterRarity",     0,  300, MinMonsterRarity);
        readInt("MinMonsterEff",        0,  200, MinMonsterEff);
        readInt("MinWaystoneDrop",      0,  800, MinWaystoneDrop);
        readInt("MaxChaosPerMap",       1,  30,  MaxChaosPerMap);
        readInt("ActionDelayMs",        60, 600, ActionDelayMs);
        PickSortAscending  = readBool("PickSortAscending", PickSortAscending);
        readInt("PickCount",            0,  60,  PickCount);
        readInt("PickMinTier",          1,  16,  PickMinTier);
        readInt("PickMaxTier",          0,  16,  PickMaxTier);
        readInt("PickMinAffixes",       0,  8,   PickMinAffixes);
        readInt("PickMaxAffixes",       0,  8,   PickMaxAffixes);
        readInt("PickKinds",            0,  kPickAll, PickKinds);
        readInt("PickCorruption",       0,  2,   PickCorruption);
        readInt("PickSortBy",           0,  4,   PickSortBy);
        readInt("PickMinItemRarity",    0,  300, PickMinItemRarity);
        readInt("PickMaxItemRarity",    0,  300, PickMaxItemRarity);
        readInt("PickMinPackSize",      0,  200, PickMinPackSize);
        readInt("PickMaxPackSize",      0,  200, PickMaxPackSize);
        readInt("PickMinMonsterRarity", 0,  300, PickMinMonsterRarity);
        readInt("PickMaxMonsterRarity", 0,  300, PickMaxMonsterRarity);
        readInt("PickMinMonsterEff",    0,  200, PickMinMonsterEff);
        readInt("PickMaxMonsterEff",    0,  200, PickMaxMonsterEff);
        readInt("PickMinWaystoneDrop",  0,  800, PickMinWaystoneDrop);
        readInt("PickMaxWaystoneDrop",  0,  800, PickMaxWaystoneDrop);
        readStr("PickSkipMods", PickSkipMods);
        readInt("ActivePickPreset", 0, 31, ActivePickPreset);
        const bool legacyPicker = c.find("\"PickKinds\"") == std::string::npos;
        if (legacyPicker) {
            int rarityFilter = 1;
            readInt("PickRarityFilter", 0, 1, rarityFilter);
            PickKinds = KindsFromRarityFilter(rarityFilter, PickMinAffixes);
            PickCount = 0;
        }
        int presetCount = -1;
        readInt("PickPresetCount", 0, 32, presetCount);
        if (presetCount > 0) {
            PickPresets.clear();
            PickPresets.resize(static_cast<size_t>(presetCount));
            for (size_t i = 0; i < PickPresets.size(); ++i) {
                auto& p = PickPresets[i];
                const std::string pfx = "PickPreset" + std::to_string(i) + "_";
                readStr((pfx + "Name").c_str(),             p.Name);
                readStr((pfx + "SkipMods").c_str(),         p.SkipMods);
                p.SortAscending = readBool((pfx + "SortAscending").c_str(), p.SortAscending);
                readInt((pfx + "PickCount").c_str(),        0, 60,  p.PickCount);
                readInt((pfx + "MinTier").c_str(),          1, 16,  p.MinTier);
                readInt((pfx + "MaxTier").c_str(),          0, 16,  p.MaxTier);
                readInt((pfx + "MinAffixes").c_str(),       0, 8,   p.MinAffixes);
                readInt((pfx + "MaxAffixes").c_str(),       0, 8,   p.MaxAffixes);
                readInt((pfx + "Kinds").c_str(),            0, kPickAll, p.Kinds);
                if (legacyPicker) {
                    int rarityFilter = 1;
                    readInt((pfx + "RarityFilter").c_str(), 0, 1, rarityFilter);
                    p.Kinds     = KindsFromRarityFilter(rarityFilter, p.MinAffixes);
                    p.PickCount = 0;
                }
                readInt((pfx + "Corruption").c_str(),       0, 2,   p.Corruption);
                readInt((pfx + "SortBy").c_str(),           0, 4,   p.SortBy);
                readInt((pfx + "MinRarity").c_str(),        0, 300, p.MinItemRarity);
                readInt((pfx + "MaxRarity").c_str(),        0, 300, p.MaxItemRarity);
                readInt((pfx + "MinPack").c_str(),          0, 200, p.MinPackSize);
                readInt((pfx + "MaxPack").c_str(),          0, 200, p.MaxPackSize);
                readInt((pfx + "MinMonsterRarity").c_str(), 0, 300, p.MinMonsterRarity);
                readInt((pfx + "MaxMonsterRarity").c_str(), 0, 300, p.MaxMonsterRarity);
                readInt((pfx + "MinEff").c_str(),           0, 200, p.MinMonsterEff);
                readInt((pfx + "MaxEff").c_str(),           0, 200, p.MaxMonsterEff);
                readInt((pfx + "MinDrop").c_str(),          0, 800, p.MinWaystoneDrop);
                readInt((pfx + "MaxDrop").c_str(),          0, 800, p.MaxWaystoneDrop);
            }
        }
        if (legacyPicker) AddMissingCraftingPresets();
        if (ActivePickPreset < 0 || static_cast<size_t>(ActivePickPreset) >= PickPresets.size()) {
            ActivePickPreset = 0;
        }
        SortFromInventory = readBool("SortFromInventory", SortFromInventory);
        int ruleCount = -1;
        readInt("SortRuleCount", 0, 32, ruleCount);
        if (ruleCount >= 0) {
            SortRules.clear();
            SortRules.resize(static_cast<size_t>(ruleCount));
        }
        for (size_t i = 0; i < SortRules.size(); ++i) {
            auto& r = SortRules[i];
            const std::string pfx = "Sort" + std::to_string(i) + "_";
            r.Enabled = readBool((pfx + "Enabled").c_str(), r.Enabled);
            readStr((pfx + "Label").c_str(),          r.Label);
            readStr((pfx + "TargetFolder").c_str(),   r.TargetFolder);
            readStr((pfx + "TargetTab").c_str(),      r.TargetTab);
            readStr((pfx + "BadModKeywords").c_str(), r.BadModKeywords);
            readInt((pfx + "MinTier").c_str(),          1, 16,  r.MinTier);
            readInt((pfx + "MaxTier").c_str(),          0, 16,  r.MaxTier);
            readInt((pfx + "MinAffixes").c_str(),       0, 8,   r.MinAffixes);
            readInt((pfx + "MaxAffixes").c_str(),       0, 8,   r.MaxAffixes);
            readInt((pfx + "RarityFilter").c_str(),     0, 3,   r.RarityFilter);
            readInt((pfx + "Corruption").c_str(),       0, 2,   r.Corruption);
            readInt((pfx + "MinRarity").c_str(),        0, 300, r.MinItemRarity);
            readInt((pfx + "MaxRarity").c_str(),        0, 300, r.MaxItemRarity);
            readInt((pfx + "MinPack").c_str(),          0, 200, r.MinPackSize);
            readInt((pfx + "MaxPack").c_str(),          0, 200, r.MaxPackSize);
            readInt((pfx + "MinMonsterRarity").c_str(), 0, 300, r.MinMonsterRarity);
            readInt((pfx + "MaxMonsterRarity").c_str(), 0, 300, r.MaxMonsterRarity);
            readInt((pfx + "MinEff").c_str(),           0, 200, r.MinMonsterEff);
            readInt((pfx + "MaxEff").c_str(),           0, 200, r.MaxMonsterEff);
            readInt((pfx + "MinDrop").c_str(),          0, 800, r.MinWaystoneDrop);
            readInt((pfx + "MaxDrop").c_str(),          0, 800, r.MaxWaystoneDrop);
            readInt((pfx + "BadModFilter").c_str(),     0, 2,   r.BadModFilter);
        }
    }
};

struct WaystoneInfo {
    uintptr_t Address     = 0;
    int       InventoryId = 0;
    bool      InStash     = false;
    int       SlotX       = 0;
    int       SlotY       = 0;
    float     ScreenX     = 0.f;
    float     ScreenY     = 0.f;
    float     ScreenW     = 0.f;
    float     ScreenH     = 0.f;
    int       Tier        = 0;
    int       Rarity      = 0; // 0=Normal, 1=Magic, 2=Rare, 3=Unique
    int       AffixCount  = 0;
    bool      IsIdentified = true;
    bool      IsCorrupted  = false;
    int       ItemRarity   = 0;
    int       PackSize     = 0;
    int       MonsterRarity = 0;
    int       MonsterEff   = 0;
    int       WaystoneDrop = 0;
    std::string NextAction;    // Currency name needed, or "" if done/skipped
    bool      Passed       = false;
    bool      HasBadMod    = false;
    std::string BadModHit;
    std::string ModsHaystack; // lowercase explicit mods text for per-rule keyword matching
    int       PickRank     = 0;  // 1..N if matched by Map Picker in stash
    int       SortRuleIdx  = -1; // 0..SortRules.size()-1 if matched by Tab Sorter in stash
};

// The kPick* kind of a waystone, 0 for a unique. An unidentified rare still needs work, so it is not full.
inline int PickKindOf(const WaystoneInfo& ws) {
    if (ws.Rarity == 0) return kPickNormal;
    if (ws.Rarity == 1) return kPickMagic;
    if (ws.Rarity != 2) return 0;
    return (ws.IsIdentified && ws.AffixCount >= kFullRareAffixes) ? kPickRareFull : kPickRareOpen;
}

// What the stash bar shows.
struct BarInfo {
    bool        StashOpen = false;
    int         StashMaps = 0;
    int         Ready     = 0;
    int         Corrupted = 0;
    int         ToCraft   = 0;   // open tab and inventory, as the crafter would run
    int         BagToCraft   = 0; // inventory alone, also while it is switched off
    int         StashToCraft = 0; // open tab alone, also while it is switched off
    int         ToTake    = 0;
    int         ToSort    = 0;
    OrbStock    Orbs;
    int         BagFree   = 0;
    int         KindMatches[kPickKindCount]{}; // stash maps per kind that pass the other picker filters
};

struct CurrencySlot {
    int         InventoryId = 0;
    float       CenterX     = 0.f;
    float       CenterY     = 0.f;
    int         StackCount  = 0;
    std::string Name;
};

inline bool IsWaystoneItem(const PluginSDK::InventoryItem& it) {
    if (it.Path.find("Waystone") != std::string::npos ||
        it.Path.find("Maps/") != std::string::npos) {
        return true;
    }
    return it.BaseTypeName.find("Waystone") != std::string::npos;
}

inline int ParseWaystoneTier(const std::string& baseName) {
    const size_t pos = baseName.find("Tier ");
    if (pos == std::string::npos) return 0;
    return std::atoi(baseName.c_str() + pos + 5);
}

inline bool IsPlayerBackpack(int invId, const std::string& name) {
    if (invId == 1) return true;
    std::string low = name;
    for (char& c : low) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return low.find("maininventory") != std::string::npos;
}

inline bool IsOpenStash(int invId, const std::string& name, int w, int h) {
    if (PluginSDK::IsGuildStashInventoryId(invId)) return false;
    if (invId == 1) return false;
    std::string low = name;
    for (char& c : low) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (low.find("guild") != std::string::npos || low.find("maininventory") != std::string::npos) return false;
    static const char* kSkip[] = {
        "bodyarmour", "weapon", "offhand", "helm", "glove", "boot", "amulet",
        "ring", "belt", "flask", "charm", "cursor", "trinket", "trade", "vendor",
        "merchant", "ritual", "anoint", "bench", "passive", "skill", "gem"
    };
    for (const char* s : kSkip) {
        if (low.find(s) != std::string::npos) return false;
    }
    return low.find("stash") != std::string::npos ||
           invId >= 20 ||
           (w >= 10 && h >= 5);
}

inline bool SendClientClick(HWND gameHwnd, float clientX, float clientY, bool rightClick,
                            bool holdShift = false, bool holdCtrl = false) {
    return Humanizer::SendHumanClick(gameHwnd, clientX, clientY, rightClick, holdShift, holdCtrl);
}

inline std::string ToLowerAscii(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}

inline std::vector<std::string> ParseCsvKeywords(const std::string& csv) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < csv.size()) {
        const size_t comma = csv.find(',', i);
        std::string tok = (comma == std::string::npos) ? csv.substr(i) : csv.substr(i, comma - i);
        const size_t b = tok.find_first_not_of(" \t\r\n");
        if (b != std::string::npos) {
            const size_t e = tok.find_last_not_of(" \t\r\n");
            out.push_back(ToLowerAscii(tok.substr(b, e - b + 1)));
        }
        if (comma == std::string::npos) break;
        i = comma + 1;
    }
    return out;
}

class Crafter {
public:
    enum class State { Idle, ClickOmen, WaitAfterOmen, ClickCurrency, ClickTarget, CheckTarget, WaitRefresh };
    enum class SortState { Pull, SwitchToTarget, Dump, SwitchBack };

    Config& Settings() { return m_cfg; }
    const Config& Settings() const { return m_cfg; }
    bool IsRunning() const { return m_running || m_picking || m_sorting; }

    void Load(const std::filesystem::path& dir) {
        m_pluginDir = dir;
        m_cfg.Load(dir);
        std::snprintf(m_skipBuf, sizeof(m_skipBuf), "%s", m_cfg.PickSkipMods.c_str());
        if (!m_cfg.PickPresets.empty()) {
            const size_t idx = static_cast<size_t>((std::max)(0, m_cfg.ActivePickPreset));
            if (idx < m_cfg.PickPresets.size()) {
                std::snprintf(m_presetNameBuf, sizeof(m_presetNameBuf), "%s", m_cfg.PickPresets[idx].Name.c_str());
            }
        }
    }
    void Save(const std::filesystem::path& dir) const { m_cfg.Save(dir); }

    void Start() {
        m_picking = false;
        m_sorting = false;
        m_running = true;
        m_state = State::Idle;
        m_craftBatch.clear();
        m_batchIdx = 0;
        m_batchStackLeft = 0;
        m_chaosUsedPerAddr.clear();
        m_actionsDone = 0;
        m_stuckAddr = 0;
        m_stuckSameCount = 0;
        m_orbUse.Reset();
        m_status = "Crafting (" + Hotkeys::StopKeys() + " to stop)...";
        CraftLog::Line("--- Craft waystones: %d in reach", GetBarInfo().ToCraft);
    }

    void StartPick() {
        m_running = false;
        m_sorting = false;
        m_picking = true;
        m_state = State::Idle;
        m_pickedCount = 0;
        m_pickBagFree = -1;
        m_pickNoMove  = 0;
        m_pickedAddrs.clear();
        m_status = "Picking maps (" + Hotkeys::StopKeys() + " to stop)...";
    }

    void StartSort() {
        m_running = false;
        m_picking = false;
        m_sorting = true;
        m_sortState = SortState::Pull;
        m_sortSourceBars.clear();
        m_sortTargetFolder.clear();
        m_sortTargetTab.clear();
        m_sortFolderClicked = false;
        m_sortActiveRule = -1;
        m_sortMovedTotal = 0;
        m_sortInitialBagAddrs.clear();
        m_sortInitialBagCaptured = false;
        m_sortPulledAddrs.clear();
        m_sortDumpedAddrs.clear();
        m_sortToggleOpened = false;
        m_sortFromInventory = m_cfg.SortFromInventory;
        m_status = m_sortFromInventory
            ? "Sorting inventory (" + Hotkeys::StopKeys() + " to stop)..."
            : "Sorting stash tab (" + Hotkeys::StopKeys() + " to stop)...";
    }

    void Stop(const std::string& reason = "Stopped.") {
        Humanizer::Cancel();
        if (IsRunning()) CraftLog::Line("--- %s", reason.c_str());
        m_running = false;
        m_picking = false;
        m_sorting = false;
        m_state = State::Idle;
        m_pendingTargetAddr = 0;
        m_status = reason;
    }

    const std::string& Status() const { return m_status; }
    void SetStatus(const std::string& text) { m_status = text; }

    // Counts from the latest scan.
    BarInfo GetBarInfo() const {
        BarInfo b;
        b.BagFree      = m_bagFreeCells;
        b.Ready        = m_stashReady;
        b.BagToCraft   = m_bagToCraft;
        b.StashToCraft = m_stashToCraft;
        b.Orbs         = m_orbs;
        for (const auto& ws : m_waystones) {
            if (!ws.NextAction.empty()) { ++b.ToCraft; b.Orbs.Need(ws.NextAction); }
            if (ws.SortRuleIdx >= 0)    ++b.ToSort;
            if (!ws.InStash) continue;
            ++b.StashMaps;
            if (ws.IsCorrupted) ++b.Corrupted;
            for (int i = 0; i < kPickKindCount; ++i) {
                if (MatchesPicker(ws, kPickKinds[i].Mask)) ++b.KindMatches[i];
            }
        }
        b.StashOpen = m_stashOpen;
        b.ToTake    = (std::min)(static_cast<int>(m_pickMatches.size()), m_bagFreeCells);
        if (m_cfg.PickCount > 0) b.ToTake = (std::min)(b.ToTake, m_cfg.PickCount);
        return b;
    }

    // The active loadout's name, with * while the pick list or corruption filter differs from what it saved.
    std::string LoadoutLabel() const {
        if (static_cast<size_t>(m_cfg.ActivePickPreset) >= m_cfg.PickPresets.size()) return "(no loadout)";
        const auto& p = m_cfg.PickPresets[static_cast<size_t>(m_cfg.ActivePickPreset)];
        const bool changed = p.Kinds != m_cfg.PickKinds || p.Corruption != m_cfg.PickCorruption;
        return changed ? p.Name + " *" : p.Name;
    }

    void StepLoadout(const PluginSDK::Context* ctx, int step) {
        const int n = static_cast<int>(m_cfg.PickPresets.size());
        if (n > 0) LoadPreset(ctx, ((m_cfg.ActivePickPreset + step) % n + n) % n);
    }

    void SetPickList(const PluginSDK::Context* ctx, int kinds, int corruption) {
        m_cfg.PickKinds      = kinds;
        m_cfg.PickCorruption = corruption;
        if (ctx) ScanVisible(ctx);
    }

    void SetCraftFrom(const PluginSDK::Context* ctx, bool inventory, bool openStash) {
        m_cfg.CraftInventory = inventory;
        m_cfg.CraftOpenStash = openStash;
        if (ctx) ScanVisible(ctx);
    }

    // Called every frame from DrawUI() while in-game.
    void Tick(const PluginSDK::Context* ctx) {
        if (!ctx) return;

        const auto now = std::chrono::steady_clock::now();
        // Refresh visible waystone scan every 250ms when idle.
        if (!m_running && !m_picking && !m_sorting) {
            if (m_lastScan.time_since_epoch().count() == 0 ||
                (now - m_lastScan) >= std::chrono::milliseconds(250)) {
                m_lastScan = now;
                ScanVisible(ctx);
            }
            return;
        }

        // Safety: stop if PoE 2 is not the foreground window or host automation is driving input.
        HWND gameHwnd = ctx->Game.GetGameWindow();
        if (!gameHwnd || GetForegroundWindow() != gameHwnd) {
            Stop("Stopped: PoE 2 window lost focus.");
            return;
        }
        if (ctx->Game.IsHostAutomationActive()) {
            Stop("Stopped: Exile-UI host automation is active.");
            return;
        }

        if (Humanizer::IsBusy()) {
            m_nextStepAt = (std::max)(m_nextStepAt, now + std::chrono::milliseconds(60));
            return;
        }
        // Release continuous Shift-hold as soon as the final click of a batch finishes.
        if (m_state == State::WaitRefresh && Humanizer::BatchShiftHeld()) {
            Humanizer::SetBatchShift(false);
        }
        if (now < m_nextStepAt) return;

        if (m_sorting || m_picking) {
            ctx->Inventory.Scan(1);
        }

        const int delayMs = Humanizer::EffectiveDelayMs(m_cfg.ActionDelayMs);

        // --- Stash Tab Sorter mode (Pull batch -> Switch tab -> Dump pulled -> Switch back) ---
        if (m_sorting) {
            TickSort(ctx, gameHwnd, now, delayMs);
            return;
        }

        // --- Map Picker mode (Ctrl + Left-Click from Stash -> Inventory) ---
        if (m_picking) {
            m_lastScan = now;
            ScanVisible(ctx);

            if (m_cfg.PickCount > 0 && m_pickedCount >= m_cfg.PickCount) {
                Stop("Picked " + std::to_string(m_pickedCount) + " map(s) into Inventory.");
                return;
            }
            if (m_bagFreeCells == 0) {
                Stop("Stopped: Inventory full (" + std::to_string(m_pickedCount) + " picked).");
                return;
            }

            // Without a pick limit a refused move must not click through the whole tab.
            m_pickNoMove  = (m_pickedCount > 0 && m_bagFreeCells == m_pickBagFree) ? m_pickNoMove + 1 : 0;
            m_pickBagFree = m_bagFreeCells;
            if (m_pickNoMove >= 4) {
                Stop("Stopped: maps are not reaching the inventory. Is it full?");
                return;
            }

            for (const auto& ws : m_pickMatches) {
                if (m_pickedAddrs.find(ws.Address) != m_pickedAddrs.end()) continue;
                const float cx = ws.ScreenX + ws.ScreenW * 0.5f;
                const float cy = ws.ScreenY + ws.ScreenH * 0.5f;
                if (!SendClientClick(gameHwnd, cx, cy, false, false, true)) {
                    Stop("Stopped: failed to Ctrl+Click map.");
                    return;
                }
                m_pickedAddrs[ws.Address] = 1;
                ++m_pickedCount;
                ctx->Inventory.Scan(ws.InventoryId);
                ctx->Inventory.Scan(1);
                m_status = "Picked " + std::to_string(m_pickedCount) +
                           (m_cfg.PickCount > 0 ? "/" + std::to_string(m_cfg.PickCount) : std::string()) + " (T" + std::to_string(ws.Tier) +
                           " R" + std::to_string(ws.ItemRarity) + "%)";
                m_nextStepAt = now + std::chrono::milliseconds(delayMs + 40);
                return;
            }

            Stop("Done picking (" + std::to_string(m_pickedCount) + " picked, no more matching stash maps).");
            return;
        }

        if (m_state == State::ClickOmen) {
            if (!SendClientClick(gameHwnd, m_omenX, m_omenY, true)) {
                Stop("Stopped: failed to click Omen.");
                return;
            }
            m_state = State::WaitAfterOmen;
            m_nextStepAt = now + std::chrono::milliseconds(delayMs);
            return;
        }

        if (m_state == State::WaitAfterOmen) {
            m_state = State::ClickCurrency;
            // Fall through to ClickCurrency on next tick.
        }

        if (m_state == State::ClickCurrency) {
            if (!SendClientClick(gameHwnd, m_currX, m_currY, true)) {
                Stop("Stopped: failed to click currency.");
                return;
            }
            m_state = State::ClickTarget;
            m_nextStepAt = now + std::chrono::milliseconds((std::max)(45, delayMs / 2));
            return;
        }

        if (m_state == State::ClickTarget) {
            if (m_batchIdx >= m_craftBatch.size()) {
                m_craftBatch.clear();
                m_state = State::WaitRefresh;
                m_nextStepAt = now + std::chrono::milliseconds(Humanizer::EffectiveDelayMs(m_cfg.ActionDelayMs, 110));
                return;
            }
            // Hold Shift continuously across multi-map batches so PoE 2 keeps the orb on cursor.
            if (m_batchIdx == 0 && m_craftBatch.size() > 1 && m_batchStackLeft > 1) {
                Humanizer::SetBatchShift(true);
            }
            const auto& bt = m_craftBatch[m_batchIdx];
            m_orbUse.Begin(ctx, bt.InvId, bt.X, bt.Y, m_pendingCurrency, "Waystone T" + std::to_string(bt.Tier));
            if (!SendClientClick(gameHwnd, bt.X, bt.Y, false, false, false)) {
                Stop("Stopped: failed to click waystone.");
                return;
            }
            m_nextClickAt = now + std::chrono::milliseconds(delayMs);
            m_state = State::CheckTarget;
            return;
        }

        if (m_state == State::CheckTarget) {
            const auto result = m_orbUse.Tick(ctx, gameHwnd);
            if (result == OrbUse::Result::Wait) return;
            if (result == OrbUse::Result::Failed) {
                Stop("Stopped: " + m_orbUse.Error() + ".");
                return;
            }
            if (result == OrbUse::Result::Retry) {
                m_craftBatch.clear();
                m_state = State::Idle;
                m_nextStepAt = now + std::chrono::milliseconds(delayMs);
                return;
            }
            const auto& bt = m_craftBatch[m_batchIdx];
            ++m_actionsDone;
            --m_batchStackLeft;
            if (m_pendingCurrency == "Chaos Orb") {
                m_chaosUsedPerAddr[bt.Addr]++;
            }
            ++m_batchIdx;
            const bool moreInBatch = (m_batchIdx < m_craftBatch.size()) && (m_batchStackLeft > 0);
            if (moreInBatch) {
                m_status = m_pendingCurrency + " batch " + std::to_string(m_batchIdx) + "/" +
                           std::to_string(m_craftBatch.size()) + " (" + std::to_string(m_actionsDone) + " total)";
                m_state      = State::ClickTarget;
                m_nextStepAt = (std::max)(now, m_nextClickAt);
            } else {
                m_craftBatch.clear();
                m_state = State::WaitRefresh;
                // The check has read the item. The orb stacks still need a scan, and scans are asynchronous.
                ctx->Inventory.Scan(m_currencyInvId);
                m_nextStepAt = now + std::chrono::milliseconds(Humanizer::EffectiveDelayMs(m_cfg.ActionDelayMs, 110));
            }
            return;
        }

        // Idle or WaitRefresh -> rescan and pick the next currency batch pass.
        m_lastScan = now;
        ScanVisible(ctx);

        std::string batchCurr;
        for (const auto& orb : kCraftOrbs) {
            for (const auto& ws : m_waystones) {
                if (ws.NextAction == orb.Name) {
                    batchCurr = orb.Name;
                    break;
                }
            }
            if (!batchCurr.empty()) break;
        }

        if (batchCurr.empty()) {
            if (m_cfg.AutoSortAfterCraft && !m_activeTabName.empty()) {
                const int doneClicks = m_actionsDone;
                StartSort();
                m_status = "Crafted (" + std::to_string(doneClicks) + " clicks) -> auto-sorting...";
                return;
            }
            Stop("Done! All matching waystones crafted (" + std::to_string(m_actionsDone) + " clicks).");
            return;
        }

        const CurrencySlot* curr = FindCurrency(batchCurr);
        if (!curr) {
            Stop("Out of " + batchCurr + " (" + std::to_string(m_actionsDone) + " clicks done).");
            return;
        }

        // Optional Omen activation (Omen applies to 1 orb only -> disable multi-click batching when active).
        const CurrencySlot* omen = nullptr;
        if (batchCurr == "Chaos Orb" && m_cfg.UseOmenBeforeChaos && !m_cfg.ChaosOmenName.empty()) {
            omen = FindCurrencySubstring(m_cfg.ChaosOmenName);
        } else if (batchCurr == "Vaal Orb" && m_cfg.UseOmenBeforeVaal && !m_cfg.VaalOmenName.empty()) {
            omen = FindCurrencySubstring(m_cfg.VaalOmenName);
        }

        m_craftBatch.clear();
        const int maxBatch = omen ? 1 : (std::max)(1, curr->StackCount);
        for (const auto& ws : m_waystones) {
            if (ws.NextAction != batchCurr) continue;
            BatchTarget bt;
            bt.Addr       = ws.Address;
            bt.InvId      = ws.InventoryId;
            bt.Tier       = ws.Tier;
            bt.Rarity     = ws.Rarity;
            bt.AffixCount = ws.AffixCount;
            bt.Identified = ws.IsIdentified;
            bt.X          = ws.ScreenX + ws.ScreenW * 0.5f;
            bt.Y          = ws.ScreenY + ws.ScreenH * 0.5f;
            m_craftBatch.push_back(bt);
            if (static_cast<int>(m_craftBatch.size()) >= maxBatch) break;
        }

        // Anti-stuck guard: if first target in batch is unchanged after 3 consecutive passes, stop cleanly.
        const auto& first = m_craftBatch.front();
        const int stateHash = first.Rarity * 100 + first.AffixCount * 2 + (first.Identified ? 1 : 0);
        if (first.Addr == m_stuckAddr && stateHash == m_stuckRarity) {
            if (++m_stuckSameCount >= 3) {
                Stop("Stuck: waystone unchanged after 3 passes — raise Global Base Delay.");
                return;
            }
        } else {
            m_stuckAddr      = first.Addr;
            m_stuckRarity    = stateHash;
            m_stuckSameCount = 0;
        }

        m_batchIdx          = 0;
        m_batchStackLeft    = (std::max)(1, curr->StackCount);
        m_pendingTargetAddr = first.Addr;
        m_pendingCurrency   = batchCurr;
        m_currencyInvId     = curr->InventoryId;
        m_currX             = curr->CenterX;
        m_currY             = curr->CenterY;
        m_status            = "Picking " + batchCurr + " for " + std::to_string(m_craftBatch.size()) +
                              " map(s) (" + std::to_string(m_actionsDone) + " done)";

        if (omen) {
            m_omenX = omen->CenterX;
            m_omenY = omen->CenterY;
            m_state = State::ClickOmen;
        } else {
            m_state = State::ClickCurrency;
        }
        return;
    }

    // Draws compact badges & borders on visible waystones + floating status pill while running.
    // showBanner is off while the stash bar shows the status itself.
    void DrawOverlay(const PluginSDK::Context* ctx, bool showBanner) const {
        if (!ctx || (!m_cfg.ShowOverlay && !m_cfg.PickHighlight && !m_running && !m_picking && !m_sorting)) return;

        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        if (dl && (m_cfg.ShowOverlay || m_cfg.PickHighlight)) {
            for (const auto& ws : m_waystones) {
                if (ws.ScreenW < 8.f || ws.ScreenH < 8.f) continue;
                const ImVec2 p0(ws.ScreenX, ws.ScreenY);
                const ImVec2 p1(ws.ScreenX + ws.ScreenW, ws.ScreenY + ws.ScreenH);

                if (m_cfg.PickHighlight && ws.PickRank > 0) {
                    dl->AddRect(p0, p1, IM_COL32(0, 230, 255, 245), 0.f, 0, 2.5f);
                    char rankBuf[16]{};
                    std::snprintf(rankBuf, sizeof(rankBuf), "#%d", ws.PickRank);
                    dl->AddRectFilled(ImVec2(p1.x - 24.f, p0.y), ImVec2(p1.x, p0.y + 14.f), IM_COL32(0, 40, 50, 220));
                    dl->AddText(ImVec2(p1.x - 22.f, p0.y), IM_COL32(80, 245, 255, 255), rankBuf);
                } else if (m_cfg.ShowOverlay) {
                    ImU32 borderCol = IM_COL32(160, 160, 160, 180);
                    if (ws.IsCorrupted) {
                        borderCol = IM_COL32(220, 60, 60, 220);
                    } else if (ws.Passed && ws.NextAction.empty()) {
                        borderCol = IM_COL32(60, 220, 90, 235);
                    } else if (!ws.NextAction.empty()) {
                        borderCol = IM_COL32(255, 195, 50, 235);
                    }
                    dl->AddRect(p0, p1, borderCol, 0.f, 0, 2.0f);
                }

                if (m_cfg.ShowOverlay) {
                    // Top-left affix count badge
                    char badge[32]{};
                    std::snprintf(badge, sizeof(badge), "%dm", ws.AffixCount);
                    dl->AddRectFilled(p0, ImVec2(p0.x + 24.f, p0.y + 14.f), IM_COL32(0, 0, 0, 200));
                    dl->AddText(ImVec2(p0.x + 2.f, p0.y), IM_COL32(100, 220, 255, 255), badge);

                    // Bottom badge: next currency or OK
                    const char* tag = ws.IsCorrupted ? "CORR" : (ws.NextAction.empty() ? "OK" : ShortCurrencyTag(ws.NextAction));
                    const ImU32 tagCol = ws.IsCorrupted ? IM_COL32(255, 90, 90, 255)
                                       : (ws.NextAction.empty() ? IM_COL32(90, 240, 110, 255)
                                                                : IM_COL32(255, 210, 70, 255));
                    dl->AddRectFilled(ImVec2(p0.x, p1.y - 14.f), p1, IM_COL32(0, 0, 0, 200));
                    dl->AddText(ImVec2(p0.x + 2.f, p1.y - 14.f), tagCol, tag);
                }
            }
        }

        if (showBanner && (m_running || m_picking || m_sorting)) {
            ImGui::SetNextWindowPos(ImVec2(24.f, 24.f), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowBgAlpha(0.88f);
            const ImVec4 borderC = m_sorting ? ImVec4(0.75f, 0.45f, 1.0f, 0.95f)
                                 : (m_picking ? ImVec4(0.15f, 0.90f, 1.0f, 0.95f)
                                              : ImVec4(1.0f, 0.78f, 0.20f, 0.95f));
            ImGui::PushStyleColor(ImGuiCol_Border, borderC);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
            if (ImGui::Begin("##WaystoneCrafterBanner", nullptr,
                             ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                             ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings)) {
                ImGui::TextColored(borderC, m_sorting ? "Tab Sorter ACTIVE"
                                          : (m_picking ? "Map Picker ACTIVE" : "Waystone Crafter ACTIVE"));
                ImGui::SameLine();
                ImGui::TextDisabled("(%s to stop)", Hotkeys::StopKeys().c_str());
                ImGui::TextUnformatted(m_status.c_str());
            }
            ImGui::End();
            ImGui::PopStyleVar();
            ImGui::PopStyleColor();
        }
    }

    void DrawSettings(const PluginSDK::Context* ctx) {
        if (ImGui::BeginTabBar("##WaystoneSubTabs")) {
            if (ImGui::BeginTabItem((Hotkeys::Label("Crafter", Hotkeys::Get().Craft) + "###Craft").c_str())) {
                DrawCrafterSettings(ctx);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem((Hotkeys::Label("Map Picker", Hotkeys::Get().Pick) + "###Pick").c_str())) {
                DrawPickerSettings(ctx);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem((Hotkeys::Label("Tab Sorter", Hotkeys::Get().Sort) + "###Sort").c_str())) {
                DrawSorterSettings(ctx);
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }

    static void DrawMinMaxRow(const char* label, const char* idSuffix, int& minV, int& maxV,
                              int minLo, int hi, const char* fmtMin, const char* fmtMax) {
        ImGui::PushID(idSuffix);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(115.f);
        const float avail = ImGui::GetContentRegionAvail().x;
        const float w = (std::max)(68.f, (avail - 32.f) * 0.5f);
        ImGui::SetNextItemWidth(w);
        ImGui::DragInt("##min", &minV, 1.0f, minLo, hi, fmtMin);
        ImGui::SameLine();
        ImGui::TextColored(CardUi::kMutedText, "to");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(w);
        ImGui::DragInt("##max", &maxV, 1.0f, 0, hi, maxV == 0 ? "Any" : fmtMax);
        ImGui::PopID();
    }

    void DrawSorterSettings(const PluginSDK::Context* ctx) {
        if (CardUi::BeginCard("##SortTop", "Stash Tab Sorter",
                "Top-to-bottom priority (first enabled match wins). Works with top tabs, folder tabs, and Map Stash sub-tabs.")) {
            if (!IsRunning()) {
                const std::string sortBtnLbl = Hotkeys::Label(m_cfg.SortFromInventory ? "Sort Inventory" : "Sort Current Tab",
                                                              Hotkeys::Get().Sort);
                if (CardUi::PrimaryButton(sortBtnLbl.c_str())) StartSort();
            } else {
                if (CardUi::DangerButton(("STOP (" + Hotkeys::StopKeys() + ")").c_str())) Stop("Stopped by button.");
            }
            ImGui::SameLine();
            if (ImGui::Button("Rescan##sort") && ctx) {
                ctx->Inventory.Scan(1);
                ScanVisible(ctx);
            }
            ImGui::SameLine();
            if (ImGui::Button("+ Add Rule")) {
                SortRule nr;
                nr.Label = "Rule " + std::to_string(m_cfg.SortRules.size() + 1);
                m_cfg.SortRules.push_back(std::move(nr));
            }
            ImGui::SameLine();
            if (ImGui::Button("Save Rules") && !m_pluginDir.empty()) {
                m_cfg.Save(m_pluginDir);
                m_status = "Saved " + std::to_string(m_cfg.SortRules.size()) + " sort rule(s).";
            }
            ImGui::SameLine();
            CardUi::Badge(IsRunning() ? "Running" : "Idle",
                              IsRunning() ? CardUi::kAccentAmber : CardUi::kMutedText);
            ImGui::TextUnformatted("Source:");
            ImGui::SameLine();
            if (ImGui::RadioButton("Current Stash Tab", !m_cfg.SortFromInventory)) m_cfg.SortFromInventory = false;
            ImGui::SameLine();
            if (ImGui::RadioButton("Inventory", m_cfg.SortFromInventory)) m_cfg.SortFromInventory = true;
            ImGui::TextColored(CardUi::kMutedText, "Active: %s | %s",
                m_activePathStr.empty() ? "(open stash)" : m_activePathStr.c_str(),
                m_status.c_str());
        }
        CardUi::EndCard();

        const char* rarItems[]    = { "Any", "Normal", "Magic", "Rare" };
        const char* corrItems[]   = { "Any", "Corrupted only", "Not corrupted" };
        const char* badModItems[] = { "Any (ignore bad-mod list)", "Skip bad mods", "ONLY bad mods (brick)" };

        int moveUpIdx = -1, moveDownIdx = -1, deleteIdx = -1;
        for (size_t i = 0; i < m_cfg.SortRules.size(); ++i) {
            auto& r = m_cfg.SortRules[i];
            int matchCount = 0;
            const bool wantStash = !m_cfg.SortFromInventory;
            for (const auto& ws : m_waystones) {
                if (ws.InStash == wantStash && ws.SortRuleIdx == static_cast<int>(i)) ++matchCount;
            }
            ImGui::PushID(static_cast<int>(i));
            char cardId[32]{};
            std::snprintf(cardId, sizeof(cardId), "##SortCard%zu", i);
            char hdr[160]{};
            std::snprintf(hdr, sizeof(hdr), "%sRule %d: %s -> [%s] (%d map%s)###SortRule%zu",
                r.Enabled ? "" : "[OFF] ",
                static_cast<int>(i + 1),
                r.Label.empty() ? "Unnamed" : r.Label.c_str(),
                r.TargetTab.empty() ? "pick tab" : r.TargetTab.c_str(),
                matchCount, matchCount == 1 ? "" : "s", i);

            if (CardUi::BeginCard(cardId, nullptr)) {
                if (ImGui::CollapsingHeader(hdr, i == 0 ? ImGuiTreeNodeFlags_DefaultOpen : 0)) {
                    ImGui::Checkbox("Enabled", &r.Enabled);
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Up") && i > 0) moveUpIdx = static_cast<int>(i);
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Down") && i + 1 < m_cfg.SortRules.size()) moveDownIdx = static_cast<int>(i);
                    ImGui::SameLine();
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.65f, 0.18f, 0.18f, 1.0f));
                    if (ImGui::SmallButton("Delete")) deleteIdx = static_cast<int>(i);
                    ImGui::PopStyleColor();

                    CardUi::TwoColLayout rcols("##SortRuleCols", 540.f);

                    char nameBuf[64]{};
                    std::snprintf(nameBuf, sizeof(nameBuf), "%s", r.Label.c_str());
                    CardUi::RowLabel("Rule name", 115.f);
                    if (ImGui::InputText("##rName", nameBuf, sizeof(nameBuf))) r.Label = nameBuf;

                    const char* folderPreview = r.TargetFolder.empty() ? "(none / current folder)" : r.TargetFolder.c_str();
                    CardUi::RowLabel("Folder", 115.f);
                    if (ImGui::BeginCombo("##rFolder", folderPreview)) {
                        if (ImGui::Selectable("(none / current folder)", r.TargetFolder.empty())) r.TargetFolder.clear();
                        for (const auto& tn : m_stashTabNames) {
                            const bool sel = (r.TargetFolder == tn);
                            if (ImGui::Selectable(tn.c_str(), sel)) r.TargetFolder = tn;
                            if (sel) ImGui::SetItemDefaultFocus();
                        }
                        ImGui::EndCombo();
                    }

                    const char* curPreview = r.TargetTab.empty() ? "(select destination tab)" : r.TargetTab.c_str();
                    CardUi::RowLabel("Destination", 115.f);
                    if (ImGui::BeginCombo("##rDest", curPreview)) {
                        for (const auto& bar : m_uiTabBars) {
                            const char* pfx = (bar.Level == 0) ? "[Top] " : (bar.Level == 1) ? "[Folder] " : "[SubTab] ";
                            for (const auto& btn : bar.Buttons) {
                                const bool sel = (r.TargetTab == btn.Name);
                                const std::string lbl = std::string(pfx) + btn.Name + (btn.IsActive ? " (current)" : "");
                                if (ImGui::Selectable(lbl.c_str(), sel)) r.TargetTab = btn.Name;
                                if (sel) ImGui::SetItemDefaultFocus();
                            }
                        }
                        for (const auto& tn : m_stashTabNames) {
                            bool already = false;
                            for (const auto& bar : m_uiTabBars) {
                                for (const auto& b : bar.Buttons) if (b.Name == tn) already = true;
                            }
                            if (already) continue;
                            const bool sel = (r.TargetTab == tn);
                            const std::string lbl = "[List] " + tn;
                            if (ImGui::Selectable(lbl.c_str(), sel)) r.TargetTab = tn;
                            if (sel) ImGui::SetItemDefaultFocus();
                        }
                        ImGui::EndCombo();
                    }

                    CardUi::RowLabel("Rarity", 115.f);
                    ImGui::Combo("##rRar", &r.RarityFilter, rarItems, 4);
                    CardUi::RowLabel("Corruption", 115.f);
                    ImGui::Combo("##rCorr", &r.Corruption, corrItems, 3);
                    CardUi::RowLabel("Bad mods", 115.f);
                    ImGui::Combo("##rBad", &r.BadModFilter, badModItems, 3);
                    ImGui::BeginDisabled(r.BadModFilter == 0);
                    char kwBuf[256]{};
                    std::snprintf(kwBuf, sizeof(kwBuf), "%s", r.BadModKeywords.c_str());
                    CardUi::RowLabel("Keywords", 115.f);
                    if (ImGui::InputTextWithHint("##rKw", "blank = Map Picker list", kwBuf, sizeof(kwBuf))) {
                        r.BadModKeywords = kwBuf;
                    }
                    ImGui::EndDisabled();

                    rcols.NextColumn();
                    DrawMinMaxRow("Tier",           "s_tier", r.MinTier,          r.MaxTier,          1, 16,  "T%d",  "T%d");
                    DrawMinMaxRow("Explicit Mods",  "s_mods", r.MinAffixes,       r.MaxAffixes,       0, 8,   "%d",   "%d");
                    DrawMinMaxRow("Item Rarity",    "s_rar",  r.MinItemRarity,    r.MaxItemRarity,    0, 300, "%d%%", "%d%%");
                    DrawMinMaxRow("Pack Size",      "s_pack", r.MinPackSize,      r.MaxPackSize,      0, 200, "%d%%", "%d%%");
                    DrawMinMaxRow("Monster Rarity", "s_mrar", r.MinMonsterRarity, r.MaxMonsterRarity, 0, 300, "%d%%", "%d%%");
                    DrawMinMaxRow("Monster Eff",    "s_eff",  r.MinMonsterEff,    r.MaxMonsterEff,    0, 200, "%d%%", "%d%%");
                    DrawMinMaxRow("Waystone Drop",  "s_drop", r.MinWaystoneDrop,  r.MaxWaystoneDrop,  0, 800, "%d%%", "%d%%");
                }
            }
            CardUi::EndCard();
            ImGui::PopID();
        }
        if (moveUpIdx > 0) {
            std::swap(m_cfg.SortRules[static_cast<size_t>(moveUpIdx)],
                      m_cfg.SortRules[static_cast<size_t>(moveUpIdx - 1)]);
        } else if (moveDownIdx >= 0 && static_cast<size_t>(moveDownIdx + 1) < m_cfg.SortRules.size()) {
            std::swap(m_cfg.SortRules[static_cast<size_t>(moveDownIdx)],
                      m_cfg.SortRules[static_cast<size_t>(moveDownIdx + 1)]);
        } else if (deleteIdx >= 0 && static_cast<size_t>(deleteIdx) < m_cfg.SortRules.size()) {
            m_cfg.SortRules.erase(m_cfg.SortRules.begin() + deleteIdx);
        }
    }

    void DrawPickerSettings(const PluginSDK::Context* ctx) {
        if (!m_picking && !m_running) {
            if (CardUi::PrimaryButton(Hotkeys::Label("Pick Matching Maps", Hotkeys::Get().Pick).c_str())) StartPick();
        } else {
            if (CardUi::DangerButton(("STOP (" + Hotkeys::StopKeys() + ")").c_str())) Stop("Stopped by button.");
        }
        ImGui::SameLine();
        if (ImGui::Button("Rescan Stash") && ctx) {
            ctx->Inventory.Scan(1);
            ScanVisible(ctx);
        }
        ImGui::SameLine();
        CardUi::Badge(m_picking ? "Picking" : "Idle",
                          m_picking ? CardUi::kAccentAmber : CardUi::kMutedText);
        ImGui::SameLine();
        ImGui::TextColored(CardUi::kMutedText, "%s", m_status.c_str());
        ImGui::Dummy(ImVec2(0.f, 3.f));

        CardUi::TwoColLayout cols("##PickerCols");

        // --- LEFT COLUMN ---
        if (CardUi::BeginCard("##PickLoadout", "Loadouts & Picking")) {
            const char* activePresetLabel = (!m_cfg.PickPresets.empty() &&
                                             m_cfg.ActivePickPreset >= 0 &&
                                             static_cast<size_t>(m_cfg.ActivePickPreset) < m_cfg.PickPresets.size())
                ? m_cfg.PickPresets[static_cast<size_t>(m_cfg.ActivePickPreset)].Name.c_str()
                : "(none)";
            CardUi::RowLabel("Loadout", 105.f);
            if (ImGui::BeginCombo("##pLoadout", activePresetLabel)) {
                for (size_t i = 0; i < m_cfg.PickPresets.size(); ++i) {
                    const bool sel = (m_cfg.ActivePickPreset == static_cast<int>(i));
                    if (ImGui::Selectable(m_cfg.PickPresets[i].Name.c_str(), sel)) {
                        LoadPreset(ctx, static_cast<int>(i));
                    }
                    if (sel) ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }

            CardUi::RowLabel("Name", 105.f);
            ImGui::InputText("##pName", m_presetNameBuf, sizeof(m_presetNameBuf));

            if (ImGui::SmallButton("Save")) {
                std::string nm = m_presetNameBuf[0] ? std::string(m_presetNameBuf) : std::string(activePresetLabel);
                if (m_cfg.ActivePickPreset >= 0 && static_cast<size_t>(m_cfg.ActivePickPreset) < m_cfg.PickPresets.size()) {
                    m_cfg.PickPresets[static_cast<size_t>(m_cfg.ActivePickPreset)] = m_cfg.CapturePickPreset(nm);
                } else {
                    m_cfg.PickPresets.push_back(m_cfg.CapturePickPreset(nm));
                    m_cfg.ActivePickPreset = static_cast<int>(m_cfg.PickPresets.size()) - 1;
                }
                if (!m_pluginDir.empty()) m_cfg.Save(m_pluginDir);
                m_status = "Saved loadout: " + nm;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("+ New")) {
                std::string nm = "Loadout " + std::to_string(m_cfg.PickPresets.size() + 1);
                m_cfg.PickPresets.push_back(m_cfg.CapturePickPreset(nm));
                m_cfg.ActivePickPreset = static_cast<int>(m_cfg.PickPresets.size()) - 1;
                std::snprintf(m_presetNameBuf, sizeof(m_presetNameBuf), "%s", nm.c_str());
                if (!m_pluginDir.empty()) m_cfg.Save(m_pluginDir);
                m_status = "Created loadout: " + nm;
            }
            if (m_cfg.PickPresets.size() > 1) {
                ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.65f, 0.18f, 0.18f, 1.0f));
                if (ImGui::SmallButton("Delete##preset")) {
                    const int idx = m_cfg.ActivePickPreset;
                    if (idx >= 0 && static_cast<size_t>(idx) < m_cfg.PickPresets.size()) {
                        m_cfg.PickPresets.erase(m_cfg.PickPresets.begin() + idx);
                        m_cfg.ActivePickPreset = (std::max)(0, idx - 1);
                        m_cfg.ApplyPickPreset(m_cfg.ActivePickPreset);
                        std::snprintf(m_skipBuf, sizeof(m_skipBuf), "%s", m_cfg.PickSkipMods.c_str());
                        std::snprintf(m_presetNameBuf, sizeof(m_presetNameBuf), "%s",
                                      m_cfg.PickPresets[static_cast<size_t>(m_cfg.ActivePickPreset)].Name.c_str());
                        if (!m_pluginDir.empty()) m_cfg.Save(m_pluginDir);
                    }
                }
                ImGui::PopStyleColor();
            }

            ImGui::Separator();
            ImGui::Checkbox("Highlight matching stash maps (Cyan #1, #2...)", &m_cfg.PickHighlight);
            CardUi::RowLabel("Pick count", 105.f);
            ImGui::SliderInt("##pCount", &m_cfg.PickCount, 0, 60, m_cfg.PickCount == 0 ? "Until inventory is full" : "%d map(s)");

            for (int i = 0; i < kPickKindCount; ++i) {
                if (i % 2 == 0) CardUi::RowLabel(i == 0 ? "Pick list" : "", 105.f);
                else            ImGui::SameLine(250.f);
                ImGui::CheckboxFlags(kPickKinds[i].Name, &m_cfg.PickKinds, kPickKinds[i].Mask);
            }

            const char* corrItems[] = { "Any", "Corrupted only", "Not corrupted" };
            CardUi::RowLabel("Corruption", 105.f);
            ImGui::Combo("##pickCorr", &m_cfg.PickCorruption, corrItems, 3);

            const char* sortItems[] = { "Item Rarity", "Pack Size", "Monster Effectiveness", "Waystone Drop", "Slot order" };
            CardUi::RowLabel("Sort by", 105.f);
            ImGui::Combo("##pickSort", &m_cfg.PickSortBy, sortItems, 5);

            ImGui::BeginDisabled(m_cfg.PickSortBy == 4);
            int dir = m_cfg.PickSortAscending ? 1 : 0;
            const char* dirItems[] = { "Highest first", "Lowest first" };
            CardUi::RowLabel("Order", 105.f);
            if (ImGui::Combo("##pickDir", &dir, dirItems, 2)) {
                m_cfg.PickSortAscending = (dir == 1);
            }
            ImGui::EndDisabled();
        }
        CardUi::EndCard();

        if (CardUi::BeginCard("##PickBadMods", "Bad-Mod Skip",
                "Comma-separated keywords (case-insensitive). Examples: Temporal Chains, Recovery Rate, Elemental Weakness, Penetrates, Chilled Ground")) {
            ImGui::SetNextItemWidth(-1.f);
            if (ImGui::InputTextWithHint("##PickSkipMods", "Temporal Chains, Recovery Rate...", m_skipBuf, sizeof(m_skipBuf))) {
                m_cfg.PickSkipMods = m_skipBuf;
            }
        }
        CardUi::EndCard();

        // --- RIGHT COLUMN ---
        cols.NextColumn();

        if (CardUi::BeginCard("##PickFilters", "Min / Max Filters",
                "Drag or double-click to type. Set Max to 0 for Any. Explicit Mods applies to rare maps only.")) {
            DrawMinMaxRow("Tier",           "p_tier", m_cfg.PickMinTier,          m_cfg.PickMaxTier,          1, 16,  "T%d",  "T%d");
            DrawMinMaxRow("Explicit Mods",  "p_mods", m_cfg.PickMinAffixes,       m_cfg.PickMaxAffixes,       0, 8,   "%d",   "%d");
            DrawMinMaxRow("Item Rarity",    "p_rar",  m_cfg.PickMinItemRarity,    m_cfg.PickMaxItemRarity,    0, 300, "%d%%", "%d%%");
            DrawMinMaxRow("Pack Size",      "p_pack", m_cfg.PickMinPackSize,      m_cfg.PickMaxPackSize,      0, 200, "%d%%", "%d%%");
            DrawMinMaxRow("Monster Rarity", "p_mrar", m_cfg.PickMinMonsterRarity, m_cfg.PickMaxMonsterRarity, 0, 300, "%d%%", "%d%%");
            DrawMinMaxRow("Monster Eff",    "p_eff",  m_cfg.PickMinMonsterEff,    m_cfg.PickMaxMonsterEff,    0, 200, "%d%%", "%d%%");
            DrawMinMaxRow("Waystone Drop",  "p_drop", m_cfg.PickMinWaystoneDrop,  m_cfg.PickMaxWaystoneDrop,  0, 800, "%d%%", "%d%%");
        }
        CardUi::EndCard();

        if (CardUi::BeginCard("##PickMatches", "Matching Stash Maps")) {
            ImGui::TextColored(CardUi::kMutedText, "Matches: %d | Bag free cells: %d",
                static_cast<int>(m_pickMatches.size()), m_bagFreeCells);
            if (!m_pickMatches.empty() && ImGui::BeginTable("##PickPreview", 7,
                    ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                    ImVec2(0.f, 150.f))) {
                ImGui::TableSetupColumn("#");
                ImGui::TableSetupColumn("Tier");
                ImGui::TableSetupColumn("Mods");
                ImGui::TableSetupColumn("Rar%");
                ImGui::TableSetupColumn("Pack%");
                ImGui::TableSetupColumn("Eff%");
                ImGui::TableSetupColumn("Drop%");
                ImGui::TableHeadersRow();
                for (const auto& ws : m_pickMatches) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0); ImGui::TextColored(ImVec4(0.3f, 0.95f, 1.f, 1.f), "#%d", ws.PickRank);
                    ImGui::TableSetColumnIndex(1); ImGui::Text("T%d%s", ws.Tier, ws.IsCorrupted ? "*" : "");
                    ImGui::TableSetColumnIndex(2); ImGui::Text("%d", ws.AffixCount);
                    ImGui::TableSetColumnIndex(3); ImGui::Text("%d", ws.ItemRarity);
                    ImGui::TableSetColumnIndex(4); ImGui::Text("%d", ws.PackSize);
                    ImGui::TableSetColumnIndex(5); ImGui::Text("%d", ws.MonsterEff);
                    ImGui::TableSetColumnIndex(6); ImGui::Text("%d", ws.WaystoneDrop);
                }
                ImGui::EndTable();
            }
        }
        CardUi::EndCard();
    }

    void DrawCrafterSettings(const PluginSDK::Context* ctx) {
        if (!m_running) {
            if (CardUi::PrimaryButton(Hotkeys::Label("Start Crafting", Hotkeys::Get().Craft).c_str())) Start();
        } else {
            if (CardUi::DangerButton(("STOP (" + Hotkeys::StopKeys() + ")").c_str())) Stop("Stopped by button.");
        }
        ImGui::SameLine();
        if (ImGui::Button("Rescan Now") && ctx) {
            ctx->Inventory.Scan(1);
            ScanVisible(ctx);
        }
        ImGui::SameLine();
        CardUi::Badge(m_running ? "Running" : "Idle",
                          m_running ? CardUi::kAccentAmber : CardUi::kMutedText);
        ImGui::SameLine();
        ImGui::TextColored(CardUi::kMutedText, "%s", m_status.c_str());
        ImGui::Dummy(ImVec2(0.f, 3.f));

        {
            CardUi::TwoColLayout cols("##WsCraftCols");

            // --- LEFT COLUMN ---
        if (CardUi::BeginCard("##WsGeneral", "General")) {
            ImGui::Checkbox("Show waystone status badges on screen", &m_cfg.ShowOverlay);
            ImGui::Checkbox("Craft Inventory", &m_cfg.CraftInventory);
            ImGui::SameLine();
            ImGui::Checkbox("Craft Open Stash Tab", &m_cfg.CraftOpenStash);

            CardUi::RowLabel("Min tier", 115.f);
            ImGui::SliderInt("##wsMinTier", &m_cfg.MinTier, 1, 16, "Tier %d");
            CardUi::RowLabel("Target mods", 115.f);
            ImGui::SliderInt("##wsAffixes", &m_cfg.TargetAffixes, 3, 6, "%d mods");
            CardUi::RowLabel("Click delay", 115.f);
            ImGui::SliderInt("##wsDelay", &m_cfg.ActionDelayMs, 60, 500, "%d ms");
        }
        CardUi::EndCard();

        if (CardUi::BeginCard("##WsStep1", "Step 1: Identify, Upgrade & Fill")) {
            ImGui::Checkbox("Auto-Identify unID maps (Scroll of Wisdom)", &m_cfg.AutoIdentify);
            ImGui::Checkbox("Orb of Alchemy (Normal & Magic -> Rare)", &m_cfg.UseAlch);
            ImGui::Checkbox("Transmute + Aug fallback (Normal -> Magic)", &m_cfg.UseTransmuteAug);
            ImGui::Checkbox("Regal Orb (Magic -> Rare, if no Alch)", &m_cfg.UseRegal);
            ImGui::Checkbox("Exalted Orb (fill Rare up to target mods)", &m_cfg.UseExalt);
        }
        CardUi::EndCard();

        // --- RIGHT COLUMN ---
        cols.NextColumn();

        if (CardUi::BeginCard("##WsStep2", "Step 2: Map-Stat Thresholds",
                "Set any threshold to 0% to ignore it.")) {
            CardUi::RowLabel("Item rarity", 115.f);
            ImGui::SliderInt("##wsRar", &m_cfg.MinItemRarity, 0, 200, "%d%%");
            CardUi::RowLabel("Pack size", 115.f);
            ImGui::SliderInt("##wsPack", &m_cfg.MinPackSize, 0, 120, "%d%%");
            CardUi::RowLabel("Monster rarity", 115.f);
            ImGui::SliderInt("##wsMrar", &m_cfg.MinMonsterRarity, 0, 200, "%d%%");
            CardUi::RowLabel("Monster eff.", 115.f);
            ImGui::SliderInt("##wsEff", &m_cfg.MinMonsterEff, 0, 120, "%d%%");
            CardUi::RowLabel("Waystone drop", 115.f);
            ImGui::SliderInt("##wsDrop", &m_cfg.MinWaystoneDrop, 0, 500, "%d%%");

            ImGui::Checkbox("Chaos Orb reroll if below thresholds", &m_cfg.UseChaosReroll);
            ImGui::BeginDisabled(!m_cfg.UseChaosReroll);
            CardUi::RowLabel("Max Chaos / map", 115.f);
            ImGui::SliderInt("##wsMaxChaos", &m_cfg.MaxChaosPerMap, 1, 30);
            ImGui::EndDisabled();
        }
        CardUi::EndCard();

        if (CardUi::BeginCard("##WsStep3", "Step 3: Finish")) {
            ImGui::Checkbox("Activate Omen before Chaos (Omen of Chaotic)", &m_cfg.UseOmenBeforeChaos);
            ImGui::Checkbox("Vaal Orb finish (corrupt passing maps)", &m_cfg.UseVaalFinish);
            ImGui::BeginDisabled(!m_cfg.UseVaalFinish);
            ImGui::Indent(14.f);
            ImGui::Checkbox("Activate Omen before Vaal (Omen of Corruption)", &m_cfg.UseOmenBeforeVaal);
            ImGui::Unindent(14.f);
            ImGui::EndDisabled();
            ImGui::Checkbox("Auto-run Tab Sorter when finished", &m_cfg.AutoSortAfterCraft);
            ImGui::TextColored(CardUi::kMutedText, "Distilled Emotions use the Instill UI and are not automated.");
        }
        CardUi::EndCard();
        }

        // Full-width preview card below columns
        if (CardUi::BeginCard("##WsPreviewCard", "Visible Waystones")) {
            int readyCount = 0, needCount = 0;
            for (const auto& ws : m_waystones) {
                if (ws.NextAction.empty()) ++readyCount;
                else ++needCount;
            }
            ImGui::TextColored(CardUi::kMutedText,
                "T%d+: %d total | %d need crafting | %d done/skipped | Currencies: %d",
                m_cfg.MinTier, static_cast<int>(m_waystones.size()), needCount, readyCount,
                static_cast<int>(m_currencies.size()));
            if (m_waystones.empty()) {
                ImGui::TextColored(CardUi::kMutedText,
                    "Diag: %d invs scanned, %d raw items, %d with screen rect (open Inventory/Stash in-game)",
                    m_diagInvs, m_diagRawItems, m_diagRectItems);
            }

            if (!m_waystones.empty() && ImGui::BeginTable("##WaystonePreview", 7,
                    ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                    ImVec2(0.f, 150.f))) {
                ImGui::TableSetupColumn("Tier");
                ImGui::TableSetupColumn("Rarity");
                ImGui::TableSetupColumn("Mods");
                ImGui::TableSetupColumn("Rar%");
                ImGui::TableSetupColumn("Pack%");
                ImGui::TableSetupColumn("Eff%");
                ImGui::TableSetupColumn("Next Step");
                ImGui::TableHeadersRow();
                for (const auto& ws : m_waystones) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0); ImGui::Text("T%d", ws.Tier);
                    ImGui::TableSetColumnIndex(1);
                    const char* rarStr = (ws.Rarity == 0) ? "Norm" : (ws.Rarity == 1) ? "Magic" : (ws.Rarity == 2) ? "Rare" : "Uniq";
                    ImGui::TextUnformatted(rarStr);
                    ImGui::TableSetColumnIndex(2); ImGui::Text("%d", ws.AffixCount);
                    ImGui::TableSetColumnIndex(3); ImGui::Text("%d", ws.ItemRarity);
                    ImGui::TableSetColumnIndex(4); ImGui::Text("%d", ws.PackSize);
                    ImGui::TableSetColumnIndex(5); ImGui::Text("%d", ws.MonsterEff);
                    ImGui::TableSetColumnIndex(6);
                    if (ws.IsCorrupted) ImGui::TextColored(ImVec4(1.f, 0.35f, 0.35f, 1.f), "Corrupted");
                    else if (!ws.IsIdentified) ImGui::TextColored(ImVec4(1.f, 0.55f, 0.25f, 1.f), "UnID");
                    else if (ws.NextAction.empty()) ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.45f, 1.f), "Done");
                    else ImGui::TextColored(ImVec4(1.f, 0.84f, 0.25f, 1.f), "%s", ws.NextAction.c_str());
                }
                ImGui::EndTable();
            }
        }
        CardUi::EndCard();
    }

private:
    void LoadPreset(const PluginSDK::Context* ctx, int idx) {
        m_cfg.ApplyPickPreset(idx);
        std::snprintf(m_skipBuf, sizeof(m_skipBuf), "%s", m_cfg.PickSkipMods.c_str());
        std::snprintf(m_presetNameBuf, sizeof(m_presetNameBuf), "%s", m_cfg.PickPresets[static_cast<size_t>(idx)].Name.c_str());
        m_status = "Loaded loadout: " + m_cfg.PickPresets[static_cast<size_t>(idx)].Name;
        if (ctx) ScanVisible(ctx);
    }

    static const char* ShortCurrencyTag(const std::string& name) {
        if (name == "Scroll of Wisdom")     return "ID";
        if (name == "Orb of Alchemy")       return "ALCH";
        if (name == "Orb of Transmutation") return "TRNS";
        if (name == "Orb of Augmentation")  return "AUG";
        if (name == "Regal Orb")            return "REGL";
        if (name == "Exalted Orb")          return "EX";
        if (name == "Chaos Orb")            return "CHAO";
        if (name == "Vaal Orb")             return "VAAL";
        return "USE";
    }

    bool PassesThresholds(const WaystoneInfo& ws) const {
        if (m_cfg.MinItemRarity    > 0 && ws.ItemRarity    < m_cfg.MinItemRarity)    return false;
        if (m_cfg.MinPackSize      > 0 && ws.PackSize      < m_cfg.MinPackSize)      return false;
        if (m_cfg.MinMonsterRarity > 0 && ws.MonsterRarity < m_cfg.MinMonsterRarity) return false;
        if (m_cfg.MinMonsterEff    > 0 && ws.MonsterEff    < m_cfg.MinMonsterEff)    return false;
        if (m_cfg.MinWaystoneDrop  > 0 && ws.WaystoneDrop  < m_cfg.MinWaystoneDrop)  return false;
        return true;
    }

    std::string DecideNextAction(const WaystoneInfo& ws) const {
        if (ws.IsCorrupted || ws.Rarity >= 3) return "";
        if (!ws.IsIdentified) {
            return m_cfg.AutoIdentify ? "Scroll of Wisdom" : "";
        }

        // Normal (0)
        if (ws.Rarity == 0) {
            if (m_cfg.UseAlch && FindCurrency("Orb of Alchemy")) return "Orb of Alchemy";
            if (m_cfg.UseTransmuteAug) return "Orb of Transmutation";
            if (m_cfg.UseAlch) return "Orb of Alchemy"; // lets runner report "Out of Orb of Alchemy"
            return "";
        }

        // Magic (1): PoE 2 Orb of Alchemy upgrades Magic directly to 4-mod Rare.
        if (ws.Rarity == 1) {
            if (m_cfg.UseAlch && FindCurrency("Orb of Alchemy")) return "Orb of Alchemy";
            if (m_cfg.UseRegal && FindCurrency("Regal Orb")) return "Regal Orb";
            if (m_cfg.UseTransmuteAug && ws.AffixCount < 2) return "Orb of Augmentation";
            if (m_cfg.UseAlch) return "Orb of Alchemy";
            if (m_cfg.UseRegal) return "Regal Orb";
            return "";
        }

        // Rare (2): fill affixes first
        if (ws.AffixCount < m_cfg.TargetAffixes) {
            if (m_cfg.UseExalt) return "Exalted Orb";
            return "";
        }

        // Rare with target affixes: check map-stat thresholds
        if (!PassesThresholds(ws)) {
            if (m_cfg.UseChaosReroll) {
                const auto it = m_chaosUsedPerAddr.find(ws.Address);
                const int used = (it != m_chaosUsedPerAddr.end()) ? it->second : 0;
                if (used < m_cfg.MaxChaosPerMap) {
                    return "Chaos Orb";
                }
            }
            return "";
        }

        // Passed thresholds -> optional Vaal finish
        if (m_cfg.UseVaalFinish) {
            return "Vaal Orb";
        }
        return "";
    }

    const CurrencySlot* FindCurrency(const std::string& exactName) const {
        for (const auto& c : m_currencies) {
            if (c.Name == exactName && c.StackCount > 0) return &c;
        }
        return nullptr;
    }

    const CurrencySlot* FindCurrencySubstring(const std::string& substr) const {
        for (const auto& c : m_currencies) {
            if (c.StackCount > 0 && c.Name.find(substr) != std::string::npos) return &c;
        }
        return nullptr;
    }

    bool MatchesPicker(const WaystoneInfo& ws, int kinds) const {
        const int kind = PickKindOf(ws);
        if (!ws.InStash || (kind & kinds) == 0) return false;
        // The mods of an unidentified map cannot be checked, so it only passes when no mod filter is set.
        if (kind != kPickNormal && !ws.IsIdentified &&
            (m_cfg.PickMinAffixes > 0 || !m_cfg.PickSkipMods.empty())) return false;
        if (ws.HasBadMod) return false;
        if (ws.Tier > 0 && ws.Tier < m_cfg.PickMinTier) return false;
        if (m_cfg.PickMaxTier > 0 && ws.Tier > 0 && ws.Tier > m_cfg.PickMaxTier) return false;
        if ((kind & kPickRare) != 0) {
            if (ws.AffixCount < m_cfg.PickMinAffixes) return false;
            if (m_cfg.PickMaxAffixes > 0 && ws.AffixCount > m_cfg.PickMaxAffixes) return false;
        }
        if (m_cfg.PickCorruption == 1 && !ws.IsCorrupted) return false;
        if (m_cfg.PickCorruption == 2 && ws.IsCorrupted) return false;
        if (m_cfg.PickMinItemRarity    > 0 && ws.ItemRarity    < m_cfg.PickMinItemRarity)    return false;
        if (m_cfg.PickMaxItemRarity    > 0 && ws.ItemRarity    > m_cfg.PickMaxItemRarity)    return false;
        if (m_cfg.PickMinPackSize      > 0 && ws.PackSize      < m_cfg.PickMinPackSize)      return false;
        if (m_cfg.PickMaxPackSize      > 0 && ws.PackSize      > m_cfg.PickMaxPackSize)      return false;
        if (m_cfg.PickMinMonsterRarity > 0 && ws.MonsterRarity < m_cfg.PickMinMonsterRarity) return false;
        if (m_cfg.PickMaxMonsterRarity > 0 && ws.MonsterRarity > m_cfg.PickMaxMonsterRarity) return false;
        if (m_cfg.PickMinMonsterEff    > 0 && ws.MonsterEff    < m_cfg.PickMinMonsterEff)    return false;
        if (m_cfg.PickMaxMonsterEff    > 0 && ws.MonsterEff    > m_cfg.PickMaxMonsterEff)    return false;
        if (m_cfg.PickMinWaystoneDrop  > 0 && ws.WaystoneDrop  < m_cfg.PickMinWaystoneDrop)  return false;
        if (m_cfg.PickMaxWaystoneDrop  > 0 && ws.WaystoneDrop  > m_cfg.PickMaxWaystoneDrop)  return false;
        return true;
    }

    bool MatchesSortRule(const WaystoneInfo& ws, const SortRule& r) const {
        if (!r.Enabled || r.TargetTab.empty()) return false;
        if ((ws.InStash == m_cfg.SortFromInventory) || !ws.IsIdentified) return false;
        if (!m_cfg.SortFromInventory && !m_activeLeafTab.empty() && r.TargetTab == m_activeLeafTab) return false;
        if (r.BadModFilter != 0) {
            bool hitBad = ws.HasBadMod;
            if (!r.BadModKeywords.empty()) {
                hitBad = false;
                const auto kws = ParseCsvKeywords(r.BadModKeywords);
                for (const auto& kw : kws) {
                    if (!kw.empty() && ws.ModsHaystack.find(kw) != std::string::npos) {
                        hitBad = true;
                        break;
                    }
                }
            }
            if (r.BadModFilter == 1 && hitBad) return false;
            if (r.BadModFilter == 2 && !hitBad) return false;
        }
        if (ws.Tier > 0 && ws.Tier < r.MinTier) return false;
        if (r.MaxTier > 0 && ws.Tier > 0 && ws.Tier > r.MaxTier) return false;
        if (ws.AffixCount < r.MinAffixes) return false;
        if (r.MaxAffixes > 0 && ws.AffixCount > r.MaxAffixes) return false;
        if (r.RarityFilter > 0 && ws.Rarity != (r.RarityFilter - 1)) return false;
        if (r.Corruption == 1 && !ws.IsCorrupted) return false;
        if (r.Corruption == 2 && ws.IsCorrupted) return false;
        if (r.MinItemRarity    > 0 && ws.ItemRarity    < r.MinItemRarity)    return false;
        if (r.MaxItemRarity    > 0 && ws.ItemRarity    > r.MaxItemRarity)    return false;
        if (r.MinPackSize      > 0 && ws.PackSize      < r.MinPackSize)      return false;
        if (r.MaxPackSize      > 0 && ws.PackSize      > r.MaxPackSize)      return false;
        if (r.MinMonsterRarity > 0 && ws.MonsterRarity < r.MinMonsterRarity) return false;
        if (r.MaxMonsterRarity > 0 && ws.MonsterRarity > r.MaxMonsterRarity) return false;
        if (r.MinMonsterEff    > 0 && ws.MonsterEff    < r.MinMonsterEff)    return false;
        if (r.MaxMonsterEff    > 0 && ws.MonsterEff    > r.MaxMonsterEff)    return false;
        if (r.MinWaystoneDrop  > 0 && ws.WaystoneDrop  < r.MinWaystoneDrop)  return false;
        if (r.MaxWaystoneDrop  > 0 && ws.WaystoneDrop  > r.MaxWaystoneDrop)  return false;
        return true;
    }

    int FindSortRule(const WaystoneInfo& ws) const {
        for (size_t i = 0; i < m_cfg.SortRules.size(); ++i) {
            if (MatchesSortRule(ws, m_cfg.SortRules[i])) return static_cast<int>(i);
        }
        return -1;
    }

    struct UiTabButton {
        std::string Name;
        float       CenterX  = 0.f;
        float       CenterY  = 0.f;
        bool        IsActive = false;
    };

    struct UiTabBar {
        int                      Level = 0; // 0=Top, 1=Folder, 2=MapStash SubTab
        float                    Y     = 0.f;
        std::vector<UiTabButton> Buttons;
    };

    // Walks `stash_control` up to depth 24 to find every visible `buttons_container`.
    // In PoE 2, every tab bar places its active tab button immediately after `fade_bar`.
    static std::vector<UiTabBar> ScanStashTabBars(const PluginSDK::Context* ctx) {
        std::vector<UiTabBar> bars;
        if (!ctx) return bars;
        const auto& ui = ctx->Ui;
        if (!ui.HasControlNames()) return bars;

        uintptr_t stashCtrl = 0;
        auto findStash = [&](auto&& self, uintptr_t node, int depth) -> void {
            if (!node || depth > 8 || stashCtrl) return;
            if (depth > 0 && !ui.IsVisible(node)) return;
            if (ui.GetControlName(node) == "stash_control") { stashCtrl = node; return; }
            for (uintptr_t ch : ui.GetChildren(node)) {
                self(self, ch, depth + 1);
                if (stashCtrl) return;
            }
        };
        findStash(findStash, ui.GetGameUiRoot(), 0);
        if (!stashCtrl) return bars;

        auto findLabelIn = [&](auto&& self, uintptr_t node, int depth, std::string& outTxt,
                               float& cx, float& cy) -> bool {
            if (!node || depth > 6) return false;
            if (depth > 0 && !ui.IsVisible(node)) return false;
            const std::string ctrl = ui.GetControlName(node);
            const std::string txt  = ui.GetText(node);
            if (!txt.empty() && txt.size() <= 48 && (ctrl == "label" || ctrl.empty())) {
                float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
                if (ui.ComputeScreenRect(node, x, y, w, h) && w >= 4.f && h >= 8.f) {
                    outTxt = txt;
                    cx = x + w * 0.5f;
                    cy = y + h * 0.5f;
                    return true;
                }
            }
            for (uintptr_t ch : ui.GetChildren(node)) {
                if (self(self, ch, depth + 1, outTxt, cx, cy)) return true;
            }
            return false;
        };

        auto walk = [&](auto&& self, uintptr_t node, int depth) -> void {
            if (!node || depth > 24) return;
            if (depth > 0 && !ui.IsVisible(node)) return;
            if (ui.GetControlName(node) == "buttons_container") {
                float bx = 0.f, by = 0.f, bw = 0.f, bh = 0.f;
                ui.ComputeScreenRect(node, bx, by, bw, bh);
                UiTabBar bar;
                bar.Y = by;
                bool sawFadeBar = false;
                for (uintptr_t ch : ui.GetChildren(node)) {
                    if (!ui.IsVisible(ch)) continue;
                    if (ui.GetControlName(ch) == "fade_bar") {
                        sawFadeBar = true;
                        continue;
                    }
                    std::string lbl;
                    float cx = 0.f, cy = 0.f;
                    if (findLabelIn(findLabelIn, ch, 0, lbl, cx, cy)) {
                        UiTabButton btn;
                        btn.Name     = std::move(lbl);
                        btn.CenterX  = cx;
                        btn.CenterY  = cy;
                        btn.IsActive = sawFadeBar;
                        bar.Buttons.push_back(std::move(btn));
                    }
                }
                if (!bar.Buttons.empty()) {
                    bars.push_back(std::move(bar));
                }
                return; // don't recurse inside a buttons_container
            }
            for (uintptr_t ch : ui.GetChildren(node)) {
                self(self, ch, depth + 1);
            }
        };
        walk(walk, stashCtrl, 0);

        std::sort(bars.begin(), bars.end(), [](const UiTabBar& a, const UiTabBar& b) {
            return a.Y < b.Y;
        });
        for (size_t i = 0; i < bars.size(); ++i) {
            bars[i].Level = static_cast<int>(i);
        }
        return bars;
    }

    // Attempts to switch to `tabName` (checking live `buttons_container` bars first for exact
    // active verification across top tabs, folder tabs, and Map Stash sub-tabs; then EnumerateStashTabs).
    // Returns: 1 = verified active, 2 = clicked (wait), 0 = failed/not found.
    int TrySwitchToTab(const PluginSDK::Context* ctx, HWND gameHwnd, const std::string& tabName,
                       std::chrono::steady_clock::time_point now, int delayMs) {
        // Check visible UI tab bars from deepest (Map Stash sub-tab) up to top-level.
        for (auto it = m_uiTabBars.rbegin(); it != m_uiTabBars.rend(); ++it) {
            for (const auto& btn : it->Buttons) {
                if (btn.Name == tabName) {
                    if (btn.IsActive) {
                        m_sortToggleOpened = false;
                        return 1;
                    }
                    if (!SendClientClick(gameHwnd, btn.CenterX, btn.CenterY, false)) {
                        Stop("Stopped: failed to click tab '" + tabName + "'.");
                        return 0;
                    }
                    m_sortToggleOpened = false;
                    m_nextStepAt = now + std::chrono::milliseconds(delayMs + 150);
                    return 2;
                }
            }
        }

        // Fallback to EnumerateStashTabs (handles off-strip top-level tabs via right-side Toggle list).
        const auto tabs = ctx->Game.EnumerateStashTabs(PluginSDK::StashDomain::Own);
        if (!tabs.Supported || !tabs.IsOpen()) {
            Stop("Stopped: Stash panel is not open.");
            return 0;
        }
        for (const auto& t : tabs.Tabs) {
            if (t.Name == tabName) {
                if (t.IsActive == 1) {
                    m_sortToggleOpened = false;
                    return 1;
                }
                if (t.OnScreen && t.W > 2.f && t.H > 2.f) {
                    if (!SendClientClick(gameHwnd, t.CenterX(), t.CenterY(), false)) {
                        Stop("Stopped: failed to click tab '" + tabName + "'.");
                        return 0;
                    }
                    m_sortToggleOpened = false;
                    m_nextStepAt = now + std::chrono::milliseconds(delayMs + 150);
                    return 2;
                }
                if (!m_sortToggleOpened && tabs.Toggle.OnScreen && tabs.Toggle.W > 2.f) {
                    SendClientClick(gameHwnd, tabs.Toggle.CenterX(), tabs.Toggle.CenterY(), false);
                    m_sortToggleOpened = true;
                    m_nextStepAt = now + std::chrono::milliseconds(delayMs + 100);
                    return 2;
                }
            }
        }
        Stop("Stopped: stash tab '" + tabName + "' not found on screen.");
        return 0;
    }

    void TickSort(const PluginSDK::Context* ctx, HWND gameHwnd,
                  std::chrono::steady_clock::time_point now, int delayMs) {
        m_lastScan = now;
        ScanVisible(ctx);

        // Lock in full active source path (e.g. ["Mapping", "Map", "Unfiltered"]) on first tick.
        if (m_sortSourceBars.empty()) {
            for (const auto& bar : m_uiTabBars) {
                for (const auto& btn : bar.Buttons) {
                    if (btn.IsActive) {
                        m_sortSourceBars.push_back(btn.Name);
                        break;
                    }
                }
            }
            if (m_sortSourceBars.empty() && !m_activeTabName.empty()) {
                m_sortSourceBars.push_back(m_activeTabName);
            }
            if (m_sortSourceBars.empty()) {
                Stop("Stopped: open your Stash panel first.");
                return;
            }
        }

        if (m_sortState == SortState::Pull) {
            if (m_sortFromInventory) {
                // Inventory mode: no pull needed — pick next enabled rule that matches a map in Backpack.
                if (m_sortActiveRule < 0) {
                    for (size_t r = 0; r < m_cfg.SortRules.size(); ++r) {
                        if (!m_cfg.SortRules[r].Enabled || m_cfg.SortRules[r].TargetTab.empty()) continue;
                        for (const auto& ws : m_waystones) {
                            if (ws.InStash || ws.SortRuleIdx != static_cast<int>(r)) continue;
                            if (m_sortDumpedAddrs.find(ws.Address) != m_sortDumpedAddrs.end()) continue;
                            m_sortActiveRule    = static_cast<int>(r);
                            m_sortTargetFolder  = m_cfg.SortRules[r].TargetFolder;
                            m_sortTargetTab     = m_cfg.SortRules[r].TargetTab;
                            m_sortFolderClicked = false;
                            break;
                        }
                        if (m_sortActiveRule >= 0) break;
                    }
                    if (m_sortActiveRule < 0) {
                        Stop("Sort complete! Moved " + std::to_string(m_sortMovedTotal) + " map(s) from Inventory.");
                        return;
                    }
                }
                m_sortState = SortState::SwitchToTarget;
                m_status = "Switching to [" + m_sortTargetTab + "]...";
                m_nextStepAt = now + std::chrono::milliseconds(delayMs);
                return;
            }

            // Snapshot existing backpack item addresses once before pulling so Dump never touches pre-existing items.
            if (!m_sortInitialBagCaptured) {
                m_sortInitialBagAddrs.clear();
                const auto invs = ctx->Inventory.GetAll();
                for (const auto& inv : invs) {
                    const std::string invName = ctx->Inventory.GetName(inv.InventoryId);
                    if (!IsPlayerBackpack(inv.InventoryId, invName)) continue;
                    for (const auto& it : inv.Items) {
                        m_sortInitialBagAddrs[it.Address] = 1;
                    }
                }
                m_sortInitialBagCaptured = true;
            }

            // Pick an active rule if not yet chosen for this batch.
            if (m_sortActiveRule < 0) {
                for (size_t r = 0; r < m_cfg.SortRules.size(); ++r) {
                    if (!m_cfg.SortRules[r].Enabled || m_cfg.SortRules[r].TargetTab.empty()) continue;
                    if (!m_activeLeafTab.empty() && m_cfg.SortRules[r].TargetTab == m_activeLeafTab) continue;
                    for (const auto& ws : m_waystones) {
                        if (ws.InStash && ws.SortRuleIdx == static_cast<int>(r)) {
                            m_sortActiveRule    = static_cast<int>(r);
                            m_sortTargetFolder  = m_cfg.SortRules[r].TargetFolder;
                            m_sortTargetTab     = m_cfg.SortRules[r].TargetTab;
                            m_sortFolderClicked = false;
                            break;
                        }
                    }
                    if (m_sortActiveRule >= 0) break;
                }
                if (m_sortActiveRule < 0) {
                    Stop("Sort complete! Moved " + std::to_string(m_sortMovedTotal) + " map(s).");
                    return;
                }
            }

            // Pull next matching map for m_sortActiveRule into Inventory (up to 24 per batch or until bag full).
            const bool canPullMore = (m_bagFreeCells > 0) && (static_cast<int>(m_sortPulledAddrs.size()) < 24);
            if (canPullMore) {
                for (const auto& ws : m_waystones) {
                    if (!ws.InStash || ws.SortRuleIdx != m_sortActiveRule) continue;
                    if (m_sortPulledAddrs.find(ws.Address) != m_sortPulledAddrs.end()) continue;
                    const float cx = ws.ScreenX + ws.ScreenW * 0.5f;
                    const float cy = ws.ScreenY + ws.ScreenH * 0.5f;
                    if (!SendClientClick(gameHwnd, cx, cy, false, false, true)) {
                        Stop("Stopped: failed to pull map from stash.");
                        return;
                    }
                    m_sortPulledAddrs[ws.Address] = 1;
                    ctx->Inventory.Scan(ws.InventoryId);
                    ctx->Inventory.Scan(1);
                    m_status = "Pulling for [" + m_sortTargetTab + "] (" +
                               std::to_string(m_sortPulledAddrs.size()) + " in bag)";
                    m_nextStepAt = now + std::chrono::milliseconds(delayMs + 30);
                    return;
                }
            }

            if (m_sortPulledAddrs.empty()) {
                Stop("Stopped: Inventory full — free at least 1 bag slot to sort.");
                return;
            }
            m_sortDumpedAddrs.clear();
            m_sortState = SortState::SwitchToTarget;
            m_status = "Switching to [" + m_sortTargetTab + "]...";
            m_nextStepAt = now + std::chrono::milliseconds(delayMs);
            return;
        }

        if (m_sortState == SortState::SwitchToTarget) {
            if (!m_sortTargetFolder.empty() && !m_sortFolderClicked) {
                const int fres = TrySwitchToTab(ctx, gameHwnd, m_sortTargetFolder, now, delayMs);
                if (fres == 1) {
                    m_sortFolderClicked = true;
                    m_status = "Folder [" + m_sortTargetFolder + "] open -> [" + m_sortTargetTab + "]...";
                    m_nextStepAt = now + std::chrono::milliseconds(delayMs);
                }
                return;
            }
            const int res = TrySwitchToTab(ctx, gameHwnd, m_sortTargetTab, now, delayMs);
            if (res == 1) {
                m_sortState = SortState::Dump;
                m_status = "Dumping into [" + m_sortTargetTab + "]...";
                m_nextStepAt = now + std::chrono::milliseconds(delayMs + 60);
            }
            return;
        }

        if (m_sortState == SortState::Dump) {
            if (m_sortFromInventory) {
                for (const auto& ws : m_waystones) {
                    if (ws.InStash || ws.SortRuleIdx != m_sortActiveRule) continue;
                    if (m_sortDumpedAddrs.find(ws.Address) != m_sortDumpedAddrs.end()) continue;
                    // Shift + Ctrl + Left-Click bypasses Stash Affinity so maps land in the currently open target tab.
                    if (!SendClientClick(gameHwnd, ws.ScreenX + ws.ScreenW * 0.5f, ws.ScreenY + ws.ScreenH * 0.5f, false, true, true)) {
                        Stop("Stopped: failed to dump map into [" + m_sortTargetTab + "].");
                        return;
                    }
                    m_sortDumpedAddrs[ws.Address] = 1;
                    ++m_sortMovedTotal;
                    ctx->Inventory.Scan(1);
                    m_status = "Moving into [" + m_sortTargetTab + "] (" + std::to_string(m_sortMovedTotal) + " moved)";
                    m_nextStepAt = now + std::chrono::milliseconds(delayMs + 30);
                    return;
                }
                m_sortActiveRule = -1;
                m_sortState = SortState::Pull;
                m_status = "Checking Inventory for next rule...";
                m_nextStepAt = now + std::chrono::milliseconds(delayMs);
                return;
            }

            // Ctrl+Click only newly-pulled waystones in Backpack (moving Stash->Bag assigns a new entity Address).
            const auto invs = ctx->Inventory.GetAll();
            for (const auto& inv : invs) {
                const std::string invName = ctx->Inventory.GetName(inv.InventoryId);
                if (!IsPlayerBackpack(inv.InventoryId, invName)) continue;
                for (const auto& it : inv.Items) {
                    if (!IsWaystoneItem(it)) continue;
                    if (m_sortInitialBagAddrs.find(it.Address) != m_sortInitialBagAddrs.end()) continue;
                    if (m_sortDumpedAddrs.find(it.Address) != m_sortDumpedAddrs.end()) continue;
                    float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
                    if (!ResolveItemRect(inv, it, sx, sy, sw, sh)) continue;
                    // Shift + Ctrl + Left-Click bypasses Stash Affinity so maps land in the currently open target tab.
                    if (!SendClientClick(gameHwnd, sx + sw * 0.5f, sy + sh * 0.5f, false, true, true)) {
                        Stop("Stopped: failed to dump map into [" + m_sortTargetTab + "].");
                        return;
                    }
                    m_sortDumpedAddrs[it.Address] = 1;
                    ++m_sortMovedTotal;
                    ctx->Inventory.Scan(1);
                    m_status = "Dumping into [" + m_sortTargetTab + "] (" +
                               std::to_string(m_sortDumpedAddrs.size()) + "/" +
                               std::to_string(m_sortPulledAddrs.size()) + ")";
                    m_nextStepAt = now + std::chrono::milliseconds(delayMs + 30);
                    return;
                }
            }
            // All pulled maps dumped -> return along source breadcrumb.
            m_sortPulledAddrs.clear();
            m_sortDumpedAddrs.clear();
            m_sortInitialBagCaptured = false;
            m_sortActiveRule = -1;
            m_sortState = SortState::SwitchBack;
            m_status = "Returning to [" + m_sortSourceBars.back() + "]...";
            m_nextStepAt = now + std::chrono::milliseconds(delayMs);
            return;
        }

        if (m_sortState == SortState::SwitchBack) {
            // Walk source breadcrumb top-down (e.g. Mapping -> Map -> Unfiltered); first inactive level gets clicked.
            for (const auto& tabName : m_sortSourceBars) {
                const int res = TrySwitchToTab(ctx, gameHwnd, tabName, now, delayMs);
                if (res != 1) return; // clicked (wait) or failed (stopped)
            }
            m_sortState = SortState::Pull;
            m_status = "Checking [" + m_sortSourceBars.back() + "] for more maps...";
            m_nextStepAt = now + std::chrono::milliseconds(delayMs + 60);
            return;
        }
    }

    void ScanVisible(const PluginSDK::Context* ctx) {
        m_waystones.clear();
        m_pickMatches.clear();
        m_currencies.clear();
        m_stashTabNames.clear();
        m_uiTabBars.clear();
        m_activeTabName.clear();
        m_activeLeafTab.clear();
        m_activePathStr.clear();
        m_diagInvs = 0;
        m_diagRawItems = 0;
        m_diagRectItems = 0;
        m_bagFreeCells = 0;
        m_stashOpen = false;
        m_bagToCraft = m_stashToCraft = m_stashReady = 0;
        m_orbs = {};

        if (ctx->Game.HasStashTabs()) {
            const auto tabs = ctx->Game.EnumerateStashTabs(PluginSDK::StashDomain::Own);
            if (tabs.IsOpen()) {
                m_stashOpen = true;
                for (const auto& t : tabs.Tabs) {
                    if (!t.Name.empty()) {
                        m_stashTabNames.push_back(t.Name);
                        if (t.IsActive == 1) m_activeTabName = t.Name;
                    }
                }
                m_uiTabBars = ScanStashTabBars(ctx);
                for (const auto& bar : m_uiTabBars) {
                    for (const auto& btn : bar.Buttons) {
                        if (btn.IsActive) {
                            if (!m_activePathStr.empty()) m_activePathStr += " > ";
                            m_activePathStr += btn.Name;
                            m_activeLeafTab = btn.Name;
                            break;
                        }
                    }
                }
                if (m_activeLeafTab.empty()) {
                    m_activeLeafTab = m_activeTabName;
                    m_activePathStr = m_activeTabName;
                }
            }
        }

        const auto skipKeys = ParseCsvKeywords(m_cfg.PickSkipMods);
        const auto invs = ctx->Inventory.GetAll();
        // Pass 1: collect all visible currencies + count free backpack cells.
        for (const auto& inv : invs) {
            const std::string invName = ctx->Inventory.GetName(inv.InventoryId);
            const bool isBag   = IsPlayerBackpack(inv.InventoryId, invName);
            const bool isStash = IsOpenStash(inv.InventoryId, invName, inv.TotalBoxesX, inv.TotalBoxesY);
            if (!isBag && !isStash) continue;
            ++m_diagInvs;

            if (isBag && inv.TotalBoxesX > 0 && inv.TotalBoxesY > 0) {
                int usedCells = 0;
                for (const auto& it : inv.Items) {
                    usedCells += (std::max)(1, it.Width) * (std::max)(1, it.Height);
                }
                const int total = inv.TotalBoxesX * inv.TotalBoxesY;
                m_bagFreeCells = (std::max)(0, total - usedCells);
            }

            for (const auto& it : inv.Items) {
                ++m_diagRawItems;
                float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
                if (!ResolveItemRect(inv, it, sx, sy, sw, sh)) continue;
                ++m_diagRectItems;
                if (it.IsCurrency || it.BaseTypeName.find("Omen") != std::string::npos) {
                    CurrencySlot cs;
                    cs.InventoryId = inv.InventoryId;
                    cs.CenterX     = sx + sw * 0.5f;
                    cs.CenterY     = sy + sh * 0.5f;
                    cs.StackCount  = (it.StackCount > 0) ? it.StackCount : 1;
                    cs.Name        = it.BaseTypeName;
                    const int orb = CraftOrbIndex(cs.Name);
                    if (orb >= 0) {
                        m_orbs.Count[orb] += cs.StackCount;
                        m_orbs.InStash     = m_orbs.InStash || isStash;
                    }
                    m_currencies.push_back(std::move(cs));
                }
            }
        }

        // Pass 2: collect visible waystones (for Crafter, Map Picker, and Tab Sorter).
        for (const auto& inv : invs) {
            const std::string invName = ctx->Inventory.GetName(inv.InventoryId);
            const bool isBag   = IsPlayerBackpack(inv.InventoryId, invName);
            const bool isStash = IsOpenStash(inv.InventoryId, invName, inv.TotalBoxesX, inv.TotalBoxesY);
            if (!isBag && !isStash) continue;

            for (const auto& it : inv.Items) {
                float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
                if (!ResolveItemRect(inv, it, sx, sy, sw, sh)) continue;
                if (!IsWaystoneItem(it)) continue;

                const int tier = ParseWaystoneTier(it.BaseTypeName);
                const bool inTier   = tier == 0 || tier >= m_cfg.MinTier;
                const bool forCraft = (isStash ? m_cfg.CraftOpenStash : m_cfg.CraftInventory) && inTier;
                const bool forSortTools = m_cfg.SortFromInventory ? isBag : isStash;
                const bool forStashTools = isStash || forSortTools;
                if (!inTier && !forStashTools) continue;

                WaystoneInfo ws;
                ws.Address      = it.Address;
                ws.InventoryId  = inv.InventoryId;
                ws.InStash      = isStash;
                ws.SlotX        = it.SlotX;
                ws.SlotY        = it.SlotY;
                ws.ScreenX      = sx;
                ws.ScreenY      = sy;
                ws.ScreenW      = sw;
                ws.ScreenH      = sh;
                ws.Tier         = tier;
                ws.Rarity       = it.Rarity;
                ws.IsIdentified = it.IsIdentified;
                ws.IsCorrupted  = it.IsCorrupted;

                const auto mods = ctx->Inventory.ReadItemMods(it.Address);
                if (mods.Valid) {
                    ws.Rarity       = mods.Rarity;
                    ws.IsIdentified = mods.IsIdentified;
                    ws.IsCorrupted  = mods.IsCorrupted;
                    ws.AffixCount   = static_cast<int>(mods.ExplicitMods.size());

                    if (forStashTools) {
                        for (const auto& m : mods.ExplicitMods) {
                            const std::string line = ToLowerAscii(
                                m.Id + " " + m.StatKey + " " + m.AffixName + " " +
                                ctx->Inventory.FormatStat(m.StatKey, m.Value0, m.Value1));
                            ws.ModsHaystack += line;
                            ws.ModsHaystack.push_back('\n');
                            if (!ws.HasBadMod && !skipKeys.empty()) {
                                for (const auto& kw : skipKeys) {
                                    if (!kw.empty() && line.find(kw) != std::string::npos) {
                                        ws.HasBadMod = true;
                                        ws.BadModHit = kw;
                                        break;
                                    }
                                }
                            }
                        }
                    }
                }

                const auto stats = ctx->Inventory.ReadItemAggregatedStats(it.Address);
                for (const auto& [k, v] : stats) {
                    if (k == kStatItemRarity)         ws.ItemRarity    = v;
                    else if (k == kStatPackSize)      ws.PackSize      = v;
                    else if (k == kStatMonsterRarity) ws.MonsterRarity = v;
                    else if (k == kStatMonsterEff)    ws.MonsterEff    = v;
                    else if (k == kStatWaystoneDropChance) ws.WaystoneDrop = v;
                }

                if (inTier) {
                    ws.Passed     = (ws.Rarity == 2 && ws.AffixCount >= m_cfg.TargetAffixes && PassesThresholds(ws));
                    ws.NextAction = DecideNextAction(ws);
                    if (!ws.NextAction.empty())                           ++(isStash ? m_stashToCraft : m_bagToCraft);
                    else if (isStash && ws.Passed && !ws.IsCorrupted)     ++m_stashReady;
                }
                if (!forCraft) {
                    // Counted for the stash bar, but not crafted.
                    ws.Passed = false;
                    ws.NextAction.clear();
                    if (!forStashTools) continue;
                }
                if (forSortTools) {
                    ws.SortRuleIdx = FindSortRule(ws);
                }
                m_waystones.push_back(std::move(ws));
            }
        }

        // Snake grid order (even rows L->R, odd rows R->L) to minimize cursor travel between adjacent slots.
        std::sort(m_waystones.begin(), m_waystones.end(), [](const WaystoneInfo& a, const WaystoneInfo& b) {
            if (a.InventoryId != b.InventoryId) return a.InventoryId < b.InventoryId;
            if (a.SlotY != b.SlotY) return a.SlotY < b.SlotY;
            return ((a.SlotY & 1) == 0) ? (a.SlotX < b.SlotX) : (a.SlotX > b.SlotX);
        });

        // Build ranked Map Picker match list (stash only) and tag PickRank back onto m_waystones.
        std::vector<size_t> matchIdx;
        for (size_t i = 0; i < m_waystones.size(); ++i) {
            if (MatchesPicker(m_waystones[i], m_cfg.PickKinds)) matchIdx.push_back(i);
        }
        std::sort(matchIdx.begin(), matchIdx.end(), [&](size_t ia, size_t ib) {
            const auto& a = m_waystones[ia];
            const auto& b = m_waystones[ib];
            auto score = [&](const WaystoneInfo& w) -> int {
                if (m_cfg.PickSortBy == 0) return w.ItemRarity;
                if (m_cfg.PickSortBy == 1) return w.PackSize;
                if (m_cfg.PickSortBy == 2) return w.MonsterEff;
                if (m_cfg.PickSortBy == 3) return w.WaystoneDrop;
                return 0;
            };
            if (m_cfg.PickSortBy != 4) {
                const int sa = score(a), sb = score(b);
                if (sa != sb) return m_cfg.PickSortAscending ? (sa < sb) : (sa > sb);
                if (a.ItemRarity != b.ItemRarity) {
                    return m_cfg.PickSortAscending ? (a.ItemRarity < b.ItemRarity) : (a.ItemRarity > b.ItemRarity);
                }
            }
            if (a.SlotY != b.SlotY) return a.SlotY < b.SlotY;
            return a.SlotX < b.SlotX;
        });
        for (size_t r = 0; r < matchIdx.size(); ++r) {
            m_waystones[matchIdx[r]].PickRank = static_cast<int>(r + 1);
            m_pickMatches.push_back(m_waystones[matchIdx[r]]);
        }
    }

    Config                                m_cfg;
    std::filesystem::path                 m_pluginDir;
    bool                                  m_running = false;
    bool                                  m_picking = false;
    bool                                  m_sorting = false;
    State                                 m_state   = State::Idle;
    SortState                             m_sortState = SortState::Pull;
    std::chrono::steady_clock::time_point m_lastScan{};
    std::chrono::steady_clock::time_point m_nextStepAt{};

    uintptr_t                             m_pendingTargetAddr = 0;
    bool                                  m_pendingInStash    = false;
    std::string                           m_pendingCurrency;
    float                                 m_omenX = 0.f, m_omenY = 0.f;
    float                                 m_currX = 0.f, m_currY = 0.f;
    float                                 m_targetX = 0.f, m_targetY = 0.f;

    std::string                           m_activeTabName;
    std::string                           m_activeLeafTab;
    std::string                           m_activePathStr;
    std::vector<std::string>              m_stashTabNames;
    std::vector<UiTabBar>                 m_uiTabBars;
    std::vector<std::string>              m_sortSourceBars;
    std::string                           m_sortTargetFolder;
    std::string                           m_sortTargetTab;
    int                                   m_sortActiveRule = -1;
    int                                   m_sortMovedTotal = 0;
    bool                                  m_sortFolderClicked = false;
    bool                                  m_sortFromInventory = false;
    bool                                  m_sortToggleOpened = false;
    bool                                  m_sortInitialBagCaptured = false;
    std::unordered_map<uintptr_t, int>    m_sortInitialBagAddrs;
    std::unordered_map<uintptr_t, int>    m_sortPulledAddrs;
    std::unordered_map<uintptr_t, int>    m_sortDumpedAddrs;

    int                                   m_actionsDone = 0;
    uintptr_t                             m_stuckAddr = 0;
    int                                   m_stuckRarity = -1;
    int                                   m_stuckAffixes = -1;
    int                                   m_stuckSameCount = 0;
    int                                   m_pickedCount = 0;
    int                                   m_bagToCraft   = 0; // the counts of BarInfo
    int                                   m_stashToCraft = 0;
    int                                   m_stashReady   = 0;
    OrbStock                              m_orbs;
    int                                   m_pickBagFree = -1; // free cells at the previous pick
    int                                   m_pickNoMove = 0;   // picks in a row that did not reach the bag
    int                                   m_bagFreeCells = 0;
    bool                                  m_stashOpen = false;
    int                                   m_diagInvs = 0;
    int                                   m_diagRawItems = 0;
    int                                   m_diagRectItems = 0;
    char                                  m_skipBuf[256] = "Temporal Chains, Recovery Rate";
    char                                  m_presetNameBuf[64] = "Chill 6-Mod";
    std::string                           m_status = "Idle";
    std::unordered_map<uintptr_t, int>    m_chaosUsedPerAddr;
    std::unordered_map<uintptr_t, int>    m_pickedAddrs;
    struct BatchTarget {
        uintptr_t Addr       = 0;
        int       InvId      = 0;
        int       Tier       = 0;
        int       Rarity     = 0;
        int       AffixCount = 0;
        bool      Identified = false;
        float     X          = 0.f;
        float     Y          = 0.f;
    };

    std::vector<BatchTarget>              m_craftBatch;
    size_t                                m_batchIdx = 0;
    int                                   m_batchStackLeft = 0;
    OrbUse                                m_orbUse;
    int                                   m_currencyInvId = 0;
    std::chrono::steady_clock::time_point m_nextClickAt{};
    std::vector<WaystoneInfo>             m_waystones;
    std::vector<WaystoneInfo>             m_pickMatches;
    std::vector<CurrencySlot>             m_currencies;
};

} // namespace WaystoneCrafter
