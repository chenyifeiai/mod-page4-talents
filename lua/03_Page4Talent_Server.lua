-- Soulcore Phase 2 Page 4 Talents — Server-Side AIO Handler — 03_Page4Talent_Server.lua
-- Pure server-side script (DO NOT call AIO.AddAddon() here!).
--
-- Placement rationale (same dir as 01/02 -> bin/lua_scripts/page4_talents/):
--   1. mod-ale ALE::GetScripts (LuaEngine.cpp:617-665) recursively loads ALE.ScriptPath
--      (default "lua_scripts", mod_ale.conf.dist:63).
--   2. LuaEngine.cpp:378-390,688-692 executes all .ext extensions (incl. AIO) first, then
--      all .lua scripts sorted lexicographically by filepath (ScriptPathComparator :667-670),
--      guaranteeing deterministic 01 -> 02 -> 03 load order after AIO is initialized.
--   3. mod-guild-levels uses lua/extensions/guild_levels/guild_levels.ext because it pushes
--      snapshots via C++ LANG_ADDON whispers (GuildLevelsAddonComm.h:3,.cpp:74,119) with no
--      AIO addon .lua pair; Soulcore's own AIO scripts (soulcore-work/lua_scripts/Awakening/
--      Awakening_Server.lua + Awakening_Client.lua) co-locate files under lua_scripts/<feature>/.
--
-- AIO convention reference:
--   soulcore-work/lua_scripts/Awakening/Awakening_Server.lua:4-6,214,227
--
-- mod-ale C++->Lua binding (#1158 landed, 6-point closeout per STEP1-README §15.5):
--   Bound to global functions registered inside GlobalMethods[] (modules/mod-ale/src/LuaEngine/
--   LuaFunctions.cpp:60-66) and loaded by ALEGlobal::SetMethods(E, GlobalMethods)
--   (LuaFunctions.cpp:2205-2207) on every ALE::OpenLua() (LuaEngine.cpp:271, incl. .reload ale):
--     BuildPage4Snapshot(player) -> snapshot table | nil
--     HandleLuaLearnRequest(player, requestedSpec, nodeId) -> Page4LearnError string
--   Companion staging patches:
--     step1/core/page4-core.patch     (modules/CMakeLists.txt: -DMOD_PAGE4_TALENTS, MOD_ALE_FOUND=1)
--     step1/core/mod-ale-page4.patch  (separate mod-ale repo: LuaFunctions.cpp GlobalMethods[] entries)
--   Runtime fail-closed guard remains active if either patch has not been applied at build time.
--
-- Authority rule:
--   - Thin Lua type/range guard ONLY; authoritative validation & DB persistence live in C++.
--   - Client-supplied class/points/unlock state are never accepted or trusted.
--   - Only the 20 existing Page4LearnError codes are allowed (no new codes invented).

local AIO = AIO
if not AIO and type(require) == "function" then
    local ok, mod = pcall(require, "AIO")
    if ok then
        AIO = mod
    end
end

if not AIO or type(AIO.AddHandlers) ~= "function" or type(AIO.Handle) ~= "function" then
    print("[mod-page4-talents] AIO global unavailable; 03_Page4Talent_Server.lua inactive.")
    return
end

local AIO_NAMESPACE = "SoulcorePage4"
local MSG_REQUEST_SYNC = "RequestSync"
local MSG_LEARN_NODE = "LearnNode"
local MSG_SYNC = "Sync"
local MSG_LEARN_RESULT = "LearnResult"

-- Strictly mirrored from Page4TalentDefs.h::Page4LearnError (20/20, no invented codes)
local VALID_ERROR_CODES = {
    OK                     = true,
    MODULE_DISABLED        = true,
    INVALID_PLAYER         = true,
    RANDOM_BOT_DENIED      = true,
    HEADLESS_WRITE_DENIED  = true,
    UNKNOWN_NODE           = true,
    WRONG_CLASS            = true,
    LEVEL_LOCKED           = true,
    LEVEL_LOCKED_PREVIEW   = true,
    INACTIVE_SPEC_DENIED   = true,
    SPEC_FROZEN            = true,
    COOLDOWN_ACTIVE        = true,
    OVER_CAP_LOCKED        = true,
    NO_FREE_POINTS         = true,
    PAGE4_CAP_REACHED      = true,
    NODE_MAX_RANK          = true,
    TIER_THRESHOLD_NOT_MET = true,
    PREREQ_NOT_MET         = true,
    EXCLUSIVE_CONFLICT     = true,
    DB_COMMIT_FAILED       = true,
}

local ROOT_NODE_BY_CLASS = {
    [1] = 101, [2] = 201, [3] = 301, [4] = 401, [5] = 501,
    [6] = 601, [7] = 701, [8] = 801, [9] = 901, [11] = 1101,
}

local warnedUnbound = false

local function hasAleBindings()
    if type(_G.BuildPage4Snapshot) == "function"
        and type(_G.HandleLuaLearnRequest) == "function"
    then
        return true
    end
    if not warnedUnbound then
        warnedUnbound = true
        print("[mod-page4-talents] ALE global bindings BuildPage4Snapshot/HandleLuaLearnRequest unavailable; failing closed (MODULE_DISABLED).")
    end
    return false
end

-- Mirror Page4TalentLuaBridge.h::Page4UiSnapshot verbatim (11 top-level + 4 node fields)
local function normalizeSnapshot(raw)
    if type(raw) ~= "table" then
        return nil
    end

    local outNodes = {}
    if type(raw.nodes) == "table" then
        for i = 1, #raw.nodes do
            local nv = raw.nodes[i]
            if type(nv) == "table" then
                outNodes[#outNodes + 1] = {
                    nodeId = nv.nodeId or 0,
                    currentRank = nv.currentRank or 0,
                    maxRank = nv.maxRank or 0,
                    unlocked = (nv.unlocked == true),
                }
            end
        end
    end

    return {
        classId = raw.classId or 0,
        activeSpec = raw.activeSpec or 0,
        specsCount = raw.specsCount or 1,
        cap = raw.cap or 0,
        oldUsed = raw.oldUsed or 0,
        page4Used = raw.page4Used or 0,
        freePoints = raw.freePoints or 0,
        isPreviewOnly = (raw.isPreviewOnly == true),
        isUnlocked = (raw.isUnlocked == true),
        isOverCapLocked = (raw.isOverCapLocked == true),
        nodes = outNodes,
    }
end

-- Thin Lua type/range guard (real validation happens in C++)
local function isValidSpecArg(v)
    return type(v) == "number" and v == v and v >= 0 and v <= 1 and math.floor(v) == v
end

local function isValidNodeIdArg(v)
    return type(v) == "number" and v == v and v >= 1 and v <= 65535 and math.floor(v) == v
end

local function safeBuildSnapshot(player)
    local raw = _G.BuildPage4Snapshot(player)
    return normalizeSnapshot(raw)
end

_G.SoulcorePage4Handlers = _G.SoulcorePage4Handlers or {}
local Handlers = AIO.AddHandlers(AIO_NAMESPACE, _G.SoulcorePage4Handlers)

-- Client -> Server: RequestSync(openUI: bool)
-- Server -> Client: Sync(state: Page4UiSnapshot table, openUI: bool)
function Handlers.RequestSync(player, openUI)
    if not player then
        return
    end
    local openFlag = (openUI == true)
    if not hasAleBindings() then
        -- Fail closed: do NOT fabricate a snapshot when ALE global bindings are unavailable.
        if openFlag then
            AIO.Handle(player, AIO_NAMESPACE, MSG_LEARN_RESULT, "MODULE_DISABLED", nil)
        end
        return
    end

    local snap = safeBuildSnapshot(player)
    if not snap then
        return
    end
    AIO.Handle(player, AIO_NAMESPACE, MSG_SYNC, snap, openFlag)
end

-- Client -> Server: LearnNode(activeSpec: uint8, nodeId: uint16)
-- Server -> Client: LearnResult(errCode: string, state: Page4UiSnapshot table | nil)
function Handlers.LearnNode(player, requestedSpec, nodeId)
    if not player then
        return
    end
    if not hasAleBindings() then
        AIO.Handle(player, AIO_NAMESPACE, MSG_LEARN_RESULT, "MODULE_DISABLED", nil)
        return
    end

    -- Thin Lua defense using existing 20 error codes only (no duplicate error invention).
    if not isValidSpecArg(requestedSpec) then
        AIO.Handle(player, AIO_NAMESPACE, MSG_LEARN_RESULT, "INACTIVE_SPEC_DENIED", safeBuildSnapshot(player))
        return
    end
    if not isValidNodeIdArg(nodeId) then
        AIO.Handle(player, AIO_NAMESPACE, MSG_LEARN_RESULT, "UNKNOWN_NODE", safeBuildSnapshot(player))
        return
    end

    local errCode = _G.HandleLuaLearnRequest(player, requestedSpec, nodeId)
    if type(errCode) ~= "string" or not VALID_ERROR_CODES[errCode] then
        errCode = "INVALID_PLAYER"
    end

    if errCode == "OK" then
        local cls = (type(player.GetClass) == "function") and player:GetClass() or nil
        local rootNodeId = cls and ROOT_NODE_BY_CLASS[cls] or nil
        if rootNodeId and nodeId == rootNodeId and type(_G.SoulcoreFusion_CancelTrialOnFormal) == "function" then
            pcall(_G.SoulcoreFusion_CancelTrialOnFormal, player)
        end
        if type(_G.SoulcoreSpec_InvalidatePage4Cache) == "function" then
            pcall(_G.SoulcoreSpec_InvalidatePage4Cache, player)
        end
    end
    local snap = safeBuildSnapshot(player)
    AIO.Handle(player, AIO_NAMESPACE, MSG_LEARN_RESULT, errCode, snap)
end

-- Keep references clear for static contract checks (incoming handler names match contract)
Handlers._CONTRACT_IN = { MSG_REQUEST_SYNC, MSG_LEARN_NODE }

print("[mod-page4-talents] 03_Page4Talent_Server.lua loaded (bound to ALE global BuildPage4Snapshot/HandleLuaLearnRequest; runtime fail-closed if patch not applied).")

-- ============================================================================
-- Native Addon-Proof Entrypoints: Spellbook 4th-Spec Tab + Class Trainer Cast
-- ============================================================================
local TRAINER_OPEN_SPELL = 90508
local SPEC_TRAINER_OPEN_SPELL = 90509
local TOGGLE_SPELL_BY_CLASS = {
    [1] = 90511, [2] = 90512, [3] = 90513, [4] = 90514, [5] = 90515,
    [6] = 90516, [7] = 90517, [8] = 90518, [9] = 90519, [11] = 90520,
}
local SPEC_SPELL_BY_CLASS = {
    [1] = 90521, [2] = 90522, [3] = 90523, [4] = 90524, [5] = 90525,
    [6] = 90526, [7] = 90527, [8] = 90528, [9] = 90529, [11] = 90530,
}
local TOGGLE_SPELL_SET = { [TRAINER_OPEN_SPELL] = true }
for _, sid in pairs(TOGGLE_SPELL_BY_CLASS) do TOGGLE_SPELL_SET[sid] = true end

local function isHumanRealPlayer(player)
    if not player then return false end
    local ok, bot = pcall(function() return player.IsBot and player:IsBot() end)
    if ok and bot then return false end
    local ok2, nm = pcall(function() return player.GetAccountName and player:GetAccountName() end)
    if ok2 and type(nm) == "string" and nm:upper():sub(1, 6) == "RNDBOT" then return false end
    return true
end

local function ensureNativeEntrySpells(player)
    if not isHumanRealPlayer(player) then return end
    if (player:GetLevel() or 0) < 10 then return end
    local cls = player:GetClass()
    local s1 = TOGGLE_SPELL_BY_CLASS[cls]
    local s2 = SPEC_SPELL_BY_CLASS[cls]
    if s1 and not player:HasSpell(s1) then
        player:LearnSpell(s1)
    end
    if s2 and not player:HasSpell(s2) then
        player:LearnSpell(s2)
    end
end

if type(RegisterPlayerEvent) == "function" then
    RegisterPlayerEvent(3, function(_, player)
        pcall(ensureNativeEntrySpells, player)
    end)
    RegisterPlayerEvent(13, function(_, player)
        pcall(ensureNativeEntrySpells, player)
    end)
    RegisterPlayerEvent(5, function(_, player, spell)
        if not player or not spell or not isHumanRealPlayer(player) then return end
        local sid = spell:GetEntry()
        if not TOGGLE_SPELL_SET[sid] then return end
        if not hasAleBindings() then return end
        local ok, raw = pcall(_G.BuildPage4Snapshot, player)
        if ok and raw then
            local snap = normalizeSnapshot(raw)
            if snap then
                AIO.Handle(player, AIO_NAMESPACE, MSG_SYNC, snap, true, true)
            end
        end
    end)
end

if type(GetPlayersInWorld) == "function" then
    local online = GetPlayersInWorld()
    if type(online) == "table" then
        for _, p in ipairs(online) do
            pcall(ensureNativeEntrySpells, p)
        end
    end
end
