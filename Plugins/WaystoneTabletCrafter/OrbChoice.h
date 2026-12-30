// File: Plugins/WaystoneTabletCrafter/OrbChoice.h
//
// Which orb can still turn a tablet into one that fits a keep profile. No game access, so it is tested alone.

#pragma once

#include "reforge/KeepProfiles.h"

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

namespace TabletReforger {

enum class Orb { None, Augment, Regal, Exalt };
constexpr int kOrbCount = 4;   // with None

inline const char* OrbName(Orb orb) {
    switch (orb) {
        case Orb::Augment: return "Orb of Augmentation";
        case Orb::Regal:   return "Regal Orb";
        case Orb::Exalt:   return "Exalted Orb";
        case Orb::None:    break;
    }
    return "";
}

struct OrbRules {
    bool Augment    = false;
    bool Regal      = true;
    bool Exalt      = true;
    int  MinMatched = 1;       // spend an orb only on a tablet that already has this many mods of a profile
};

// What a tablet type knows about one mod of its list.
struct ModSide {
    int  Affix = 0;            // 1 prefix, 2 suffix, 0 not known
    bool Rolls = false;        // new mods can still be this one
};
using SideOf = std::function<ModSide(const std::string& bonusId)>;

// The mods of a tablet by affix. False when one of them is not known.
inline bool CountAffixes(const TabletHelper::ParsedTablet& tablet, const std::string& category,
                         const SideOf& side, int (&count)[3]) {
    count[0] = count[1] = count[2] = 0;
    const auto& bonuses = TabletHelper::GetBonusesFor(category);
    for (const auto& id : tablet.explicitIds) {
        std::unordered_set<std::string> keys;
        TabletHelper::AddMatchKey(keys, id);
        const auto it = keys.empty() ? bonuses.end() : std::find_if(bonuses.begin(), bonuses.end(),
            [&](const TabletHelper::Bonus& b) { return TabletHelper::BonusMatches(b, keys); });
        if (it == bonuses.end()) return false;
        const int affix = side(it->Id).Affix;
        if (affix != 1 && affix != 2) return false;
        ++count[affix];
    }
    return true;
}

// The missing mods of the profile still fit on the tablet: `open` free prefixes and suffixes, `rolls` more
// mods from the orbs.
inline bool CanStillFit(const TabletHelperConfig::KeepProfile& p, const TabletHelper::ParsedTablet& tablet,
                        const std::string& category, const SideOf& side, const int (&open)[3], int rolls,
                        int minMatched) {
    if (!p.Usable()) return false;
    const int matched = TabletHelperConfig::MatchedMods(p, tablet, category);
    if (matched < minMatched) return false;
    int wanted[3]{}, must[3]{};
    for (const auto& mod : p.mods) {
        if (TabletHelperConfig::KeepModMatches(mod, tablet, category)) continue;
        const auto* bonus = TabletHelper::FindBonus(category, mod.id);
        const ModSide s = side(mod.id);
        // A mod that is there with too low a roll cannot be added a second time.
        const bool possible = bonus && s.Rolls && (s.Affix == 1 || s.Affix == 2) &&
                              !TabletHelper::BonusMatches(*bonus, tablet.matchKeys);
        if (!possible) {
            if (mod.must) return false;
            continue;
        }
        ++wanted[s.Affix];
        if (mod.must) ++must[s.Affix];
    }
    if (must[1] > open[1] || must[2] > open[2]) return false;
    const int need     = (std::max)(p.Need() - matched, must[1] + must[2]);
    const int possible = (std::min)(wanted[1], open[1]) + (std::min)(wanted[2], open[2]);
    return need <= possible && need <= rolls;
}

// The next orb for an identified magic (1) or rare (2) tablet. None: it already fits a profile, no profile
// can be reached any more, or it is not worth an orb.
inline Orb NextOrb(const TabletHelper::ParsedTablet& tablet, int rarity, const std::string& category,
                   const std::vector<TabletHelperConfig::KeepProfile>& profiles, const SideOf& side,
                   const OrbRules& rules) {
    if (!tablet.modsRead || (rarity != 1 && rarity != 2)) return Orb::None;
    if (TabletHelperConfig::KeepingProfile(profiles, tablet, category)) return Orb::None;
    int count[3];
    if (!CountAffixes(tablet, category, side, count)) return Orb::None;
    const int mods = count[1] + count[2];

    const auto reach = [&](int perSide, int rolls) {
        const int open[3] = { 0, (std::max)(0, perSide - count[1]), (std::max)(0, perSide - count[2]) };
        return rolls > 0 && std::any_of(profiles.begin(), profiles.end(), [&](const auto& p) {
            return CanStillFit(p, tablet, category, side, open, rolls, rules.MinMatched);
        });
    };
    if (rarity == 2) return rules.Exalt && reach(2, 4 - mods) ? Orb::Exalt : Orb::None;

    const int augment = rules.Augment && mods < 2 ? 1 : 0;
    // Regal adds one mod, Exalted Orbs fill the rest.
    if (rules.Regal && reach(2, rules.Exalt ? 4 - mods : augment + 1)) return augment ? Orb::Augment : Orb::Regal;
    return augment && reach(1, 1) ? Orb::Augment : Orb::None;
}

} // namespace TabletReforger
