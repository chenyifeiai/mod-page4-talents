-- ============================================================================
-- Soulcore Phase 2 Page 4 Talents Shared UI Config — 01_Page4Talent_Config.lua
-- Shared Server+Client via AIO (DO NOT return on AIO.AddAddon()!)
-- Node IDs & Page4LearnError (20/20) strictly aligned with Page4TalentDefs.h,
-- per-rank numbers strictly aligned with Page4TalentCoefficients.h.
-- ============================================================================

local AIO = AIO or require("AIO")
AIO.AddAddon()

local C = {}
C.VERSION = "step3-all10-native-wotlk-v3"
C.AIO_NAMESPACE = "SoulcorePage4"
C.AIO_MESSAGES = {
    RequestSync = "RequestSync",
    LearnNode   = "LearnNode",
    Sync        = "Sync",
    LearnResult = "LearnResult",
}
C.MAX_POINTS = 20
C.PREVIEW_LEVEL = 20
C.UNLOCK_LEVEL = 30
C.DK_UNLOCK_LEVEL = 55
C.TIER_REQ = { [1] = 0, [2] = 5, [3] = 10, [4] = 15 }

-- All 10 classes' 4th-spec metadata (aligned with SkillLine.dbc 901..910)
C.CLASS_META = {
    [1]  = { skillId = 901, shortTab = "角斗", title = "角斗士",     bgTexture = "WarriorProtection" },
    [2]  = { skillId = 902, shortTab = "神裁", title = "神圣裁决",   bgTexture = "PaladinCombat" },
    [3]  = { skillId = 903, shortTab = "兽王", title = "兽王游侠",   bgTexture = "HunterBeastMastery" },
    [4]  = { skillId = 904, shortTab = "剑舞", title = "影剑客",     bgTexture = "RogueCombat" },
    [5]  = { skillId = 905, shortTab = "炽天", title = "炽天使",     bgTexture = "PriestHoly" },
    [6]  = { skillId = 906, shortTab = "死灵", title = "死灵法师",   bgTexture = "DeathKnightUnholy" },
    [7]  = { skillId = 907, shortTab = "大地", title = "大地守护者", bgTexture = "ShamanEnhancement" },
    [8]  = { skillId = 908, shortTab = "时光", title = "时光编织者", bgTexture = "MageArcane" },
    [9]  = { skillId = 909, shortTab = "黑魔", title = "黑暗神格",   bgTexture = "WarlockSummoning" },
    [11] = { skillId = 910, shortTab = "树灵", title = "古树守卫",   bgTexture = "DruidBalance" },
}

C.ERROR_TEXT = {
    OK                    = "学习成功！",
    MODULE_DISABLED       = "该天赋系当前未开启。",
    INVALID_PLAYER        = "角色状态异常，请稍后重试。",
    RANDOM_BOT_DENIED     = "无法学习该天赋。",
    HEADLESS_WRITE_DENIED = "随从状态下无法修改天赋，请切回当前角色操作。",
    UNKNOWN_NODE          = "未知天赋。",
    WRONG_CLASS           = "该天赋不属于当前职业。",
    LEVEL_LOCKED          = "角色等级不足（满30级解锁，死亡骑士55级解锁）。",
    LEVEL_LOCKED_PREVIEW  = "满30级后方可投入点数。",
    INACTIVE_SPEC_DENIED  = "请先激活当前天赋套后再投入点数。",
    SPEC_FROZEN           = "当前天赋数据正在同步，请重新登录后再试。",
    COOLDOWN_ACTIVE       = "操作过于频繁，请稍候再试。",
    OVER_CAP_LOCKED       = "已投入点数超出上限，请找职业训练师遗忘天赋后重新分配。",
    NO_FREE_POINTS        = "剩余可用天赋点数不足。",
    PAGE4_CAP_REACHED     = "本系最多只能投入20点天赋。",
    NODE_MAX_RANK         = "该天赋已达最高等级。",
    TIER_THRESHOLD_NOT_MET= "本系已投入的天赋点数不足以解锁该层。",
    PREREQ_NOT_MET        = "需要先学习前置天赋。",
    EXCLUSIVE_CONFLICT    = "无法同时学习同层的两个终极天赋。",
    DB_COMMIT_FAILED      = "天赋保存失败，请稍后重试。",
}

C.TREES = {
    -- ========================================================================
    -- 战士 (CLASS_WARRIOR = 1): 角斗士
    -- ========================================================================
    [1] = {
        title = "角斗士",
        shortTab = "角斗",
        bgTexture = "WarriorProtection",
        subtitle = "单手武器与盾牌猛攻专精",
        themeColor = { 0.78, 0.61, 0.43 },
        nodes = {
            {
                id = 101, slot = 1, tier = 1, col = 2, maxRank = 1, prereq = 0, excl = 0,
                icon = "Ability_Warrior_SwordandBoard",
                name = "角斗誓约",
                spellMeta = { left = "15点怒气", right = "0-30码射程", line2Left = "瞬发", line2Right = "15秒冷却时间" },
                ranks = {
                    "当你装备单手武器与盾牌时，激活角斗姿态：盾牌猛击、复仇、毁灭打击与英勇打击造成的伤害提高35%（卸下盾牌立即失效；造成的威胁值降低35%，受到的所有伤害提高5%）。\n\n同时学会盾牌冲锋，举盾猛冲向敌方目标造成物理伤害，并使你在接下来6秒内造成的剑盾技能伤害提高20%。",
                },
            },
            {
                id = 102, slot = 2, tier = 1, col = 1, maxRank = 3, prereq = 0, excl = 0,
                icon = "Ability_Warrior_ShieldMastery",
                name = "重盾专精",
                ranks = {
                    "角斗姿态下，施放盾牌猛击或毁灭打击后为你返还2点怒气。",
                    "角斗姿态下，施放盾牌猛击或毁灭打击后为你返还4点怒气。",
                    "角斗姿态下，施放盾牌猛击或毁灭打击后为你返还6点怒气。",
                },
            },
            {
                id = 103, slot = 3, tier = 1, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Ability_Warrior_ShieldBash",
                name = "铁血步法",
                ranks = {
                    "角斗姿态下，施放雷霆一击后也会为你激发3秒的角斗猛攻效果，使剑盾技能伤害提高20%。",
                    "角斗姿态下，施放雷霆一击后为你激发完整的6秒角斗猛攻效果，使剑盾技能伤害提高20%。",
                },
            },
            {
                id = 104, slot = 4, tier = 2, col = 2, maxRank = 3, prereq = 101, excl = 0,
                icon = "Ability_Warrior_Devastate",
                name = "连环盾击",
                ranks = {
                    "角斗姿态下，施放毁灭打击或复仇时有20%的几率重置盾牌猛击的冷却时间，并获得5点怒气（每6秒最多触发一次）。",
                    "角斗姿态下，施放毁灭打击或复仇时有35%的几率重置盾牌猛击的冷却时间，并获得5点怒气（每6秒最多触发一次）。",
                    "角斗姿态下，施放毁灭打击或复仇时有50%的几率重置盾牌猛击的冷却时间，并获得5点怒气（每6秒最多触发一次）。",
                },
            },
            {
                id = 105, slot = 5, tier = 2, col = 3, maxRank = 3, prereq = 101, excl = 0,
                icon = "INV_Shield_05",
                name = "裂甲盾缘",
                ranks = {
                    "角斗姿态下，你的盾牌猛击与碎盾重击命中时额外附带相当于你攻击强度12%的物理伤害。",
                    "角斗姿态下，你的盾牌猛击与碎盾重击命中时额外附带相当于你攻击强度24%的物理伤害。",
                    "角斗姿态下，你的盾牌猛击与碎盾重击命中时额外附带相当于你攻击强度36%的物理伤害。",
                },
            },
            {
                id = 106, slot = 6, tier = 2, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Ability_Warrior_ShieldBreak",
                name = "碎盾重击",
                spellMeta = { left = "20点怒气", right = "近战范围", line2Left = "瞬发", line2Right = "10秒冷却时间" },
                ranks = {
                    "学会碎盾重击，以盾缘猛击敌方目标，造成400到440点外加攻击强度55%的物理伤害，并在12秒内使目标受到你的剑盾攻击伤害提高4%。",
                    "强化碎盾重击，使其攻击强度加成提高至80%，并在12秒内使目标受到你的剑盾攻击伤害提高8%。",
                },
            },
            {
                id = 107, slot = 7, tier = 3, col = 2, maxRank = 3, prereq = 104, excl = 0,
                icon = "Ability_Warrior_Bloodsurge",
                name = "血沙斗气",
                ranks = {
                    "角斗姿态下，你的核心剑盾技能造成伤害时为你恢复最大生命值的1%并获得2点怒气（每3秒最多触发一次）。",
                    "角斗姿态下，你的核心剑盾技能造成伤害时为你恢复最大生命值的2%并获得4点怒气（每3秒最多触发一次）。",
                    "角斗姿态下，你的核心剑盾技能造成伤害时为你恢复最大生命值的3%并获得6点怒气（每3秒最多触发一次）。",
                },
            },
            {
                id = 108, slot = 8, tier = 3, col = 3, maxRank = 2, prereq = 105, excl = 0,
                icon = "Ability_Warrior_Shockwave",
                name = "震荡盾波",
                ranks = {
                    "角斗姿态下，你的雷霆一击与冲击波造成的伤害提高25%。",
                    "角斗姿态下，你的雷霆一击与冲击波造成的伤害提高50%。",
                },
            },
            {
                id = 109, slot = 9, tier = 4, col = 2, maxRank = 1, prereq = 107, excl = 110,
                icon = "Ability_Warrior_IntensifyRage",
                name = "斯巴达战吼",
                spellMeta = { left = "瞬发", right = "1.5分钟冷却时间" },
                ranks = {
                    "发出震天战吼，立即重置盾牌猛击的冷却时间。在接下来的12秒内，你的近战攻击速度提高25%，造成的物理伤害提高20%，但受到的所有伤害提高10%。",
                },
            },
            {
                id = 110, slot = 10, tier = 4, col = 3, maxRank = 1, prereq = 108, excl = 109,
                icon = "INV_BannerPVP_01",
                name = "决斗旌旗",
                spellMeta = { left = "瞬发", right = "2分钟冷却时间" },
                ranks = {
                    "立起角斗士决斗战旗激励自身，立即获得30点怒气，并在15秒内使你造成的物理伤害提高12%，同时免疫缴械与移动减速效果。",
                },
            },
        },
    },

    -- ========================================================================
    -- 圣骑士 (CLASS_PALADIN = 2): 神圣裁决
    -- ========================================================================
    [2] = {
        title = "神圣裁决",
        shortTab = "神裁",
        bgTexture = "PaladinCombat",
        subtitle = "远距离神圣法术轰击专精",
        themeColor = { 0.96, 0.55, 0.73 },
        nodes = {
            {
                id = 201, slot = 1, tier = 1, col = 2, maxRank = 1, prereq = 0, excl = 0,
                icon = "Spell_Holy_SurgeOfLight",
                name = "裁决圣典",
                spellMeta = { left = "8%基础法力值", right = "30码射程", line2Left = "1.5秒施法时间" },
                ranks = {
                    "学会远程法术圣光裁决箭，向敌方目标发射凝聚的圣光箭矢，造成490到570点神圣伤害，并在目标身上刻下1层圣光烙印（最多叠加3层，持续12秒）。\n\n同时使你的每点力量转化为0.85点神圣法术强度，施放审判为你恢复最大法力值的3%；但你的近战普通攻击伤害降低55%，十字军打击与神圣风暴伤害降低45%（对玩家造成的神圣伤害降低8%）。",
                },
            },
            {
                id = 202, slot = 2, tier = 1, col = 1, maxRank = 3, prereq = 0, excl = 0,
                icon = "Ability_Paladin_EnlightenedJudgements",
                name = "圣火箭弦",
                ranks = {
                    "你的圣光裁决箭命中目标时为你恢复最大法力值的1%。",
                    "你的圣光裁决箭命中目标时为你恢复最大法力值的2%。",
                    "你的圣光裁决箭命中目标时为你恢复最大法力值的3%。",
                },
            },
            {
                id = 203, slot = 3, tier = 1, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Holy_HolySmite",
                name = "光棱折射",
                ranks = {
                    "你的圣光裁决箭命中时有35%的几率折射出光棱弹片，对目标追加相当于本次伤害12.5%的神圣伤害。",
                    "你的圣光裁决箭命中时有35%的几率折射出光棱弹片，对目标追加相当于本次伤害25%的神圣伤害。",
                },
            },
            {
                id = 204, slot = 4, tier = 2, col = 2, maxRank = 3, prereq = 201, excl = 0,
                icon = "Ability_Paladin_JudgementRed",
                name = "远距审判官",
                ranks = {
                    "你的审判与愤怒之锤造成的神圣伤害提高8%，且施放审判后有35%的几率立即重置驱邪术的冷却时间。",
                    "你的审判与愤怒之锤造成的神圣伤害提高16%，且施放审判后有70%的几率立即重置驱邪术的冷却时间。",
                    "你的审判与愤怒之锤造成的神圣伤害提高24%，且施放审判后有100%的几率立即重置驱邪术的冷却时间。",
                },
            },
            {
                id = 205, slot = 5, tier = 2, col = 3, maxRank = 3, prereq = 201, excl = 0,
                icon = "Spell_Holy_SearingLight",
                name = "烙印贯通",
                ranks = {
                    "目标身上的每层圣光烙印使其受到你的神圣法术伤害提高3%（满3层提高9%）。",
                    "目标身上的每层圣光烙印使其受到你的神圣法术伤害提高5%（满3层提高15%）。",
                    "目标身上的每层圣光烙印使其受到你的神圣法术伤害提高7%（满3层提高21%）。",
                },
            },
            {
                id = 206, slot = 6, tier = 2, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Holy_AvengersShield",
                name = "破晓圣枪",
                spellMeta = { left = "10%基础法力值", right = "30码射程", line2Left = "瞬发法术", line2Right = "10秒冷却时间" },
                ranks = {
                    "学会破晓圣枪，向目标投掷圣光长枪造成500到560点外加65%法术强度的神圣伤害；若目标带有3层圣光烙印，则消耗所有烙印使本次伤害提高45%。",
                    "强化破晓圣枪，使其法术强度加成提高至95%，并在命中时为你恢复最大法力值的4%。",
                },
            },
            {
                id = 207, slot = 7, tier = 3, col = 2, maxRank = 3, prereq = 204, excl = 0,
                icon = "Ability_Paladin_SheathofLight",
                name = "圣辉共鸣",
                ranks = {
                    "你对距离12码以外的目标造成的神圣法术伤害提高4%。",
                    "你对距离12码以外的目标造成的神圣法术伤害提高8%。",
                    "你对距离12码以外的目标造成的神圣法术伤害提高12%。",
                },
            },
            {
                id = 208, slot = 8, tier = 3, col = 3, maxRank = 2, prereq = 205, excl = 0,
                icon = "Spell_Holy_DivinePurpose",
                name = "光盾护体",
                ranks = {
                    "施放圣洁护盾或破晓圣枪命中时，为你自身附加持续8秒的圣光壁障，吸收相当于你法术强度45%的伤害（最高不超过最大生命值的16%，每12秒最多触发一次）。",
                    "施放圣洁护盾或破晓圣枪命中时，为你自身附加持续8秒的圣光壁障，吸收相当于你法术强度90%的伤害（最高不超过最大生命值的16%，每12秒最多触发一次）。",
                },
            },
            {
                id = 209, slot = 9, tier = 4, col = 2, maxRank = 1, prereq = 207, excl = 210,
                icon = "Spell_Holy_PowerInfusion",
                name = "天罚光炮",
                spellMeta = { left = "14%基础法力值", right = "30码射程", line2Left = "瞬发法术", line2Right = "1分钟冷却时间" },
                ranks = {
                    "召唤天界光炮轰击敌方目标及其周围8码内最多5名敌人，造成740到820点外加95%法术强度的神圣伤害，并使其移动速度降低30%，持续6秒。",
                },
            },
            {
                id = 210, slot = 10, tier = 4, col = 3, maxRank = 1, prereq = 208, excl = 209,
                icon = "Spell_Holy_AvengineWrath",
                name = "大审判官形态",
                spellMeta = { left = "瞬发法术", right = "1.5分钟冷却时间" },
                ranks = {
                    "化身为光辉大审判官，持续12秒。立即重置破晓圣枪与驱邪术的冷却时间，持续期间你的施法速度提高30%，造成的神圣伤害提高18%。效果结束时你将陷入6秒的圣光过载，移动速度降低15%。",
                },
            },
        },
    },

    -- ========================================================================
    -- 猎人 (CLASS_HUNTER = 3): 兽王游侠
    -- ========================================================================
    [3] = {
        title = "兽王游侠",
        shortTab = "兽王",
        bgTexture = "HunterBeastMastery",
        subtitle = "双持近战与野兽协同专精",
        themeColor = { 0.67, 0.83, 0.45 },
        nodes = {
            {
                id = 301, slot = 1, tier = 1, col = 2, maxRank = 1, prereq = 0, excl = 0,
                icon = "Ability_DualWield",
                name = "莫克纳萨双刃",
                spellMeta = { left = "6%基础法力值", right = "近战范围", line2Left = "瞬发", line2Right = "6秒冷却时间" },
                ranks = {
                    "当你双持近战武器时，激活兽王游侠姿态：近战普通攻击、猛禽一击与猫鼬撕咬造成的伤害提高35%，近战攻击命中每3秒为你恢复最大法力值的2%（卸下双持武器立即失效；所有远程弓弩枪械射击技能造成的伤害降低55%）。\n\n同时学会侧翼打击，与你的宠物同时猛击目标造成物理伤害，并使你与宠物造成的伤害提高15%，持续6秒。",
                },
            },
            {
                id = 302, slot = 2, tier = 1, col = 1, maxRank = 3, prereq = 0, excl = 0,
                icon = "Ability_Hunter_FerociousInspiration",
                name = "野性合击",
                ranks = {
                    "兽王游侠姿态下，你的侧翼打击、猛禽一击与猫鼬撕咬伤害提高6%，且侧翼打击命中时为你与宠物恢复最大生命值的1.5%。",
                    "兽王游侠姿态下，你的侧翼打击、猛禽一击与猫鼬撕咬伤害提高12%，且侧翼打击命中时为你与宠物恢复最大生命值的3%。",
                    "兽王游侠姿态下，你的侧翼打击、猛禽一击与猫鼬撕咬伤害提高18%，且侧翼打击命中时为你与宠物恢复最大生命值的4.5%。",
                },
            },
            {
                id = 303, slot = 3, tier = 1, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Ability_Hunter_CatlikeReflexes",
                name = "游侠韧皮",
                ranks = {
                    "兽王游侠姿态下，你受到的所有伤害降低5%。",
                    "兽王游侠姿态下，你受到的所有伤害降低10%。",
                },
            },
            {
                id = 304, slot = 4, tier = 2, col = 2, maxRank = 3, prereq = 301, excl = 0,
                icon = "Ability_Gouge",
                name = "撕裂双爪",
                ranks = {
                    "兽王游侠姿态下，你的侧翼打击、猛禽一击与猫鼬撕咬额外附带相当于你攻击强度15%的撕裂物理伤害。",
                    "兽王游侠姿态下，你的侧翼打击、猛禽一击与猫鼬撕咬额外附带相当于你攻击强度30%的撕裂物理伤害。",
                    "兽王游侠姿态下，你的侧翼打击、猛禽一击与猫鼬撕咬额外附带相当于你攻击强度45%的撕裂物理伤害。",
                },
            },
            {
                id = 305, slot = 5, tier = 2, col = 3, maxRank = 3, prereq = 301, excl = 0,
                icon = "Ability_Hunter_KillCommand",
                name = "兽群呼应",
                ranks = {
                    "施放猛禽一击或猫鼬撕咬时，有20%的几率立即重置杀戮命令的冷却时间、使侧翼打击冷却时间缩短1.5秒，并为宠物恢复15点集中值（每4秒最多触发一次）。",
                    "施放猛禽一击或猫鼬撕咬时，有35%的几率立即重置杀戮命令的冷却时间、使侧翼打击冷却时间缩短1.5秒，并为宠物恢复15点集中值（每4秒最多触发一次）。",
                    "施放猛禽一击或猫鼬撕咬时，有50%的几率立即重置杀戮命令的冷却时间、使侧翼打击冷却时间缩短1.5秒，并为宠物恢复15点集中值（每4秒最多触发一次）。",
                },
            },
            {
                id = 306, slot = 6, tier = 2, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Ability_Whirlwind",
                name = "荒野旋斩",
                spellMeta = { left = "8%基础法力值", right = "瞬发", line2Right = "8秒冷却时间" },
                ranks = {
                    "学会荒野旋斩，挥舞双刃横扫周围8码内最多4名敌人，造成290到330点外加42%攻击强度的物理伤害，并为在场宠物恢复其最大生命值的5%。",
                    "强化荒野旋斩，使其攻击强度加成提高至62%，并为在场宠物恢复其最大生命值的10%。",
                },
            },
            {
                id = 307, slot = 7, tier = 3, col = 2, maxRank = 3, prereq = 304, excl = 0,
                icon = "Ability_Hunter_BeastMastery",
                name = "血脉狂猎",
                ranks = {
                    "当你的宠物存活且处于你周围15码范围内时，你造成的近战物理伤害提高4%。",
                    "当你的宠物存活且处于你周围15码范围内时，你造成的近战物理伤害提高8%。",
                    "当你的宠物存活且处于你周围15码范围内时，你造成的近战物理伤害提高12%。",
                },
            },
            {
                id = 308, slot = 8, tier = 3, col = 3, maxRank = 2, prereq = 305, excl = 0,
                icon = "Ability_DualWieldSpecialization",
                name = "猎手反击",
                ranks = {
                    "兽王游侠姿态下，施放威慑时立即为你自身施加持续8秒的野性护盾，吸收相当于你最大生命值10%的伤害。",
                    "兽王游侠姿态下，施放威慑时立即为你自身施加持续8秒的野性护盾，吸收相当于你最大生命值20%的伤害。",
                },
            },
            {
                id = 309, slot = 9, tier = 4, col = 2, maxRank = 1, prereq = 307, excl = 310,
                icon = "Ability_Hunter_BeastWithin",
                name = "雷克萨战嚎",
                spellMeta = { left = "瞬发", right = "1.5分钟冷却时间" },
                ranks = {
                    "发出莫克纳萨战嚎，持续12秒。立即重置侧翼打击与杀戮命令的冷却时间，持续期间你的近战攻击速度提高25%，你与在场宠物造成的物理伤害提高15%。",
                },
            },
            {
                id = 310, slot = 10, tier = 4, col = 3, maxRank = 1, prereq = 308, excl = 309,
                icon = "Ability_Mount_JungleTiger",
                name = "荒野奔袭",
                spellMeta = { left = "8%基础法力值", right = "0-30码射程", line2Left = "瞬发", line2Right = "45秒冷却时间" },
                ranks = {
                    "携野兽之势猛扑向敌方目标，造成490到550点外加70%攻击强度的物理伤害，并为你激发6秒的野兽协同增效。",
                },
            },
        },
    },

    -- ========================================================================
    -- 潜行者 (CLASS_ROGUE = 4): 影剑客
    -- ========================================================================
    [4] = {
        title = "影剑客",
        shortTab = "剑舞",
        bgTexture = "RogueCombat",
        subtitle = "双刃闪招剑舞防护专精",
        themeColor = { 1.00, 0.96, 0.41 },
        nodes = {
            {
                id = 401, slot = 1, tier = 1, col = 2, maxRank = 1, prereq = 0, excl = 0,
                icon = "Ability_Rogue_ShadowDance",
                name = "影剑盟约",
                spellMeta = { left = "瞬发", right = "30码射程", line2Right = "8秒冷却时间" },
                ranks = {
                    "当你双持近战武器时，激活影剑守御姿态：受到的伤害降低18%，产生的威胁值提高115%，受到地下城与团队首领近战攻击暴击的几率降低6%（卸下双持武器立即失效；造成的所有伤害降低至输出形态的60%）。\n\n同时学会影袭挑衅，嘲讽敌方目标攻击你。",
                },
            },
            {
                id = 402, slot = 2, tier = 1, col = 1, maxRank = 3, prereq = 0, excl = 0,
                icon = "Ability_Parry",
                name = "剑心铁骨",
                ranks = {
                    "影剑守御姿态下，你受到的所有伤害额外降低3%，受到的治疗效果提高3%。",
                    "影剑守御姿态下，你受到的所有伤害额外降低6%，受到的治疗效果提高6%。",
                    "影剑守御姿态下，你受到的所有伤害额外降低9%，受到的治疗效果提高9%。",
                },
            },
            {
                id = 403, slot = 3, tier = 1, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Ability_Rogue_UnfairAdvantage",
                name = "借力回气",
                ranks = {
                    "影剑守御姿态下，受到攻击时为你恢复5点能量，并对攻击者产生额外的威胁值（每2秒最多触发一次）。",
                    "影剑守御姿态下，受到攻击时为你恢复10点能量，并对攻击者产生额外的威胁值（每2秒最多触发一次）。",
                },
            },
            {
                id = 404, slot = 4, tier = 2, col = 2, maxRank = 3, prereq = 401, excl = 0,
                icon = "Ability_Rogue_FanofKnives",
                name = "旋刃群嘲",
                ranks = {
                    "影剑守御姿态下，施放刀扇为你返还5点能量并引发影刃风暴，对周围8码内最多6名敌人造成高额威胁值，并使其近战攻击速度降低10%，持续15秒。",
                    "影剑守御姿态下，施放刀扇为你返还10点能量并引发影刃风暴，对周围8码内最多6名敌人造成更高威胁值，并使其近战攻击速度降低10%，持续15秒。",
                    "影剑守御姿态下，施放刀扇为你返还15点能量并引发影刃风暴，对周围8码内最多6名敌人造成极高威胁值，并使其近战攻击速度降低10%，持续15秒。",
                },
            },
            {
                id = 405, slot = 5, tier = 2, col = 3, maxRank = 3, prereq = 401, excl = 0,
                icon = "Spell_Shadow_NetherCloak",
                name = "剑幕护盾",
                spellMeta = { left = "25点能量", right = "瞬发", line2Right = "10秒冷却时间" },
                ranks = {
                    "学会剑幕护盾，展开持续10秒的护盾，吸收380点外加攻击强度90%的伤害（最高不超过最大生命值的22%）；施放终结技时也会自动刷新该护盾。",
                    "使剑幕护盾的攻击强度吸收加成提高至130%（最高不超过最大生命值的22%）；施放终结技时也会自动刷新该护盾。",
                    "使剑幕护盾的攻击强度吸收加成提高至170%（最高不超过最大生命值的22%）；施放终结技时也会自动刷新该护盾。",
                },
            },
            {
                id = 406, slot = 6, tier = 2, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Ability_Rogue_Feint",
                name = "影步卸力",
                ranks = {
                    "影剑守御姿态下，施放佯攻改为对当前目标产生高额威胁值，并使你在接下来6秒内受到的所有伤害降低8%。",
                    "影剑守御姿态下，施放佯攻改为对当前目标产生高额威胁值，并使你在接下来6秒内受到的所有伤害降低16%。",
                },
            },
            {
                id = 407, slot = 7, tier = 3, col = 2, maxRank = 3, prereq = 404, excl = 0,
                icon = "Ability_Rogue_HungerforBlood",
                name = "饮血剑舞",
                ranks = {
                    "影剑守御姿态下，施放邪恶攻击、毁伤、出血、背刺或鬼魅攻击时为你恢复最大生命值的1.2%（每3秒最多触发一次）。",
                    "影剑守御姿态下，施放邪恶攻击、毁伤、出血、背刺或鬼魅攻击时为你恢复最大生命值的2.4%（每3秒最多触发一次）。",
                    "影剑守御姿态下，施放邪恶攻击、毁伤、出血、背刺或鬼魅攻击时为你恢复最大生命值的3.6%（每3秒最多触发一次）。",
                },
            },
            {
                id = 408, slot = 8, tier = 3, col = 3, maxRank = 2, prereq = 405, excl = 0,
                icon = "Ability_CheapShot",
                name = "封喉截脉",
                ranks = {
                    "强化你的剑舞身法，使剑幕护盾与影步卸力在应对首领法术冲击时保持严密防护。",
                    "进一步精进封喉截脉，全面巩固影剑客在持续高压战斗中的护盾衔接。",
                },
            },
            {
                id = 409, slot = 9, tier = 4, col = 2, maxRank = 1, prereq = 407, excl = 410,
                icon = "Ability_Rogue_Shadowstep",
                name = "幻影残像",
                spellMeta = { left = "瞬发", right = "2分钟冷却时间" },
                ranks = {
                    "化出重重剑舞残像守护全身，持续10秒。使你受到的所有伤害降低35%，招架几率提高20%，并免疫昏迷效果。",
                },
            },
            {
                id = 410, slot = 10, tier = 4, col = 3, maxRank = 1, prereq = 408, excl = 409,
                icon = "Ability_Rogue_BladeTwisting",
                name = "赤红剑域",
                spellMeta = { left = "瞬发", right = "2分钟冷却时间" },
                ranks = {
                    "在脚下展开赤红剑域，立即为你恢复最大生命值的20%，激发一次影刃风暴吸引周围敌人仇恨，并使你的最大生命值提高20%，持续12秒。",
                },
            },
        },
    },

    -- ========================================================================
    -- 牧师 (CLASS_PRIEST = 5): 炽天使
    -- ========================================================================
    [5] = {
        title = "炽天使",
        shortTab = "炽天",
        bgTexture = "PriestHoly",
        subtitle = "纯白神圣烈焰输出专精",
        themeColor = { 1.00, 1.00, 1.00 },
        nodes = {
            {
                id = 501, slot = 1, tier = 1, col = 2, maxRank = 1, prereq = 0, excl = 0,
                icon = "Spell_Holy_GuardianSpirit",
                name = "炽天圣约",
                spellMeta = { left = "9%基础法力值", right = "30码射程", line2Left = "瞬发法术", line2Right = "8秒冷却时间" },
                ranks = {
                    "沐浴纯白圣光常驻激活炽天圣辉：你造成的所有神圣攻击法术伤害提高30%，每点精神转化为0.55点神圣法术强度；但你无法进入暗影形态，造成的暗影伤害降低40%，对其他友方目标造成的治疗效果降低40%（对玩家造成的神圣伤害降低8%）。\n\n同时学会炽天圣枪，向敌方目标投出圣焰长枪造成神圣伤害；对带有你神圣之火的目标额外造成35%伤害。",
                },
            },
            {
                id = 502, slot = 2, tier = 1, col = 1, maxRank = 3, prereq = 0, excl = 0,
                icon = "Spell_Holy_HolySmite",
                name = "圣言咏唱",
                ranks = {
                    "你的神圣攻击法术命中敌人时为你恢复最大法力值的1%（每3秒最多触发一次）。",
                    "你的神圣攻击法术命中敌人时为你恢复最大法力值的2%（每3秒最多触发一次）。",
                    "你的神圣攻击法术命中敌人时为你恢复最大法力值的3%（每3秒最多触发一次）。",
                },
            },
            {
                id = 503, slot = 3, tier = 1, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Holy_PowerWordShield",
                name = "光羽护身",
                ranks = {
                    "施放真言术：盾时，额外为你自身附加持续8秒的光羽护盾，吸收相当于你法术强度25%的伤害（每10秒最多触发一次）。",
                    "施放真言术：盾时，额外为你自身附加持续8秒的光羽护盾，吸收相当于你法术强度50%的伤害（每10秒最多触发一次）。",
                },
            },
            {
                id = 504, slot = 4, tier = 2, col = 2, maxRank = 3, prereq = 501, excl = 0,
                icon = "Spell_Holy_SearingLight",
                name = "净火燎原",
                ranks = {
                    "你的惩击命中带有你神圣之火的目标时，使神圣之火持续时间延长2秒，并立即附加相当于法术强度18%的神圣灼烧伤害。",
                    "你的惩击命中带有你神圣之火的目标时，使神圣之火持续时间延长2秒，并立即附加相当于法术强度32%的神圣灼烧伤害。",
                    "你的惩击命中带有你神圣之火的目标时，使神圣之火持续时间延长2秒，并立即附加相当于法术强度46%的神圣灼烧伤害。",
                },
            },
            {
                id = 505, slot = 5, tier = 2, col = 3, maxRank = 3, prereq = 501, excl = 0,
                icon = "Spell_Holy_Penance",
                name = "苦修审讯",
                ranks = {
                    "苦修对敌方目标造成的神圣伤害额外提高12%，且施放进攻苦修时有35%的几率立即重置炽天圣枪的冷却时间。",
                    "苦修对敌方目标造成的神圣伤害额外提高24%，且施放进攻苦修时有70%的几率立即重置炽天圣枪的冷却时间。",
                    "苦修对敌方目标造成的神圣伤害额外提高36%，且施放进攻苦修时有100%的几率立即重置炽天圣枪的冷却时间。",
                },
            },
            {
                id = 506, slot = 6, tier = 2, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Holy_HolyNova",
                name = "圣罚新星",
                spellMeta = { left = "12%基础法力值", right = "30码射程", line2Left = "瞬发法术", line2Right = "12秒冷却时间" },
                ranks = {
                    "学会圣罚新星，在30码内的敌方目标位置引爆圣洁天罚，对目标及其周围8码内最多5名敌人造成410到470点外加55%法术强度的神圣伤害。",
                    "强化圣罚新星，使其法术强度加成提高至80%。",
                },
            },
            {
                id = 507, slot = 7, tier = 3, col = 2, maxRank = 3, prereq = 504, excl = 0,
                icon = "Spell_Holy_DivineIllumination",
                name = "光涌瞬击",
                ranks = {
                    "你的神圣之火与炽天圣枪命中敌人时，有15%的几率使你下一次惩击造成的伤害额外提高25%。",
                    "你的神圣之火与炽天圣枪命中敌人时，有30%的几率使你下一次惩击造成的伤害额外提高25%。",
                    "你的神圣之火与炽天圣枪命中敌人时，有45%的几率使你下一次惩击造成的伤害额外提高25%。",
                },
            },
            {
                id = 508, slot = 8, tier = 3, col = 3, maxRank = 2, prereq = 505, excl = 0,
                icon = "Spell_Holy_TestOfFaith",
                name = "圣洁烙印",
                ranks = {
                    "使你的神圣攻击法术产生的威胁值降低20%，且炽天圣枪对生命值低于35%的目标造成的伤害提高15%。",
                    "使你的神圣攻击法术产生的威胁值降低40%，且炽天圣枪对生命值低于35%的目标造成的伤害提高30%。",
                },
            },
            {
                id = 509, slot = 9, tier = 4, col = 2, maxRank = 1, prereq = 507, excl = 510,
                icon = "Spell_Holy_SummonLightwell",
                name = "六翼炽天使",
                spellMeta = { left = "瞬发法术", right = "1.5分钟冷却时间" },
                ranks = {
                    "展开六翼炽天光辉，持续15秒。立即重置炽天圣枪的冷却时间，持续期间你的施法速度提高20%，造成的神圣伤害提高22%。",
                },
            },
            {
                id = 510, slot = 10, tier = 4, col = 3, maxRank = 1, prereq = 508, excl = 509,
                icon = "Spell_Holy_SearingLightPriest",
                name = "圣焰天降",
                spellMeta = { left = "14%基础法力值", right = "30码射程", line2Left = "瞬发法术", line2Right = "1分钟冷却时间" },
                ranks = {
                    "在敌方目标身上降下天界圣焰光柱，造成780到860点外加100%法术强度的神圣伤害，立即为你恢复最大法力值的12%，并在接下来6秒内使目标受到你的神圣法术伤害提高15%。",
                },
            },
        },
    },

    -- ========================================================================
    -- 死亡骑士 (CLASS_DEATH_KNIGHT = 6): 死灵法师
    -- ========================================================================
    [6] = {
        title = "死灵法师",
        shortTab = "死灵",
        bgTexture = "DeathKnightUnholy",
        subtitle = "远程暗影与冰霜死灵召唤专精",
        themeColor = { 0.77, 0.12, 0.23 },
        nodes = {
            {
                id = 601, slot = 1, tier = 1, col = 2, maxRank = 1, prereq = 0, excl = 0,
                icon = "Spell_Shadow_AnimateDead",
                name = "死灵法典",
                spellMeta = { left = "1.5秒施法时间", right = "30码射程" },
                ranks = {
                    "学会远程法术死灵骨箭，向目标发射暗影寒冰骨箭，造成480到560点暗影冰霜伤害并产生10点符文能量。\n\n同时使你的冰冷触摸与凋零缠绕射程延长至35码，每点力量转化为0.85点法术强度；但你的近战普通攻击伤害降低55%，招架几率降低8%，灵界打击的治疗效果降低40%（对玩家造成的伤害降低10%）。",
                },
            },
            {
                id = 602, slot = 2, tier = 1, col = 1, maxRank = 3, prereq = 0, excl = 0,
                icon = "Spell_Shadow_SoulLeech_3",
                name = "魂力转注",
                ranks = {
                    "使你的法术急速提高2%，法术暴击几率提高2%。死灵骨箭命中时有20%的几率使你下一次凋零缠绕消耗的符文能量降低15%。",
                    "使你的法术急速提高4%，法术暴击几率提高4%。死灵骨箭命中时有35%的几率使你下一次凋零缠绕消耗的符文能量降低30%。",
                    "使你的法术急速提高6%，法术暴击几率提高6%。死灵骨箭命中时有50%的几率使你下一次凋零缠绕消耗的符文能量降低45%。",
                },
            },
            {
                id = 603, slot = 3, tier = 1, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Frost_ChainsOfIce",
                name = "冰骸缚足",
                ranks = {
                    "你的冰冷触摸与寒冰锁链会使目标陷入骸骨脆化状态，持续8秒，使你的死灵骨箭与凋零缠绕对受移动限制影响的目标造成的伤害提高6%。",
                    "你的冰冷触摸与寒冰锁链会使目标陷入骸骨脆化状态，持续8秒，使你的死灵骨箭与凋零缠绕对受移动限制影响的目标造成的伤害提高12%。",
                },
            },
            {
                id = 604, slot = 4, tier = 2, col = 2, maxRank = 3, prereq = 601, excl = 0,
                icon = "Spell_Shadow_PlagueCloud",
                name = "疫病远爆",
                ranks = {
                    "使你的传染与血液沸腾改为以30码内的敌方目标为中心施放。此外，凋零缠绕命中带有冰霜疫病或血之疫病的目标时，会立即消耗3秒疾病持续时间，引爆相当于单跳疾病伤害65%的暗影冰霜伤害（对同一目标每6秒最多触发一次）。",
                    "使你的传染与血液沸腾改为以30码内的敌方目标为中心施放。此外，凋零缠绕命中带有冰霜疫病或血之疫病的目标时，会立即消耗3秒疾病持续时间，引爆相当于单跳疾病伤害85%的暗影冰霜伤害（对同一目标每6秒最多触发一次）。",
                    "使你的传染与血液沸腾改为以30码内的敌方目标为中心施放。此外，凋零缠绕命中带有冰霜疫病或血之疫病的目标时，会立即消耗3秒疾病持续时间，引爆相当于单跳疾病伤害100%的暗影冰霜伤害（对同一目标每6秒最多触发一次）。",
                },
            },
            {
                id = 605, slot = 5, tier = 2, col = 3, maxRank = 3, prereq = 601, excl = 0,
                icon = "Spell_DeathKnight_IceTouch",
                name = "碎骨齐射",
                ranks = {
                    "每施放4次死灵骨箭，该发骨箭命中时会裂解出2枚碎骨片，对周围最多2名敌人造成相当于主骨箭30%的伤害；若周围没有其他敌人，则改为为你恢复4点符文能量。",
                    "每施放4次死灵骨箭，该发骨箭命中时会裂解出2枚碎骨片，对周围最多2名敌人造成相当于主骨箭45%的伤害；若周围没有其他敌人，则改为为你恢复7点符文能量。",
                    "每施放4次死灵骨箭，该发骨箭命中时会裂解出2枚碎骨片，对周围最多2名敌人造成相当于主骨箭60%的伤害；若周围没有其他敌人，则改为为你恢复10点符文能量。",
                },
            },
            {
                id = 606, slot = 6, tier = 2, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Shadow_AntiMagicShell",
                name = "巫妖结界",
                spellMeta = { left = "30符文能量", right = "瞬发法术", line2Right = "15秒冷却时间" },
                ranks = {
                    "学会巫妖骸骨护盾，展开持续15秒的护盾，吸收相当于你法术强度60%的伤害（最高不超过最大生命值的18%），并在护盾破裂时将周围6码内的敌人震退。",
                    "使你的巫妖骸骨护盾吸收量提高至法术强度的110%（最高不超过最大生命值的18%），并在护盾破裂时将周围6码内的敌人震退。",
                },
            },
            {
                id = 607, slot = 7, tier = 3, col = 2, maxRank = 3, prereq = 604, excl = 0,
                icon = "Spell_Shadow_RaiseDead",
                name = "亡者主宰",
                ranks = {
                    "当你在距离目标15码外施放死灵骨箭或凋零缠绕时，使你的食尸鬼攻击速度提高10%，并替你分担8%的威胁值，持续12秒。",
                    "当你在距离目标15码外施放死灵骨箭或凋零缠绕时，使你的食尸鬼攻击速度提高20%，并替你分担14%的威胁值，持续12秒。",
                    "当你在距离目标15码外施放死灵骨箭或凋零缠绕时，使你的食尸鬼攻击速度提高30%，并替你分担20%的威胁值，持续12秒。",
                },
            },
            {
                id = 608, slot = 8, tier = 3, col = 3, maxRank = 2, prereq = 605, excl = 0,
                icon = "Spell_Frost_ArcticWinds",
                name = "寒霜魂火",
                ranks = {
                    "使你的死灵骨箭可以触发并消耗杀戮机器与白霜效果。",
                    "使你的死灵骨箭可以触发并消耗杀戮机器与白霜效果，并可在施放活力分流与凛冬号角时触发远程魂火增效。",
                },
            },
            {
                id = 609, slot = 9, tier = 4, col = 2, maxRank = 1, prereq = 607, excl = 610,
                icon = "Spell_DeathKnight_ArmyOfTheDead",
                name = "霜骸领主",
                spellMeta = { left = "瞬发法术", right = "30码射程", line2Right = "1分钟冷却时间" },
                ranks = {
                    "召唤2名精锐骸骨法师为你作战，持续18秒。骸骨法师每2秒向你的目标齐射暗影箭造成暗影伤害。",
                },
            },
            {
                id = 610, slot = 10, tier = 4, col = 3, maxRank = 1, prereq = 608, excl = 609,
                icon = "Spell_Shadow_Charm",
                name = "巫妖形态",
                spellMeta = { left = "瞬发法术", right = "1.5分钟冷却时间" },
                ranks = {
                    "化身为巫妖，持续12秒。持续期间你的死灵骨箭与凋零缠绕变为瞬发法术，并免疫恐惧和定身效果。效果结束时你将陷入6秒的魂力枯竭，移动速度降低15%且暂停回复符文能量。",
                },
            },
        },
    },

    -- ========================================================================
    -- 法师 (CLASS_MAGE = 8): 时光编织者
    -- ========================================================================
    [8] = {
        title = "时光编织者",
        shortTab = "时光",
        bgTexture = "MageArcane",
        subtitle = "青铜龙时光回溯治疗专精",
        themeColor = { 0.41, 0.80, 0.94 },
        nodes = {
            {
                id = 801, slot = 1, tier = 1, col = 2, maxRank = 1, prereq = 0, excl = 0,
                icon = "Spell_Holy_BorrowedTime",
                name = "青铜沙漏",
                spellMeta = { left = "瞬发法术", right = "40码射程" },
                ranks = {
                    "领悟青铜龙的时光回溯之力，学会时光道标与时间缝合。\n\n时光道标：标记友方目标（最多同时生效2个），持续30秒。你的奥术冲击、奥术飞弹、奥术弹幕与寒冰箭命中敌人时，会将基础伤害的85%转化为治疗，由所有时光道标目标共同分担。\n\n时间缝合：4.5秒冷却，立即为一名友方目标恢复1400点基础生命值。\n\n学习后你对敌人造成的伤害降低45%（火焰与非转化冰霜伤害降低50%），寒冰屏障期间暂停回溯治疗。",
                },
            },
            {
                id = 802, slot = 2, tier = 1, col = 1, maxRank = 3, prereq = 0, excl = 0,
                icon = "Spell_Arcane_ArcanePotency",
                name = "时流节律",
                ranks = {
                    "使你的时间缝合法力消耗降低8%，伤害转化为时光道标治疗的比例提高8%。",
                    "使你的时间缝合法力消耗降低16%，伤害转化为时光道标治疗的比例提高16%。",
                    "使你的时间缝合法力消耗降低24%，伤害转化为时光道标治疗的比例提高24%。",
                },
            },
            {
                id = 803, slot = 3, tier = 1, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Shadow_DetectLesserInvisibility",
                name = "凝滞微盾",
                ranks = {
                    "对友方目标施放时光道标或时间缝合时，为其施加一层持续6秒的时间滞缓护盾，吸收相当于你法术强度35%的伤害（最高不超过目标最大生命值的15%）。",
                    "对友方目标施放时光道标或时间缝合时，为其施加一层持续6秒的时间滞缓护盾，吸收相当于你法术强度70%的伤害（最高不超过目标最大生命值的15%）。",
                },
            },
            {
                id = 804, slot = 4, tier = 2, col = 2, maxRank = 3, prereq = 801, excl = 0,
                icon = "Spell_Arcane_StarFire",
                name = "时光涟漪",
                ranks = {
                    "你的奥术飞弹与奥术弹幕命中敌人时，会以主时光道标为中心荡开波纹，为周围15码内生命值最低的3名友方目标分摊恢复相当于本次转化治疗量25%的生命值。",
                    "你的奥术飞弹与奥术弹幕命中敌人时，会以主时光道标为中心荡开波纹，为周围15码内生命值最低的3名友方目标分摊恢复相当于本次转化治疗量40%的生命值。",
                    "你的奥术飞弹与奥术弹幕命中敌人时，会以主时光道标为中心荡开波纹，为周围15码内生命值最低的3名友方目标分摊恢复相当于本次转化治疗量55%的生命值。",
                },
            },
            {
                id = 805, slot = 5, tier = 2, col = 3, maxRank = 3, prereq = 801, excl = 0,
                icon = "Spell_Nature_TimeStop",
                name = "伤口倒带",
                ranks = {
                    "使你的时间缝合额外逆转目标在过去3秒内所承受伤害的20%，立即为其恢复相应生命值（单次最高不超过目标最大生命值的25%，对同一目标每8秒最多触发一次）。",
                    "使你的时间缝合额外逆转目标在过去3秒内所承受伤害的35%，立即为其恢复相应生命值（单次最高不超过目标最大生命值的25%，对同一目标每8秒最多触发一次）。",
                    "使你的时间缝合额外逆转目标在过去3秒内所承受伤害的50%，立即为其恢复相应生命值（单次最高不超过目标最大生命值的25%，对同一目标每8秒最多触发一次）。",
                },
            },
            {
                id = 806, slot = 6, tier = 2, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Nature_Purge",
                name = "秘法共鸣",
                ranks = {
                    "使你的唤醒冷却时间缩短45秒。引导唤醒期间，每秒为所有时光道标目标恢复其最大生命值的3%（引导期间伤害转治疗效果降低50%）。",
                    "使你的唤醒冷却时间缩短90秒。引导唤醒期间，每秒为所有时光道标目标恢复其最大生命值的6%（引导期间伤害转治疗效果降低50%）。",
                },
            },
            {
                id = 807, slot = 7, tier = 3, col = 2, maxRank = 3, prereq = 804, excl = 0,
                icon = "Spell_Nature_EnchantArmor",
                name = "加速沙漏",
                ranks = {
                    "施放气定神闲或冰冷血脉时，使你所有的时光道标目标急速提高4%，受到的治疗效果提高5%，持续6秒。",
                    "施放气定神闲或冰冷血脉时，使你所有的时光道标目标急速提高8%，受到的治疗效果提高10%，持续6秒。",
                    "施放气定神闲或冰冷血脉时，使你所有的时光道标目标急速提高12%，受到的治疗效果提高15%，持续6秒。",
                },
            },
            {
                id = 808, slot = 8, tier = 3, col = 3, maxRank = 2, prereq = 805, excl = 0,
                icon = "Spell_Nature_RemoveCurse",
                name = "时空驱散",
                spellMeta = { left = "瞬发法术", right = "40码射程", line2Right = "6秒冷却时间" },
                ranks = {
                    "学会时序净化，驱散友方目标身上的1个诅咒效果和1个中毒效果。",
                    "强化时序净化，使其可驱散友方目标身上的1个诅咒效果、1个中毒效果和1个魔法效果。",
                },
            },
            {
                id = 809, slot = 9, tier = 4, col = 2, maxRank = 1, prereq = 807, excl = 810,
                icon = "Spell_Arcane_MassDispel",
                name = "时光回溯领域",
                spellMeta = { left = "瞬发法术", right = "2分钟冷却时间" },
                ranks = {
                    "在自身周围展开半径15码的时光回溯领域，持续6秒。每秒为领域内最多5名小队或团队成员恢复生命值，并在领域结束时额外返还期间所承受伤害的25%（最高不超过各自最大生命值的25%）。",
                },
            },
            {
                id = 810, slot = 10, tier = 4, col = 3, maxRank = 1, prereq = 808, excl = 809,
                icon = "Spell_Holy_GuardianSpirit",
                name = "永恒时空锚点",
                spellMeta = { left = "瞬发法术", right = "40码射程", line2Right = "2分钟冷却时间" },
                ranks = {
                    "为一名友方目标刻下持续8秒的永恒时空锚点。若目标在此期间受到致命攻击，该次死亡将被阻止，并使目标生命值立即回溯至最大生命值的35%。该效果触发后，目标在60秒内无法再次获得永恒时空锚点。",
                },
            },
        },
    },

    -- ========================================================================
    -- 萨满祭司 (CLASS_SHAMAN = 7): 大地守护者
    -- ========================================================================
    [7] = {
        title = "大地守护者",
        shortTab = "大地",
        bgTexture = "ShamanEnhancement",
        subtitle = "元素重盾防护专精",
        themeColor = { 0.00, 0.44, 0.87 },
        nodes = {
            {
                id = 701, slot = 1, tier = 1, col = 2, maxRank = 1, prereq = 0, excl = 0,
                icon = "Spell_Nature_RockBiter",
                name = "磐石盟誓",
                spellMeta = { left = "瞬发法术", right = "30码射程", line2Right = "8秒冷却时间" },
                ranks = {
                    "当你装备单手武器与盾牌且主手附有石化武器效果时，激活大地盾坦姿态：锁甲提供的护甲值提高65%，盾牌格挡值提高35%，产生的威胁值提高105%，受到地下城与团队首领近战攻击暴击的几率降低6%（卸下盾牌立即失效；造成的伤害降低至输出形态的60%）。\n\n同时学会大地怒吼，嘲讽目标攻击你。",
                },
            },
            {
                id = 702, slot = 2, tier = 1, col = 1, maxRank = 3, prereq = 0, excl = 0,
                icon = "Spell_Nature_StoneSkinTotem",
                name = "岩肤图腾脉",
                ranks = {
                    "当你的任意大地系图腾在场时，使你的最大生命值提高4%，受到的物理伤害降低3%。",
                    "当你的任意大地系图腾在场时，使你的最大生命值提高8%，受到的物理伤害降低6%。",
                    "当你的任意大地系图腾在场时，使你的最大生命值提高12%，受到的物理伤害降低9%。",
                },
            },
            {
                id = 703, slot = 3, tier = 1, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Nature_LightningShield",
                name = "盾脉雷震",
                ranks = {
                    "用盾牌成功格挡攻击时，为你恢复最大法力值的1.5%，并对攻击者产生额外的自然威胁值（每1.5秒最多触发一次）。",
                    "用盾牌成功格挡攻击时，为你恢复最大法力值的3%，并对攻击者产生额外的自然威胁值（每1.5秒最多触发一次）。",
                },
            },
            {
                id = 704, slot = 4, tier = 2, col = 2, maxRank = 3, prereq = 701, excl = 0,
                icon = "Spell_Fire_SealOfFire",
                name = "地裂震荡",
                ranks = {
                    "你的火焰新星与闪电链会引发大地裂震，对周围8码内最多6名敌人造成自然伤害，额外产生20%的威胁值，并使其近战攻击速度降低10%，持续15秒。",
                    "你的火焰新星与闪电链会引发大地裂震，对周围8码内最多6名敌人造成自然伤害，额外产生35%的威胁值，并使其近战攻击速度降低10%，持续15秒。",
                    "你的火焰新星与闪电链会引发大地裂震，对周围8码内最多6名敌人造成自然伤害，额外产生50%的威胁值，并使其近战攻击速度降低10%，持续15秒。",
                },
            },
            {
                id = 705, slot = 5, tier = 2, col = 3, maxRank = 3, prereq = 701, excl = 0,
                icon = "Spell_Nature_SkinofEarth",
                name = "自护大地盾",
                spellMeta = { left = "瞬发法术", right = "持续10分钟" },
                ranks = {
                    "学会磐石大地之盾（8层充能），保护你自身，使受到的伤害降低4%，并在受到攻击时为你恢复生命值（每3.5秒最多触发一次，无法与恢复系大地之盾同时生效）。",
                    "使你的磐石大地之盾提供的伤害减免提高至7%，并提高每次受击恢复的生命值。",
                    "使你的磐石大地之盾提供的伤害减免提高至10%，并进一步提高每次受击恢复的生命值。",
                },
            },
            {
                id = 706, slot = 6, tier = 2, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Nature_StoneClawTotem",
                name = "石爪壁垒",
                ranks = {
                    "施放石爪图腾时（20秒冷却），立即为你自身施加持续15秒的岩石壁垒，吸收相当于你攻击强度120%的伤害（最高不超过最大生命值的22%）。",
                    "施放石爪图腾时（20秒冷却），立即为你自身施加持续15秒的岩石壁垒，吸收相当于你攻击强度220%的伤害（最高不超过最大生命值的22%）。",
                },
            },
            {
                id = 707, slot = 7, tier = 3, col = 2, maxRank = 3, prereq = 704, excl = 0,
                icon = "Spell_Shaman_MaelstromWeapon",
                name = "漩涡磐石桥",
                ranks = {
                    "受到近战攻击时有25%的几率叠加1层漩涡武器（每2秒最多触发一次）。消耗5层漩涡武器施放治疗波时不消耗法力值，并使你的护甲值提高15%，持续4秒。",
                    "受到近战攻击时有40%的几率叠加1层漩涡武器（每2秒最多触发一次）。消耗5层漩涡武器施放治疗波时不消耗法力值，并使你的护甲值提高15%，持续4秒。",
                    "受到近战攻击时有55%的几率叠加1层漩涡武器（每2秒最多触发一次）。消耗5层漩涡武器施放治疗波时不消耗法力值，并使你的护甲值提高15%，持续4秒。",
                },
            },
            {
                id = 708, slot = 8, tier = 3, col = 3, maxRank = 2, prereq = 705, excl = 0,
                icon = "Spell_Nature_Cyclone",
                name = "震地拉扯",
                ranks = {
                    "你的风剪成功打断施法后，使目标沉默2秒。",
                    "你的风剪成功打断施法后，使目标沉默2秒，并将非首领怪物牵引至你的近战范围内（对同一目标每15秒最多牵引一次）。",
                },
            },
            {
                id = 709, slot = 9, tier = 4, col = 2, maxRank = 1, prereq = 707, excl = 710,
                icon = "Spell_Nature_EarthElemental_Totem",
                name = "泰坦岩躯",
                spellMeta = { left = "瞬发法术", right = "2分钟冷却时间" },
                ranks = {
                    "化身为岩石泰坦，持续10秒。使你受到的所有伤害降低35%，免疫击退与昏迷效果，每次格挡都会震出岩刺对周围敌人造成高额威胁值；持续期间移动速度降低15%。",
                },
            },
            {
                id = 710, slot = 10, tier = 4, col = 3, maxRank = 1, prereq = 708, excl = 709,
                icon = "Spell_Nature_ElementalShields",
                name = "灵界土元",
                spellMeta = { left = "瞬发法术", right = "2分钟冷却时间" },
                ranks = {
                    "召唤一尊精锐大地元素护卫你，持续15秒。大地元素替你分担25%所承受的伤害，并每3秒为周围15码内最多5名小队或团队成员施加吸收最大生命值6%伤害的大地微盾。",
                },
            },
        },
    },

    -- ========================================================================
    -- 术士 (CLASS_WARLOCK = 9): 黑暗神格
    -- ========================================================================
    [9] = {
        title = "黑暗神格",
        shortTab = "黑魔",
        bgTexture = "WarlockSummoning",
        subtitle = "常驻恶魔神格防护专精",
        themeColor = { 0.58, 0.51, 0.79 },
        nodes = {
            {
                id = 901, slot = 1, tier = 1, col = 2, maxRank = 1, prereq = 0, excl = 0,
                icon = "Spell_Shadow_DemonForm",
                name = "黑暗神格",
                spellMeta = { left = "瞬发法术", right = "30码射程", line2Right = "8秒冷却时间" },
                ranks = {
                    "常驻凝结黑暗神格恶魔防护姿态：使你受到的所有伤害降低28%，产生的威胁值提高115%，受到地下城与团队首领近战攻击暴击的几率降低6%（造成的所有伤害降低至输出形态的60%）。\n\n同时学会恶魔挑衅（30码嘲讽）与魔爪顺劈（4.5秒冷却，横扫周围8码内最多5名敌人造成暗影伤害与高额威胁值，并使其近战攻击速度降低10%）。",
                },
            },
            {
                id = 902, slot = 2, tier = 1, col = 1, maxRank = 3, prereq = 0, excl = 0,
                icon = "Spell_Shadow_DemonicFortitude",
                name = "深渊魔甲",
                ranks = {
                    "黑暗神格下，你受到的所有伤害额外降低3%，受到的治疗效果提高3%。",
                    "黑暗神格下，你受到的所有伤害额外降低6%，受到的治疗效果提高6%。",
                    "黑暗神格下，你受到的所有伤害额外降低9%，受到的治疗效果提高9%。",
                },
            },
            {
                id = 903, slot = 3, tier = 1, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Fire_FelImmolation",
                name = "邪血沸腾",
                ranks = {
                    "黑暗神格下，受到攻击时为你恢复最大法力值的1.5%（每2秒最多触发一次）。",
                    "黑暗神格下，受到攻击时为你恢复最大法力值的3%（每2秒最多触发一次）。",
                },
            },
            {
                id = 904, slot = 4, tier = 2, col = 2, maxRank = 3, prereq = 901, excl = 0,
                icon = "Ability_Warlock_ShadowFlame",
                name = "冥火震爆",
                ranks = {
                    "使你的魔爪顺劈、暗影烈焰与地狱烈焰额外产生20%的威胁值。",
                    "使你的魔爪顺劈、暗影烈焰与地狱烈焰额外产生35%的威胁值。",
                    "使你的魔爪顺劈、暗影烈焰与地狱烈焰额外产生50%的威胁值。",
                },
            },
            {
                id = 905, slot = 5, tier = 2, col = 3, maxRank = 3, prereq = 901, excl = 0,
                icon = "Spell_Shadow_SoulLeech_2",
                name = "噬魂回春",
                ranks = {
                    "黑暗神格下，你的灼热之痛与腐蚀术造成伤害时为你恢复最大生命值的0.8%（每2.5秒最多触发一次）。",
                    "黑暗神格下，你的灼热之痛与腐蚀术造成伤害时为你恢复最大生命值的1.6%（每2.5秒最多触发一次）。",
                    "黑暗神格下，你的灼热之痛与腐蚀术造成伤害时为你恢复最大生命值的2.4%（每2.5秒最多触发一次）。",
                },
            },
            {
                id = 906, slot = 6, tier = 2, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Shadow_ShadowWard",
                name = "邪能魂盾",
                spellMeta = { left = "8%基础法力值", right = "瞬发法术", line2Right = "15秒冷却时间" },
                ranks = {
                    "学会邪能魂盾，凝聚持续12秒的护盾，吸收450点外加法术强度75%的所有伤害（最高不超过最大生命值的22%）；施放暗影防护结界会使邪能魂盾冷却时间缩短3秒。",
                    "强化邪能魂盾，使其法术强度吸收加成提高至135%（最高不超过最大生命值的22%）。",
                },
            },
            {
                id = 907, slot = 7, tier = 3, col = 2, maxRank = 3, prereq = 904, excl = 0,
                icon = "Spell_Shadow_DemonicEmpathy",
                name = "恶魔共生壁垒",
                ranks = {
                    "当你的恶魔仆从在场时，你受到的所有伤害额外降低4%。",
                    "当你的恶魔仆从在场时，你受到的所有伤害额外降低8%。",
                    "当你的恶魔仆从在场时，你受到的所有伤害额外降低12%。",
                },
            },
            {
                id = 908, slot = 8, tier = 3, col = 3, maxRank = 2, prereq = 905, excl = 0,
                icon = "Spell_Shadow_NetherProtection",
                name = "虚空震慑",
                ranks = {
                    "每施放3次魔爪顺劈，为你自身附加持续6秒的魔鳞壁障，吸收相当于你法术强度30%的伤害。",
                    "每施放3次魔爪顺劈，为你自身附加持续6秒的魔鳞壁障，吸收相当于你法术强度55%的伤害。",
                },
            },
            {
                id = 909, slot = 9, tier = 4, col = 2, maxRank = 1, prereq = 907, excl = 910,
                icon = "Spell_Shadow_Metamorphosis",
                name = "深渊魔躯",
                spellMeta = { left = "瞬发法术", right = "2分钟冷却时间" },
                ranks = {
                    "硬化深渊恶魔甲胄，持续10秒。使你受到的所有伤害降低35%，并免疫昏迷与击退效果。",
                },
            },
            {
                id = 910, slot = 10, tier = 4, col = 3, maxRank = 1, prereq = 908, excl = 909,
                icon = "Ability_Warlock_DemonicEmpowerment",
                name = "虚空领主盟约",
                spellMeta = { left = "瞬发法术", right = "2分钟冷却时间" },
                ranks = {
                    "激发虚空领主之血，立即为你恢复最大生命值的25%，并在接下来15秒内使你的最大生命值提高20%、受到的所有伤害降低20%。",
                },
            },
        },
    },

    -- ========================================================================
    -- 德鲁伊 (CLASS_DRUID = 11): 古树守卫
    -- ========================================================================
    [11] = {
        title = "古树守卫",
        shortTab = "树灵",
        bgTexture = "DruidBalance",
        subtitle = "森林古树召唤与荆棘自然专精",
        themeColor = { 1.00, 0.49, 0.04 },
        nodes = {
            {
                id = 1101, slot = 1, tier = 1, col = 2, maxRank = 1, prereq = 0, excl = 0,
                icon = "Ability_Druid_ForceofNature",
                name = "古树之种",
                spellMeta = { left = "10%基础法力值", right = "30码射程", line2Left = "瞬发法术", line2Right = "25秒冷却时间" },
                ranks = {
                    "学会呼唤远古树卫，召唤1尊远古树卫为你作战，持续18秒。远古树卫每2秒向你的敌方目标发射荆棘飞刺造成自然伤害。\n\n同时使你的愤怒、虫群与荆棘术造成的自然伤害提高20%；但你的星火术、撕碎与猎豹裂伤造成的伤害降低20%。",
                },
            },
            {
                id = 1102, slot = 2, tier = 1, col = 1, maxRank = 3, prereq = 0, excl = 0,
                icon = "Spell_Nature_StrangleVines",
                name = "蔓生根须",
                ranks = {
                    "每次施放愤怒，使呼唤远古树卫的剩余冷却时间缩短0.5秒。",
                    "每次施放愤怒，使呼唤远古树卫的剩余冷却时间缩短1.0秒。",
                    "每次施放愤怒，使呼唤远古树卫的剩余冷却时间缩短1.5秒。",
                },
            },
            {
                id = 1103, slot = 3, tier = 1, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Nature_Thorns",
                name = "荆棘甲胄",
                ranks = {
                    "当你身上带有荆棘术或树皮术效果时，受到的所有伤害降低4%。",
                    "当你身上带有荆棘术或树皮术效果时，受到的所有伤害降低8%。",
                },
            },
            {
                id = 1104, slot = 4, tier = 2, col = 2, maxRank = 3, prereq = 1101, excl = 0,
                icon = "Spell_Nature_InsectSwarm",
                name = "孢子爆裂",
                ranks = {
                    "你的愤怒命中带有你虫群或月火术的目标时，引爆森林孢子，额外造成相当于你法术强度16%的自然伤害（每3秒最多触发一次）。",
                    "你的愤怒命中带有你虫群或月火术的目标时，引爆森林孢子，额外造成相当于你法术强度28%的自然伤害（每3秒最多触发一次）。",
                    "你的愤怒命中带有你虫群或月火术的目标时，引爆森林孢子，额外造成相当于你法术强度40%的自然伤害（每3秒最多触发一次）。",
                },
            },
            {
                id = 1105, slot = 5, tier = 2, col = 3, maxRank = 3, prereq = 1101, excl = 0,
                icon = "Ability_Druid_TreeofLife",
                name = "树灵共生",
                ranks = {
                    "当你的远古树卫在场时，你造成的自然法术伤害提高4%，并在施放自然法术时为你恢复最大法力值的1%（每3秒最多恢复一次）。",
                    "当你的远古树卫在场时，你造成的自然法术伤害提高8%，并在施放自然法术时为你恢复最大法力值的2%（每3秒最多恢复一次）。",
                    "当你的远古树卫在场时，你造成的自然法术伤害提高12%，并在施放自然法术时为你恢复最大法力值的3%（每3秒最多恢复一次）。",
                },
            },
            {
                id = 1106, slot = 6, tier = 2, col = 4, maxRank = 2, prereq = 0, excl = 0,
                icon = "Spell_Nature_NaturesWrath",
                name = "爆裂荆棘",
                spellMeta = { left = "9%基础法力值", right = "30码射程", line2Left = "瞬发法术", line2Right = "10秒冷却时间" },
                ranks = {
                    "学会爆裂荆棘，在敌方目标脚下催生荆棘，对目标及其周围8码内最多5名敌人造成410到460点外加55%法术强度的自然伤害。",
                    "强化爆裂荆棘，使其法术强度加成提高至80%，并对带有你虫群效果的目标额外造成15%伤害。",
                },
            },
            {
                id = 1107, slot = 7, tier = 3, col = 2, maxRank = 3, prereq = 1104, excl = 0,
                icon = "Ability_Druid_ImprovedTreeForm",
                name = "林海卫队",
                ranks = {
                    "使你的远古树卫发射的荆棘飞刺伤害提高15%。",
                    "使你的远古树卫发射的荆棘飞刺伤害提高30%。",
                    "使你的远古树卫发射的荆棘飞刺伤害提高45%。",
                },
            },
            {
                id = 1108, slot = 8, tier = 3, col = 3, maxRank = 2, prereq = 1105, excl = 0,
                icon = "Ability_Druid_Flourish",
                name = "翠绿回馈",
                ranks = {
                    "触发孢子爆裂或施放爆裂荆棘时，为你恢复相当于你法术强度25%的生命值（每4秒最多触发一次）。",
                    "触发孢子爆裂或施放爆裂荆棘时，为你恢复相当于你法术强度50%的生命值（每4秒最多触发一次）。",
                },
            },
            {
                id = 1109, slot = 9, tier = 4, col = 2, maxRank = 1, prereq = 1107, excl = 1110,
                icon = "Spell_Nature_NatureGuardian",
                name = "世界树化身",
                spellMeta = { left = "瞬发法术", right = "1.5分钟冷却时间" },
                ranks = {
                    "化身为世界树守卫，持续15秒。立即重置呼唤远古树卫的冷却时间并额外召唤1尊远古树卫（场上最多同时存在2尊），持续期间你的施法速度提高15%，造成的自然伤害与远古树卫伤害提高20%。",
                },
            },
            {
                id = 1110, slot = 10, tier = 4, col = 3, maxRank = 1, prereq = 1108, excl = 1109,
                icon = "Spell_Nature_StoneClawTotem",
                name = "铁木圣域",
                spellMeta = { left = "8%基础法力值", right = "40码射程", line2Left = "瞬发法术", line2Right = "1分钟冷却时间" },
                ranks = {
                    "为一名友方目标披覆远古铁木护甲，持续10秒。使其受到的所有伤害降低25%，并对攻击该目标的敌人反弹相当于你法术强度30%的自然荆棘伤害（每秒最多反伤一次）。",
                },
            },
        },
    },
}

_G.SoulcorePage4Config = C
if type(_G.SoulcorePage4OnConfigReady) == "function" then
    pcall(_G.SoulcorePage4OnConfigReady)
end
