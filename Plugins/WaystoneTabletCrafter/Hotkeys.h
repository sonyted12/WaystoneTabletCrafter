// File: Plugins/WaystoneTabletCrafter/Hotkeys.h
//
// The user's key bindings (Windows virtual-key codes, 0 = not bound) and the labels that show them.
// Esc always stops as well, so a run can be ended whatever the bindings are.

#pragma once

#include <plugin_sdk/PluginSDK.h>
#include <plugin_sdk/PluginUi.h>

#include <Windows.h>

#include <string>

namespace Hotkeys {

struct Config {
    int Pick   = VK_F6;
    int Craft  = VK_F7;
    int Sort   = VK_F9;
    int Tablet = VK_F10;
    int Reforge = 0;       // the reforge cycle cannot be undone, so no key until the user picks one
    int Stop   = VK_F8;
};

inline Config& Get() {
    static Config cfg;
    return cfg;
}

// The crafters send Shift, Ctrl and both mouse buttons themselves, and Esc is always Stop.
inline bool IsAllowed(int vk) {
    switch (vk) {
    case VK_LBUTTON: case VK_RBUTTON: case VK_ESCAPE:
    case VK_SHIFT:   case VK_LSHIFT:   case VK_RSHIFT:
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
        return false;
    default:
        return vk > 0 && vk < 0xFF;
    }
}

inline bool IsDown(int vk) {
    return vk != 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
}

// "Start Crafting (F7)", or only the text when the action has no key.
inline std::string Label(const std::string& text, int vk) {
    return vk == 0 ? text : text + " (" + PluginUi::KeyName(vk) + ")";
}

inline std::string StopKeys() {
    return std::string(PluginUi::KeyName(Get().Stop)) + " / Esc";
}

} // namespace Hotkeys
