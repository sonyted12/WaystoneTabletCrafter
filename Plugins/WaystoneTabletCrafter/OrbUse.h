// File: Plugins/WaystoneTabletCrafter/OrbUse.h
//
// Checks that a click used the orb on the item. When the game missed the click on the orb, the click on
// the item picks the item up, and the next click would swap it with another one. So no further click is
// sent until the item changed. A picked-up item is put back first.

#pragma once

#include "CraftLog.h"
#include "InputHumanizer.h"
#include "ItemRect.h"

#include <plugin_sdk/PluginSDK.h>

#include <Windows.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>

class OrbUse {
public:
    using Clock = std::chrono::steady_clock;
    enum class Result {
        Wait,
        Applied,
        Retry,   // the item is back in its place and the mouse is empty: click the orb again
        Failed,  // see Error()
    };

    void Reset() { m_lifts = 0; }

    // Call right before the click on the item at (x, y).
    void Begin(const PluginSDK::Context* ctx, int inventoryId, float x, float y,
               const std::string& orb, const std::string& item) {
        const auto now = Clock::now();
        m_inventoryId = inventoryId;
        m_x           = x;
        m_y           = y;
        m_orb         = orb;
        m_item        = item;
        m_phase       = Phase::Check;
        m_clicks      = 1;
        m_stamp       = 0;
        m_goneScans   = 0;
        m_begin = m_since = m_lastTick = now;
        m_scanAt      = {};
        m_before      = Look(ctx).Signature;
        CraftLog::Line("%s on %s at %.0f,%.0f", orb.c_str(), item.c_str(), x, y);
    }

    // Call once the click was sent, until the result is not Wait.
    Result Tick(const PluginSDK::Context* ctx, HWND game) {
        const auto now = Clock::now();
        // A pause (the mouse is on the stash bar) does not count as waiting.
        if (now - m_lastTick > std::chrono::milliseconds(300)) m_since += now - m_lastTick;
        m_lastTick = now;

        const auto seen = Look(ctx);
        const bool newScan = seen.Ready && seen.Stamp != m_stamp;
        // Scans are asynchronous, and a new request can replace a pending one.
        if (newScan || now - m_scanAt > std::chrono::milliseconds(400)) {
            ctx->Inventory.Scan(m_inventoryId);
            m_scanAt = now;
        }
        if (newScan) {
            m_stamp     = seen.Stamp;
            m_goneScans = seen.Found ? 0 : m_goneScans + 1;
        }

        const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(now - m_since).count();
        if (m_phase == Phase::PutBack) {
            if (seen.Ready && seen.Found) {
                CraftLog::Line("  put back");
                if (++m_lifts >= 3) return Fail("the game keeps missing the click on " + m_orb + ". Raise the Global Base Delay", true);
                return Result::Retry;
            }
            return waited > kTimeoutMs ? Fail(m_item + " is on the mouse, put it back") : Result::Wait;
        }

        if (seen.Ready && seen.Found && seen.Signature != 0 && seen.Signature != m_before) {
            CraftLog::Line("  used after %d ms", static_cast<int>(
                std::chrono::duration_cast<std::chrono::milliseconds>(now - m_begin).count()));
            m_lifts = 0;
            return Result::Applied;
        }
        // Two scans in a row, so that an item the game is just replacing does not count.
        if (m_goneScans >= 2) {
            CraftLog::Line("  the click picked the item up, putting it back");
            m_phase = Phase::PutBack;
            Humanizer::SetBatchShift(false);
            return Click(game, now);
        }
        if (waited <= kTimeoutMs) return Result::Wait;
        if (!seen.Ready || !seen.Found || seen.Signature == 0) return Fail("cannot read " + m_item);
        if (m_clicks >= 3) return Fail(m_orb + " does not change " + m_item, true);
        // Either the orb is still on the mouse, and this click uses it, or this click picks the item up.
        ++m_clicks;
        CraftLog::Line("  nothing changed, clicking again");
        return Click(game, now);
    }

    const std::string& Error() const { return m_error; }
    // After Failed: the item lies in its place, and the orb did nothing to it.
    bool NoEffect() const { return m_noEffect; }

private:
    enum class Phase { Check, PutBack };
    static constexpr int kTimeoutMs = 1200;

    struct Sight {
        bool     Ready     = false;
        bool     Found     = false;
        uint64_t Stamp     = 0;
        uint64_t Signature = 0;  // 0: unreadable
    };

    Result Click(HWND game, Clock::time_point now) {
        m_since     = now;
        m_goneScans = 0;
        if (!Humanizer::SendHumanClick(game, m_x, m_y, false)) return Fail("the click failed");
        return Result::Wait;
    }

    Result Fail(const std::string& why, bool noEffect = false) {
        m_error    = why;
        m_noEffect = noEffect;
        return Result::Failed;
    }

    static uint64_t Mix(uint64_t h, uint64_t v) { return (h ^ v) * 1099511628211ull; }

    // The item under the click position, from the latest finished scan.
    Sight Look(const PluginSDK::Context* ctx) const {
        Sight s;
        const auto snap = ctx->Inventory.ReadSnapshot(m_inventoryId);
        if (snap.Supported && !snap.Ready) return s;
        const auto inv = snap.Supported ? snap.Value : ctx->Inventory.Get(m_inventoryId);
        if (inv.InventoryId != m_inventoryId) return s;
        s.Ready = true;
        // An older host has no scan stamp: count one scan per 150 ms.
        s.Stamp = snap.Supported ? snap.ScanStamp
                                 : 1 + static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                           Clock::now().time_since_epoch()).count() / 150);
        for (const auto& it : inv.Items) {
            float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
            if (!WaystoneCrafter::ResolveItemRect(inv, it, x, y, w, h)) continue;
            if (m_x < x || m_x >= x + w || m_y < y || m_y >= y + h) continue;
            s.Found = true;
            const auto mods = ctx->Inventory.ReadItemMods(it.Address);
            if (!mods.Valid) break;
            uint64_t sig = Mix(1469598103934665603ull, static_cast<uint64_t>(mods.Rarity) * 4 +
                                                       (mods.IsIdentified ? 2 : 0) + (mods.IsCorrupted ? 1 : 0));
            for (const auto* list : { &mods.ImplicitMods, &mods.ExplicitMods }) {
                for (const auto& m : *list) {
                    sig = Mix(sig, std::hash<std::string>{}(m.Id));
                    sig = Mix(sig, static_cast<uint64_t>(static_cast<int64_t>(m.Value0 * 100.f)));
                    sig = Mix(sig, static_cast<uint64_t>(static_cast<int64_t>(m.Value1 * 100.f)));
                }
                sig = Mix(sig, list->size() + 1);
            }
            s.Signature = sig == 0 ? 1 : sig;
            break;
        }
        return s;
    }

    int         m_inventoryId = 0;
    float       m_x = 0.f, m_y = 0.f;
    std::string m_orb, m_item, m_error;
    bool        m_noEffect  = false;
    Phase       m_phase     = Phase::Check;
    int         m_clicks    = 0;
    int         m_lifts     = 0;   // pick-ups in a row
    int         m_goneScans = 0;
    uint64_t    m_before    = 0;
    uint64_t    m_stamp     = 0;
    Clock::time_point m_begin{}, m_since{}, m_lastTick{}, m_scanAt{};
};
