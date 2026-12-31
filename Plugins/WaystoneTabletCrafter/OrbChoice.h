// File: Plugins/WaystoneTabletCrafter/OrbChoice.h
//
// Which orb can still turn a tablet into one that fits a keep profile. No game access, so it is tested alone.

#pragma once

#include "reforge/KeepProfiles.h"

#include <algorithm>
#include <functional>
#include <iterator>
#include <string>
#include <vector>

namespace TabletReforger {

enum class Orb { None, Augment, Regal, Exalt, Transmute, Alchemy };
constexpr int kOrbCount = 6;   // with None
inline constexpr Orb kAllOrbs[] = { Orb::Transmute, Orb::Augment, Orb::Alchemy, Orb::Regal, Orb::Exalt };

inline const char* OrbName(Orb orb) {
    switch (orb) {
        case Orb::Augment: return "Orb of Augmentation";
        case Orb::Regal:   return "Regal Orb";
        case Orb::Exalt:   return "Exalted Orb";
        case Orb::Transmute: return "Orb of Transmutation";
        case Orb::Alchemy: return "Orb of Alchemy";
        case Orb::None:    break;
    }
    return "";
}

struct OrbRules {
    bool Augment    = false;
    bool Regal      = true;
    bool Exalt      = true;
    int  MinMatched = 1;       // spend an orb only on a tablet that already has this many mods of a profile
    // The Tablet Crafter's own (NextCraftOrb).
    bool Transmute  = false;
    bool Alchemy    = false;
    bool MagicFirst = true;    // look at the magic mods first: Regal with a wanted one, else Alchemy
    bool FillUp     = false;   // a tablet that fits gets more mods, up to 4

    bool& On(Orb orb) {
        switch (orb) {
            case Orb::Augment:   return Augment;
            case Orb::Regal:     return Regal;
            case Orb::Transmute: return Transmute;
            case Orb::Alchemy:   return Alchemy;
            default:             return Exalt;
        }
    }
    bool Has(Orb orb) const { return const_cast<OrbRules*>(this)->On(orb); }
    bool Any() const { return std::any_of(std::begin(kAllOrbs), std::end(kAllOrbs), [&](Orb orb) { return Has(orb); }); }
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

// The next orb of the Tablet Crafter for an identified normal (0), magic (1) or rare (2) tablet. An Orb of
// Alchemy gives four new mods in place of the ones that are there, so it never goes on a tablet that fits.
// None: it fits already, or no switched-on profile can be reached any more.
inline Orb NextCraftOrb(const TabletHelper::ParsedTablet& tablet, int rarity, const std::string& category,
                        const std::vector<TabletHelperConfig::KeepProfile>& profiles, const SideOf& side,
                        const OrbRules& rules) {
    if (!tablet.modsRead || rarity < 0 || rarity > 2) return Orb::None;
    int count[3];
    if (!CountAffixes(tablet, category, side, count)) return Orb::None;
    const int mods = count[1] + count[2];

    if (rarity > 0 && TabletHelperConfig::KeepingProfile(profiles, tablet, category)) {
        if (!rules.FillUp || mods >= 4) return Orb::None;
        if (rarity == 2) return rules.Exalt ? Orb::Exalt : Orb::None;
        if (mods < 2 && rules.Augment) return Orb::Augment;
        return rules.Regal ? Orb::Regal : Orb::None;
    }

    const auto reach = [&](const TabletHelper::ParsedTablet& from, int perSide, int rolls, int minMatched) {
        const bool fresh = &from != &tablet;   // without the mods of now
        const int open[3] = { 0, (std::max)(0, perSide - (fresh ? 0 : count[1])), (std::max)(0, perSide - (fresh ? 0 : count[2])) };
        return rolls > 0 && std::any_of(profiles.begin(), profiles.end(), [&](const auto& p) {
            return CanStillFit(p, from, category, side, open, rolls, minMatched);
        });
    };
    if (rarity == 2) return rules.Exalt && reach(tablet, 2, 4 - mods, 0) ? Orb::Exalt : Orb::None;

    TabletHelper::ParsedTablet blank;
    blank.typeKey  = tablet.typeKey;
    blank.modsRead = true;
    const bool alchemy = rules.Alchemy && reach(blank, 2, 4, 0);
    // What Augmentation, Regal and Exalted Orbs can still add to a magic tablet with `have` mods.
    const auto grows = [&](const TabletHelper::ParsedTablet& from, int have, int minMatched) {
        const int augment = rules.Augment && have < 2 ? 1 : 0;
        return (rules.Regal && reach(from, 2, rules.Exalt ? 4 - have : augment + 1, minMatched)) ||
               (augment && reach(from, 1, 1, minMatched));
    };
    if (rarity == 0) {
        // The Transmutation itself adds the first mod.
        const bool magic = rules.Transmute &&
            (reach(blank, 1, rules.Augment ? 2 : 1, 0) ||
             (rules.Regal && reach(blank, 2, rules.Exalt ? 4 : rules.Augment ? 3 : 2, 0)));
        if (magic && (rules.MagicFirst || !alchemy)) return Orb::Transmute;
        return alchemy ? Orb::Alchemy : Orb::None;
    }
    if (alchemy && !rules.MagicFirst) return Orb::Alchemy;
    if (grows(tablet, mods, 0) && rules.Augment && mods < 2) return Orb::Augment;
    if (grows(tablet, mods, 1)) return Orb::Regal;
    if (alchemy) return Orb::Alchemy;
    return grows(tablet, mods, 0) ? Orb::Regal : Orb::None;
}

} // namespace TabletReforger
