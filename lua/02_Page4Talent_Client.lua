-- Soulcore Phase 2 Page 4 Talents Native N-Key Parchment UI — 02_Page4Talent_Client.lua
-- Pure client UI: renders authoritative C++ Page4UiSnapshot, NEVER modifies talent points locally.

local AIO = AIO or require("AIO")
if AIO.AddAddon() then return end

local function getCfg()
    return _G.SoulcorePage4Config
end

local Frame = nil
local DockBtn = nil
local HeaderSub = nil
local BannerTxt = nil
local FooterTxt = nil
local NodeButtons = {}
local Connectors = {}
local LastState = nil
local PendingOpen = false
local LastReqAt = nil

local function requestSync(openFlag, force)
    local now = (type(GetTime) == "function") and GetTime() or 0
    if not force and LastReqAt ~= nil and now >= LastReqAt and (now - LastReqAt) < 1.5 then
        if openFlag then PendingOpen = true end
        return
    end
    LastReqAt = now
    if openFlag then PendingOpen = true end
    AIO.Handle("SoulcorePage4", "RequestSync", openFlag and true or false)
end

local function applyParchment(f)
    f:SetBackdrop({
        edgeFile = "Interface\\DialogFrame\\UI-DialogBox-Gold-Border",
        tile = false, edgeSize = 32,
        insets = { left = 11, right = 12, top = 12, bottom = 11 },
    })
    local bg = f:CreateTexture(nil, "BACKGROUND")
    bg:SetTexture("Interface\\QuestFrame\\UI-QuestBG")
    bg:SetTexCoord(0, 0.58, 0, 0.65)
    bg:SetPoint("TOPLEFT", 8, -8)
    bg:SetPoint("BOTTOMRIGHT", -8, 8)
    bg:SetVertexColor(0.96, 0.92, 0.84, 1)

    local tint = f:CreateTexture(nil, "BORDER")
    tint:SetTexture(0.08, 0.05, 0.02, 0.12)
    tint:SetPoint("TOPLEFT", 8, -8)
    tint:SetPoint("BOTTOMRIGHT", -8, 8)
end

local function makeLine(parent, x1, y1, x2, y2, r, g, b, a)
    local tex = parent:CreateTexture(nil, "ARTWORK")
    tex:SetTexture("Interface\\Buttons\\WHITE8X8")
    tex:SetVertexColor(r or 0.72, g or 0.56, b or 0.24, a or 0.85)
    if math.abs(x1 - x2) < 2 then
        tex:SetWidth(4)
        tex:SetHeight(math.abs(y2 - y1))
        tex:SetPoint("TOP", parent, "TOPLEFT", x1, math.max(y1, y2))
    else
        tex:SetHeight(4)
        tex:SetWidth(math.abs(x2 - x1))
        tex:SetPoint("LEFT", parent, "TOPLEFT", math.min(x1, x2), y1)
    end
    return tex
end

local function getNodePos(tier, col)
    local colX = { [1] = 118, [2] = 280, [3] = 442 }
    local rowY = { [1] = -126, [2] = -226, [3] = -326, [4] = -426 }
    return colX[col] or 280, rowY[tier] or -126
end

local function buildFrame()
    if Frame then return Frame end
    local f = CreateFrame("Frame", "SoulcorePage4Frame", UIParent)
    f:SetWidth(560)
    f:SetHeight(560)
    f:SetPoint("CENTER", UIParent, "CENTER", 40, 20)
    f:SetFrameStrata("HIGH")
    f:SetMovable(true)
    f:EnableMouse(true)
    f:RegisterForDrag("LeftButton")
    f:SetScript("OnDragStart", f.StartMoving)
    f:SetScript("OnDragStop", f.StopMovingOrSizing)
    f:Hide()
    tinsert(UISpecialFrames, "SoulcorePage4Frame")
    applyParchment(f)

    local hdr = f:CreateTexture(nil, "OVERLAY")
    hdr:SetTexture("Interface\\DialogFrame\\UI-DialogBox-Gold-Header")
    hdr:SetWidth(360)
    hdr:SetHeight(64)
    hdr:SetPoint("TOP", f, "TOP", 0, 12)

    local title = f:CreateFontString(nil, "OVERLAY", "GameFontNormal")
    title:SetPoint("TOP", hdr, "TOP", 0, -14)
    title:SetText("第 4 页 · 灵魂进阶天赋树")
    f.titleText = title

    local closeBtn = CreateFrame("Button", nil, f, "UIPanelCloseButton")
    closeBtn:SetPoint("TOPRIGHT", f, "TOPRIGHT", -6, -6)

    HeaderSub = f:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    HeaderSub:SetPoint("TOP", f, "TOP", 0, -36)
    HeaderSub:SetTextColor(0.22, 0.14, 0.06)

    BannerTxt = f:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
    BannerTxt:SetPoint("TOP", f, "TOP", 0, -56)
    BannerTxt:SetWidth(510)

    local tierLabels = { "T1 (0点)", "T2 (5点)", "T3 (10点)", "T4 (15点)" }
    for t = 1, 4 do
        local _, ry = getNodePos(t, 1)
        local tl = f:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
        tl:SetPoint("LEFT", f, "TOPLEFT", 18, ry)
        tl:SetTextColor(0.38, 0.25, 0.10)
        tl:SetText(tierLabels[t])
    end

    local x1, y1 = getNodePos(1, 2)
    local x4, y4 = getNodePos(2, 1)
    local x5, y5 = getNodePos(2, 3)
    local x7, y7 = getNodePos(3, 1)
    local x8, y8 = getNodePos(3, 3)
    local x9, y9 = getNodePos(4, 1)
    local x10, y10 = getNodePos(4, 3)
    local midY12 = (y1 + y4) * 0.5
    table.insert(Connectors, makeLine(f, x1, y1 - 24, x1, midY12))
    table.insert(Connectors, makeLine(f, x4, midY12, x5, midY12))
    table.insert(Connectors, makeLine(f, x4, midY12, x4, y4 + 24))
    table.insert(Connectors, makeLine(f, x5, midY12, x5, y5 + 24))
    table.insert(Connectors, makeLine(f, x4, y4 - 24, x7, y7 + 24))
    table.insert(Connectors, makeLine(f, x5, y5 - 24, x8, y8 + 24))
    table.insert(Connectors, makeLine(f, x7, y7 - 24, x9, y9 + 24))
    table.insert(Connectors, makeLine(f, x8, y8 - 24, x10, y10 + 24))
    table.insert(Connectors, makeLine(f, x9 + 28, y9, x10 - 28, y10, 0.75, 0.20, 0.20, 0.75))
    local exclLbl = f:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    exclLbl:SetPoint("CENTER", f, "TOPLEFT", (x9 + x10) * 0.5, y9 + 12)
    exclLbl:SetText("|cffAA2222二选一互斥|r")

    for idx = 1, 10 do
        local b = CreateFrame("Button", "SoulcorePage4NodeBtn" .. idx, f)
        b:SetWidth(48)
        b:SetHeight(48)
        b:RegisterForClicks("LeftButtonUp")

        b.bg = b:CreateTexture(nil, "BACKGROUND")
        b.bg:SetAllPoints(b)
        b.bg:SetTexture("Interface\\Buttons\\UI-Quickslot2")
        b.bg:SetTexCoord(0.15, 0.85, 0.15, 0.85)

        b.icon = b:CreateTexture(nil, "ARTWORK")
        b.icon:SetWidth(40)
        b.icon:SetHeight(40)
        b.icon:SetPoint("CENTER", b, "CENTER", 0, 0)

        b.border = b:CreateTexture(nil, "OVERLAY")
        b.border:SetWidth(54)
        b.border:SetHeight(54)
        b.border:SetPoint("CENTER", b, "CENTER", 0, 0)
        b.border:SetTexture("Interface\\Buttons\\UI-ActionButton-Border")
        b.border:SetBlendMode("ADD")

        b.rankBg = b:CreateTexture(nil, "OVERLAY")
        b.rankBg:SetTexture(0.05, 0.03, 0.02, 0.88)
        b.rankBg:SetWidth(34)
        b.rankBg:SetHeight(14)
        b.rankBg:SetPoint("BOTTOMRIGHT", b, "BOTTOMRIGHT", 4, -4)

        b.rankTxt = b:CreateFontString(nil, "OVERLAY", "GameFontHighlightSmall")
        b.rankTxt:SetPoint("CENTER", b.rankBg, "CENTER", 0, 0)

        b.nameTxt = b:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
        b.nameTxt:SetPoint("TOP", b, "BOTTOM", 0, -6)
        b.nameTxt:SetWidth(116)
        b.nameTxt:SetTextColor(0.18, 0.11, 0.04)

        b:SetScript("OnEnter", function(self)
            if not self.nodeDef then return end
            GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
            GameTooltip:ClearLines()
            local nd = self.nodeDef
            local rk = self.curRank or 0
            GameTooltip:AddLine(string.format("%s (%d/%d)", nd.name, rk, nd.maxRank), 1, 0.84, 0.25)
            local reqPts = (getCfg() and getCfg().TIER_REQ[nd.tier]) or 0
            GameTooltip:AddLine(string.format("第 %d 层 · 需本页已投 %d 点", nd.tier, reqPts), 0.72, 0.85, 1.0)
            if nd.prereq and nd.prereq > 0 then
                GameTooltip:AddLine("前置连线：上一层关联节点至少 1 点即可解锁", 0.70, 0.95, 0.70)
            end
            if nd.excl and nd.excl > 0 then
                GameTooltip:AddLine("终极基石：与同层另一终极节点二选一互斥", 1.0, 0.45, 0.45)
            end
            GameTooltip:AddLine(" ", 1, 1, 1)
            GameTooltip:AddLine(nd.desc, 1, 0.96, 0.86, true)
            GameTooltip:AddLine(" ", 1, 1, 1)
            if LastState and LastState.isPreviewOnly then
                GameTooltip:AddLine("当前为 20 级预览状态，满 30 级开放加点", 1.0, 0.75, 0.20)
            elseif LastState and LastState.isOverCapLocked then
                GameTooltip:AddLine("总天赋点超额锁定：保留已学效果，洗天赋可恢复", 1.0, 0.35, 0.35)
            elseif self.canLearn then
                GameTooltip:AddLine("左键点击：消耗 1 点原版天赋点立即学习（即时提交）", 0.25, 1.0, 0.35)
            elseif rk >= nd.maxRank then
                GameTooltip:AddLine("已点满", 0.95, 0.85, 0.25)
            else
                GameTooltip:AddLine("暂未满足学习条件", 0.65, 0.65, 0.65)
            end
            GameTooltip:Show()
        end)
        b:SetScript("OnLeave", function() GameTooltip:Hide() end)
        b:SetScript("OnClick", function(self)
            if not self.nodeDef or not LastState then return end
            AIO.Handle("SoulcorePage4", "LearnNode", LastState.activeSpec or 0, self.nodeDef.id)
        end)

        NodeButtons[idx] = b
    end

    FooterTxt = f:CreateFontString(nil, "OVERLAY", "GameFontNormalSmall")
    FooterTxt:SetPoint("BOTTOM", f, "BOTTOM", 0, 18)
    FooterTxt:SetWidth(520)
    FooterTxt:SetTextColor(0.28, 0.18, 0.08)

    Frame = f
    return f
end

local function refreshUI(st)
    if st then LastState = st end
    local s = LastState
    local C = getCfg()
    if not s or not C or not C.TREES then return end
    local tree = C.TREES[s.classId]
    local f = buildFrame()

    if not tree then
        f.titleText:SetText("第 4 页 · 灵魂进阶天赋树")
        HeaderSub:SetText("该职业第 4 页专属天赋树将于下一批开放，敬请期待！")
        BannerTxt:SetText("")
        FooterTxt:SetText("首批黄金样板已开放：死亡骑士（死灵法师）/ 法师（时光编织者）/ 萨满祭司（大地守护者）")
        for i = 1, 10 do NodeButtons[i]:Hide() end
        return
    end

    f.titleText:SetText("第 4 页 · " .. tree.title)
    local specLabel = ((s.activeSpec or 0) == 0) and "主天赋" or "副天赋"
    HeaderSub:SetText(string.format(
        "当前套：%s  |  总预算：%d 点  |  老三页：%d  +  第 4 页：%d / %d  |  剩余：%d 点",
        specLabel, s.cap or 0, s.oldUsed or 0, s.page4Used or 0, C.MAX_POINTS, s.freePoints or 0
    ))

    if s.isOverCapLocked then
        BannerTxt:SetText("|cffCC2222[超额锁定]|r 已花点数高于当前总预算，保留已学效果并锁定加点；可找训练师洗天赋一键全返。")
    elseif s.isPreviewOnly then
        BannerTxt:SetText("|cffB86B00[20 级预览]|r " .. tree.subtitle .. "（满 30 级正式开点）")
    elseif not s.isUnlocked then
        BannerTxt:SetText("|cff666666[尚未解锁]|r 20 级可预览，30 级开点（死亡骑士 55 级出生即开）。")
    elseif (s.page4Used or 0) == 0 then
        BannerTxt:SetText("|cff225522[可投入]|r " .. tree.subtitle .. " · 第 4 页点击即即时提交（老三页预览提交仅作用于老三页）")
    else
        BannerTxt:SetText("|cff1D5C1D[已激活]|r " .. tree.subtitle .. " · 与一期 30 系专精双层自由联动")
    end

    local stateById = {}
    if type(s.nodes) == "table" then
        for _, nv in ipairs(s.nodes) do
            stateById[nv.nodeId] = nv
        end
    end

    for idx, nd in ipairs(tree.nodes) do
        local b = NodeButtons[idx]
        if b then
            local x, y = getNodePos(nd.tier, nd.col)
            b:ClearAllPoints()
            b:SetPoint("CENTER", f, "TOPLEFT", x, y)
            b.nodeDef = nd
            local nv = stateById[nd.id]
            local rk = (nv and nv.currentRank) or 0
            local unlocked = (nv and nv.unlocked) and true or false
            b.curRank = rk
            b.canLearn = unlocked and s.isUnlocked and (not s.isPreviewOnly) and (not s.isOverCapLocked)
                and (rk < nd.maxRank) and ((s.freePoints or 0) > 0) and ((s.page4Used or 0) < C.MAX_POINTS)

            b.icon:SetTexture("Interface\\Icons\\" .. nd.icon)
            b.rankTxt:SetText(string.format("%d/%d", rk, nd.maxRank))
            b.nameTxt:SetText(nd.name)

            if rk >= nd.maxRank then
                b.icon:SetDesaturated(false)
                b.icon:SetVertexColor(1, 1, 1)
                b.border:SetVertexColor(1.0, 0.82, 0.15, 0.95)
                b.rankTxt:SetTextColor(1.0, 0.85, 0.20)
            elseif rk > 0 then
                b.icon:SetDesaturated(false)
                b.icon:SetVertexColor(1, 1, 1)
                b.border:SetVertexColor(0.25, 0.95, 0.35, 0.90)
                b.rankTxt:SetTextColor(0.35, 1.0, 0.40)
            elseif b.canLearn then
                b.icon:SetDesaturated(false)
                b.icon:SetVertexColor(0.95, 0.95, 0.95)
                b.border:SetVertexColor(0.40, 0.85, 1.0, 0.70)
                b.rankTxt:SetTextColor(0.85, 0.95, 1.0)
            else
                b.icon:SetDesaturated(true)
                b.icon:SetVertexColor(0.55, 0.55, 0.55)
                b.border:SetVertexColor(0.35, 0.35, 0.35, 0.35)
                b.rankTxt:SetTextColor(0.65, 0.65, 0.65)
            end
            b:Show()
        end
    end

    FooterTxt:SetText("与原版老三页共用总天赋点 · 双天赋各自独立保存 · 洗天赋时「老三页 + 第 4 页」一键全额返还")
end

local function tryDock()
    if DockBtn or not PlayerTalentFrame then return end
    local btn = CreateFrame("Button", "SoulcorePage4DockBtn", PlayerTalentFrame, "UIPanelButtonTemplate")
    btn:SetWidth(96)
    btn:SetHeight(22)
    if _G.SoulcoreSpecDockBtn then
        btn:SetPoint("RIGHT", _G.SoulcoreSpecDockBtn, "LEFT", -6, 0)
    else
        btn:SetPoint("TOPRIGHT", PlayerTalentFrame, "TOPRIGHT", -154, -40)
    end
    btn:SetText("第4页·进阶")
    btn:SetScript("OnClick", function()
        local f = buildFrame()
        if f:IsShown() then
            f:Hide()
        else
            requestSync(true, true)
        end
    end)
    DockBtn = btn

    PlayerTalentFrame:HookScript("OnShow", function()
        requestSync(false, false)
    end)

    if StaticPopupDialogs and StaticPopupDialogs["CONFIRM_TALENT_WIPE"] then
        local origOnShow = StaticPopupDialogs["CONFIRM_TALENT_WIPE"].OnShow
        StaticPopupDialogs["CONFIRM_TALENT_WIPE"].OnShow = function(self, ...)
            if origOnShow then origOnShow(self, ...) end
            if LastState and (LastState.page4Used or 0) > 0 and self.text then
                local cur = self.text:GetText() or ""
                local note = string.format("\n|cffFFD24A（本次洗天赋将一并返还：老三页 %d 点 + 第 4 页灵魂进阶 %d 点）|r",
                    LastState.oldUsed or 0, LastState.page4Used or 0)
                if not string.find(cur, "第 4 页灵魂进阶", 1, true) then
                    self.text:SetText(cur .. note)
                end
            end
        end
    end
end

_G.SoulcorePage4OnConfigReady = function()
    if LastState ~= nil then
        local shouldOpen = PendingOpen
        PendingOpen = false
        refreshUI(LastState)
        if shouldOpen and Frame then Frame:Show() end
    end
end

local Handlers = AIO.AddHandlers("SoulcorePage4", {})

function Handlers.Sync(player, state, openUI)
    LastState = state
    local C = getCfg()
    if not C or not C.TREES then
        if openUI then PendingOpen = true end
        return
    end
    local shouldOpen = openUI or PendingOpen
    PendingOpen = false
    refreshUI(state)
    if shouldOpen and Frame then Frame:Show() end
end

function Handlers.LearnResult(player, errCode, state)
    if state then
        LastState = state
        refreshUI(state)
    end
    local C = getCfg()
    local msg = (C and C.ERROR_TEXT and C.ERROR_TEXT[errCode]) or tostring(errCode)
    if errCode == "OK" then
        DEFAULT_CHAT_FRAME:AddMessage("|cff55FF55[灵魂进阶]|r " .. msg)
    else
        DEFAULT_CHAT_FRAME:AddMessage("|cffFF5555[灵魂进阶]|r " .. msg)
    end
end

local Loader = CreateFrame("Frame")
Loader:RegisterEvent("ADDON_LOADED")
Loader:RegisterEvent("PLAYER_ENTERING_WORLD")
Loader:RegisterEvent("ACTIVE_TALENT_GROUP_CHANGED")
Loader:RegisterEvent("CHARACTER_POINTS_CHANGED")
Loader:SetScript("OnEvent", function(_, ev, arg1)
    if ev == "ADDON_LOADED" and arg1 == "Blizzard_TalentUI" then
        tryDock()
    elseif ev == "PLAYER_ENTERING_WORLD" then
        tryDock()
        requestSync(false, true)
    elseif ev == "ACTIVE_TALENT_GROUP_CHANGED" or ev == "CHARACTER_POINTS_CHANGED" then
        if Frame and Frame:IsShown() then
            requestSync(false, false)
        end
    end
end)

SLASH_SOULCOREPAGE41 = "/page4"
SLASH_SOULCOREPAGE42 = "/进阶天赋"
SlashCmdList["SOULCOREPAGE4"] = function()
    requestSync(true, true)
end

tryDock()
requestSync(false, false)
