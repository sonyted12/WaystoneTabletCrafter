#pragma once

// Added for Waystone & Tablet Crafter (not part of the original Tablet Reforge): the loop that identifies and
// crafts the results of a bench pass and reforges the ones that fit no profile again. The cycle calls the
// crafting through these hooks; LoopCrafter.h has it.

#include "InventoryContents.h"
#include "TabletScanner.h"

#include <plugin_sdk/PluginSDK.h>

#include <Windows.h>

#include <functional>
#include <string>
#include <vector>

namespace TabletReforge {

// A place in the inventory. The game can hand out a new item object when a tablet changes, so the loop knows
// its tablets by their place while they are identified and crafted.
struct BagCell {
    int x = 0, y = 0;
    bool operator==(const BagCell&) const = default;
};

struct CraftStep {
    enum class What {
        Working,
        Progress,    // something changed: the step gets its full time again
        Done,
        OutOfOrbs,   // text: the orb
        Failed,      // text: why
    };
    What        what = What::Working;
    std::string text;
    bool        none = false;   // OutOfOrbs: there is not one, so no limit was reached
};

struct LoopOptions {
    bool on        = false;
    int  stopAfter = 10;   // good tablets
    // Also without the loop: the stash tab for the results (in a loop the good ones), empty: none. `put`
    // Ctrl+Shift-clicks a place in the game window, which moves the item into the shown tab.
    std::string resultsTab;
    std::function<bool(HWND window, float x, float y)> put;
    std::function<bool()> putting;   // carries a click of `put` on; true while it is under way
    bool stashOrbs = false;   // the orbs come from the stash tab that orbTab names, not from the inventory
    std::function<std::string(const PluginSDK::StashTabList&)>       orbTab;   // empty: none known
    std::function<bool(const PluginSDK::Context*, const std::vector<BagCell>&)> wants;   // a tablet needs an orb
    std::function<std::string(const PluginSDK::Inventory& bag)>      check;    // why it cannot start, else empty
    std::function<void(const std::vector<BagCell>&)>                 begin;
    std::function<CraftStep(const PluginSDK::Context*, HWND window)> tick;
    std::function<std::string()>                                     doing;    // for the status line
    std::function<void()>                                            cancel;   // lets go of the mouse, Shift and Ctrl

    // The Tablet Crafter's run: no bench. The bag is filled from the stash, crafted and put away, over and over.
    bool craftOnly = false;
    bool identify  = false;       // also takes unidentified tablets, for Doryani
    std::string missesTab;        // for the ones that can no longer fit a profile; empty: back to the Tablets page
    std::function<bool(const ReforgeItem&, const TabletHelper::ParsedTablet&)> needsOrb;   // of an identified tablet
};

struct LoopTotals {
    int round = 0, sets = 0, kept = 0;
};

} // namespace TabletReforge
