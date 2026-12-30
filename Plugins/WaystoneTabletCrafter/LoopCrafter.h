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

    void NewRun(const OrbRules& rules, int leaveAtLeast, Choose choose) {
        m_rules  = rules;
        m_leave  = leaveAtLeast;
        m_choose = std::move(choose);
        m_used   = {};
        m_doing.clear();
        m_orbUse.Reset();
    }

    void Begin(const std::vector<TabletReforge::BagCell>& cells) {
        m_cells = cells;
        m_at    = 0;
        m_phase = Phase::Pick;
        m_stamp = 0;
        m_next  = {};
        m_scan  = {};
        m_doing.clear();
        m_orbUse.Reset();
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
                break;
            case OrbUse::Result::Retry: break;
            case OrbUse::Result::Failed:
                if (!m_orbUse.NoEffect()) return { Step::What::Failed, m_orbUse.Error() };
                // The tablet lies in its place and the orb did nothing: an Atlas passive is missing.
                CraftLog::Line("loop: %s does not work on tablets here", OrbName(m_orb));
                Allow(m_orb) = false;
                if (!m_rules.Augment && !m_rules.Regal && !m_rules.Exalt) {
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

    int Used(Orb orb) const { return m_used[static_cast<int>(orb)]; }
    const std::string& Doing() const { return m_doing; }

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

    bool& Allow(Orb orb) {
        return orb == Orb::Augment ? m_rules.Augment : orb == Orb::Regal ? m_rules.Regal : m_rules.Exalt;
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
            const auto it = std::find_if(bag.Items.begin(), bag.Items.end(), [&](const auto& i) {
                return i.SlotX == cell.x && i.SlotY == cell.y;
            });
            if (it == bag.Items.end()) return { Step::What::Failed, "a new tablet left its place in the inventory" };
            const auto mods = ctx->Inventory.ReadItemMods(it->Address);
            if (!mods.Valid) return wait();
            const Orb orb = m_choose(*it, mods, m_rules);
            if (orb == Orb::None) continue;

            if (InBag(bag, orb) <= m_leave) return { Step::What::OutOfOrbs, OrbName(orb) };
            float x = 0.f, y = 0.f, w = 0.f, h = 0.f;
            if (!WaystoneCrafter::ResolveItemRect(bag, *it, x, y, w, h)) return wait();
            m_x = x + w * 0.5f;
            m_y = y + h * 0.5f;
            const auto stack = std::find_if(bag.Items.begin(), bag.Items.end(), [&](const auto& i) {
                return i.IsCurrency && i.BaseTypeName == OrbName(orb) &&
                       WaystoneCrafter::ResolveItemRect(bag, i, x, y, w, h);
            });
            if (stack == bag.Items.end()) return wait();
            if (!Humanizer::SendHumanClick(game, x + w * 0.5f, y + h * 0.5f, true)) {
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
    Phase                               m_phase = Phase::Pick;
    Orb                                 m_orb = Orb::None;
    float                               m_x = 0.f, m_y = 0.f;
    uint64_t                            m_stamp = 0;     // the reading the last orb was chosen from
    std::array<int, kOrbCount>          m_used{};
    std::string                         m_doing;
    OrbUse                              m_orbUse;
    Clock::time_point                   m_next{}, m_scan{};
};

} // namespace TabletReforger
