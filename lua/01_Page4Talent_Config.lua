-- ============================================================================
-- Soulcore Phase 2 Page 4 Talents Shared UI Config — 01_Page4Talent_Config.lua
-- Shared Server+Client via AIO (DO NOT return on AIO.AddAddon()!)
-- Node IDs & Page4LearnError (20/20) strictly aligned with Page4TalentDefs.h,
-- per-rank numbers strictly aligned with Page4TalentCoefficients.h.
-- ============================================================================

local AIO = AIO or require("AIO")
AIO.AddAddon()

local C = {}
C.VERSION = "step2-native-wotlk-v2"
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
}

_G.SoulcorePage4Config = C
if type(_G.SoulcorePage4OnConfigReady) == "function" then
    pcall(_G.SoulcorePage4OnConfigReady)
end
