/*
 * Soulcore Page 4 Talents — Lua / AIO UI Bridge Interface Declaration (Step 1)
 *
 * Authority rule (#932 / #937 / #939):
 *   - C++ owns the authoritative ledger, validation, DB persistence, and aura mounting.
 *   - Lua ONLY renders the N-key Page 4 UI and forwards requests via AIO.
 *   - 01_Page4Talent_Config.lua & 02_Page4Talent_Client.lua merged under mod-page4-talents/lua/
 *     (aligned on all 20 Page4LearnError codes and AIO message contracts below).
 *   - Lua 严禁调 SetFreeTalentPoints 改账本。
 *
 * AIO binding contract (#947 UI prototype / #948 feiyu ruling — names fixed here,
 * neither side invents its own):
 *   Client -> Server (AIO.Handle "SoulcorePage4"):
 *     RequestSync(openUI: bool)
 *     LearnNode(activeSpec: uint8, nodeId: uint16)   -> HandleLuaLearnRequest
 *   Server -> Client (AIO handlers "SoulcorePage4"):
 *     Sync(state: Page4UiSnapshot as table, openUI: bool)
 *     LearnResult(errCode: string, state: Page4UiSnapshot as table)
 *   Snapshot table keys mirror Page4UiSnapshot field names verbatim
 *   (classId/activeSpec/specsCount/cap/oldUsed/page4Used/freePoints/
 *    isPreviewOnly/isUnlocked/isOverCapLocked/nodes[]).
 *
 * Progress (server AIO bridge bundle #1135 / #1138):
 *   - Landed: Page4TalentLuaBridge.cpp (BuildPage4Snapshot / HandleLuaLearnRequest),
 *             zero-core-dep pure snapshot helper (BuildPage4SnapshotFromInput / IsSupportedPage4Class),
 *             lua/03_Page4Talent_Server.lua (fail-closed AIO handlers),
 *             mod-page4-talents.cmake (MOD_ALE_FOUND lua copy/install rules),
 *             and expanded static probes in tests/static_probes.py.
 *   - Landed (mod-ale 6-point binding #1158):
 *       1) step1/core/page4-core.patch (modules/CMakeLists.txt defines MOD_PAGE4_TALENTS / MOD_ALE_FOUND=1);
 *       2) step1/core/mod-ale-page4.patch (separate mod-ale repo: registers BuildPage4Snapshot &
 *          HandleLuaLearnRequest in GlobalMethods[] inside LuaFunctions.cpp:60-66, loaded by
 *          ALEGlobal::SetMethods(E, GlobalMethods) at LuaFunctions.cpp:2205-2207);
 *       3) Page4TalentLuaBridge.cpp implements LuaBuildPage4Snapshot / LuaHandleLuaLearnRequest under
 *          #ifdef MOD_ALE_FOUND;
 *       4) lua/03_Page4Talent_Server.lua replaces all 6 TODO/stub sites with direct global calls
 *          (retaining runtime fail-closed guard if either patch is not applied).
 *   - Remaining: full core compilation (with both patches applied) and live staging AIO/.reload ale tests.
 */

#ifndef PAGE4_TALENT_LUA_BRIDGE_H
#define PAGE4_TALENT_LUA_BRIDGE_H

#include "Define.h"
#include "Page4TalentDefs.h"

#include <unordered_map>
#include <vector>

class Player;
struct lua_State;

namespace Page4Talents
{
    struct Page4NodeStateView
    {
        uint16 nodeId = 0;
        uint8 currentRank = 0;
        uint8 maxRank = 0;
        bool unlocked = false;
    };

    struct Page4UiSnapshot
    {
        // Server-filled, client read-only (#948): client selects its tree by
        // s.classId (02_Page4Talent_Client.lua:233); never trust a client-sent class.
        uint8 classId = 0;
        uint8 activeSpec = 0;
        uint8 specsCount = 1;
        uint32 cap = 0;
        uint32 oldUsed = 0;
        uint32 page4Used = 0;
        uint32 freePoints = 0;
        bool isPreviewOnly = false;
        bool isUnlocked = false;
        bool isOverCapLocked = false;
        std::vector<Page4NodeStateView> nodes;
    };

    // Zero-core-dependency input pod for BuildPage4SnapshotFromInput (unit-tested with g++ -std=c++17)
    struct Page4SnapshotInput
    {
        bool moduleEnabled = false;
        bool validPlayer = false;
        uint8 classId = 0;
        uint8 level = 0;
        uint8 activeSpec = 0;
        uint8 specsCount = 1;
        uint32 cap = 0;
        uint32 oldUsed = 0;
        uint32 page4Used = 0;
        uint32 freePoints = 0;
        bool isSpecFrozen = false;
    };

    // All 10 playable WotLK classes enabled for Page 4 Talents (1..9, 11)
    constexpr bool IsSupportedPage4Class(uint8 classId)
    {
        return classId == CLASS_WARRIOR
            || classId == CLASS_PALADIN
            || classId == CLASS_HUNTER
            || classId == CLASS_ROGUE
            || classId == CLASS_PRIEST
            || classId == CLASS_DEATH_KNIGHT
            || classId == CLASS_SHAMAN
            || classId == CLASS_MAGE
            || classId == CLASS_WARLOCK
            || classId == CLASS_DRUID;
    }

    // Pure snapshot builder (zero core dependencies; mirrors Page4TalentLedger.cpp:446-520 rules)
    inline Page4UiSnapshot BuildPage4SnapshotFromInput(
        Page4SnapshotInput const& in,
        std::unordered_map<uint16, uint8> const* activeSpecRanks)
    {
        Page4UiSnapshot snap;
        if (!in.validPlayer)
            return snap;

        snap.classId = in.classId;
        snap.activeSpec = in.activeSpec;
        snap.specsCount = in.specsCount;
        snap.cap = in.cap;
        snap.oldUsed = in.oldUsed;
        snap.page4Used = in.page4Used;
        snap.freePoints = in.freePoints;
        snap.isOverCapLocked = (uint64(in.oldUsed) + uint64(in.page4Used) > uint64(in.cap));

        if (!in.moduleEnabled || !IsSupportedPage4Class(in.classId))
        {
            snap.isPreviewOnly = false;
            snap.isUnlocked = false;
            return snap;
        }

        // Level unlock gates (P0 Pilot-scoped: mirror Page4TalentLedger.cpp)
        uint8 const previewLv = GetPage4PreviewLevel(in.classId);
        uint8 const unlockLv = GetPage4UnlockLevel(in.classId);
        if (in.classId == CLASS_DEATH_KNIGHT)
        {
            snap.isPreviewOnly = false;
            snap.isUnlocked = (in.level >= unlockLv);
        }
        else
        {
            snap.isPreviewOnly = (in.level >= previewLv && in.level < unlockLv);
            snap.isUnlocked = (in.level >= unlockLv);
        }

        auto rankOf = [activeSpecRanks](uint16 nodeId) -> uint8
        {
            if (!activeSpecRanks)
                return 0;
            auto it = activeSpecRanks->find(nodeId);
            return it != activeSpecRanks->end() ? it->second : 0;
        };

        snap.nodes.reserve(10);
        for (Page4NodeDef const& def : GetAllPage4Nodes())
        {
            if (def.classId != in.classId)
                continue;

            Page4NodeStateView view;
            view.nodeId = def.nodeId;
            view.currentRank = rankOf(def.nodeId);
            view.maxRank = def.maxRank;

            bool const specValid = (in.activeSpec < PAGE4_MAX_SPEC_SLOTS);
            bool const tierOk = (in.page4Used >= def.tierRequiredPoints);
            bool const prereqOk = (def.prereqNodeId == 0 || rankOf(def.prereqNodeId) >= def.prereqMinRank);
            bool const exclOk = (def.exclusiveNodeId == 0 || rankOf(def.exclusiveNodeId) == 0);
            view.unlocked = specValid && !in.isSpecFrozen && tierOk && prereqOk && exclOk;

            snap.nodes.push_back(view);
        }

        return snap;
    }

    // Query authoritative snapshot for N-key Page 4 rendering (implemented in Page4TalentLuaBridge.cpp)
    Page4UiSnapshot BuildPage4Snapshot(Player* player);

    // Forward learn request to authoritative C++ ledger (implemented in Page4TalentLuaBridge.cpp)
    Page4LearnError HandleLuaLearnRequest(Player* player, uint8 requestedSpec, uint16 nodeId);

    // mod-ale GlobalMethods[] C-closure entry points (defined in Page4TalentLuaBridge.cpp under #ifdef MOD_ALE_FOUND)
    int LuaBuildPage4Snapshot(lua_State* L);
    int LuaHandleLuaLearnRequest(lua_State* L);
}

#endif // PAGE4_TALENT_LUA_BRIDGE_H
