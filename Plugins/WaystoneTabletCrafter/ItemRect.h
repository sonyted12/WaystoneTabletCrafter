// File: Plugins/WaystoneTabletCrafter/ItemRect.h
//
// Where an item is on the screen.

#pragma once

#include <plugin_sdk/PluginSDK.h>

#include <algorithm>

namespace WaystoneCrafter {

inline bool ResolveItemRect(const PluginSDK::Inventory& inv, const PluginSDK::InventoryItem& it,
                            float& x, float& y, float& w, float& h) {
    if (it.ScreenValid && it.ScreenW > 1.f && it.ScreenH > 1.f) {
        x = it.ScreenX;
        y = it.ScreenY;
        w = it.ScreenW;
        h = it.ScreenH;
        return true;
    }
    if (inv.Grid.Valid && inv.Grid.CellSize > 1.f) {
        x = inv.Grid.GridScreenX + static_cast<float>(it.SlotX) * inv.Grid.CellSize;
        y = inv.Grid.GridScreenY + static_cast<float>(it.SlotY) * inv.Grid.CellSize;
        w = static_cast<float>((std::max)(1, it.Width))  * inv.Grid.CellSize;
        h = static_cast<float>((std::max)(1, it.Height)) * inv.Grid.CellSize;
        return true;
    }
    return false;
}

} // namespace WaystoneCrafter
