// File: Plugins/WaystoneTabletCrafter/TabletCrafter.h
//
// In-game Precursor Tablet Crafter module (POEFixer SDK v6).
// Loads all 13 prefixes & 73 suffixes at runtime from Resources/mod_categories/Tablet.json,
// matches rolled tablet mods by hash32 / id / statKey, highlights hits on screen, and
// upgrades/fills tablets (Transmute/Aug/Alch/Regal/Exalt up to 4 mods), and takes tablets from the open
// stash tab into the inventory. The plugin starts and stops it (hotkeys and the stash bar).

#pragma once

#include "WaystoneCrafter.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace TabletCrafter {

struct ModDef {
    std::string Id;
    uint32_t    Hash32 = 0;
    std::string Text;
    std::string StatKey;
    bool        IsPrefix = false;
    std::string Mechanic; // "Prefix", "Shared", "Breach", "Delirium", "Ritual", "Expedition", "Abyss", "Boss"
    std::string RangeStr; // e.g. "[8-12]"
    int         RollMin = 0;
    int         RollMax = 0;
};

constexpr int kTabletProfileCount = 8; // 0=Ritual, 1=Breach, 2=Delirium, 3=Expedition, 4=Irradiated, 5=Overseer, 6=Abyss, 7=Temple

constexpr int kFullTabletAffixes = 4;  // a rare tablet holds 4 mods

// Names of TabletTypeFilter: 0 is every type, 1..8 is the profile of that type.
inline constexpr const char* kTabletTypeNames[kTabletProfileCount + 1] = {
    "All types", "Ritual", "Breach", "Delirium", "Expedition", "Irradiated", "Overseer", "Abyss", "Temple"
};

struct TabletProfile {
    int  TargetAffixes     = 4;
    int  MinMatchedTargets = 1;
    bool StopOnTargetHit   = false;
    bool SmartMagicFishing = true;
    bool UseAlch           = true;
    bool UseTransmuteAug   = true;
    bool UseRegal          = true;
    bool UseExalt          = true;
    std::unordered_set<std::string> WantedModIds;
};

struct Config {
    bool ShowOverlay       = true;
    bool CraftInventory    = true;
    bool CraftOpenStash    = true;
    int  TabletTypeFilter  = 0;     // 0=All, 1=Ritual, 2=Breach, 3=Delirium, 4=Expedition, 5=Irradiated, 6=Overseer, 7=Abyss, 8=Temple
    int  EditProfileIdx    = 0;     // 0..7 active profile edited in Crafter UI
    int  ActionDelayMs     = 140;
    int  TakeKinds         = WaystoneCrafter::kPickAll; // what Take moves to the inventory (kPick* mask)
    bool TakeCorrupted     = false;
    bool TakeOnlyHits      = false;

    TabletProfile Profiles[kTabletProfileCount];

    TabletProfile& ActiveProfile() {
        return Profiles[std::clamp(EditProfileIdx, 0, kTabletProfileCount - 1)];
    }
    const TabletProfile& ActiveProfile() const {
        return Profiles[std::clamp(EditProfileIdx, 0, kTabletProfileCount - 1)];
    }

    void Save(const std::filesystem::path& dir) const {
        const auto p = dir / "config" / "tablet_crafter.json";
        std::error_code ec;
        std::filesystem::create_directories(p.parent_path(), ec);
        std::ofstream out(p, std::ios::trunc);
        if (!out.is_open()) return;
        out << "{\n";
        out << "  \"ShowOverlay\": "         << (ShowOverlay         ? "true" : "false") << ",\n";
        out << "  \"CraftInventory\": "      << (CraftInventory      ? "true" : "false") << ",\n";
        out << "  \"CraftOpenStash\": "      << (CraftOpenStash      ? "true" : "false") << ",\n";
        out << "  \"TabletTypeFilter\": "    << TabletTypeFilter << ",\n";
        out << "  \"EditProfileIdx\": "      << EditProfileIdx << ",\n";
        out << "  \"ActionDelayMs\": "       << ActionDelayMs << ",\n";
        out << "  \"TakeKinds\": "           << TakeKinds << ",\n";
        out << "  \"TakeCorrupted\": "       << (TakeCorrupted ? "true" : "false") << ",\n";
        out << "  \"TakeOnlyHits\": "        << (TakeOnlyHits  ? "true" : "false") << ",\n";
        for (int i = 0; i < kTabletProfileCount; ++i) {
            const auto& pr = Profiles[i];
            const std::string pfx = "Profile" + std::to_string(i) + "_";
            out << "  \"" << pfx << "TargetAffixes\": "     << pr.TargetAffixes << ",\n";
            out << "  \"" << pfx << "MinMatchedTargets\": " << pr.MinMatchedTargets << ",\n";
            out << "  \"" << pfx << "StopOnTargetHit\": "   << (pr.StopOnTargetHit   ? "true" : "false") << ",\n";
            out << "  \"" << pfx << "SmartMagicFishing\": " << (pr.SmartMagicFishing ? "true" : "false") << ",\n";
            out << "  \"" << pfx << "UseAlch\": "           << (pr.UseAlch           ? "true" : "false") << ",\n";
            out << "  \"" << pfx << "UseTransmuteAug\": "   << (pr.UseTransmuteAug   ? "true" : "false") << ",\n";
            out << "  \"" << pfx << "UseRegal\": "          << (pr.UseRegal          ? "true" : "false") << ",\n";
            out << "  \"" << pfx << "UseExalt\": "          << (pr.UseExalt          ? "true" : "false") << ",\n";
            out << "  \"" << pfx << "WantedModIds\": [";
            bool first = true;
            for (const auto& id : pr.WantedModIds) {
                if (!first) out << ", ";
                first = false;
                out << "\"" << id << "\"";
            }
            out << "]" << (i + 1 < kTabletProfileCount ? ",\n" : "\n");
        }
        out << "}\n";
    }

    void Load(const std::filesystem::path& dir) {
        const auto p = dir / "config" / "tablet_crafter.json";
        std::ifstream in(p);
        if (!in.is_open()) return;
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
        auto readIdSet = [&](const char* k, std::unordered_set<std::string>& dst) {
            const size_t wp = c.find(std::string("\"") + k + "\"");
            if (wp == std::string::npos) return;
            dst.clear();
            const size_t lb = c.find('[', wp);
            const size_t rb = (lb != std::string::npos) ? c.find(']', lb) : std::string::npos;
            if (lb != std::string::npos && rb != std::string::npos) {
                size_t i = lb + 1;
                while (i < rb) {
                    const size_t q1 = c.find('"', i);
                    if (q1 == std::string::npos || q1 >= rb) break;
                    const size_t q2 = c.find('"', q1 + 1);
                    if (q2 == std::string::npos || q2 >= rb) break;
                    if (q2 > q1 + 1) dst.insert(c.substr(q1 + 1, q2 - q1 - 1));
                    i = q2 + 1;
                }
            }
        };
        ShowOverlay         = readBool("ShowOverlay", ShowOverlay);
        CraftInventory      = readBool("CraftInventory", CraftInventory);
        CraftOpenStash      = readBool("CraftOpenStash", CraftOpenStash);
        readInt("TabletTypeFilter",   0,  8,   TabletTypeFilter);
        readInt("EditProfileIdx",     0,  7,   EditProfileIdx);
        readInt("ActionDelayMs",      60, 600, ActionDelayMs);
        readInt("TakeKinds",          0,  WaystoneCrafter::kPickAll, TakeKinds);
        TakeCorrupted       = readBool("TakeCorrupted", TakeCorrupted);
        TakeOnlyHits        = readBool("TakeOnlyHits", TakeOnlyHits);

        if (c.find("\"Profile0_WantedModIds\"") != std::string::npos) {
            for (int i = 0; i < kTabletProfileCount; ++i) {
                auto& pr = Profiles[i];
                const std::string pfx = "Profile" + std::to_string(i) + "_";
                readInt((pfx + "TargetAffixes").c_str(),     2, 4, pr.TargetAffixes);
                readInt((pfx + "MinMatchedTargets").c_str(), 1, 4, pr.MinMatchedTargets);
                pr.StopOnTargetHit   = readBool((pfx + "StopOnTargetHit").c_str(),   pr.StopOnTargetHit);
                pr.SmartMagicFishing = readBool((pfx + "SmartMagicFishing").c_str(), pr.SmartMagicFishing);
                pr.UseAlch           = readBool((pfx + "UseAlch").c_str(),           pr.UseAlch);
                pr.UseTransmuteAug   = readBool((pfx + "UseTransmuteAug").c_str(),   pr.UseTransmuteAug);
                pr.UseRegal          = readBool((pfx + "UseRegal").c_str(),          pr.UseRegal);
                pr.UseExalt          = readBool((pfx + "UseExalt").c_str(),          pr.UseExalt);
                readIdSet((pfx + "WantedModIds").c_str(), pr.WantedModIds);
            }
        } else {
            // Migrate legacy single-profile config into Profile[0] (Ritual)
            auto& pr = Profiles[0];
            readInt("TargetAffixes",     2, 4, pr.TargetAffixes);
            readInt("MinMatchedTargets", 1, 4, pr.MinMatchedTargets);
            pr.StopOnTargetHit   = readBool("StopOnTargetHit",   pr.StopOnTargetHit);
            pr.SmartMagicFishing = readBool("SmartMagicFishing", pr.SmartMagicFishing);
            pr.UseAlch           = readBool("UseAlch",           pr.UseAlch);
            pr.UseTransmuteAug   = readBool("UseTransmuteAug",   pr.UseTransmuteAug);
            pr.UseRegal          = readBool("UseRegal",          pr.UseRegal);
            pr.UseExalt          = readBool("UseExalt",          pr.UseExalt);
            readIdSet("WantedModIds", pr.WantedModIds);
        }
    }
};

// What the reforge cycle would do with a tablet. None: its type has no keep profile.
enum class Fate { None, Keep, Reforge, Skip };
struct Verdict {
    Fate        What = Fate::None;
    std::string Why;
    // How the tablet fits the keep profiles, also when the cycle would skip it.
    bool        Fits    = false;
    int         Matched = 0;     // of the profile that fits, or of the closest one
    int         Of      = 0;
};
using JudgeFn = std::function<Verdict(const PluginSDK::InventoryItem&, const PluginSDK::ItemMods&)>;

struct TabletInfo {
    uintptr_t   Address      = 0;
    int         InventoryId  = 0;
    bool        InStash      = false;
    bool        ForCraft     = false; // false: listed only so that Take can move it
    int         SlotX        = 0;
    int         SlotY        = 0;
    float       ScreenX      = 0.f;
    float       ScreenY      = 0.f;
    float       ScreenW      = 0.f;
    float       ScreenH      = 0.f;
    std::string BaseName;
    int         ProfileIdx   = 0; // 0..7 auto-detected tablet type profile
    int         Rarity       = 0;
    int         AffixCount   = 0;
    bool        IsIdentified = true;
    bool        IsCorrupted  = false;
    int         MatchedCount = 0;
    bool        TargetHit    = false;
    std::string MatchedSummary;
    std::string NextAction;
    Verdict     Reforge;
};

// A tablet in the inventory that has wanted mods.
struct BagMark {
    float X = 0.f, Y = 0.f, W = 0.f, H = 0.f;
    bool  Fits    = false;
    int   Matched = 0;
    int   Of      = 0;
};

// The kPick* kind of a tablet, 0 for a unique. An unidentified rare still needs work, so it is not full.
inline int TakeKindOf(const TabletInfo& t) {
    if (t.Rarity == 0) return WaystoneCrafter::kPickNormal;
    if (t.Rarity == 1) return WaystoneCrafter::kPickMagic;
    if (t.Rarity != 2) return 0;
    return (t.IsIdentified && t.AffixCount >= kFullTabletAffixes) ? WaystoneCrafter::kPickRareFull
                                                                  : WaystoneCrafter::kPickRareOpen;
}

// What the stash bar shows. The counts are for the chosen tablet type unless noted.
struct BarInfo {
    bool StashOpen  = false;
    int  AllTablets = 0;   // stash tablets of every type
    int  Tablets    = 0;
    int  Hits       = 0;
    int  Corrupted  = 0;
    int  ToCraft    = 0;   // open tab and inventory, as the crafter would run
    int  BagToCraft    = 0; // inventory alone, also while it is switched off
    int  StashToCraft  = 0; // open tab alone, also while it is switched off
    int  AllBagToCraft = 0; // BagToCraft for every type
    int  ToTake     = 0;
    int  HitMatches = 0;   // what Take finds with "Only hits" on
    int  BagFree    = 0;
    int  Keep       = 0;   // what the reforge cycle would do with the stash tablets
    int  Reforge[2]{};     // Magic, Rare
    int  ToPick     = 0;   // the full sets of three among them that fit in the inventory
    int  NoProfile  = 0;
    int  BagKeep    = 0;   // inventory tablets that fit a keep profile
    int  BagPartly  = 0;   // inventory tablets with some of the mods of one
    WaystoneCrafter::OrbStock Orbs;
    int  KindMatches[WaystoneCrafter::kPickKindCount]{}; // stash tablets per kind, hit or not
};

inline bool IsTabletItem(const PluginSDK::InventoryItem& it) {
    if (it.Path.find("TowerAugment") != std::string::npos) return true;
    return it.BaseTypeName.find("Tablet") != std::string::npos;
}

inline int DetectTabletProfileIdx(const PluginSDK::InventoryItem& it) {
    const std::string hay = WaystoneCrafter::ToLowerAscii(it.Path + " " + it.BaseTypeName);
    if (hay.find("ritual")     != std::string::npos) return 0;
    if (hay.find("breach")     != std::string::npos) return 1;
    if (hay.find("delirium")   != std::string::npos) return 2;
    if (hay.find("expedition") != std::string::npos) return 3;
    if (hay.find("overseer")   != std::string::npos || hay.find("boss") != std::string::npos) return 5;
    if (hay.find("abyss")      != std::string::npos) return 6;
    if (hay.find("incursion")  != std::string::npos || hay.find("temple") != std::string::npos) return 7;
    return 4; // Irradiated / Generic Precursor Tablet
}

inline bool MatchesTabletType(const PluginSDK::InventoryItem& it, int filter) {
    if (filter == 0) return true;
    return DetectTabletProfileIdx(it) == (filter - 1);
}

inline std::string ClassifyMechanic(const std::string& id, bool isPrefix) {
    if (isPrefix) return "Prefix";
    if (id.find("Breach")     != std::string::npos) return "Breach";
    if (id.find("Delirium")   != std::string::npos) return "Delirium";
    if (id.find("Ritual")     != std::string::npos) return "Ritual";
    if (id.find("Expedition") != std::string::npos) return "Expedition";
    if (id.find("Abyss")      != std::string::npos) return "Abyss";
    if (id.find("Incursion")  != std::string::npos) return "Temple";
    if (id.find("Boss")       != std::string::npos || id.find("Overseer") != std::string::npos) return "Boss";
    return "Shared";
}

// Lightweight parser for Resources/mod_categories/Tablet.json (extracts prefix & suffix ModDefs).
inline std::vector<ModDef> LoadTabletModCatalog(const std::filesystem::path& pluginDir) {
    std::vector<ModDef> out;
    const auto jsonPath = pluginDir.parent_path().parent_path() / "Resources" / "mod_categories" / "Tablet.json";
    std::ifstream in(jsonPath);
    if (!in.is_open()) return out;
    const std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

    auto readQuotedAfter = [&](size_t from, size_t limit, const char* key) -> std::string {
        const size_t p = s.find(std::string("\"") + key + "\"", from);
        if (p == std::string::npos || p >= limit) return {};
        const size_t col = s.find(':', p);
        if (col == std::string::npos || col >= limit) return {};
        const size_t q1 = s.find('"', col + 1);
        if (q1 == std::string::npos || q1 >= limit) return {};
        std::string val;
        for (size_t i = q1 + 1; i < limit && s[i] != '"'; ++i) {
            if (s[i] == '\\' && i + 1 < limit) ++i;
            val.push_back(s[i]);
        }
        return val;
    };

    auto parseSection = [&](const char* sectionKey, bool isPrefix) {
        const size_t secPos = s.find(std::string("\"") + sectionKey + "\"");
        if (secPos == std::string::npos) return;
        const size_t arrStart = s.find('[', secPos);
        if (arrStart == std::string::npos) return;

        // Find matching closing bracket of the section array.
        int depth = 0;
        size_t arrEnd = arrStart;
        bool inStr = false;
        for (size_t i = arrStart; i < s.size(); ++i) {
            if (s[i] == '"' && (i == 0 || s[i - 1] != '\\')) inStr = !inStr;
            if (inStr) continue;
            if (s[i] == '[') ++depth;
            else if (s[i] == ']') {
                --depth;
                if (depth == 0) { arrEnd = i; break; }
            }
        }

        // Walk each top-level { ... } object inside the section array.
        size_t pos = arrStart + 1;
        while (pos < arrEnd) {
            const size_t objStart = s.find('{', pos);
            if (objStart == std::string::npos || objStart >= arrEnd) break;
            int od = 0;
            size_t objEnd = objStart;
            bool str = false;
            for (size_t i = objStart; i < arrEnd; ++i) {
                if (s[i] == '"' && (i == 0 || s[i - 1] != '\\')) str = !str;
                if (str) continue;
                if (s[i] == '{') ++od;
                else if (s[i] == '}') {
                    --od;
                    if (od == 0) { objEnd = i; break; }
                }
            }
            if (objEnd <= objStart) break;

            ModDef m;
            m.IsPrefix = isPrefix;
            m.Text     = readQuotedAfter(objStart, objEnd, "text");

            // First statKey
            const size_t skp = s.find("\"statKeys\"", objStart);
            if (skp != std::string::npos && skp < objEnd) {
                const size_t q1 = s.find('"', s.find('[', skp));
                const size_t q2 = (q1 != std::string::npos) ? s.find('"', q1 + 1) : std::string::npos;
                if (q1 != std::string::npos && q2 != std::string::npos && q2 < objEnd) {
                    m.StatKey = s.substr(q1 + 1, q2 - q1 - 1);
                }
            }

            // First tier's id, hash32, values
            const size_t tp = s.find("\"tiers\"", objStart);
            if (tp != std::string::npos && tp < objEnd) {
                m.Id = readQuotedAfter(tp, objEnd, "id");
                const size_t hp = s.find("\"hash32\"", tp);
                if (hp != std::string::npos && hp < objEnd) {
                    const size_t col = s.find(':', hp);
                    if (col != std::string::npos && col < objEnd) {
                        m.Hash32 = static_cast<uint32_t>(std::strtoul(s.c_str() + col + 1, nullptr, 10));
                    }
                }
                const size_t vp = s.find("\"values\"", tp);
                if (vp != std::string::npos && vp < objEnd) {
                    const size_t b1 = s.find('[', vp);
                    const size_t b2 = (b1 != std::string::npos) ? s.find('[', b1 + 1) : std::string::npos;
                    const size_t e2 = (b2 != std::string::npos) ? s.find(']', b2 + 1) : std::string::npos;
                    if (b2 != std::string::npos && e2 != std::string::npos && e2 < objEnd) {
                        const int lo = std::atoi(s.c_str() + b2 + 1);
                        const size_t cm = s.find(',', b2 + 1);
                        const int hi = (cm != std::string::npos && cm < e2) ? std::atoi(s.c_str() + cm + 1) : lo;
                        int rLo = std::abs(lo), rHi = std::abs(hi);
                        if (rLo > rHi) std::swap(rLo, rHi);
                        // Basis-point percentages like 300-600 (3-6%)
                        if (rHi >= 300 && (rLo % 100 == 0) && (rHi % 100 == 0)) { rLo /= 100; rHi /= 100; }
                        m.RollMin = rLo;
                        m.RollMax = rHi;
                        char rbuf[32]{};
                        if (lo == hi) std::snprintf(rbuf, sizeof(rbuf), "[%d]", lo);
                        else          std::snprintf(rbuf, sizeof(rbuf), "[%d-%d]", lo, hi);
                        m.RangeStr = rbuf;
                    }
                }
            }

            if (!m.Id.empty() && !m.Text.empty()) {
                // Trim trailing hidden stat clauses (" / #% increased ...") for clean display
                const size_t sl = m.Text.find(" / ");
                if (sl != std::string::npos) m.Text.resize(sl);
                m.Mechanic = ClassifyMechanic(m.Id, isPrefix);
                out.push_back(std::move(m));
            }
            pos = objEnd + 1;
        }
    };

    parseSection("prefixes", true);
    parseSection("suffixes", false);
    return out;
}

class Crafter {
public:
    enum class State { Idle, ClickCurrency, ClickTarget, CheckTarget, WaitRefresh };

    bool IsRunning() const { return m_running || m_taking; }

    const Config& Settings() const { return m_cfg; }
    const std::string& Status() const { return m_status; }
    void SetStatus(const std::string& text) { m_status = text; }

    // Counts from the latest scan.
    BarInfo GetBarInfo() const {
        BarInfo b;
        b.StashOpen  = m_stashOpen;
        b.AllTablets = m_stashTablets;
        b.BagFree    = m_bagFreeCells;
        b.BagToCraft    = m_bagToCraft;
        b.StashToCraft  = m_stashToCraft;
        b.AllBagToCraft = m_allBagToCraft;
        b.Orbs          = m_orbs;
        for (const auto& t : m_tablets) {
            if (!t.NextAction.empty()) { ++b.ToCraft; b.Orbs.Need(t.NextAction); }
            if (!t.InStash) continue;
            ++b.Tablets;
            if (t.TargetHit)   ++b.Hits;
            if (t.IsCorrupted) ++b.Corrupted;
            if (MatchesTake(t, m_cfg.TakeKinds, m_cfg.TakeOnlyHits)) ++b.ToTake;
            if (MatchesTake(t, m_cfg.TakeKinds, true))               ++b.HitMatches;
            for (int i = 0; i < WaystoneCrafter::kPickKindCount; ++i) {
                if (MatchesTake(t, WaystoneCrafter::kPickKinds[i].Mask, false)) ++b.KindMatches[i];
            }
        }
        b.ToTake = (std::min)(b.ToTake, m_bagFreeCells);
        for (const auto& t : m_tablets) {
            if (!t.InStash) continue;
            if (t.Reforge.What == Fate::Keep) ++b.Keep;
            if (t.Reforge.What == Fate::None) ++b.NoProfile;
            if (t.Reforge.What == Fate::Reforge) ++b.Reforge[t.Rarity == 1 ? 0 : 1];
        }
        for (const auto& mark : m_bagMarks) ++(mark.Fits ? b.BagKeep : b.BagPartly);
        for (const auto& set : SetsToPick()) b.ToPick += set.second;
        return b;
    }

    void StepType(const PluginSDK::Context* ctx, int step) {
        constexpr int n = kTabletProfileCount + 1;
        m_cfg.TabletTypeFilter = ((m_cfg.TabletTypeFilter + step) % n + n) % n;
        if (m_cfg.TabletTypeFilter > 0) m_cfg.EditProfileIdx = m_cfg.TabletTypeFilter - 1;
        if (ctx) ScanVisible(ctx);
    }

    void SetCraftFrom(const PluginSDK::Context* ctx, bool inventory, bool openStash) {
        m_cfg.CraftInventory = inventory;
        m_cfg.CraftOpenStash = openStash;
        if (ctx) ScanVisible(ctx);
    }

    void SetTakeList(int kinds, bool corrupted, bool onlyHits) {
        m_cfg.TakeKinds     = kinds;
        m_cfg.TakeCorrupted = corrupted;
        m_cfg.TakeOnlyHits  = onlyHits;
    }

    void Load(const std::filesystem::path& dir) {
        m_pluginDir = dir;
        m_cfg.Load(dir);
        m_catalog = LoadTabletModCatalog(dir);
    }

    void Save(const std::filesystem::path& dir) const { m_cfg.Save(dir); }

    void Start() {
        m_taking  = false;
        m_running = true;
        m_state = State::Idle;
        m_actionsDone = 0;
        m_stuckAddr = 0;
        m_stuckSameCount = 0;
        m_orbUse.Reset();
        m_status = "Crafting tablets (" + Hotkeys::StopKeys() + " to stop)...";
        CraftLog::Line("--- Craft tablets: %d in reach", GetBarInfo().ToCraft);
    }

    // Decides for every tablet of a scan what the reforge cycle would do with it.
    void SetJudge(JudgeFn judge) { m_judge = std::move(judge); }
    const std::vector<TabletInfo>& Tablets() const { return m_tablets; }

    void SetType(const PluginSDK::Context* ctx, int type) {
        m_cfg.TabletTypeFilter = std::clamp(type, 0, kTabletProfileCount);
        if (m_cfg.TabletTypeFilter > 0) m_cfg.EditProfileIdx = m_cfg.TabletTypeFilter - 1;
        if (ctx) ScanVisible(ctx);
    }

    // Takes the tablets to reforge from the open tab, in full sets of one type and rarity.
    void StartPickReforge(const PluginSDK::Context* ctx) {
        if (ctx) ScanVisible(ctx);
        const auto sets = SetsToPick();
        StartTake();
        m_pickSets  = sets;
        m_pickSetsOn = true;
        m_status = "Picking tablets to reforge (" + Hotkeys::StopKeys() + " to stop)...";
    }

    void StartTake() {
        m_pickSetsOn   = false;
        m_pickSets.clear();
        m_running      = false;
        m_taking       = true;
        m_state        = State::Idle;
        m_takenCount   = 0;
        m_takeBagFree  = -1;
        m_takeNoMove   = 0;
        m_takenAddrs.clear();
        m_status = "Taking tablets (" + Hotkeys::StopKeys() + " to stop)...";
    }

    void Stop(const std::string& reason = "Stopped.") {
        Humanizer::Cancel();
        if (IsRunning()) CraftLog::Line("--- %s", reason.c_str());
        m_running = false;
        m_taking  = false;
        m_state = State::Idle;
        m_status = reason;
    }

    void Tick(const PluginSDK::Context* ctx) {
        if (!ctx) return;

        const auto now = std::chrono::steady_clock::now();
        if (!IsRunning()) {
            if (m_lastScan.time_since_epoch().count() == 0 ||
                (now - m_lastScan) >= std::chrono::milliseconds(250)) {
                m_lastScan = now;
                ScanVisible(ctx);
            }
            return;
        }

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
        if (now < m_nextStepAt) return;

        const int delayMs = Humanizer::EffectiveDelayMs(m_cfg.ActionDelayMs);

        if (m_taking) {
            TickTake(ctx, gameHwnd, now, delayMs);
            return;
        }

        if (m_state == State::ClickCurrency) {
            if (!WaystoneCrafter::SendClientClick(gameHwnd, m_currX, m_currY, true)) {
                Stop("Stopped: failed to click currency.");
                return;
            }
            m_state = State::ClickTarget;
            m_nextStepAt = now + std::chrono::milliseconds((std::max)(70, delayMs / 2));
            return;
        }

        if (m_state == State::ClickTarget) {
            m_orbUse.Begin(ctx, m_targetInvId, m_targetX, m_targetY, m_pendingCurrency, m_pendingName);
            if (!WaystoneCrafter::SendClientClick(gameHwnd, m_targetX, m_targetY, false)) {
                Stop("Stopped: failed to click tablet.");
                return;
            }
            m_nextClickAt = now + std::chrono::milliseconds(Humanizer::EffectiveDelayMs(m_cfg.ActionDelayMs, 110));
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
            if (result == OrbUse::Result::Applied) ++m_actionsDone;
            // The check has read the tablet. The orb stacks still need a scan, and scans are asynchronous.
            ctx->Inventory.Scan(m_currencyInvId);
            m_state      = State::WaitRefresh;
            m_nextStepAt = (std::max)(now + std::chrono::milliseconds(100), m_nextClickAt);
            return;
        }

        // Idle / WaitRefresh -> rescan and pick next tablet needing currency.
        m_lastScan = now;
        ScanVisible(ctx);

        for (const auto& t : m_tablets) {
            if (t.NextAction.empty()) continue;

            // Anti-stuck guard: stop cleanly if same tablet doesn't change after 3 consecutive clicks.
            if (t.Address == m_stuckAddr && t.Rarity == m_stuckRarity && t.AffixCount == m_stuckAffixes) {
                if (++m_stuckSameCount >= 3) {
                    Stop("Stuck: tablet unchanged after 3 clicks (" + t.NextAction + ") — raise Global Base Delay.");
                    return;
                }
            } else {
                m_stuckAddr      = t.Address;
                m_stuckRarity    = t.Rarity;
                m_stuckAffixes   = t.AffixCount;
                m_stuckSameCount = 0;
            }
            const WaystoneCrafter::CurrencySlot* curr = FindCurrency(t.NextAction);
            if (!curr) {
                Stop("Out of " + t.NextAction + " (" + std::to_string(m_actionsDone) + " clicks done).");
                return;
            }
            m_targetInvId     = t.InventoryId;
            m_currencyInvId   = curr->InventoryId;
            m_pendingCurrency = t.NextAction;
            m_pendingName     = t.BaseName;
            m_currX          = curr->CenterX;
            m_currY          = curr->CenterY;
            m_targetX        = t.ScreenX + t.ScreenW * 0.5f;
            m_targetY        = t.ScreenY + t.ScreenH * 0.5f;
            m_status         = "Using " + t.NextAction + " on " + t.BaseName +
                               " (" + std::to_string(m_actionsDone) + " done)";
            m_state          = State::ClickCurrency;
            return;
        }

        Stop("Done! All matching tablets crafted (" + std::to_string(m_actionsDone) + " clicks).");
    }

    // showBanner is off while the stash bar shows the status itself.
    void DrawOverlay(const PluginSDK::Context* ctx, bool showBanner, bool reforge = false) const {
        if (!ctx || (!m_cfg.ShowOverlay && !IsRunning())) return;

        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        if (m_cfg.ShowOverlay && dl) {
            if (reforge) {
                for (const auto& mark : m_bagMarks) DrawBagMark(dl, mark);
            }
            for (const auto& t : m_tablets) {
                if (reforge) { DrawFate(dl, t); continue; }
                if (!t.ForCraft || t.ScreenW < 8.f || t.ScreenH < 8.f) continue;
                const ImVec2 p0(t.ScreenX, t.ScreenY);
                const ImVec2 p1(t.ScreenX + t.ScreenW, t.ScreenY + t.ScreenH);

                ImU32 borderCol = IM_COL32(150, 150, 160, 175);
                if (t.IsCorrupted)       borderCol = IM_COL32(220, 60, 60, 220);
                else if (t.TargetHit)    borderCol = IM_COL32(60, 240, 110, 245);
                else if (!t.NextAction.empty()) borderCol = IM_COL32(255, 195, 50, 235);
                dl->AddRect(p0, p1, borderCol, 0.f, 0, t.TargetHit ? 2.6f : 1.8f);

                // Top-left affix count
                char mb[16]{};
                std::snprintf(mb, sizeof(mb), "%dm", t.AffixCount);
                dl->AddRectFilled(p0, ImVec2(p0.x + 24.f, p0.y + 14.f), IM_COL32(0, 0, 0, 200));
                dl->AddText(ImVec2(p0.x + 2.f, p0.y), IM_COL32(110, 225, 255, 255), mb);

                // Bottom tag: HIT (N), currency tag, or OK
                char tag[24]{};
                ImU32 tagCol = IM_COL32(180, 185, 200, 240);
                if (t.IsCorrupted) {
                    std::snprintf(tag, sizeof(tag), "CORR");
                    tagCol = IM_COL32(255, 90, 90, 255);
                } else if (t.TargetHit) {
                    std::snprintf(tag, sizeof(tag), "HIT %d", t.MatchedCount);
                    tagCol = IM_COL32(80, 255, 120, 255);
                } else if (!t.NextAction.empty()) {
                    std::snprintf(tag, sizeof(tag), "%s", ShortTag(t.NextAction));
                    tagCol = IM_COL32(255, 210, 70, 255);
                } else {
                    std::snprintf(tag, sizeof(tag), "OK");
                    tagCol = IM_COL32(140, 200, 150, 230);
                }
                dl->AddRectFilled(ImVec2(p0.x, p1.y - 14.f), p1, IM_COL32(0, 0, 0, 205));
                dl->AddText(ImVec2(p0.x + 2.f, p1.y - 14.f), tagCol, tag);
            }
        }

        if (showBanner && IsRunning()) {
            ImGui::SetNextWindowPos(ImVec2(24.f, 74.f), ImGuiCond_FirstUseEver);
            ImGui::SetNextWindowBgAlpha(0.88f);
            ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.35f, 0.95f, 0.55f, 0.95f));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.5f);
            if (ImGui::Begin("##TabletCrafterBanner", nullptr,
                             ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                             ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings)) {
                ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.55f, 1.0f), m_taking ? "Taking Tablets" : "Tablet Crafter ACTIVE");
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
        if (!IsRunning()) {
            if (CardUi::PrimaryButton(Hotkeys::Label("Start Tablet Craft", Hotkeys::Get().Tablet).c_str())) Start();
        } else {
            if (CardUi::DangerButton(("STOP (" + Hotkeys::StopKeys() + ")").c_str())) Stop("Stopped by button.");
        }
        ImGui::SameLine();
        if (ImGui::Button("Rescan##tab") && ctx) {
            ctx->Inventory.Scan(1);
            ScanVisible(ctx);
        }
        ImGui::SameLine();
        if (ImGui::Button("Save##tab") && !m_pluginDir.empty()) {
            m_cfg.Save(m_pluginDir);
            m_status = "Saved Tablet Crafter settings.";
        }
        ImGui::SameLine();
        CardUi::Badge(IsRunning() ? "Running" : "Idle",
                          IsRunning() ? CardUi::kAccentAmber : CardUi::kMutedText);
        ImGui::SameLine();
        ImGui::TextColored(CardUi::kMutedText, "%s", m_status.c_str());
        ImGui::Dummy(ImVec2(0.f, 3.f));

        static const char* kProfileNames[] = {
            "Ritual", "Breach", "Delirium", "Expedition", "Irradiated", "Overseer / Boss", "Abyss", "Temple"
        };
        auto& prof = m_cfg.ActiveProfile();

        {
            CardUi::TwoColLayout cols("##TabCraftCols");

            // --- LEFT COLUMN ---
        if (CardUi::BeginCard("##TabGeneral", "General & Per-Tablet Profile")) {
            ImGui::Checkbox("Show tablet badges & HIT borders on screen", &m_cfg.ShowOverlay);
            ImGui::Checkbox("Craft Inventory##tab", &m_cfg.CraftInventory);
            ImGui::SameLine();
            ImGui::Checkbox("Craft Open Stash Tab##tab", &m_cfg.CraftOpenStash);

            const char* typeItems[] = { "All Tablets (auto-profile)", "Ritual only", "Breach only", "Delirium only", "Expedition only", "Irradiated only", "Overseer / Boss only", "Abyss only", "Temple only" };
            CardUi::RowLabel("Craft filter", 115.f);
            if (ImGui::Combo("##tabType", &m_cfg.TabletTypeFilter, typeItems, 9)) {
                if (m_cfg.TabletTypeFilter > 0) m_cfg.EditProfileIdx = m_cfg.TabletTypeFilter - 1;
            }
            CardUi::RowLabel("Edit profile", 115.f);
            ImGui::Combo("##tabProf", &m_cfg.EditProfileIdx, kProfileNames, kTabletProfileCount);
            CardUi::RowLabel("Target mods", 115.f);
            ImGui::SliderInt("##tabAffixes", &prof.TargetAffixes, 2, 4, "%d mods");
            CardUi::RowLabel("Click delay", 115.f);
            ImGui::SliderInt("##tabDelay", &m_cfg.ActionDelayMs, 60, 500, "%d ms");
        }
        CardUi::EndCard();

        if (CardUi::BeginCard("##TabCurrency", "Upgrade & Fill Currency (this profile)")) {
            ImGui::Checkbox("Smart Magic Fishing (Transmute+Aug -> Regal HIT, Alch MISS)", &prof.SmartMagicFishing);
            ImGui::Checkbox("Orb of Alchemy (Normal & Magic -> Rare)##tab", &prof.UseAlch);
            ImGui::Checkbox("Transmute + Aug (Normal -> Magic -> 2-mod)##tab", &prof.UseTransmuteAug);
            ImGui::Checkbox("Regal Orb (Magic -> Rare, if no Alch)##tab", &prof.UseRegal);
            ImGui::Checkbox("Exalted Orb (fill Rare up to target mods)##tab", &prof.UseExalt);
        }
        CardUi::EndCard();

        // --- RIGHT COLUMN ---
        cols.NextColumn();

        if (CardUi::BeginCard("##TabTargets", "Target Mod Checklist (per tablet profile)")) {
            ImGui::TextColored(CardUi::kMutedText, "[%s] %d selected / %d loaded from Tablet.json",
                kProfileNames[std::clamp(m_cfg.EditProfileIdx, 0, kTabletProfileCount - 1)],
                static_cast<int>(prof.WantedModIds.size()), static_cast<int>(m_catalog.size()));
            CardUi::RowLabel("Min hits", 105.f);
            ImGui::SliderInt("##tabMinHits", &prof.MinMatchedTargets, 1, 4, "%d mod(s)");
            ImGui::Checkbox("Stop crafting a tablet as soon as it hits target mods", &prof.StopOnTargetHit);

            const char* mechItems[] = { "All", "Prefix", "Shared", "Breach", "Delirium", "Ritual", "Expedition", "Abyss", "Boss", "Temple" };
            ImGui::SetNextItemWidth(110.f);
            ImGui::Combo("##tabMech", &m_mechFilter, mechItems, 10);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 72.f);
            ImGui::InputTextWithHint("##tabSearch", "Filter mods...", m_searchBuf, sizeof(m_searchBuf));
            ImGui::SameLine();
            if (ImGui::Button("Clear##tab")) prof.WantedModIds.clear();

            const std::string needle = WaystoneCrafter::ToLowerAscii(m_searchBuf);
            if (ImGui::BeginChild("##TabletModList", ImVec2(0.f, 175.f), ImGuiChildFlags_Borders)) {
                for (const auto& m : m_catalog) {
                    if (m_mechFilter > 0 && m.Mechanic != mechItems[m_mechFilter]) continue;
                    if (!needle.empty()) {
                        const std::string hay = WaystoneCrafter::ToLowerAscii(m.Text + " " + m.Mechanic + " " + m.Id);
                        if (hay.find(needle) == std::string::npos) continue;
                    }
                    bool checked = (prof.WantedModIds.find(m.Id) != prof.WantedModIds.end());
                    std::string lbl = "[" + m.Mechanic + "] " + m.Text + " " + m.RangeStr + "##" + m.Id;
                    if (ImGui::Checkbox(lbl.c_str(), &checked)) {
                        if (checked) prof.WantedModIds.insert(m.Id);
                        else         prof.WantedModIds.erase(m.Id);
                    }
                }
            }
            ImGui::EndChild();
        }
        CardUi::EndCard();
        }

        // Full-width visible tablets card below
        if (CardUi::BeginCard("##TabPreviewCard", "Visible Tablets")) {
            int visible = 0, hits = 0, need = 0;
            for (const auto& t : m_tablets) {
                if (!t.ForCraft) continue;
                ++visible;
                if (t.TargetHit) ++hits;
                if (!t.NextAction.empty()) ++need;
            }
            ImGui::TextColored(CardUi::kMutedText, "Visible: %d | HIT: %d | Need crafting: %d",
                visible, hits, need);

            if (visible > 0 && ImGui::BeginTable("##TabletPreview", 5,
                    ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                    ImVec2(0.f, 135.f))) {
                ImGui::TableSetupColumn("Tablet");
                ImGui::TableSetupColumn("Rarity");
                ImGui::TableSetupColumn("Mods");
                ImGui::TableSetupColumn("Hits");
                ImGui::TableSetupColumn("Next Step");
                ImGui::TableHeadersRow();
                for (const auto& t : m_tablets) {
                    if (!t.ForCraft) continue;
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(t.BaseName.c_str());
                    ImGui::TableSetColumnIndex(1);
                    const char* rs = (t.Rarity == 0) ? "Norm" : (t.Rarity == 1) ? "Magic" : (t.Rarity == 2) ? "Rare" : "Uniq";
                    ImGui::TextUnformatted(rs);
                    ImGui::TableSetColumnIndex(2); ImGui::Text("%d", t.AffixCount);
                    ImGui::TableSetColumnIndex(3);
                    if (t.TargetHit) ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.45f, 1.f), "HIT (%d)", t.MatchedCount);
                    else             ImGui::Text("%d", t.MatchedCount);
                    ImGui::TableSetColumnIndex(4);
                    if (t.IsCorrupted)           ImGui::TextColored(ImVec4(1.f, 0.35f, 0.35f, 1.f), "Corrupted");
                    else if (!t.IsIdentified)    ImGui::TextColored(ImVec4(1.f, 0.55f, 0.25f, 1.f), "UnID");
                    else if (t.NextAction.empty()) ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.45f, 1.f), "Done");
                    else                         ImGui::TextColored(ImVec4(1.f, 0.84f, 0.25f, 1.f), "%s", t.NextAction.c_str());
                }
                ImGui::EndTable();
            }
        }
        CardUi::EndCard();
    }

private:
    static const char* ShortTag(const std::string& name) {
        if (name == "Orb of Alchemy")       return "ALCH";
        if (name == "Orb of Transmutation") return "TRNS";
        if (name == "Orb of Augmentation")  return "AUG";
        if (name == "Regal Orb")            return "REGL";
        if (name == "Exalted Orb")          return "EX";
        return "USE";
    }

    static void DrawBagMark(ImDrawList* dl, const BagMark& m) {
        if (m.W < 8.f || m.H < 8.f) return;
        char part[16];
        std::snprintf(part, sizeof(part), "%d/%d", m.Matched, m.Of);
        DrawTag(dl, ImVec2(m.X, m.Y), ImVec2(m.X + m.W, m.Y + m.H),
                m.Fits ? IM_COL32(60, 240, 110, 245) : IM_COL32(255, 200, 60, 245), m.Fits ? "KEEP" : part);
    }

    static void DrawTag(ImDrawList* dl, const ImVec2& p0, const ImVec2& p1, ImU32 color, const char* text) {
        dl->AddRect(p0, p1, color, 0.f, 0, 2.2f);
        dl->AddRectFilled(ImVec2(p0.x, p1.y - 14.f), p1, IM_COL32(0, 0, 0, 205));
        dl->AddText(ImVec2(p0.x + 2.f, p1.y - 14.f), color, text);
    }

    static void DrawFate(ImDrawList* dl, const TabletInfo& t) {
        if (!t.InStash || t.ScreenW < 8.f || t.ScreenH < 8.f) return;
        if (t.Reforge.What != Fate::Keep && t.Reforge.What != Fate::Reforge) return;
        const bool  keep  = t.Reforge.What == Fate::Keep;
        DrawTag(dl, ImVec2(t.ScreenX, t.ScreenY), ImVec2(t.ScreenX + t.ScreenW, t.ScreenY + t.ScreenH),
                keep ? IM_COL32(60, 240, 110, 245) : IM_COL32(255, 110, 90, 245), keep ? "KEEP" : "RFG");
    }

    bool MatchesTake(const TabletInfo& t, int kinds, bool onlyHits) const {
        return t.InStash && (TakeKindOf(t) & kinds) != 0 &&
               (m_cfg.TakeCorrupted || !t.IsCorrupted) && (!onlyHits || t.TargetHit);
    }

    using PickSets = std::map<std::pair<int, int>, int>;   // type and rarity -> tablets
    static std::pair<int, int> SetKey(const TabletInfo& t) { return { t.ProfileIdx, t.Rarity }; }

    bool WantedForSet(const TabletInfo& t) const {
        if (!t.InStash || t.Reforge.What != Fate::Reforge) return false;
        const auto set = m_pickSets.find(SetKey(t));
        return set != m_pickSets.end() && set->second > 0;
    }

    // The bench takes three tablets of one type and rarity.
    PickSets SetsToPick() const {
        PickSets sets;
        for (const auto& t : m_tablets) {
            if (t.InStash && t.Reforge.What == Fate::Reforge) ++sets[SetKey(t)];
        }
        int room = m_bagFreeCells / 3;
        for (auto& set : sets) {
            const int trios = (std::min)(set.second / 3, room);
            room -= trios;
            set.second = trios * 3;
        }
        return sets;
    }

    // Ctrl + left-click moves one tablet per step, until the inventory is full or nothing matches.
    void TickTake(const PluginSDK::Context* ctx, HWND gameHwnd,
                  std::chrono::steady_clock::time_point now, int delayMs) {
        ctx->Inventory.Scan(1);
        m_lastScan = now;
        ScanVisible(ctx);

        const bool pickDone = m_pickSetsOn && std::all_of(m_pickSets.begin(), m_pickSets.end(),
                                                          [](const auto& set) { return set.second <= 0; });
        if (m_bagFreeCells == 0 && !pickDone) {
            Stop("Stopped: Inventory full (" + std::to_string(m_takenCount) + " taken).");
            return;
        }
        // A refused move must not click through the whole tab.
        m_takeNoMove  = (m_takenCount > 0 && m_bagFreeCells == m_takeBagFree) ? m_takeNoMove + 1 : 0;
        m_takeBagFree = m_bagFreeCells;
        if (m_takeNoMove >= 4) {
            Stop("Stopped: tablets are not reaching the inventory. Is it full?");
            return;
        }

        for (const auto& t : m_tablets) {
            if (m_pickSetsOn ? !WantedForSet(t) : !MatchesTake(t, m_cfg.TakeKinds, m_cfg.TakeOnlyHits)) continue;
            if (m_takenAddrs.find(t.Address) != m_takenAddrs.end()) continue;
            if (!WaystoneCrafter::SendClientClick(gameHwnd, t.ScreenX + t.ScreenW * 0.5f, t.ScreenY + t.ScreenH * 0.5f,
                                                  false, false, true)) {
                Stop("Stopped: failed to Ctrl+Click tablet.");
                return;
            }
            m_takenAddrs.insert(t.Address);
            if (m_pickSetsOn) --m_pickSets[SetKey(t)];
            ++m_takenCount;
            m_status = "Taking tablets: " + std::to_string(m_takenCount) + " (" + t.BaseName + ")";
            ctx->Inventory.Scan(t.InventoryId);
            ctx->Inventory.Scan(1);
            m_nextStepAt = now + std::chrono::milliseconds(delayMs + 40);
            return;
        }
        if (m_pickSetsOn) {
            Stop("Done picking (" + std::to_string(m_takenCount) + " to reforge). Start the cycle, or reforge them at the bench.");
            return;
        }
        Stop("Done taking (" + std::to_string(m_takenCount) + " taken, no more matching tablets in this tab).");
    }

    const WaystoneCrafter::CurrencySlot* FindCurrency(const std::string& exactName) const {
        for (const auto& c : m_currencies) {
            if (c.Name == exactName && c.StackCount > 0) return &c;
        }
        return nullptr;
    }

    std::string DecideNextAction(const TabletInfo& t, const TabletProfile& pr) const {
        if (t.IsCorrupted || !t.IsIdentified || t.Rarity >= 3) return "";
        if (pr.StopOnTargetHit && t.TargetHit) return "";

        if (pr.SmartMagicFishing) {
            if (t.Rarity == 0) {
                if (pr.UseTransmuteAug) return "Orb of Transmutation";
                if (pr.UseAlch) return "Orb of Alchemy";
                return "";
            }
            if (t.Rarity == 1) {
                if (pr.UseTransmuteAug && t.AffixCount < 2) return "Orb of Augmentation";
                if (t.MatchedCount > 0) {
                    if (pr.UseRegal) return "Regal Orb";
                    if (pr.UseAlch)  return "Orb of Alchemy";
                    return "";
                }
                if (pr.UseAlch)  return "Orb of Alchemy";
                if (pr.UseRegal) return "Regal Orb";
                return "";
            }
            if (t.AffixCount < pr.TargetAffixes && pr.UseExalt) return "Exalted Orb";
            return "";
        }

        if (t.Rarity == 0) {
            if (pr.UseAlch && FindCurrency("Orb of Alchemy")) return "Orb of Alchemy";
            if (pr.UseTransmuteAug) return "Orb of Transmutation";
            if (pr.UseAlch) return "Orb of Alchemy";
            return "";
        }
        if (t.Rarity == 1) {
            if (pr.UseAlch && FindCurrency("Orb of Alchemy")) return "Orb of Alchemy";
            if (pr.UseTransmuteAug && t.AffixCount < 2) return "Orb of Augmentation";
            if (pr.UseRegal) return "Regal Orb";
            if (pr.UseAlch) return "Orb of Alchemy";
            return "";
        }
        if (t.AffixCount < pr.TargetAffixes) {
            if (pr.UseExalt) return "Exalted Orb";
            return "";
        }
        return "";
    }

    void ScanVisible(const PluginSDK::Context* ctx) {
        m_tablets.clear();
        m_bagMarks.clear();
        m_currencies.clear();
        m_stashTablets = 0;
        m_bagFreeCells = 0;
        m_bagToCraft = m_stashToCraft = m_allBagToCraft = 0;
        m_orbs = {};
        m_stashOpen    = ctx->Game.HasStashTabs() &&
                         ctx->Game.EnumerateStashTabs(PluginSDK::StashDomain::Own).IsOpen();

        // Precompute fast wanted-mod lookups per tablet profile (0..7).
        std::unordered_set<uint32_t>    wantedHashes[kTabletProfileCount];
        std::unordered_set<std::string> wantedStatKeys[kTabletProfileCount];
        for (int pi = 0; pi < kTabletProfileCount; ++pi) {
            const auto& ids = m_cfg.Profiles[pi].WantedModIds;
            if (ids.empty()) continue;
            for (const auto& def : m_catalog) {
                if (ids.find(def.Id) != ids.end()) {
                    if (def.Hash32 != 0) wantedHashes[pi].insert(def.Hash32);
                    if (!def.StatKey.empty()) wantedStatKeys[pi].insert(def.StatKey);
                }
            }
        }

        const auto invs = ctx->Inventory.GetAll();
        // Pass 1: currencies and free inventory cells
        for (const auto& inv : invs) {
            const std::string invName = ctx->Inventory.GetName(inv.InventoryId);
            const bool isBag   = WaystoneCrafter::IsPlayerBackpack(inv.InventoryId, invName);
            const bool isStash = WaystoneCrafter::IsOpenStash(inv.InventoryId, invName, inv.TotalBoxesX, inv.TotalBoxesY);
            if (!isBag && !isStash) continue;
            if (isBag && inv.TotalBoxesX > 0 && inv.TotalBoxesY > 0) {
                int usedCells = 0;
                for (const auto& it : inv.Items) usedCells += (std::max)(1, it.Width) * (std::max)(1, it.Height);
                m_bagFreeCells = (std::max)(0, inv.TotalBoxesX * inv.TotalBoxesY - usedCells);
            }
            for (const auto& it : inv.Items) {
                float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
                if (!WaystoneCrafter::ResolveItemRect(inv, it, sx, sy, sw, sh)) continue;
                if (it.IsCurrency) {
                    WaystoneCrafter::CurrencySlot cs;
                    cs.InventoryId = inv.InventoryId;
                    cs.CenterX     = sx + sw * 0.5f;
                    cs.CenterY     = sy + sh * 0.5f;
                    cs.StackCount  = (it.StackCount > 0) ? it.StackCount : 1;
                    cs.Name        = it.BaseTypeName;
                    const int orb = WaystoneCrafter::CraftOrbIndex(cs.Name);
                    if (orb >= 0) {
                        m_orbs.Count[orb] += cs.StackCount;
                        m_orbs.InStash     = m_orbs.InStash || isStash;
                    }
                    m_currencies.push_back(std::move(cs));
                }
            }
        }

        // Pass 2: tablets
        for (const auto& inv : invs) {
            const std::string invName = ctx->Inventory.GetName(inv.InventoryId);
            const bool isBag   = WaystoneCrafter::IsPlayerBackpack(inv.InventoryId, invName);
            const bool isStash = WaystoneCrafter::IsOpenStash(inv.InventoryId, invName, inv.TotalBoxesX, inv.TotalBoxesY);
            if (!isBag && !isStash) continue;
            const bool forCraft = isBag ? m_cfg.CraftInventory : m_cfg.CraftOpenStash;

            for (const auto& it : inv.Items) {
                float sx = 0.f, sy = 0.f, sw = 0.f, sh = 0.f;
                if (!WaystoneCrafter::ResolveItemRect(inv, it, sx, sy, sw, sh)) continue;
                if (!IsTabletItem(it)) continue;
                if (isStash) ++m_stashTablets;
                const bool typeMatches = MatchesTabletType(it, m_cfg.TabletTypeFilter);
                if (isStash && !typeMatches) continue;

                TabletInfo t;
                t.Address      = it.Address;
                t.InventoryId  = inv.InventoryId;
                t.InStash      = isStash;
                t.ForCraft     = forCraft;
                t.SlotX        = it.SlotX;
                t.SlotY        = it.SlotY;
                t.ScreenX      = sx;
                t.ScreenY      = sy;
                t.ScreenW      = sw;
                t.ScreenH      = sh;
                t.BaseName     = it.BaseTypeName;
                t.ProfileIdx   = DetectTabletProfileIdx(it);
                t.Rarity       = it.Rarity;
                t.IsIdentified = it.IsIdentified;
                t.IsCorrupted  = it.IsCorrupted;

                const auto& pr = m_cfg.Profiles[t.ProfileIdx];
                const auto mods = ctx->Inventory.ReadItemMods(it.Address);
                if (mods.Valid) {
                    t.Rarity       = mods.Rarity;
                    t.IsIdentified = mods.IsIdentified;
                    t.IsCorrupted  = mods.IsCorrupted;
                    t.AffixCount   = static_cast<int>(mods.ExplicitMods.size());

                    if (!pr.WantedModIds.empty()) {
                        for (const auto& m : mods.ExplicitMods) {
                            const bool match =
                                (m.Hash32 != 0 && wantedHashes[t.ProfileIdx].find(m.Hash32) != wantedHashes[t.ProfileIdx].end()) ||
                                (!m.Id.empty() && pr.WantedModIds.find(m.Id) != pr.WantedModIds.end()) ||
                                (!m.StatKey.empty() && wantedStatKeys[t.ProfileIdx].find(m.StatKey) != wantedStatKeys[t.ProfileIdx].end());
                            if (match) ++t.MatchedCount;
                        }
                        t.TargetHit = (t.MatchedCount >= pr.MinMatchedTargets);
                    }
                }

                if (m_judge) {
                    const Verdict verdict = m_judge(it, mods);
                    if (isStash) t.Reforge = verdict;
                    else if (verdict.Fits || verdict.What == Fate::Keep || verdict.Matched > 0) {
                        m_bagMarks.push_back({ sx, sy, sw, sh, verdict.Fits || verdict.What == Fate::Keep,
                                               verdict.Matched, verdict.Of });
                    }
                }

                t.NextAction = DecideNextAction(t, pr);
                const int toCraft = t.NextAction.empty() ? 0 : 1;
                if (isBag) m_allBagToCraft += toCraft;
                if (!typeMatches) continue;
                (isBag ? m_bagToCraft : m_stashToCraft) += toCraft;
                if (!forCraft) {
                    // Counted for the stash bar, but not crafted.
                    t.NextAction.clear();
                    if (isBag) continue;
                }
                m_tablets.push_back(std::move(t));
            }
        }

        std::sort(m_tablets.begin(), m_tablets.end(), [](const TabletInfo& a, const TabletInfo& b) {
            if (a.InventoryId != b.InventoryId) return a.InventoryId < b.InventoryId;
            if (a.SlotY != b.SlotY) return a.SlotY < b.SlotY;
            return a.SlotX < b.SlotX;
        });
    }

    Config                                m_cfg;
    std::filesystem::path                 m_pluginDir;
    std::vector<ModDef>                   m_catalog;
    bool                                  m_running = false;
    bool                                  m_taking  = false;
    State                                 m_state   = State::Idle;
    std::chrono::steady_clock::time_point m_lastScan{};
    std::chrono::steady_clock::time_point m_nextStepAt{};

    int                                   m_targetInvId    = 0;
    int                                   m_currencyInvId  = 0;
    std::string                           m_pendingCurrency;
    std::string                           m_pendingName;
    std::chrono::steady_clock::time_point m_nextClickAt{};
    OrbUse                                m_orbUse;
    float                                 m_currX = 0.f, m_currY = 0.f;
    float                                 m_targetX = 0.f, m_targetY = 0.f;

    bool                                  m_stashOpen    = false;
    int                                   m_stashTablets = 0;
    int                                   m_bagFreeCells = 0;
    int                                   m_bagToCraft    = 0; // the counts of BarInfo
    int                                   m_stashToCraft  = 0;
    int                                   m_allBagToCraft = 0;
    WaystoneCrafter::OrbStock             m_orbs;
    int                                   m_takenCount   = 0;
    int                                   m_takeBagFree  = -1; // free cells at the previous take
    int                                   m_takeNoMove   = 0;  // takes in a row that did not reach the bag
    std::unordered_set<uintptr_t>         m_takenAddrs;
    JudgeFn                               m_judge;
    bool                                  m_pickSetsOn = false; // Take works through m_pickSets
    std::map<std::pair<int, int>, int>    m_pickSets;

    int                                   m_actionsDone = 0;
    uintptr_t                             m_stuckAddr = 0;
    int                                   m_stuckRarity = -1;
    int                                   m_stuckAffixes = -1;
    int                                   m_stuckSameCount = 0;
    int                                   m_mechFilter  = 0;
    char                                  m_searchBuf[64] = "";
    std::string                           m_status = "Idle";
    std::vector<TabletInfo>               m_tablets;
    std::vector<BagMark>                  m_bagMarks;
    std::vector<WaystoneCrafter::CurrencySlot> m_currencies;
};

} // namespace TabletCrafter
