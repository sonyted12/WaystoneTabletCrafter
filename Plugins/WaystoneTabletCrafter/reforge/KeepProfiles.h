#pragma once

// Added for Waystone & Tablet Crafter (not part of the original Tablet Reforge): saved keep profiles.
// A tablet type can have several. A tablet that fits any switched-on profile stays; the rest may be reforged.
// Doubt keeps the tablet: a mod id the catalog does not know counts as present, and a roll that cannot be
// read counts as high enough.

#include "TabletBonusCatalog.h"
#include "TabletScanner.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

namespace TabletHelperConfig {

struct KeepMod {
    std::string id;            // a catalog bonus id
    bool        must    = false;
    int         minRoll = 0;   // as the game shows it, without a sign; 0 = any roll
    bool operator==(const KeepMod&) const = default;
};

struct KeepProfile {
    std::string          name;
    bool                 on         = true;
    int                  minMatched = 1;
    std::vector<KeepMod> mods;

    bool Usable() const { return on && !mods.empty(); }   // a profile without mods would keep nothing
    int  Need() const { return std::clamp(minMatched, 1, (std::max)(1, static_cast<int>(mods.size()))); }
    bool operator==(const KeepProfile&) const = default;
};

// The roll as the game shows it: "reduced" mods are negative in the data, and this one is in 1/100 %.
inline int ShownRoll(const std::string& id, int raw) {
    const int value = std::abs(raw);
    return id == "TowerRitualChanceForNoCost" ? value / 100 : value;
}

inline bool KeepModMatches(const KeepMod& mod, const TabletHelper::ParsedTablet& tablet, const std::string& category) {
    const TabletHelper::Bonus* bonus = TabletHelper::FindBonus(category, mod.id);
    if (!bonus) return true;
    if (!TabletHelper::BonusMatches(*bonus, tablet.matchKeys)) return false;
    if (mod.minRoll <= 0) return true;
    auto value = tablet.matchValues.find(bonus->NormId);
    if (value == tablet.matchValues.end()) value = tablet.matchValues.find(bonus->NormIdStripped);
    if (value == tablet.matchValues.end() || value->second == 0) return true;
    return ShownRoll(bonus->Id, value->second) >= mod.minRoll;
}

inline int MatchedMods(const KeepProfile& profile, const TabletHelper::ParsedTablet& tablet, const std::string& category) {
    return static_cast<int>(std::count_if(profile.mods.begin(), profile.mods.end(),
        [&](const KeepMod& mod) { return KeepModMatches(mod, tablet, category); }));
}

inline bool ProfileKeeps(const KeepProfile& profile, const TabletHelper::ParsedTablet& tablet, const std::string& category) {
    if (!profile.Usable()) return false;
    for (const auto& mod : profile.mods)
        if (mod.must && !KeepModMatches(mod, tablet, category)) return false;
    return MatchedMods(profile, tablet, category) >= profile.Need();
}

inline const KeepProfile* KeepingProfile(const std::vector<KeepProfile>& profiles,
                                         const TabletHelper::ParsedTablet& tablet, const std::string& category) {
    for (const auto& profile : profiles)
        if (ProfileKeeps(profile, tablet, category)) return &profile;
    return nullptr;
}

} // namespace TabletHelperConfig
