/*
 * Soulcore Page 4 Talents — Server-Side AIO Bridge Implementation (#1135 / #1138)
 *
 * AIO contract mirrored from Page4TalentLuaBridge.h & 01/02/03 Lua:
 *   Namespace: "SoulcorePage4"
 *   Client -> Server: RequestSync(openUI), LearnNode(activeSpec, nodeId)
 *   Server -> Client: Sync(state, openUI), LearnResult(errCode, state)
 *
 * Snapshot fields (11 top-level + 4 per node) and authoritative provenance:
 *   - classId         <- player->getClass() (Unit.h:849)
 *   - activeSpec      <- player->GetActiveSpec() (Player.h:1769)
 *   - specsCount      <- player->GetSpecsCount() (Player.h:1772)
 *   - cap             <- player->CalculateTalentsPoints() (Player.h:1761)
 *   - oldUsed         <- player->GetUsedTalentCount() (step1/core/page4-core.patch Player.h hunk; reads m_usedTalentCount at Player.h:2962)
 *   - page4Used       <- player->GetPage4UsedTalentCount(activeSpec) (step1/core/page4-core.patch Player.h hunk)
 *   - freePoints      <- player->GetFreeTalentPoints() (Player.h:1742)
 *   - isPreviewOnly   <- derived in BuildPage4SnapshotFromInput from classId + player->GetLevel() (Unit.h:1117)
 *   - isUnlocked      <- derived in BuildPage4SnapshotFromInput from moduleEnabled + classId + player->GetLevel() (Unit.h:1117)
 *   - isOverCapLocked <- derived in BuildPage4SnapshotFromInput from (oldUsed + page4Used > cap)
 *   - nodes[]         <- PAGE4_NODES (Page4TalentDefs.h) + sPage4TalentLedger->GetLedger(guidLow) (Page4TalentLedger.h:158)
 *       - nodeId      <- Page4NodeDef::nodeId (Page4TalentDefs.h)
 *       - currentRank <- ledger->specs[activeSpec][nodeId] (0 if absent)
 *       - maxRank     <- Page4NodeDef::maxRank (Page4TalentDefs.h)
 *       - unlocked    <- derived from activeSpec < 2 && !isSpecFrozen && tierRequiredPoints && prereq && exclusive
 *   - guidLow         <- player->GetGUID().GetCounter() (Object.h:121, ObjectGuid.h:149)
 *   - isSpecFrozen    <- sPage4TalentLedger->IsSpecFrozen(guidLow, activeSpec) (Page4TalentLedger.h:123)
 *
 * Verified core API declarations (read-only static check against soulcore-full/core):
 *   - Unit::getClass()                     : core/src/server/game/Entities/Unit/Unit.h:849
 *   - Unit::GetLevel()                     : core/src/server/game/Entities/Unit/Unit.h:1117
 *   - Player::GetFreeTalentPoints()        : core/src/server/game/Entities/Player/Player.h:1742
 *   - Player::CalculateTalentsPoints()     : core/src/server/game/Entities/Player/Player.h:1761
 *   - Player::GetActiveSpec()              : core/src/server/game/Entities/Player/Player.h:1769
 *   - Player::GetSpecsCount()              : core/src/server/game/Entities/Player/Player.h:1772
 *   - Object::GetGUID()                    : core/src/server/game/Entities/Object/Object.h:121
 *   - ObjectGuid::GetCounter()             : core/src/server/game/Entities/Object/ObjectGuid.h:149
 *   - Player::GetUsedTalentCount()         : step1/core/page4-core.patch (Player.h hunk @@ -1741,6 +1741,12 @@)
 *   - Player::GetPage4UsedTalentCount(u8)  : step1/core/page4-core.patch (Player.h hunk @@ -1741,6 +1741,12 @@)
 *
 * mod-ale binding status (#1158):
 *   - mod-ale lives in a separate git repo (soulcore-full/modules/mod-ale), so registration
 *     is split cleanly across two apply-check verified staging patches:
 *       1) step1/core/page4-core.patch     (modules/CMakeLists.txt: -DMOD_PAGE4_TALENTS, MOD_ALE_FOUND=1)
 *       2) step1/core/mod-ale-page4.patch  (src/LuaEngine/LuaFunctions.cpp: GlobalMethods[] entries)
 *   - Both patches register global Lua functions BuildPage4Snapshot(player) and
 *     HandleLuaLearnRequest(player, requestedSpec, nodeId) via ALEGlobal::SetMethods(E, GlobalMethods)
 *     (LuaFunctions.cpp:2205-2207) on every ALE::OpenLua() (incl. .reload ale).
 *   - Verification scope: static header/API signature audit + git apply --check + static probes;
 *     full core compilation and live .reload ale runtime tests remain deferred.
 */

#include "Page4TalentLuaBridge.h"

#include "Page4TalentLedger.h"
#include "Player.h"

namespace Page4Talents
{
    inline constexpr char const* PAGE4_AIO_NAMESPACE = "SoulcorePage4";
    inline constexpr char const* PAGE4_AIO_MSG_REQUEST_SYNC = "RequestSync";
    inline constexpr char const* PAGE4_AIO_MSG_LEARN_NODE = "LearnNode";
    inline constexpr char const* PAGE4_AIO_MSG_SYNC = "Sync";
    inline constexpr char const* PAGE4_AIO_MSG_LEARN_RESULT = "LearnResult";

    Page4UiSnapshot BuildPage4Snapshot(Player* player)
    {
        if (!player)
            return Page4UiSnapshot{};

        Page4SnapshotInput in;
        in.validPlayer = true;
        in.moduleEnabled = sPage4TalentLedger->IsEnabled(); // Page4TalentLedger.h:76
        in.classId = player->getClass();                    // Unit.h:849
        in.level = player->GetLevel();                      // Unit.h:1117
        in.activeSpec = player->GetActiveSpec();            // Player.h:1769
        in.specsCount = player->GetSpecsCount();            // Player.h:1772
        in.cap = player->CalculateTalentsPoints();          // Player.h:1761
        in.oldUsed = player->GetUsedTalentCount();          // page4-core.patch Player.h hunk
        in.page4Used = (in.activeSpec < PAGE4_MAX_SPEC_SLOTS)
            ? player->GetPage4UsedTalentCount(in.activeSpec) // page4-core.patch Player.h hunk
            : 0u;
        in.freePoints = player->GetFreeTalentPoints();      // Player.h:1742

        uint32 const guidLow = player->GetGUID().GetCounter(); // Object.h:121, ObjectGuid.h:149
        Page4CharacterLedger const* ledger = sPage4TalentLedger->GetLedger(guidLow); // Page4TalentLedger.h:158
        in.isSpecFrozen = (in.activeSpec < PAGE4_MAX_SPEC_SLOTS)
            ? sPage4TalentLedger->IsSpecFrozen(guidLow, in.activeSpec) // Page4TalentLedger.h:123
            : true;

        std::unordered_map<uint16, uint8> const* activeSpecRanks = nullptr;
        if (ledger && in.activeSpec < PAGE4_MAX_SPEC_SLOTS)
            activeSpecRanks = &ledger->specs[in.activeSpec];

        // Populates classId/activeSpec/specsCount/cap/oldUsed/page4Used/freePoints/
        // isPreviewOnly/isUnlocked/isOverCapLocked and nodes[] (nodeId/currentRank/maxRank/unlocked).
        return BuildPage4SnapshotFromInput(in, activeSpecRanks);
    }

    Page4LearnError HandleLuaLearnRequest(Player* player, uint8 requestedSpec, uint16 nodeId)
    {
        // Authoritative fail-closed entry guards before forwarding to the single ledger path.
        // No second ledger logic and no re-translation of errors returned by LearnNode().
        if (!sPage4TalentLedger->IsEnabled())
            return Page4LearnError::MODULE_DISABLED;

        if (!player)
            return Page4LearnError::INVALID_PLAYER;

        if (Page4TalentLedgerMgr::IsRandomBotPlayer(player))
            return Page4LearnError::RANDOM_BOT_DENIED;

        if (Page4TalentLedgerMgr::IsHeadlessSession(player))
            return Page4LearnError::HEADLESS_WRITE_DENIED;

        if (!IsSupportedPage4Class(player->getClass()))
            return Page4LearnError::WRONG_CLASS;

        // Pass through verbatim from Page4TalentLedgerMgr::LearnNode / ValidateLearnNode:
        //   UNKNOWN_NODE, WRONG_CLASS (cross-class nodeId), LEVEL_LOCKED, LEVEL_LOCKED_PREVIEW,
        //   INACTIVE_SPEC_DENIED, SPEC_FROZEN, COOLDOWN_ACTIVE, OVER_CAP_LOCKED, NO_FREE_POINTS,
        //   PAGE4_CAP_REACHED, NODE_MAX_RANK, TIER_THRESHOLD_NOT_MET, PREREQ_NOT_MET,
        //   EXCLUSIVE_CONFLICT, DB_COMMIT_FAILED, OK.
        return sPage4TalentLedger->LearnNode(player, requestedSpec, nodeId);
    }

#ifdef MOD_ALE_FOUND
} // close Page4Talents briefly for mod-ale header include

#include "ALETemplate.h"
#include "LuaEngine.h"

namespace Page4Talents
{
    int LuaBuildPage4Snapshot(lua_State* L)
    {
        // Verified against mod-ale/src/LuaEngine/LuaEngine.h:357 (ALE::CHECKOBJ<Player>).
        Player* player = ALE::CHECKOBJ<Player>(L, 1, false);
        if (!player)
        {
            ALE::Push(L); // nil
            return 1;
        }

        Page4UiSnapshot const snap = BuildPage4Snapshot(player);

        lua_newtable(L);
        int const snapTbl = lua_gettop(L);

        lua_pushinteger(L, static_cast<lua_Integer>(snap.classId));
        lua_setfield(L, snapTbl, "classId");
        lua_pushinteger(L, static_cast<lua_Integer>(snap.activeSpec));
        lua_setfield(L, snapTbl, "activeSpec");
        lua_pushinteger(L, static_cast<lua_Integer>(snap.specsCount));
        lua_setfield(L, snapTbl, "specsCount");
        lua_pushinteger(L, static_cast<lua_Integer>(snap.cap));
        lua_setfield(L, snapTbl, "cap");
        lua_pushinteger(L, static_cast<lua_Integer>(snap.oldUsed));
        lua_setfield(L, snapTbl, "oldUsed");
        lua_pushinteger(L, static_cast<lua_Integer>(snap.page4Used));
        lua_setfield(L, snapTbl, "page4Used");
        lua_pushinteger(L, static_cast<lua_Integer>(snap.freePoints));
        lua_setfield(L, snapTbl, "freePoints");
        lua_pushboolean(L, snap.isPreviewOnly ? 1 : 0);
        lua_setfield(L, snapTbl, "isPreviewOnly");
        lua_pushboolean(L, snap.isUnlocked ? 1 : 0);
        lua_setfield(L, snapTbl, "isUnlocked");
        lua_pushboolean(L, snap.isOverCapLocked ? 1 : 0);
        lua_setfield(L, snapTbl, "isOverCapLocked");

        lua_newtable(L);
        int const nodesTbl = lua_gettop(L);
        int idx = 0;
        for (Page4NodeStateView const& nv : snap.nodes)
        {
            lua_newtable(L);
            int const nvTbl = lua_gettop(L);
            lua_pushinteger(L, static_cast<lua_Integer>(nv.nodeId));
            lua_setfield(L, nvTbl, "nodeId");
            lua_pushinteger(L, static_cast<lua_Integer>(nv.currentRank));
            lua_setfield(L, nvTbl, "currentRank");
            lua_pushinteger(L, static_cast<lua_Integer>(nv.maxRank));
            lua_setfield(L, nvTbl, "maxRank");
            lua_pushboolean(L, nv.unlocked ? 1 : 0);
            lua_setfield(L, nvTbl, "unlocked");
            lua_rawseti(L, nodesTbl, ++idx);
        }
        lua_setfield(L, snapTbl, "nodes");
        return 1;
    }

    int LuaHandleLuaLearnRequest(lua_State* L)
    {
        // Verified against mod-ale/src/LuaEngine/LuaEngine.cpp:1143,1151 (CHECKVAL<unsigned char/short>).
        Player* player = ALE::CHECKOBJ<Player>(L, 1, false);
        uint8 const requestedSpec = ALE::CHECKVAL<unsigned char>(L, 2);
        uint16 const nodeId = ALE::CHECKVAL<unsigned short>(L, 3);
        Page4LearnError const err = HandleLuaLearnRequest(player, requestedSpec, nodeId);
        ALE::Push(L, ToString(err));
        return 1;
    }
#endif // MOD_ALE_FOUND
}
