// File: Plugins/WaystoneTabletCrafter/LoopCrafter.h
//
// Uses orbs from the inventory on the tablets that came out of a bench pass, one after the other, as long as
// OrbChoice.h says that one can still fit a keep profile.

#pragma once

#include "CraftLog.h"
#include "InputHumanizer.h"
#include "ItemRect.h"
#include "OrbChoice.h"
#include "OrbUse.h"

#include "reforge/LoopHooks.h"

#include "WaystoneCrafter.h"

#include <array>
#include <chrono>
#include <functional>
#include <string>
#include <vector>

namespace TabletReforger {

class LoopCrafter {
    using Clock = std::chrono::steady_clock;
    using Step  = TabletReforge::CraftStep;

public:
    // The next orb for one tablet; the rules are without the orbs that turned out not to work.
    using Choose = std::function<Orb(const PluginSDK::InventoryItem&, const PluginSDK::ItemMods&, const OrbRules&)>;

    // A tablet that needs no orb and fits a profile.
    using Fits = std::function<bool(const PluginSDK::InventoryItem&, const PluginSDK::ItemMods&)>;

    void NewRun(const OrbRules& rules, int leaveAtLeast, bool fromStash, Choose choose, Fits fits = {}) {
        m_fits   = std::move(fits);
        m_rules  = rules;
        m_stash  = fromStash;
        m_leave  = leaveAtLeast;
        m_choose = std::move(choose);
        m_used   = {};
        m_doing.clear();
        m_orbUse.Reset();
    }

    // `goal`: how many tablets that fit are enough, 0 = all of them are crafted.
    void Begin(const std::vector<TabletReforge::BagCell>& cells, int goal = 0) {
        m_goal  = goal;
        m_good  = 0;
        m_cells = cells;
        m_at    = 0;
        m_phase = Phase::Pick;
        m_stamp = 0;
        m_next  = {};
        m_scan  = {};
        m_have  = {};
        m_known = !m_stash;
        m_begun = Clock::now();
        m_doing.clear();
        m_orbUse.Reset();
    }

    // At least one of the tablets needs an orb. True as well when one cannot be read right now.
    bool Wants(const PluginSDK::Context* ctx, const std::vector<TabletReforge::BagCell>& cells) const {
        const auto bag = ctx->Inventory.ReadSnapshot(kBag);
        return !bag.Ready || std::any_of(cells.begin(), cells.end(), [&](const auto& cell) {
            const auto it = At(bag.Value, cell);
            if (it == bag.Value.Items.end()) return true;
            const auto mods = ctx->Inventory.ReadItemMods(it->Address);
            return !mods.Valid || m_choose(*it, mods, m_rules) != Orb::None;
        });
    }

    Step Tick(const PluginSDK::Context* ctx, HWND game) {
        Humanizer::Tick();
        const auto now = Clock::now();
        if (Humanizer::IsBusy() || now < m_next) return {};
        switch (m_phase) {
            case Phase::Pick:   return PickNext(ctx, game, now);
            case Phase::Target:
                m_orbUse.Begin(ctx, kBag, m_x, m_y, OrbName(m_orb), "the tablet");
                if (!Humanizer::SendHumanClick(game, m_x, m_y, false)) return { Step::What::Failed, "the click failed" };
                m_phase = Phase::Check;
                return {};
            case Phase::Check:  break;
        }
        switch (m_orbUse.Tick(ctx, game)) {
            case OrbUse::Result::Wait: return {};
            case OrbUse::Result::Applied:
                ++m_used[static_cast<int>(m_orb)];
                --m_have[static_cast<int>(m_orb)];
                break;
            case OrbUse::Result::Retry: break;
            case OrbUse::Result::Failed:
                if (!m_orbUse.NoEffect()) return { Step::What::Failed, m_orbUse.Error() };
                // The tablet lies in its place and the orb did nothing: an Atlas passive is missing.
                CraftLog::Line("loop: %s does not work on tablets here", OrbName(m_orb));
                m_rules.On(m_orb) = false;
                if (!m_rules.Any()) {
                    return { Step::What::Failed, std::string(OrbName(m_orb)) +
                             " does not work on tablets. Check the tablet passives in your Atlas tree" };
                }
                m_orbUse.Reset();
                break;
        }
        ctx->Inventory.Scan(kBag);
        m_scan  = now;
        m_phase = Phase::Pick;
        m_next  = now + std::chrono::milliseconds(Humanizer::EffectiveDelayMs(0));
        return { Step::What::Progress, {} };
    }

    void Cancel() { Humanizer::Cancel(); }

    const OrbRules& Rules() const { return m_rules; }   // without the orbs that turned out not to work
    int Used(Orb orb) const { return m_used[static_cast<int>(orb)]; }
    const std::string& Doing() const { return m_doing; }

    // The stacks of an orb in the open stash tab.
    template <class Fn>
    static void ForEachStashStack(const PluginSDK::Context* ctx, Orb orb, Fn fn) {
        for (const auto& inv : ctx->Inventory.GetAll()) {
            if (!WaystoneCrafter::IsOpenStash(inv.InventoryId, ctx->Inventory.GetName(inv.InventoryId),
                                              inv.TotalBoxesX, inv.TotalBoxesY)) continue;
            for (const auto& it : inv.Items) {
                float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
                if (it.IsCurrency && it.BaseTypeName == OrbName(orb) && WaystoneCrafter::ResolveItemRect(inv, it, x, y, w, h)) {
                    fn((std::max)(1, it.StackCount), x + w * 0.5f, y + h * 0.5f);
                }
            }
        }
    }

    static int InOpenTab(const PluginSDK::Context* ctx, Orb orb) {
        int n = 0;
        ForEachStashStack(ctx, orb, [&](int count, float, float) { n += count; });
        return n;
    }

    // How many of an orb lie in the inventory.
    static int InBag(const PluginSDK::Inventory& bag, Orb orb) {
        int n = 0;
        for (const auto& it : bag.Items) {
            if (it.IsCurrency && it.BaseTypeName == OrbName(orb)) n += (std::max)(1, it.StackCount);
        }
        return n;
    }

private:
    enum class Phase { Pick, Target, Check };
    static constexpr int kBag = 1;
    static constexpr int kTabReadMs = 3000;   // the open tab may need a moment until its items are read

    static std::vector<PluginSDK::InventoryItem>::const_iterator At(const PluginSDK::Inventory& bag,
                                                                    TabletReforge::BagCell cell) {
        return std::find_if(bag.Items.begin(), bag.Items.end(), [&](const auto& i) {
            return i.SlotX == cell.x && i.SlotY == cell.y;
        });
    }

    // Counted once per visit to the tab, then by the orbs used.
    bool ReadTab(const PluginSDK::Context* ctx, Clock::time_point now) {
        if (m_known) return true;
        int seen = 0;
        for (const Orb orb : kAllOrbs) {
            seen += m_have[static_cast<int>(orb)] = InOpenTab(ctx, orb);
        }
        m_known = seen > 0 || now - m_begun > std::chrono::milliseconds(kTabReadMs);
        if (m_known) {
            std::string text;
            for (const Orb orb : kAllOrbs) text += (text.empty() ? "" : ", ") + std::to_string(m_have[static_cast<int>(orb)]) + " " + OrbName(orb);
            CraftLog::Line("loop: the open tab has %s", text.c_str());
            if (seen == 0) LogInventories(ctx);
        }
        return m_known;
    }

    // What the host reads, for a tab where no orb was found.
    static void LogInventories(const PluginSDK::Context* ctx) {
        for (const auto& inv : ctx->Inventory.GetAll()) {
            const std::string name = ctx->Inventory.GetName(inv.InventoryId);
            const int currency = static_cast<int>(std::count_if(inv.Items.begin(), inv.Items.end(), [](const auto& i) { return i.IsCurrency; }));
            CraftLog::Line("loop: inventory %d \"%s\" %dx%d, %d items, %d currency%s", inv.InventoryId, name.c_str(),
                           inv.TotalBoxesX, inv.TotalBoxesY, static_cast<int>(inv.Items.size()), currency,
                           WaystoneCrafter::IsOpenStash(inv.InventoryId, name, inv.TotalBoxesX, inv.TotalBoxesY) ? ", open stash" : "");
        }
    }

    Step PickNext(const PluginSDK::Context* ctx, HWND game, Clock::time_point now) {
        const auto wait = [&]() -> Step {
            if (now - m_scan > std::chrono::milliseconds(200)) { ctx->Inventory.Scan(kBag); m_scan = now; }
            return {};
        };
        const auto snap = ctx->Inventory.ReadSnapshot(kBag);
        if (!snap.Ready || snap.ScanStamp == m_stamp) return wait();
        const auto& bag = snap.Value;
        for (; m_at < m_cells.size(); ++m_at) {
            const auto cell = m_cells[m_at];
            const auto it = At(bag, cell);
            if (it == bag.Items.end()) return { Step::What::Failed, "a new tablet left its place in the inventory" };
            const auto mods = ctx->Inventory.ReadItemMods(it->Address);
            if (!mods.Valid) return wait();
            const Orb orb = m_choose(*it, mods, m_rules);
            if (orb == Orb::None) {
                if (m_goal > 0 && m_fits && m_fits(*it, mods) && ++m_good >= m_goal) break;
                continue;
            }

            if (!ReadTab(ctx, now)) return wait();
            const int have = m_stash ? m_have[static_cast<int>(orb)] : InBag(bag, orb);
            if (have <= m_leave) return { Step::What::OutOfOrbs, OrbName(orb), have <= 0 };
            float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
            if (!WaystoneCrafter::ResolveItemRect(bag, *it, x, y, w, h)) return wait();
            m_x = x + w * 0.5f;
            m_y = y + h * 0.5f;
            float orbX = 0.f, orbY = 0.f;
            bool found = false;
            const auto take = [&](int, float cx, float cy) {
                if (!found) { orbX = cx; orbY = cy; found = true; }
            };
            if (m_stash) {
                ForEachStashStack(ctx, orb, take);
            } else {
                for (const auto& i : bag.Items) {
                    if (i.IsCurrency && i.BaseTypeName == OrbName(orb) && WaystoneCrafter::ResolveItemRect(bag, i, x, y, w, h)) {
                        take(1, x + w * 0.5f, y + h * 0.5f);
                    }
                }
            }
            if (!found) return wait();
            if (!Humanizer::SendHumanClick(game, orbX, orbY, true)) {
                return { Step::What::Failed, "the click failed" };
            }
            m_orb   = orb;
            m_stamp = snap.ScanStamp;
            m_phase = Phase::Target;
            m_next  = now + std::chrono::milliseconds((std::max)(70, Humanizer::EffectiveDelayMs(0) / 2));
            m_doing = std::string(OrbName(orb)) + " on tablet " + std::to_string(m_at + 1) + " of " +
                      std::to_string(m_cells.size());
            return { Step::What::Progress, {} };
        }
        m_doing.clear();
        return { Step::What::Done, {} };
    }

    OrbRules                            m_rules;
    int                                 m_leave = 0;
    Choose                              m_choose;
    std::vector<TabletReforge::BagCell> m_cells;
    size_t                              m_at = 0;
    int                                 m_goal = 0, m_good = 0;
    Fits                                m_fits;
    Phase                               m_phase = Phase::Pick;
    Orb                                 m_orb = Orb::None;
    float                               m_x = 0.f, m_y = 0.f;
    uint64_t                            m_stamp = 0;     // the reading the last orb was chosen from
    std::array<int, kOrbCount>          m_used{};
    bool                                m_stash = false;   // orbs from the open stash tab
    bool                                m_known = false;   // m_have was read
    std::array<int, kOrbCount>          m_have{};          // orbs in the open tab
    Clock::time_point                   m_begun{};
    std::string                         m_doing;
    OrbUse                              m_orbUse;
    Clock::time_point                   m_next{}, m_scan{};
};

} // namespace TabletReforger
