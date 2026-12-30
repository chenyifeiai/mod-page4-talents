-- ============================================================================
-- Soulcore Phase 2 Page 4 Talents — Seamless Native WotLK PlayerTalentFrame UI
-- 02_Page4Talent_Client.lua
--
-- Pure client UI via AIO:
--   - Integrates directly into native Blizzard PlayerTalentFrame as bottom tab
--     PlayerTalentFrameTab5 (visually positioned between Tab 3 and Tab 4 Glyphs:
--     e.g. [奥术] [火焰] [冰霜] [时光] [雕文]).
--   - Removes external floating window & top header red button completely.
--   - Uses authentic 3.3.5a TalentButtonTemplate, 4-quadrant UI-TalentFrame
--     background paintings, UI-TalentBranches & UI-TalentArrows 63px grid,
--     native PlayerTalentFramePointsBar, and Dual-Spec tab synchronization.
--   - Authoritative C++ Page4UiSnapshot only; NEVER modifies talent points locally.
-- ============================================================================

local AIO = AIO or require("AIO")
if AIO.AddAddon() then return end

-- Tier-1 Keystone two-step confirmation dialog (registered at addon load so BOTH native
-- PlayerTalentFrame and DragonUI StandaloneFrame always show it before switching forms)
if StaticPopupDialogs and not StaticPopupDialogs["SOULCORE_PAGE4_CONFIRM_KEYSTONE"] then
    StaticPopupDialogs["SOULCORE_PAGE4_CONFIRM_KEYSTONE"] = {
        text = "确定学习第 4 页首格核心天赋 |cffffd700【%s · %s】|r 吗？\n\n学习后将立即激活该职业的第 4 系进阶形态与定位约束。\n|cff90ee90（若需回退或改换流派，随时可在职业训练师处洗天赋返还全部点数）|r",
        button1 = "确定切换",
        button2 = "再想想",
        OnAccept = function(self, data)
            local payload = data or self.data
            if payload and payload.nodeId then
                AIO.Handle("SoulcorePage4", "LearnNode", payload.spec or 0, payload.nodeId)
            end
        end,
        timeout = 0,
        whileDead = true,
        hideOnEscape = true,
        preferredIndex = 3,
    }
end

local PAGE4_TAB_ID = 5
local NUM_COLS = 4
local NUM_TIERS = 4
local MAX_BRANCH_TEX = 24
local MAX_ARROW_TEX = 16
local GRID_PITCH = 63
local BASE_OFFSET_X = 35
local BASE_OFFSET_Y = 20
local BTN_SIZE = 32

local CLASS_EN_TO_ID = {
    WARRIOR     = 1,
    PALADIN     = 2,
    HUNTER      = 3,
    ROGUE       = 4,
    PRIEST      = 5,
    DEATHKNIGHT = 6,
    SHAMAN      = 7,
    MAGE        = 8,
    WARLOCK     = 9,
    DRUID       = 11,
}

local NativeTab = nil
local Canvas = nil
local ArrowLayer = nil
local EmptyNoticeFrame = nil
local EmptyNoticeTitle = nil
local EmptyNoticeSub = nil
local HintBanner = nil
local NodeButtons = {}
local BranchTextures = {}
local ArrowTextures = {}
local BranchArray = {}

local LastState = nil
local PendingOpenTab = false
local LastReqAt = nil
local HooksInstalled = false

for r = 1, NUM_TIERS do
    BranchArray[r] = {}
    for c = 1, NUM_COLS do
        BranchArray[r][c] = { id = nil, up = 0, down = 0, left = 0, right = 0, topArrow = 0, leftArrow = 0, rightArrow = 0 }
    end
end

local function getCfg()
    return _G.SoulcorePage4Config
end

local function getPlayerClassId()
    if LastState and LastState.classId and LastState.classId > 0 then
        return LastState.classId
    end
    if type(UnitClass) == "function" then
        local _, clsFile = UnitClass("player")
        if clsFile and CLASS_EN_TO_ID[clsFile] then
            return CLASS_EN_TO_ID[clsFile]
        end
    end
    return 0
end

local function getClassMeta()
    local C = getCfg()
    if C and C.CLASS_META then
        return C.CLASS_META[getPlayerClassId()]
    end
    return nil
end

local function getActiveTree()
    local C = getCfg()
    if not C or not C.TREES then return nil end
    return C.TREES[getPlayerClassId()]
end

local function isPage4TabSelected()
    return PlayerTalentFrame
        and (not PlayerTalentFrame.pet)
        and PanelTemplates_GetSelectedTab(PlayerTalentFrame) == PAGE4_TAB_ID
end

local function isViewingActiveTalentGroup()
    if not PlayerTalentFrame then return true end
    if PlayerTalentFrame.inspect then return false end
    local activeGrp = (type(GetActiveTalentGroup) == "function") and GetActiveTalentGroup(false, false) or 1
    return (PlayerTalentFrame.talentGroup or 1) == activeGrp
end

local function requestSync(selectTabFlag, force)
    local now = (type(GetTime) == "function") and GetTime() or 0
    if selectTabFlag then
        PendingOpenTab = true
    end
    if not force and LastReqAt ~= nil and now >= LastReqAt and (now - LastReqAt) < 1.2 then
        return
    end
    LastReqAt = now
    AIO.Handle("SoulcorePage4", "RequestSync", selectTabFlag and true or false)
end

-- ============================================================================
-- Blizzard 3.3.5a Exact Branch & Arrow Grid Engine (Mirrors TalentFrameBase.lua)
-- ============================================================================
local function resetBranchArray()
    for r = 1, NUM_TIERS do
        for c = 1, NUM_COLS do
            local cell = BranchArray[r][c]
            cell.id = nil
            cell.up = 0
            cell.down = 0
            cell.left = 0
            cell.right = 0
            cell.topArrow = 0
            cell.leftArrow = 0
            cell.rightArrow = 0
        end
    end
end

local function enqueueBranchLine(btnTier, btnCol, preTier, preCol, met)
    local state = met and 1 or -1
    if btnCol == preCol then
        for i = preTier, btnTier - 1 do
            BranchArray[i][btnCol].down = state
            if (i + 1) <= (btnTier - 1) then
                BranchArray[i + 1][btnCol].up = state
            end
        end
        BranchArray[btnTier][btnCol].topArrow = state
        return
    end

    if btnTier == preTier then
        local left = math.min(btnCol, preCol)
        local right = math.max(btnCol, preCol)
        for i = left, right - 1 do
            BranchArray[preTier][i].right = state
            BranchArray[preTier][i + 1].left = state
        end
        if btnCol < preCol then
            BranchArray[btnTier][btnCol].rightArrow = state
        else
            BranchArray[btnTier][btnCol].leftArrow = state
        end
        return
    end

    -- Diagonal prerequisite: horizontal from (preTier, preCol) to (preTier, btnCol), then straight down
    local left = math.min(btnCol, preCol)
    local right = math.max(btnCol, preCol)
    local blocked = false
    for c = left, right do
        if c ~= preCol and BranchArray[preTier][c].id then
            blocked = true
            break
        end
    end

    if not blocked then
        BranchArray[preTier][btnCol].down = state
        BranchArray[btnTier][btnCol].up = state
        for i = preTier, btnTier - 1 do
            BranchArray[i][btnCol].down = state
            if (i + 1) <= (btnTier - 1) then
                BranchArray[i + 1][btnCol].up = state
            end
        end
        for c = left, right - 1 do
            BranchArray[preTier][c].right = state
            BranchArray[preTier][c + 1].left = state
        end
        BranchArray[btnTier][btnCol].topArrow = state
    else
        for i = preTier, btnTier - 1 do
            BranchArray[i][preCol].down = state
            BranchArray[i + 1][preCol].up = state
        end
        for c = left, right - 1 do
            BranchArray[btnTier][c].right = state
            BranchArray[btnTier][c + 1].left = state
        end
        if btnCol < preCol then
            BranchArray[btnTier][btnCol].rightArrow = state
        else
            BranchArray[btnTier][btnCol].leftArrow = state
        end
    end
end

local function renderBranchesAndArrows()
    local bCoords = _G.TALENT_BRANCH_TEXTURECOORDS
    local aCoords = _G.TALENT_ARROW_TEXTURECOORDS
    if not bCoords or not aCoords then return end

    local bIdx = 0
    local aIdx = 0

    local function placeBranch(coords, xOff, yOff)
        if not coords then return end
        bIdx = bIdx + 1
        local tex = BranchTextures[bIdx]
        if not tex then return end
        tex:SetTexCoord(coords[1], coords[2], coords[3], coords[4])
        tex:ClearAllPoints()
        tex:SetPoint("TOPLEFT", Canvas, "TOPLEFT", xOff, yOff)
        tex:Show()
    end

    local function placeArrow(coords, xOff, yOff)
        if not coords then return end
        aIdx = aIdx + 1
        local tex = ArrowTextures[aIdx]
        if not tex then return end
        tex:SetTexCoord(coords[1], coords[2], coords[3], coords[4])
        tex:ClearAllPoints()
        tex:SetPoint("TOPLEFT", ArrowLayer, "TOPLEFT", xOff, yOff)
        tex:Show()
    end

    local ignoreUp = nil
    for r = 1, NUM_TIERS do
        for c = 1, NUM_COLS do
            local node = BranchArray[r][c]
            local xOff = ((c - 1) * GRID_PITCH) + BASE_OFFSET_X + 2
            local yOff = -((r - 1) * GRID_PITCH) - BASE_OFFSET_Y - 2

            if node.id then
                if node.up ~= 0 then
                    if not ignoreUp then
                        placeBranch(bCoords.up[node.up], xOff, yOff + BTN_SIZE)
                    else
                        ignoreUp = nil
                    end
                end
                if node.down ~= 0 then
                    placeBranch(bCoords.down[node.down], xOff, yOff - BTN_SIZE + 1)
                end
                if node.left ~= 0 then
                    placeBranch(bCoords.left[node.left], xOff - BTN_SIZE, yOff)
                end
                if node.right ~= 0 then
                    local nextCell = (c < NUM_COLS) and BranchArray[r][c + 1] or nil
                    if nextCell and nextCell.left ~= 0 and nextCell.down < 0 then
                        placeBranch(bCoords.right[nextCell.down], xOff + BTN_SIZE, yOff)
                    else
                        placeBranch(bCoords.right[node.right], xOff + BTN_SIZE + 1, yOff)
                    end
                end
                if node.rightArrow ~= 0 then
                    placeArrow(aCoords.right[node.rightArrow], xOff + BTN_SIZE * 0.5 + 5, yOff)
                end
                if node.leftArrow ~= 0 then
                    placeArrow(aCoords.left[node.leftArrow], xOff - BTN_SIZE * 0.5 - 5, yOff)
                end
                if node.topArrow ~= 0 then
                    placeArrow(aCoords.top[node.topArrow], xOff, yOff + BTN_SIZE * 0.5 + 5)
                end
            else
                if node.up ~= 0 and node.left ~= 0 and node.right ~= 0 then
                    placeBranch(bCoords.tup[node.up], xOff, yOff)
                elseif node.down ~= 0 and node.left ~= 0 and node.right ~= 0 then
                    placeBranch(bCoords.tdown[node.down], xOff, yOff)
                elseif node.left ~= 0 and node.down ~= 0 then
                    placeBranch(bCoords.topright[node.left], xOff, yOff)
                    placeBranch(bCoords.down[node.down], xOff, yOff - 32)
                elseif node.left ~= 0 and node.up ~= 0 then
                    placeBranch(bCoords.bottomright[node.left], xOff, yOff)
                elseif node.left ~= 0 and node.right ~= 0 then
                    placeBranch(bCoords.right[node.right], xOff + BTN_SIZE, yOff)
                    placeBranch(bCoords.left[node.left], xOff + 1, yOff)
                elseif node.right ~= 0 and node.down ~= 0 then
                    placeBranch(bCoords.topleft[node.right], xOff, yOff)
                    placeBranch(bCoords.down[node.down], xOff, yOff - 32)
                elseif node.right ~= 0 and node.up ~= 0 then
                    placeBranch(bCoords.bottomleft[node.right], xOff, yOff)
                elseif node.up ~= 0 and node.down ~= 0 then
                    placeBranch(bCoords.up[node.up], xOff, yOff)
                    placeBranch(bCoords.down[node.down], xOff, yOff - 32)
                    ignoreUp = true
                end
            end
        end
    end

    for i = bIdx + 1, MAX_BRANCH_TEX do
        if BranchTextures[i] then BranchTextures[i]:Hide() end
    end
    for i = aIdx + 1, MAX_ARROW_TEX do
        if ArrowTextures[i] then ArrowTextures[i]:Hide() end
    end
end

-- ============================================================================
-- Native Canvas Construction Inside PlayerTalentFrameScrollFrame
-- ============================================================================

-- Real-time WoW-style dynamic number annotations (reads live AP / SP / MaxHP / Level)
local function getLivePlayerStats()
    local lv = (UnitLevel and UnitLevel("player")) or 1
    local ap = 0
    if UnitAttackPower then
        local okA, b, p, n = pcall(UnitAttackPower, "player")
        if okA then ap = math.max(0, math.floor((b or 0) + (p or 0) + (n or 0))) end
    end
    local sp = 0
    if GetSpellBonusHealing then
        local okH, h = pcall(GetSpellBonusHealing)
        if okH and (h or 0) > sp then sp = h end
    end
    if GetSpellBonusDamage then
        for sch = 2, 7 do
            local okD, d = pcall(GetSpellBonusDamage, sch)
            if okD and (d or 0) > sp then sp = d end
        end
    end
    sp = math.max(0, math.floor(sp))
    local hp = 0
    if UnitHealthMax then
        local okHp, v = pcall(UnitHealthMax, "player")
        if okHp and v then hp = math.max(0, math.floor(v)) end
    end
    return lv, ap, sp, hp
end

local function formatLiveTalentText(text)
    if type(text) ~= "string" or text == "" then return text end
    local ok, res = pcall(function()
        local lv, ap, sp, hp = getLivePlayerStats()
        local out = text
        if sp > 0 then
            out = out:gsub("法术强度(%d+%.?%d*)%%", function(pct)
                local val = math.floor(sp * (tonumber(pct) or 0) / 100 + 0.5)
                return string.format("法术强度%s%%（约%d点）", pct, val)
            end)
            out = out:gsub("(%d+%.?%d*)%%法术强度", function(pct)
                local val = math.floor(sp * (tonumber(pct) or 0) / 100 + 0.5)
                return string.format("%s%%法术强度（约%d点）", pct, val)
            end)
        end
        if ap > 0 then
            out = out:gsub("攻击强度(%d+%.?%d*)%%", function(pct)
                local val = math.floor(ap * (tonumber(pct) or 0) / 100 + 0.5)
                return string.format("攻击强度%s%%（约%d点）", pct, val)
            end)
            out = out:gsub("(%d+%.?%d*)%%攻击强度", function(pct)
                local val = math.floor(ap * (tonumber(pct) or 0) / 100 + 0.5)
                return string.format("%s%%攻击强度（约%d点）", pct, val)
            end)
        end
        if hp > 0 then
            out = out:gsub("最大生命值的(%d+%.?%d*)%%", function(pct)
                local val = math.floor(hp * (tonumber(pct) or 0) / 100 + 0.5)
                return string.format("最大生命值的%s%%（约%d点）", pct, val)
            end)
            out = out:gsub("最大生命值(%d+%.?%d*)%%", function(pct)
                local val = math.floor(hp * (tonumber(pct) or 0) / 100 + 0.5)
                return string.format("最大生命值%s%%（约%d点）", pct, val)
            end)
        end
        return out
    end)
    return (ok and res) or text
end

-- Hook action-bar spell tooltips for Page-4 active spells to show live scaling estimates
local LIVE_SPELL_ESTIMATES = {
    ["时间缝合"] = function(lv, ap, sp) return string.format("当前实时治疗预估：约 %d 点生命值", math.floor(1400 + sp * 0.55 + 0.5)) end,
    ["侧翼打击"] = function(lv, ap, sp) return string.format("当前实时协同加成：约 %d 点物理伤害", math.floor(ap * 0.50 + 0.5)) end,
    ["荒野旋斩"] = function(lv, ap, sp) return string.format("当前实时范围打击基准：约 %d 点（含当前攻强）", math.floor(310 + ap * 0.42 + 0.5)) end,
    ["白骨箭"]   = function(lv, ap, sp) return string.format("当前实时法术伤害预估：约 %d 点", math.floor(520 + sp * 0.72 + 0.5)) end,
    ["圣光裁决箭"] = function(lv, ap, sp) return string.format("当前实时神圣伤害预估：约 %d 点", math.floor(420 + sp * 0.65 + 0.5)) end,
}
if GameTooltip and GameTooltip.HookScript then
    pcall(function()
        GameTooltip:HookScript("OnTooltipSetSpell", function(tt)
            local ok, name = pcall(tt.GetSpell, tt)
            if ok and name and LIVE_SPELL_ESTIMATES[name] then
                local lv, ap, sp = getLivePlayerStats()
                local msg = LIVE_SPELL_ESTIMATES[name](lv, ap, sp)
                tt:AddLine(msg, 0.4, 1.0, 0.5, true)
                tt:Show()
            end
        end)
    end)
end

local function showNodeTooltip(btn)
    local nd = btn.nodeDef
    if not nd then return end
    local C = getCfg()
    local tree = getActiveTree()
    local meta = getClassMeta()
    local treeTitle = (tree and tree.title) or (meta and meta.title) or "进阶"
    local rk = btn.curRank or 0
    local maxRk = nd.maxRank or 1
    local s = LastState

    GameTooltip:SetOwner(btn, "ANCHOR_RIGHT")
    GameTooltip:ClearLines()

    -- 1. Official Blizzard Talent Header: White Name + White "等级 X/Y"
    GameTooltip:AddLine(nd.name, 1.0, 1.0, 1.0)
    local rankFmt = _G.TOOLTIP_TALENT_RANK or "等级 %d/%d"
    GameTooltip:AddLine(string.format(rankFmt, rk, maxRk), 1.0, 1.0, 1.0)

    -- 2. Active Spell Header Lines (Cast time / Cost / Range / Cooldown), identical to WotLK active talents
    if nd.spellMeta then
        if nd.spellMeta.left and nd.spellMeta.right then
            GameTooltip:AddDoubleLine(nd.spellMeta.left, nd.spellMeta.right, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0)
        elseif nd.spellMeta.left then
            GameTooltip:AddLine(nd.spellMeta.left, 1.0, 1.0, 1.0)
        end
        if nd.spellMeta.line2Left and nd.spellMeta.line2Right then
            GameTooltip:AddDoubleLine(nd.spellMeta.line2Left, nd.spellMeta.line2Right, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0)
        elseif nd.spellMeta.line2Right then
            GameTooltip:AddDoubleLine(" ", nd.spellMeta.line2Right, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0)
        elseif nd.spellMeta.line2Left then
            GameTooltip:AddLine(nd.spellMeta.line2Left, 1.0, 1.0, 1.0)
        end
    end

    -- 3. Unmet Requirements ONLY when unmet (official Blizzard red 1.0, 0.1, 0.1; zero clutter when met!)
    local isActiveGrp = isViewingActiveTalentGroup()
    local page4Used = (s and isActiveGrp and s.page4Used) or 0
    local reqPts = (C and C.TIER_REQ and C.TIER_REQ[nd.tier]) or 0

    if isActiveGrp then
        if s and (not s.isUnlocked or s.isPreviewOnly) then
            local clsId = getPlayerClassId()
            local reqLv = (C and C.GetUnlockLevel and C.GetUnlockLevel(clsId)) or ((clsId == 6) and ((C and C.DK_UNLOCK_LEVEL) or 55) or ((C and C.UNLOCK_LEVEL) or 30))
            GameTooltip:AddLine(string.format("需要等级 %d", reqLv), 1.0, 0.1, 0.1)
        end
        if page4Used < reqPts then
            local reqFmt = _G.TOOLTIP_TALENT_TIER_POINTS or "需要%d点%s系天赋"
            local ok, line = pcall(string.format, reqFmt, reqPts, treeTitle)
            GameTooltip:AddLine(ok and line or string.format("需要%d点%s天赋", reqPts, treeTitle), 1.0, 0.1, 0.1)
        end
        if nd.prereq and nd.prereq > 0 and not btn.prereqMet then
            GameTooltip:AddLine(string.format("需要1点%s", btn.prereqName or "前置天赋"), 1.0, 0.1, 0.1)
        end
        if nd.excl and nd.excl > 0 and btn.exclLocked then
            GameTooltip:AddLine(string.format("无法与%s同时学习", btn.exclName or "同层另一终极天赋"), 1.0, 0.1, 0.1)
        end
        if rk < maxRk and C and page4Used >= (C.MAX_POINTS or 20) then
            GameTooltip:AddLine(string.format("本系最多投入%d点天赋", C.MAX_POINTS or 20), 1.0, 0.1, 0.1)
        end
    end

    -- 4. Official Blizzard Dynamic Per-Rank Description (+ "下一等级：" when 0 < rk < maxRank!)
    local ranks = nd.ranks
    if type(ranks) == "table" and #ranks > 0 then
        if rk <= 0 then
            GameTooltip:AddLine(formatLiveTalentText(ranks[1]), 1.0, 0.82, 0.0, true)
        elseif rk < maxRk then
            GameTooltip:AddLine(formatLiveTalentText(ranks[rk] or ranks[1]), 1.0, 0.82, 0.0, true)
            if ranks[rk + 1] then
                GameTooltip:AddLine(" ")
                GameTooltip:AddLine(_G.TOOLTIP_TALENT_NEXT_RANK or "下一等级：", 1.0, 1.0, 1.0)
                GameTooltip:AddLine(formatLiveTalentText(ranks[rk + 1]), 1.0, 0.82, 0.0, true)
            end
        else
            GameTooltip:AddLine(formatLiveTalentText(ranks[maxRk] or ranks[#ranks]), 1.0, 0.82, 0.0, true)
        end
    elseif nd.desc then
        GameTooltip:AddLine(formatLiveTalentText(nd.desc), 1.0, 0.82, 0.0, true)
    end

    if nd.excl and nd.excl > 0 and not btn.exclLocked then
        GameTooltip:AddLine(string.format("与%s二选一", btn.exclName or "同层另一终极天赋"), 0.75, 0.75, 0.75)
    end

    -- 5. Official Blizzard Green "点击这里学习" Footer
    if isActiveGrp and btn.canLearn then
        GameTooltip:AddLine(_G.TOOLTIP_TALENT_LEARN or "点击这里学习", 0.1, 1.0, 0.1)
    end

    GameTooltip:Show()
end

local function buildNativeCanvas(parentOverride)
    if Canvas then return Canvas end
    local host = parentOverride or PlayerTalentFrameScrollFrame or UIParent
    if not host then return nil end

    local c = CreateFrame("Frame", "SoulcorePage4NativeCanvas", host)
    c:SetWidth(296)
    c:SetHeight(332)
    c:SetPoint("TOPLEFT", host, "TOPLEFT", 0, 0)
    c:Hide()

    for i = 1, MAX_BRANCH_TEX do
        local bt = c:CreateTexture("SoulcorePage4Branch" .. i, "BACKGROUND")
        bt:SetWidth(32)
        bt:SetHeight(32)
        bt:SetTexture("Interface\\TalentFrame\\UI-TalentBranches")
        bt:Hide()
        BranchTextures[i] = bt
    end

    ArrowLayer = CreateFrame("Frame", "SoulcorePage4ArrowFrame", c)
    ArrowLayer:SetAllPoints(c)

    for i = 1, MAX_ARROW_TEX do
        local at = ArrowLayer:CreateTexture("SoulcorePage4Arrow" .. i, "OVERLAY")
        at:SetWidth(32)
        at:SetHeight(32)
        at:SetTexture("Interface\\TalentFrame\\UI-TalentArrows")
        at:Hide()
        ArrowTextures[i] = at
    end

    for idx = 1, 10 do
        local bName = "SoulcorePage4TalentBtn" .. idx
        local b = CreateFrame("Button", bName, c, "TalentButtonTemplate")
        b:SetID(idx)
        b:UnregisterAllEvents()
        b:SetScript("OnEvent", nil)
        b:RegisterForClicks("LeftButtonUp")

        b:SetScript("OnEnter", function(self)
            showNodeTooltip(self)
        end)
        b:SetScript("OnLeave", function()
            GameTooltip:Hide()
        end)
        b:SetScript("OnClick", function(self)
            if not self.nodeDef or not LastState then return end
            if not isViewingActiveTalentGroup() then
                UIErrorsFrame:AddMessage("请先激活该套天赋后再投入点数", 1.0, 0.1, 0.1, 1.0)
                return
            end
            local spec = LastState.activeSpec or 0
            local nd = self.nodeDef
            local curRank = self.curRank or 0
            local isKeystone = (nd.tier == 1) and ((nd.id % 100) == 1)
            if isKeystone and curRank == 0 and self.canLearn then
                if StaticPopup_Show and StaticPopupDialogs and StaticPopupDialogs["SOULCORE_PAGE4_CONFIRM_KEYSTONE"] then
                    local tree = getActiveTree()
                    local meta = getClassMeta()
                    local branchName = (tree and tree.title) or (meta and meta.title) or nd.name or "第 4 系进阶流派"
                    local dialog = StaticPopup_Show("SOULCORE_PAGE4_CONFIRM_KEYSTONE", branchName, nd.name or branchName)
                    if dialog then
                        dialog.data = { spec = spec, nodeId = nd.id }
                        return
                    end
                end
                UIErrorsFrame:AddMessage("请先关闭当前弹窗后再确认切换第 4 系进阶流派", 1.0, 0.2, 0.2, 1.0)
                return
            end
            AIO.Handle("SoulcorePage4", "LearnNode", spec, nd.id)
        end)

        NodeButtons[idx] = b
    end

    -- Subtle bottom-edge status caption only when locked/preview (zero clutter once unlocked)
    HintBanner = c:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    HintBanner:SetPoint("BOTTOM", c, "BOTTOM", 8, 12)
    HintBanner:SetWidth(276)
    HintBanner:SetShadowOffset(1, -1)
    HintBanner:SetShadowColor(0, 0, 0, 1)
    HintBanner:Hide()

    -- Placeholder plaque for the remaining 7 classes awaiting Batch 2
    EmptyNoticeFrame = CreateFrame("Frame", nil, c)
    EmptyNoticeFrame:SetWidth(262)
    EmptyNoticeFrame:SetHeight(118)
    EmptyNoticeFrame:SetPoint("CENTER", c, "CENTER", 8, 10)
    EmptyNoticeFrame:SetBackdrop({
        bgFile = "Interface\\Tooltips\\UI-Tooltip-Background",
        edgeFile = "Interface\\Tooltips\\UI-Tooltip-Border",
        tile = true, tileSize = 16, edgeSize = 16,
        insets = { left = 4, right = 4, top = 4, bottom = 4 },
    })
    EmptyNoticeFrame:SetBackdropColor(0.05, 0.05, 0.07, 0.86)
    EmptyNoticeFrame:SetBackdropBorderColor(0.85, 0.70, 0.28, 0.95)
    EmptyNoticeFrame:Hide()

    EmptyNoticeTitle = EmptyNoticeFrame:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    EmptyNoticeTitle:SetPoint("TOP", EmptyNoticeFrame, "TOP", 0, -18)
    EmptyNoticeTitle:SetText("第 4 系进阶天赋即将开放")

    EmptyNoticeSub = EmptyNoticeFrame:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    EmptyNoticeSub:SetPoint("TOP", EmptyNoticeTitle, "BOTTOM", 0, -10)
    EmptyNoticeSub:SetWidth(236)
    EmptyNoticeSub:SetText("本职业专属第 4 系破界天赋树正在紧锣密鼓实装中。\n\n|cffFFD200当前已开放体验：|r\n法师（时光） · 死亡骑士（死灵） · 萨满（大地）")

    Canvas = c
    return c
end

-- ============================================================================
-- Native Background, Points Bar & Tree Rendering
-- ============================================================================
local function applyNativeBackground(tree, desaturate)
    if not PlayerTalentFrame then return end
    local meta = getClassMeta()
    local bgName = (tree and tree.bgTexture) or (meta and meta.bgTexture)
    if not bgName and type(GetTalentTabInfo) == "function" then
        local _, _, _, tabBg = GetTalentTabInfo(1, false, false, PlayerTalentFrame.talentGroup or 1)
        bgName = tabBg
    end
    bgName = bgName or "MageFire"
    local base = "Interface\\TalentFrame\\" .. bgName .. "-"

    local pieces = {
        { tex = _G.PlayerTalentFrameBackgroundTopLeft,     suffix = "TopLeft" },
        { tex = _G.PlayerTalentFrameBackgroundTopRight,    suffix = "TopRight" },
        { tex = _G.PlayerTalentFrameBackgroundBottomLeft,  suffix = "BottomLeft" },
        { tex = _G.PlayerTalentFrameBackgroundBottomRight, suffix = "BottomRight" },
    }
    for _, p in ipairs(pieces) do
        if p.tex then
            p.tex:SetTexture(base .. p.suffix)
            SetDesaturation(p.tex, desaturate and true or nil)
        end
    end
end

local function updateNativePointsBar(tree)
    if not PlayerTalentFrame then return end
    local isActiveGrp = isViewingActiveTalentGroup()
    local s = LastState
    local meta = getClassMeta()
    local treeTitle = (tree and tree.title) or (meta and meta.title) or "进阶"
    local spent = (s and isActiveGrp and s.page4Used) or 0

    local freePts = 0
    if s and isActiveGrp and s.freePoints ~= nil then
        freePts = s.freePoints
    elseif type(GetUnspentTalentPoints) == "function" then
        freePts = GetUnspentTalentPoints(false, false, PlayerTalentFrame.talentGroup or 1) or 0
    end

    if PlayerTalentFrameSpentPointsText then
        PlayerTalentFrameSpentPointsText:SetFormattedText(
            _G.MASTERY_POINTS_SPENT or "%s天赋：%s",
            treeTitle,
            (_G.HIGHLIGHT_FONT_COLOR_CODE or "|cffffffff") .. tostring(spent) .. (_G.FONT_COLOR_CODE_CLOSE or "|r")
        )
    end
    if PlayerTalentFrameTalentPointsText then
        PlayerTalentFrameTalentPointsText:SetFormattedText(
            _G.UNSPENT_TALENT_POINTS or "剩余天赋点数：%s",
            (_G.HIGHLIGHT_FONT_COLOR_CODE or "|cffffffff") .. tostring(freePts) .. (_G.FONT_COLOR_CODE_CLOSE or "|r")
        )
    end
end

local StandaloneFrame = nil
local StandaloneTitle = nil
local StandaloneSpent = nil
local StandaloneFree = nil
local StandaloneBg = {}
local DragonUIHooksInstalled = false
local DragonUIPage4Tab = nil
local DragonUIPage4Btn = nil
local DragonUISpecBtn = nil

local function isStandaloneShown()
    return StandaloneFrame and StandaloneFrame:IsShown()
end

local function isDragonUIActive()
    return _G.DragonUI_TalentFrame ~= nil
end

local function shouldUseStandalone(forceStandalone)
    if forceStandalone then return true end
    if _G.DragonUI_TalentFrame ~= nil then return true end
    if _G.TalentedFrame ~= nil then return true end
    return false
end

local function buildStandaloneFrame()
    if StandaloneFrame then return StandaloneFrame end
    local f = CreateFrame("Frame", "SoulcorePage4StandaloneFrame", UIParent)
    f:SetSize(356, 452)
    f:SetPoint("CENTER", UIParent, "CENTER", 0, 20)
    f:SetFrameStrata("DIALOG")
    f:SetToplevel(true)
    f:EnableMouse(true)
    f:SetMovable(true)
    f:SetClampedToScreen(true)
    f:RegisterForDrag("LeftButton")
    f:SetScript("OnDragStart", function(self) self:StartMoving() end)
    f:SetScript("OnDragStop", function(self) self:StopMovingOrSizing() end)
    f:SetBackdrop({
        bgFile = "Interface\\DialogFrame\\UI-DialogBox-Background",
        edgeFile = "Interface\\DialogFrame\\UI-DialogBox-Gold-Border",
        tile = true, tileSize = 32, edgeSize = 24,
        insets = { left = 6, right = 6, top = 6, bottom = 6 },
    })
    f:SetBackdropColor(0.05, 0.05, 0.07, 0.96)
    f:Hide()
    tinsert(UISpecialFrames, "SoulcorePage4StandaloneFrame")

    StandaloneTitle = f:CreateFontString(nil, "OVERLAY", "GameFontNormalLarge")
    StandaloneTitle:SetPoint("TOPLEFT", f, "TOPLEFT", 18, -14)
    StandaloneTitle:SetText("第 4 系进阶天赋")

    local close = CreateFrame("Button", "SoulcorePage4StandaloneClose", f, "UIPanelCloseButton")
    close:SetPoint("TOPRIGHT", f, "TOPRIGHT", -4, -4)

    local specBtn = CreateFrame("Button", "SoulcorePage4StandaloneSpecBtn", f, "UIPanelButtonTemplate")
    specBtn:SetSize(96, 22)
    specBtn:SetPoint("TOPRIGHT", close, "TOPLEFT", -4, -5)
    specBtn:SetText("职业专精风格")
    specBtn:SetScript("OnClick", function()
        if SlashCmdList and SlashCmdList["SOULCORESPEC"] then
            SlashCmdList["SOULCORESPEC"]()
        else
            AIO.Handle("SoulcoreSpecStyle", "RequestSync", true)
        end
    end)

    -- 4-quadrant authentic WoW talent painting area
    local bgHolder = CreateFrame("Frame", nil, f)
    bgHolder:SetSize(296, 332)
    bgHolder:SetPoint("TOP", f, "TOP", 0, -48)

    local tl = bgHolder:CreateTexture(nil, "BACKGROUND")
    tl:SetSize(210, 210); tl:SetPoint("TOPLEFT", bgHolder, "TOPLEFT", 0, 0)
    local tr = bgHolder:CreateTexture(nil, "BACKGROUND")
    tr:SetSize(86, 210); tr:SetPoint("TOPRIGHT", bgHolder, "TOPRIGHT", 0, 0)
    local bl = bgHolder:CreateTexture(nil, "BACKGROUND")
    bl:SetSize(210, 122); bl:SetPoint("BOTTOMLEFT", bgHolder, "BOTTOMLEFT", 0, 0)
    local br = bgHolder:CreateTexture(nil, "BACKGROUND")
    br:SetSize(86, 122); br:SetPoint("BOTTOMRIGHT", bgHolder, "BOTTOMRIGHT", 0, 0)
    StandaloneBg = {
        { tex = tl, suffix = "TopLeft" },
        { tex = tr, suffix = "TopRight" },
        { tex = bl, suffix = "BottomLeft" },
        { tex = br, suffix = "BottomRight" },
    }
    f.bgHolder = bgHolder

    -- Border frame around canvas
    local frameBox = CreateFrame("Frame", nil, f)
    frameBox:SetSize(304, 340)
    frameBox:SetPoint("CENTER", bgHolder, "CENTER", 0, 0)
    frameBox:SetBackdrop({
        edgeFile = "Interface\\Tooltips\\UI-Tooltip-Border",
        edgeSize = 14,
        insets = { left = 3, right = 3, top = 3, bottom = 3 },
    })
    frameBox:SetBackdropBorderColor(0.85, 0.70, 0.28, 0.9)

    -- Bottom points bar
    StandaloneSpent = f:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    StandaloneSpent:SetPoint("BOTTOMLEFT", f, "BOTTOMLEFT", 20, 32)
    StandaloneSpent:SetText("进阶天赋：0")

    StandaloneFree = f:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    StandaloneFree:SetPoint("BOTTOMRIGHT", f, "BOTTOMRIGHT", -20, 32)
    StandaloneFree:SetText("剩余点数：0")

    local tip = f:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    tip:SetPoint("BOTTOM", f, "BOTTOM", 0, 14)
    tip:SetText("|cffaaaaaa独立原生面板（不受第三方插件影响）· 可从法术书或职业训练师随时打开|r")

    StandaloneFrame = f
    return f
end

local function updateStandaloneChrome(tree)
    if not StandaloneFrame then return end
    local meta = getClassMeta()
    local treeTitle = (tree and tree.title) or (meta and meta.title) or "进阶天赋"
    local bgName = (tree and tree.bgTexture) or (meta and meta.bgTexture) or "MageFire"
    local base = "Interface\\TalentFrame\\" .. bgName .. "-"
    for _, p in ipairs(StandaloneBg) do
        p.tex:SetTexture(base .. p.suffix)
    end
    StandaloneTitle:SetText("|cffffd700" .. treeTitle .. "|r · 第 4 系进阶天赋")
    local s = LastState
    local isActiveGrp = isViewingActiveTalentGroup()
    local spent = (s and isActiveGrp and s.page4Used) or 0
    local freePts = 0
    if s and isActiveGrp and s.freePoints ~= nil then
        freePts = s.freePoints
    elseif type(GetUnspentTalentPoints) == "function" then
        freePts = GetUnspentTalentPoints(false, false, (type(GetActiveTalentGroup) == "function" and GetActiveTalentGroup(false, false)) or 1) or 0
    end
    StandaloneSpent:SetText(string.format("%s天赋：|cffffffff%d|r / 20", treeTitle, spent))
    StandaloneFree:SetText(string.format("剩余可用点数：|cffffffff%d|r", freePts))
end

local function attachCanvasTo(parentFrame)
    local c = buildNativeCanvas(parentFrame)
    if not c or not parentFrame then return nil end
    if c:GetParent() ~= parentFrame then
        c:SetParent(parentFrame)
    end
    c:ClearAllPoints()
    c:SetPoint("TOPLEFT", parentFrame, "TOPLEFT", 0, 0)
    c:SetFrameLevel((parentFrame:GetFrameLevel() or 1) + 4)
    return c
end

local function renderPage4NativeView(standaloneMode)
    if standaloneMode == nil then
        standaloneMode = isStandaloneShown() and not isPage4TabSelected()
    end
    if not standaloneMode and (not PlayerTalentFrame or not isPage4TabSelected()) then return end
    local c
    if standaloneMode then
        local sf = buildStandaloneFrame()
        c = attachCanvasTo(sf.bgHolder)
    else
        c = attachCanvasTo(PlayerTalentFrameScrollFrame)
    end
    if not c then return end

    if not standaloneMode then
        -- Hide native old-3-tab scroll child & glyph frame & preview bar cleanly
        PlayerTalentFrame_HideGlyphFrame()
    if PlayerTalentFrameScrollButtonOverlay then
        UIFrameFlashStop(PlayerTalentFrameScrollButtonOverlay)
        PlayerTalentFrameScrollButtonOverlay:Hide()
    end
    if PlayerTalentFrameScrollChildFrame then
        PlayerTalentFrameScrollChildFrame:Hide()
    end
    if PlayerTalentFramePreviewBar then
        PlayerTalentFramePreviewBar:Hide()
    end
    if PlayerTalentFramePointsBar then
        PlayerTalentFramePointsBar:SetPoint("BOTTOM", PlayerTalentFrame, "BOTTOM", 0, 81)
    end
    if PlayerTalentFrameScrollFrame then
        PlayerTalentFrameScrollFrame:SetVerticalScroll(0)
        if PlayerTalentFrameScrollFrameScrollBar then
            PlayerTalentFrameScrollFrameScrollBar:SetMinMaxValues(0, 0)
            PlayerTalentFrameScrollFrameScrollBar:SetValue(0)
        end
        if PlayerTalentFrameScrollFrameScrollBarScrollUpButton then
            PlayerTalentFrameScrollFrameScrollBarScrollUpButton:Disable()
        end
        if PlayerTalentFrameScrollFrameScrollBarScrollDownButton then
            PlayerTalentFrameScrollFrameScrollBarScrollDownButton:Disable()
        end
        if PlayerTalentFrameScrollFrameScrollBarThumbTexture then
            PlayerTalentFrameScrollFrameScrollBarThumbTexture:Hide()
        end
    end

    end -- end if not standaloneMode

    local isActiveGrp = isViewingActiveTalentGroup()
    local tree = getActiveTree()
    local C = getCfg()

    if standaloneMode then
        updateStandaloneChrome(tree)
    else
        applyNativeBackground(tree, not isActiveGrp)
        updateNativePointsBar(tree)
    end
    resetBranchArray()

    c:Show()

    if not tree or not C then
        for i = 1, 10 do
            if NodeButtons[i] then NodeButtons[i]:Hide() end
        end
        for i = 1, MAX_BRANCH_TEX do
            if BranchTextures[i] then BranchTextures[i]:Hide() end
        end
        for i = 1, MAX_ARROW_TEX do
            if ArrowTextures[i] then ArrowTextures[i]:Hide() end
        end
        HintBanner:Hide()
        EmptyNoticeFrame:Show()
        return
    end

    EmptyNoticeFrame:Hide()

    local s = LastState
    local stateById = {}
    local defById = {}
    for _, nd in ipairs(tree.nodes) do
        defById[nd.id] = nd
    end
    if s and isActiveGrp and type(s.nodes) == "table" then
        for _, nv in ipairs(s.nodes) do
            stateById[nv.nodeId] = nv
        end
    end

    local page4Used = (s and isActiveGrp and s.page4Used) or 0
    local freePoints = (s and isActiveGrp and s.freePoints) or 0
    local levelUnlocked = s and s.isUnlocked and (not s.isPreviewOnly) and (not s.isOverCapLocked)
    local capReached = C and (page4Used >= (C.MAX_POINTS or 20))

    -- First pass: populate node coords in BranchArray so blocker detection matches Blizzard TalentFrameBase
    for idx, nd in ipairs(tree.nodes) do
        if nd.tier >= 1 and nd.tier <= NUM_TIERS and nd.col >= 1 and nd.col <= NUM_COLS then
            BranchArray[nd.tier][nd.col].id = idx
        end
    end

    -- Second pass: style TalentButtonTemplate buttons & enqueue prerequisite branch/arrow segments
    for idx, nd in ipairs(tree.nodes) do
        local b = NodeButtons[idx]
        if b then
            local bName = b:GetName()
            local slotTex = _G[bName .. "Slot"]
            local rankBorder = _G[bName .. "RankBorder"]
            local rankText = _G[bName .. "Rank"]

            local x = ((nd.col - 1) * GRID_PITCH) + BASE_OFFSET_X
            local y = -((nd.tier - 1) * GRID_PITCH) - BASE_OFFSET_Y
            b:ClearAllPoints()
            b:SetPoint("TOPLEFT", c, "TOPLEFT", x, y)

            local nv = stateById[nd.id]
            local rk = (nv and nv.currentRank) or 0
            local reqPts = (C.TIER_REQ and C.TIER_REQ[nd.tier]) or 0
            local tierMet = (page4Used >= reqPts)

            local prereqMet = true
            local prereqName = nil
            local preDef = (nd.prereq and nd.prereq > 0) and defById[nd.prereq] or nil
            if preDef then
                prereqName = preDef.name
                local preState = stateById[preDef.id]
                prereqMet = (preState and (preState.currentRank or 0) >= 1) and true or false
            end

            local exclLocked = false
            local exclName = nil
            local exclDef = (nd.excl and nd.excl > 0) and defById[nd.excl] or nil
            if exclDef then
                exclName = exclDef.name
                local exclState = stateById[exclDef.id]
                exclLocked = (exclState and (exclState.currentRank or 0) >= 1) and true or false
            end

            local serverUnlocked = (nv and nv.unlocked) and true or false
            local canLearn = isActiveGrp and serverUnlocked and levelUnlocked
                and (rk < nd.maxRank) and (freePoints > 0) and (not capReached)

            b.nodeDef = nd
            b.curRank = rk
            b.canLearn = canLearn
            b.prereqMet = prereqMet
            b.prereqName = prereqName
            b.exclLocked = exclLocked
            b.exclName = exclName

            SetItemButtonTexture(b, "Interface\\Icons\\" .. nd.icon)
            if rankText then rankText:SetText(rk) end

            -- Draw prerequisite line in gold when prereq + tier are met on active spec (or node already learned)
            if preDef then
                local lineLit = isActiveGrp and ((rk > 0) or (tierMet and prereqMet and not exclLocked and (freePoints > 0 or rk > 0) and levelUnlocked))
                enqueueBranchLine(nd.tier, nd.col, preDef.tier, preDef.col, lineLit)
            end

            -- Exact WotLK TalentButtonTemplate visual state machine (TalentFrameBase.lua:199-224)
            if isActiveGrp and rk >= nd.maxRank then
                SetItemButtonDesaturated(b, nil)
                if slotTex then slotTex:SetVertexColor(1.0, 0.82, 0.0) end
                if rankBorder then rankBorder:SetVertexColor(1.0, 1.0, 1.0); rankBorder:Show() end
                if rankText then
                    rankText:SetTextColor(NORMAL_FONT_COLOR.r, NORMAL_FONT_COLOR.g, NORMAL_FONT_COLOR.b)
                    rankText:Show()
                end
            elseif isActiveGrp and (rk > 0 or canLearn) then
                SetItemButtonDesaturated(b, nil)
                if slotTex then slotTex:SetVertexColor(0.1, 1.0, 0.1) end
                if rankBorder then rankBorder:SetVertexColor(1.0, 1.0, 1.0); rankBorder:Show() end
                if rankText then
                    rankText:SetTextColor(GREEN_FONT_COLOR.r, GREEN_FONT_COLOR.g, GREEN_FONT_COLOR.b)
                    rankText:Show()
                end
            else
                SetItemButtonDesaturated(b, 1, 0.65, 0.65, 0.65)
                if slotTex then slotTex:SetVertexColor(0.5, 0.5, 0.5) end
                if rk == 0 then
                    if rankBorder then rankBorder:Hide() end
                    if rankText then rankText:Hide() end
                else
                    if rankBorder then rankBorder:SetVertexColor(0.5, 0.5, 0.5); rankBorder:Show() end
                    if rankText then
                        rankText:SetTextColor(GRAY_FONT_COLOR.r, GRAY_FONT_COLOR.g, GRAY_FONT_COLOR.b)
                        rankText:Show()
                    end
                end
            end

            b:Show()
            if GameTooltip:IsOwned(b) then
                showNodeTooltip(b)
            end
        end
    end

    renderBranchesAndArrows()

    -- Show subtle single-line hint ONLY if locked/preview/inactive; zero text clutter during normal play
    if not isActiveGrp then
        HintBanner:SetText("|cffFFD200当前为未激活副天赋 · 激活后即可查看与投入本系天赋|r")
        HintBanner:Show()
    elseif s and s.isOverCapLocked then
        HintBanner:SetText("|cffFF5555已投点数超出预算，找职业训练师洗天赋即可恢复|r")
        HintBanner:Show()
    elseif s and (not s.isUnlocked or s.isPreviewOnly) then
        local clsId = getPlayerClassId()
        local reqLv = (C and C.GetUnlockLevel and C.GetUnlockLevel(clsId)) or ((clsId == 6) and ((C and C.DK_UNLOCK_LEVEL) or 55) or ((C and C.UNLOCK_LEVEL) or 30))
        HintBanner:SetText(string.format("|cffFFD200满 %d 级开放加点（上限 %d 点，与前三系共用总点数）|r", reqLv, C.MAX_POINTS or 20))
        HintBanner:Show()
    else
        HintBanner:Hide()
    end
end

local function restoreNativeOldTabView()
    if Canvas and Canvas:IsShown() then
        Canvas:Hide()
    end
    if PlayerTalentFrameScrollChildFrame and not PlayerTalentFrameScrollChildFrame:IsShown() then
        PlayerTalentFrameScrollChildFrame:Show()
    end
end

-- ============================================================================
-- Native Bottom Tab (PlayerTalentFrameTab5) & Blizzard_TalentUI Integration
-- ============================================================================
local function syncBottomTabStrip()
    if not PlayerTalentFrame or not NativeTab then return end
    local tab3 = _G.PlayerTalentFrameTab3
    local tab4 = _G.PlayerTalentFrameTab4 -- GLYPH_TALENT_TAB = 4

    -- Hide Page 4 tab when viewing Hunter Pet talents
    if PlayerTalentFrame.pet then
        NativeTab:Hide()
        if tab4 and tab3 then
            tab4:ClearAllPoints()
            tab4:SetPoint("LEFT", tab3, "RIGHT", -15, 0)
        end
        if PanelTemplates_GetSelectedTab(PlayerTalentFrame) == PAGE4_TAB_ID then
            PanelTemplates_SetTab(PlayerTalentFrame, 1)
        end
        return
    end

    local tree = getActiveTree()
    local meta = getClassMeta()
    local shortTitle = (tree and tree.shortTab) or (meta and meta.shortTab) or "进阶"
    NativeTab:SetText(shortTitle)
    PanelTemplates_TabResize(NativeTab, 0)
    NativeTab.textWidth = NativeTab:GetTextWidth()
    NativeTab:Show()

    -- Position visually right between Tab 3 (Spec 3) and Tab 4 (Glyphs):
    -- [Spec 1] [Spec 2] [Spec 3] [Page 4] [Glyphs]
    if tab3 and tab3:IsShown() then
        NativeTab:ClearAllPoints()
        NativeTab:SetPoint("LEFT", tab3, "RIGHT", -15, 0)
    end
    if tab4 and tab4:IsShown() then
        tab4:ClearAllPoints()
        tab4:SetPoint("LEFT", NativeTab, "RIGHT", -15, 0)
    end

    -- Ensure all 5 bottom tabs fit cleanly inside PlayerTalentFrame width (384px) in both zhCN & enUS
    local ordered = {
        _G.PlayerTalentFrameTab1,
        _G.PlayerTalentFrameTab2,
        _G.PlayerTalentFrameTab3,
        NativeTab,
        _G.PlayerTalentFrameTab4,
    }
    local widths = {}
    local visibleTabs = {}
    local totalSpan = 15
    for _, t in ipairs(ordered) do
        if t and t:IsShown() then
            PanelTemplates_TabResize(t, 0)
            local w = PanelTemplates_GetTabWidth(t)
            table.insert(visibleTabs, t)
            table.insert(widths, w)
            if #visibleTabs == 1 then
                totalSpan = totalSpan + w
            else
                totalSpan = totalSpan + (w - 15)
            end
        end
    end

    local maxSpan = (PlayerTalentFrame:GetWidth() or 384) - 18
    local guard = 0
    while totalSpan > maxSpan and guard < 24 do
        guard = guard + 1
        local largestIdx = 1
        for i = 2, #widths do
            if widths[i] > widths[largestIdx] then
                largestIdx = i
            end
        end
        if widths[largestIdx] <= 46 then break end
        widths[largestIdx] = widths[largestIdx] - 6
        PanelTemplates_TabResize(visibleTabs[largestIdx], 0, widths[largestIdx])
        totalSpan = totalSpan - 6
    end

    PanelTemplates_SetNumTabs(PlayerTalentFrame, PAGE4_TAB_ID)
    PanelTemplates_UpdateTabs(PlayerTalentFrame)
end

local function installTalentUIHooks()
    if HooksInstalled or not PlayerTalentFrame then return end
    HooksInstalled = true

    -- Remove legacy top red button & floating frame if any existed from a prior reload
    if _G.SoulcorePage4DockBtn then
        _G.SoulcorePage4DockBtn:Hide()
    end
    if _G.SoulcorePage4Frame then
        _G.SoulcorePage4Frame:Hide()
    end

    -- Create native bottom tab #5 inheriting Blizzard's exact CharacterFrameTabButtonTemplate
    local tab = _G.PlayerTalentFrameTab5
    if not tab then
        tab = CreateFrame("Button", "PlayerTalentFrameTab5", PlayerTalentFrame, "CharacterFrameTabButtonTemplate")
        tab:SetID(PAGE4_TAB_ID)
    end
    if _G.PlayerTalentFrameTab3 then
        tab:SetFrameLevel(_G.PlayerTalentFrameTab3:GetFrameLevel())
    end

    tab:SetScript("OnClick", function(self)
        PanelTemplates_SetTab(PlayerTalentFrame, PAGE4_TAB_ID)
        PlayerTalentFrame_Refresh()
        PlaySound("igCharacterInfoTab")
        requestSync(false, false)
    end)
    tab:SetScript("OnEnter", function(self)
        local tree = getActiveTree()
        GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
        if tree then
            local s = LastState
            local spent = (s and isViewingActiveTalentGroup() and s.page4Used) or 0
            GameTooltip:AddLine(string.format("%s（已投入 %d / 20 点）", tree.title, spent), 1.0, 0.82, 0.0)
            GameTooltip:AddLine(tree.subtitle, 0.90, 0.90, 0.90, true)
        else
            GameTooltip:AddLine("第 4 系进阶天赋", 1.0, 0.82, 0.0)
        end
        GameTooltip:Show()
    end)
    tab:SetScript("OnLeave", function()
        GameTooltip:Hide()
    end)
    NativeTab = tab

    buildNativeCanvas()

    -- Post-hook PlayerTalentFrame_UpdateTabs so Tab 5 stays anchored & sized after every Blizzard update
    hooksecurefunc("PlayerTalentFrame_UpdateTabs", function()
        syncBottomTabStrip()
        if isPage4TabSelected() then
            updateNativePointsBar(getActiveTree())
        end
    end)

    -- Post-hook PlayerTalentFrame_UpdateControls so PreviewBar hides cleanly while on Tab 5
    hooksecurefunc("PlayerTalentFrame_UpdateControls", function()
        if isPage4TabSelected() then
            if PlayerTalentFramePreviewBar then
                PlayerTalentFramePreviewBar:Hide()
            end
            if PlayerTalentFramePointsBar then
                PlayerTalentFramePointsBar:SetPoint("BOTTOM", PlayerTalentFrame, "BOTTOM", 0, 81)
            end
        end
    end)

    -- Wrap PlayerTalentFrame_Refresh so Tab 5 renders our native canvas without calling GetTalentTabInfo(5)
    local origRefresh = _G.PlayerTalentFrame_Refresh
    _G.PlayerTalentFrame_Refresh = function(...)
        if isPage4TabSelected() then
            PlayerTalentFrame_Update()
            renderPage4NativeView()
        else
            restoreNativeOldTabView()
            if origRefresh then
                return origRefresh(...)
            end
        end
    end

    PlayerTalentFrame:HookScript("OnShow", function()
        syncBottomTabStrip()
        requestSync(false, false)
        if isPage4TabSelected() then
            renderPage4NativeView()
        end
    end)

    -- Enrich trainer talent-wipe confirmation dialog when Page 4 points exist
    if StaticPopupDialogs and StaticPopupDialogs["CONFIRM_TALENT_WIPE"] then
        local origOnShow = StaticPopupDialogs["CONFIRM_TALENT_WIPE"].OnShow
        StaticPopupDialogs["CONFIRM_TALENT_WIPE"].OnShow = function(self, ...)
            if origOnShow then origOnShow(self, ...) end
            if LastState and (LastState.page4Used or 0) > 0 and self.text then
                local cur = self.text:GetText() or ""
                local note = string.format("\n|cffFFD24A（本次洗天赋将一并返还：前三系 %d 点 + 第 4 系 %d 点）|r",
                    LastState.oldUsed or 0, LastState.page4Used or 0)
                if not string.find(cur, "第 4 系", 1, true) then
                    self.text:SetText(cur .. note)
                end
            end
        end
    end

    syncBottomTabStrip()
end

local function openStandaloneNow()
    local sf = buildStandaloneFrame()
    sf:Show()
    sf:Raise()
    renderPage4NativeView(true)
end

local function installDragonUIHooks()
    local dWin = _G.DragonUI_TalentFrame
    if not dWin then return end
    if not DragonUIPage4Btn then
        local btn = CreateFrame("Button", "DragonUI_SoulcorePage4Btn", dWin, "UIPanelButtonTemplate")
        btn:SetSize(112, 22)
        btn:SetPoint("TOPRIGHT", dWin, "TOPRIGHT", -34, -28)
        btn:SetFrameLevel((dWin:GetFrameLevel() or 5) + 12)
        btn:SetScript("OnClick", function()
            if isStandaloneShown() then
                StandaloneFrame:Hide()
            else
                PendingOpenTab = true
                openStandaloneNow()
                requestSync(true, true)
            end
        end)
        DragonUIPage4Btn = btn
    end
    if not DragonUISpecBtn then
        local sbtn = CreateFrame("Button", "DragonUI_SoulcoreSpecBtn", dWin, "UIPanelButtonTemplate")
        sbtn:SetSize(104, 22)
        sbtn:SetPoint("RIGHT", DragonUIPage4Btn, "LEFT", -6, 0)
        sbtn:SetFrameLevel((dWin:GetFrameLevel() or 5) + 12)
        sbtn:SetText("职业专精风格")
        sbtn:SetScript("OnClick", function()
            if SlashCmdList and SlashCmdList["SOULCORESPEC"] then
                SlashCmdList["SOULCORESPEC"]()
            else
                AIO.Handle("SoulcoreSpecStyle", "RequestSync", true)
            end
        end)
        DragonUISpecBtn = sbtn
    end
    if not DragonUIPage4Tab then
        local tab = CreateFrame("Button", "DragonUI_TalentFrameTab5", dWin, "CharacterFrameTabButtonTemplate")
        tab:SetID(5)
        tab:SetFrameLevel((dWin:GetFrameLevel() or 5) + 12)
        tab:SetScript("OnClick", function()
            PlaySound("igCharacterInfoTab")
            PendingOpenTab = true
            openStandaloneNow()
            requestSync(true, true)
        end)
        tab:SetScript("OnEnter", function(self)
            local tree = getActiveTree()
            GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
            GameTooltip:AddLine((tree and tree.title) or "第 4 系进阶天赋", 1.0, 0.82, 0.0)
            GameTooltip:AddLine("点击打开第 4 系进阶天赋树（独立原生面板）", 0.9, 0.9, 0.9, true)
            GameTooltip:Show()
        end)
        tab:SetScript("OnLeave", function() GameTooltip:Hide() end)
        DragonUIPage4Tab = tab
    end

    local tree = getActiveTree()
    local meta = getClassMeta()
    local shortTitle = (tree and tree.shortTab) or (meta and meta.shortTab) or "进阶"
    if DragonUIPage4Btn then
        DragonUIPage4Btn:SetText("进阶天赋：" .. shortTitle)
        DragonUIPage4Btn:Show()
    end
    if DragonUISpecBtn then
        DragonUISpecBtn:Show()
    end
    if DragonUIPage4Tab then
        DragonUIPage4Tab:SetText(shortTitle)
        PanelTemplates_TabResize(DragonUIPage4Tab, 0)
        local anchor = nil
        for i = 4, 1, -1 do
            local t = _G["DragonUI_TalentFrameTab" .. i]
            if t and t:IsShown() then anchor = t; break end
        end
        DragonUIPage4Tab:ClearAllPoints()
        if anchor then
            DragonUIPage4Tab:SetPoint("TOPLEFT", anchor, "TOPRIGHT", 4, 0)
        else
            DragonUIPage4Tab:SetPoint("TOPLEFT", dWin, "BOTTOMLEFT", 11, 2)
        end
        DragonUIPage4Tab:Show()
    end

    if not DragonUIHooksInstalled then
        DragonUIHooksInstalled = true
        dWin:HookScript("OnShow", function()
            installDragonUIHooks()
            requestSync(false, false)
        end)
    end
end

_G.SoulcoreSyncDragonUITabs = installDragonUIHooks

local function openPage4TabNow(forceStandalone)
    installDragonUIHooks()
    if shouldUseStandalone(forceStandalone) then
        openStandaloneNow()
        return
    end
    if not PlayerTalentFrame and type(TalentFrame_LoadUI) == "function" then
        pcall(TalentFrame_LoadUI)
    end
    installTalentUIHooks()
    if not PlayerTalentFrame then
        openStandaloneNow()
        return
    end
    if not PlayerTalentFrame:IsShown() then
        ShowUIPanel(PlayerTalentFrame)
    end
    if PlayerTalentFrame.pet and _G.PlayerSpecTab1 then
        PlayerSpecTab_OnClick(_G.PlayerSpecTab1)
    end
    PanelTemplates_SetTab(PlayerTalentFrame, PAGE4_TAB_ID)
    PlayerTalentFrame_Refresh()
end

_G.SoulcorePage4OnConfigReady = function()
    if HooksInstalled then
        syncBottomTabStrip()
    end
    installDragonUIHooks()
    if PendingOpenTab then
        PendingOpenTab = false
        openPage4TabNow(false)
    elseif isStandaloneShown() then
        renderPage4NativeView(true)
    elseif isPage4TabSelected() then
        renderPage4NativeView(false)
    end
end

-- ============================================================================
-- AIO Server <-> Client Handlers
-- ============================================================================
local Handlers = AIO.AddHandlers("SoulcorePage4", {})

function Handlers.Sync(player, state, openUI, forceStandalone)
    LastState = state
    if HooksInstalled then
        syncBottomTabStrip()
    end
    installDragonUIHooks()
    local shouldSelect = openUI or PendingOpenTab
    local C = getCfg()
    if not C or not C.TREES then
        if shouldSelect then PendingOpenTab = true end
        return
    end
    PendingOpenTab = false
    if shouldSelect then
        openPage4TabNow(forceStandalone)
    elseif isStandaloneShown() then
        renderPage4NativeView(true)
    elseif isPage4TabSelected() then
        renderPage4NativeView(false)
    end
end

function Handlers.LearnResult(player, errCode, state)
    if state then
        LastState = state
    end
    if isStandaloneShown() then
        renderPage4NativeView(true)
    elseif isPage4TabSelected() then
        renderPage4NativeView(false)
    end
    if errCode == "OK" then
        PlaySound("igCharacterInfoTab")
    else
        local C = getCfg()
        local msg = (C and C.ERROR_TEXT and C.ERROR_TEXT[errCode]) or tostring(errCode)
        if UIErrorsFrame then
            UIErrorsFrame:AddMessage(msg, 1.0, 0.1, 0.1, 1.0)
        end
        DEFAULT_CHAT_FRAME:AddMessage("|cffFF5555[进阶天赋]|r " .. msg)
    end
end

-- ============================================================================
-- Lifecycle Events & Slash Commands
-- ============================================================================
local Loader = CreateFrame("Frame")
Loader:RegisterEvent("ADDON_LOADED")
Loader:RegisterEvent("PLAYER_ENTERING_WORLD")
Loader:RegisterEvent("ACTIVE_TALENT_GROUP_CHANGED")
Loader:RegisterEvent("CHARACTER_POINTS_CHANGED")
Loader:RegisterEvent("PLAYER_TALENT_UPDATE")
Loader:RegisterEvent("PLAYER_LEVEL_UP")
Loader:SetScript("OnEvent", function(_, ev, arg1)
    if ev == "ADDON_LOADED" and arg1 == "Blizzard_TalentUI" then
        installTalentUIHooks()
    elseif ev == "PLAYER_ENTERING_WORLD" then
        installTalentUIHooks()
        installDragonUIHooks()
        requestSync(false, true)
    elseif ev == "ACTIVE_TALENT_GROUP_CHANGED" or ev == "CHARACTER_POINTS_CHANGED" or ev == "PLAYER_TALENT_UPDATE" or ev == "PLAYER_LEVEL_UP" then
        if PlayerTalentFrame and PlayerTalentFrame:IsShown() then
            requestSync(false, ev == "ACTIVE_TALENT_GROUP_CHANGED")
            if isPage4TabSelected() then
                renderPage4NativeView()
            end
        end
    end
end)

SLASH_SOULCOREPAGE41 = "/page4"
SLASH_SOULCOREPAGE42 = "/进阶天赋"
SlashCmdList["SOULCOREPAGE4"] = function()
    PendingOpenTab = true
    openPage4TabNow()
    requestSync(true, true)
end

installTalentUIHooks()
requestSync(false, false)
