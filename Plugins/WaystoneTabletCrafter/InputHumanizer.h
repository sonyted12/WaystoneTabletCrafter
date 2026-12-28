// File: Plugins/WaystoneTabletCrafter/InputHumanizer.h
//
// Shared global input humanizer (Waystone Crafter, Map Picker, Tab Sorter, Tablet Crafter).
// Provides eased cursor glide with slight curve, safe click offset jitter, randomized click/modifier hold,
// and jittered action delays with occasional micro-pauses.

#pragma once

#include <Windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>

namespace Humanizer {

struct Config {
    bool Enabled        = true;
    int  BaseDelayMs    = 200; // Global base delay between steps (100..600)
    int  DelayJitterPct = 25;  // ±% random jitter on delays (0..50)
    int  CursorMoveMs   = 70;  // Smooth cursor glide duration (0=instant, up to 250ms)
    int  ClickJitterPx  = 4;   // Safe ±px offset around target center (0..10)
    int  HoldSettleMs   = 25;  // Click hold & Shift/Ctrl settle ms (12..60)
    int  MicroPausePct  = 4;   // % chance of a brief 220..450ms human hesitation (0..15)
};

inline Config& Get() {
    static Config cfg;
    return cfg;
}

inline std::mt19937& Rng() {
    static std::mt19937 rng(
        static_cast<unsigned int>(std::chrono::steady_clock::now().time_since_epoch().count()) ^
        static_cast<unsigned int>(GetCurrentProcessId()));
    return rng;
}

inline int RandInt(int lo, int hi) {
    if (hi <= lo) return lo;
    std::uniform_int_distribution<int> d(lo, hi);
    return d(Rng());
}

inline int EffectiveDelayMs(int localDelayMs, int extraMs = 0) {
    const auto& c = Get();
    int base = (std::max)(localDelayMs, c.Enabled ? c.BaseDelayMs : 60) + extraMs;
    if (!c.Enabled) return (std::max)(60, base);

    if (c.DelayJitterPct > 0) {
        const int span = (base * c.DelayJitterPct) / 100;
        base += RandInt(-span, span);
    }
    if (c.MicroPausePct > 0 && RandInt(1, 100) <= c.MicroPausePct) {
        base += RandInt(220, 450);
    }
    return (std::max)(75, base);
}

enum class ClickPhase { Idle, Glide, WaitModDown, WaitMouseUp, WaitModUp };

struct ActiveClick {
    ClickPhase Phase = ClickPhase::Idle;
    POINT      Src{};
    POINT      Dst{};
    float      CtrlX = 0.f;
    float      CtrlY = 0.f;
    bool       RightClick = false;
    bool       HoldShift  = false;
    bool       HoldCtrl   = false;
    bool       ModsHeld   = false;
    bool       MouseHeld  = false;
    int        DurMs      = 0;
    int        SettleMs   = 15;
    int        HoldMs     = 20;
    std::chrono::steady_clock::time_point StartTime{};
    std::chrono::steady_clock::time_point PhaseEnd{};
};

inline ActiveClick& ClickState() {
    static ActiveClick st;
    return st;
}

inline void SendMods(bool shift, bool ctrl, bool up) {
    if (!shift && !ctrl) return;
    INPUT keys[2]{};
    UINT n = 0;
    const DWORD fl = up ? KEYEVENTF_KEYUP : 0;
    if (up) {
        if (shift) { keys[n].type = INPUT_KEYBOARD; keys[n].ki.wVk = VK_SHIFT;   keys[n].ki.dwFlags = fl; ++n; }
        if (ctrl)  { keys[n].type = INPUT_KEYBOARD; keys[n].ki.wVk = VK_CONTROL; keys[n].ki.dwFlags = fl; ++n; }
    } else {
        if (ctrl)  { keys[n].type = INPUT_KEYBOARD; keys[n].ki.wVk = VK_CONTROL; keys[n].ki.dwFlags = fl; ++n; }
        if (shift) { keys[n].type = INPUT_KEYBOARD; keys[n].ki.wVk = VK_SHIFT;   keys[n].ki.dwFlags = fl; ++n; }
    }
    if (n > 0) SendInput(n, keys, sizeof(INPUT));
}

inline void SendMouseBtn(bool rightClick, bool up) {
    INPUT ev{};
    ev.type = INPUT_MOUSE;
    ev.mi.dwFlags = rightClick
        ? (up ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_RIGHTDOWN)
        : (up ? MOUSEEVENTF_LEFTUP  : MOUSEEVENTF_LEFTDOWN);
    SendInput(1, &ev, sizeof(INPUT));
}

inline bool IsBusy() {
    return ClickState().Phase != ClickPhase::Idle;
}

inline bool& BatchShiftHeld() {
    static bool held = false;
    return held;
}

inline void SetBatchShift(bool hold) {
    bool& held = BatchShiftHeld();
    if (hold == held) return;
    INPUT k{};
    k.type       = INPUT_KEYBOARD;
    k.ki.wVk     = VK_SHIFT;
    k.ki.dwFlags = hold ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &k, sizeof(INPUT));
    held = hold;
}

inline void Cancel() {
    auto& s = ClickState();
    if (s.MouseHeld) {
        SendMouseBtn(s.RightClick, true);
        s.MouseHeld = false;
    }
    if (s.ModsHeld) {
        SendMods(s.HoldShift, s.HoldCtrl, true);
        s.ModsHeld = false;
    }
    SetBatchShift(false);
    s.Phase = ClickPhase::Idle;
}

// Frame-driven non-blocking glide & click (zero Sleep() on DrawUI thread).
inline void Tick() {
    auto& s = ClickState();
    if (s.Phase == ClickPhase::Idle) return;

    if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) || (GetAsyncKeyState(VK_F8) & 0x8000)) {
        Cancel();
        return;
    }

    const auto now = std::chrono::steady_clock::now();

    if (s.Phase == ClickPhase::Glide) {
        const float elapsed = std::chrono::duration<float, std::milli>(now - s.StartTime).count();
        const float u = (s.DurMs > 0) ? std::clamp(elapsed / static_cast<float>(s.DurMs), 0.f, 1.f) : 1.f;
        const float t = u * u * (3.f - 2.f * u);
        const float inv = 1.f - t;
        const float px = inv * inv * s.Src.x + 2.f * inv * t * s.CtrlX + t * t * s.Dst.x;
        const float py = inv * inv * s.Src.y + 2.f * inv * t * s.CtrlY + t * t * s.Dst.y;
        SetCursorPos(static_cast<int>(std::lround(px)), static_cast<int>(std::lround(py)));
        if (u < 1.f) return;

        SetCursorPos(s.Dst.x, s.Dst.y);
        if (s.HoldShift || s.HoldCtrl) {
            SendMods(s.HoldShift, s.HoldCtrl, false);
            s.ModsHeld = true;
            s.Phase    = ClickPhase::WaitModDown;
            s.PhaseEnd = now + std::chrono::milliseconds(s.SettleMs);
        } else {
            SendMouseBtn(s.RightClick, false);
            s.MouseHeld = true;
            s.Phase     = ClickPhase::WaitMouseUp;
            s.PhaseEnd  = now + std::chrono::milliseconds(s.HoldMs);
        }
        return;
    }

    if (now < s.PhaseEnd) return;

    if (s.Phase == ClickPhase::WaitModDown) {
        SendMouseBtn(s.RightClick, false);
        s.MouseHeld = true;
        s.Phase     = ClickPhase::WaitMouseUp;
        s.PhaseEnd  = now + std::chrono::milliseconds(s.HoldMs);
        return;
    }

    if (s.Phase == ClickPhase::WaitMouseUp) {
        SendMouseBtn(s.RightClick, true);
        s.MouseHeld = false;
        if (s.ModsHeld) {
            s.Phase    = ClickPhase::WaitModUp;
            s.PhaseEnd = now + std::chrono::milliseconds(s.SettleMs);
        } else {
            s.Phase = ClickPhase::Idle;
        }
        return;
    }

    if (s.Phase == ClickPhase::WaitModUp) {
        SendMods(s.HoldShift, s.HoldCtrl, true);
        s.ModsHeld = false;
        s.Phase    = ClickPhase::Idle;
    }
}

inline bool SendHumanClick(HWND gameHwnd, float clientX, float clientY, bool rightClick,
                           bool holdShift = false, bool holdCtrl = false) {
    if (!gameHwnd || !IsWindow(gameHwnd)) return false;
    if (IsBusy()) Cancel();
    const auto& c = Get();

    float tx = clientX;
    float ty = clientY;
    if (c.Enabled && c.ClickJitterPx > 0) {
        tx += static_cast<float>(RandInt(-c.ClickJitterPx, c.ClickJitterPx));
        ty += static_cast<float>(RandInt(-c.ClickJitterPx, c.ClickJitterPx));
    }

    POINT dst{ static_cast<LONG>(std::lround(tx)), static_cast<LONG>(std::lround(ty)) };
    if (!ClientToScreen(gameHwnd, &dst)) return false;

    auto& s = ClickState();
    s.Dst        = dst;
    s.RightClick = rightClick;
    s.HoldShift  = holdShift;
    s.HoldCtrl   = holdCtrl;
    s.ModsHeld   = false;
    s.MouseHeld  = false;
    s.SettleMs   = c.Enabled
        ? (std::max)(12, c.HoldSettleMs + RandInt(-c.HoldSettleMs / 4, c.HoldSettleMs / 3))
        : 15;
    s.HoldMs     = c.Enabled ? RandInt(16, 36) : 10;

    const auto now = std::chrono::steady_clock::now();
    POINT src{};
    if (c.Enabled && c.CursorMoveMs > 0 && GetCursorPos(&src)) {
        const float dx = static_cast<float>(dst.x - src.x);
        const float dy = static_cast<float>(dst.y - src.y);
        const float dist = std::sqrt(dx * dx + dy * dy);
        if (dist > 6.f) {
            s.Src   = src;
            // Scale glide duration by distance: short adjacent-slot hops (~50px) take ~32% of full duration.
            const float distScale = std::clamp(dist / 350.f, 0.32f, 1.15f);
            const int scaledMs = static_cast<int>(std::lround(c.CursorMoveMs * distScale));
            const int jitter   = (std::max)(2, scaledMs / 5);
            s.DurMs = (std::max)(14, scaledMs + RandInt(-jitter, jitter));
            const float arcMag  = (std::min)(18.f, dist * 0.06f);
            const float arcSign = (RandInt(0, 1) == 0) ? 1.f : -1.f;
            s.CtrlX = (src.x + dst.x) * 0.5f + (-dy / dist) * arcMag * arcSign;
            s.CtrlY = (src.y + dst.y) * 0.5f + ( dx / dist) * arcMag * arcSign;
            s.StartTime = now;
            s.Phase     = ClickPhase::Glide;
            return true;
        }
    }

    // Instant move: begin modifier/mouse phase without blocking DrawUI.
    SetCursorPos(dst.x, dst.y);
    if (holdShift || holdCtrl) {
        SendMods(holdShift, holdCtrl, false);
        s.ModsHeld = true;
        s.Phase    = ClickPhase::WaitModDown;
        s.PhaseEnd = now + std::chrono::milliseconds(s.SettleMs);
    } else {
        SendMouseBtn(rightClick, false);
        s.MouseHeld = true;
        s.Phase     = ClickPhase::WaitMouseUp;
        s.PhaseEnd  = now + std::chrono::milliseconds(s.HoldMs);
    }
    return true;
}

} // namespace Humanizer
