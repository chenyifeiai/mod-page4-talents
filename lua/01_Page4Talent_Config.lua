-- Soulcore Phase 2 Page 4 Talents Shared UI Config — 01_Page4Talent_Config.lua
-- Merged into mod-page4-talents/lua/ (step2_draft/lua_ui/ original kept untouched).
-- Shared Server+Client via AIO (DO NOT return on AIO.AddAddon()!)
-- Node IDs & Page4LearnError (20/20) strictly aligned with mod-page4-talents/src/Page4TalentDefs.h:
--   CLASS_DEATH_KNIGHT = 6 (601..610)
--   CLASS_SHAMAN       = 7 (701..710)
--   CLASS_MAGE         = 8 (801..810)

local AIO = AIO or require("AIO")
AIO.AddAddon()

local C = {}
C.VERSION = "step1-merged-v1"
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

C.ERROR_TEXT = {
    OK                    = "学习成功！",
    MODULE_DISABLED       = "第 4 页灵魂进阶天赋当前未开启。",
    INVALID_PLAYER        = "角色状态异常，请稍后重试。",
    RANDOM_BOT_DENIED     = "随机机器人无法学习第 4 页天赋。",
    HEADLESS_WRITE_DENIED = "随从召唤态仅保留已学被动，请切回本体操作。",
    UNKNOWN_NODE          = "未知天赋节点。",
    WRONG_CLASS           = "该天赋不属于当前职业。",
    LEVEL_LOCKED          = "尚未达到解锁等级（20 级预览，30 级开点；死骑 55 级开点）。",
    LEVEL_LOCKED_PREVIEW  = "当前为 20 级预览状态，满 30 级即可正式投入天赋点！",
    INACTIVE_SPEC_DENIED  = "只能为当前激活的天赋套加点。",
    SPEC_FROZEN           = "当前天赋套因保存异常已安全冻结，请重新登录完成对账后再操作。",
    COOLDOWN_ACTIVE       = "操作过于频繁，请稍候片刻再试。",
    OVER_CAP_LOCKED       = "当前已花点数超过总预算，已锁定加点（保留已学效果，洗天赋可恢复）。",
    NO_FREE_POINTS        = "剩余可用天赋点不足（与老三页共用总天赋点）。",
    PAGE4_CAP_REACHED     = "本页已达 20 点上限（保终极、舍副系）。",
    NODE_MAX_RANK         = "该天赋节点已点满。",
    TIER_THRESHOLD_NOT_MET= "本页已投点数未达到该层门槛（T2需5点 / T3需10点 / T4需15点）。",
    PREREQ_NOT_MET        = "请先点出上一层前置连线节点（点 1 点即可向下解锁）。",
    EXCLUSIVE_CONFLICT    = "第 4 层两大终极基石二选一互斥，不可同时学习。",
    DB_COMMIT_FAILED      = "保存失败（已安全回滚，未扣点数），请稍后再试。",
}

C.TREES = {
    [6] = {
        title = "死灵法师",
        shortTab = "死灵",
        bgTexture = "DeathKnightUnholy",
        subtitle = "板甲近战 -> 30 码远程暗冰召唤师（保终极、舍副系）",
        themeColor = { 0.77, 0.12, 0.23 },
        nodes = {
            { id=601, slot=1, tier=1, col=2, maxRank=1, prereq=0,   excl=0,   icon="Spell_Shadow_AnimateDead",       name="死灵法典",
              desc="核心变身：解锁 30 码远程「死灵骨箭」（耗符文、攒符能、联动三系专精），力量折算法强，凋零缠绕与冰触延至 35 码。\n|cffFF6666代价：近战白字 -55%，招架降低，灵界打击自疗 -40%，PVP 对玩家伤害 -10%。|r" },
            { id=602, slot=2, tier=1, col=1, maxRank=3, prereq=0,   excl=0,   icon="Spell_Shadow_SoulLeech_3",       name="魂力转注",
              desc="死灵形态下提供额外法术急速与法术暴击，且死灵骨箭有几率令下一发凋零缠绕符能消耗降低 15%/30%/45%（仅对缠绕生效、绝不连锁）。" },
            { id=603, slot=3, tier=1, col=4, maxRank=2, prereq=0,   excl=0,   icon="Spell_Frost_ChainsOfIce",        name="冰骸缚足",
              desc="冰冷触摸与寒冰锁链施加「骸骨脆化」，远程死灵骨箭与凋零缠绕命中减速目标附带暗冰穿刺追伤（PVP 不延长减速）。" },
            { id=604, slot=4, tier=2, col=2, maxRank=3, prereq=601, excl=0,   icon="Spell_Shadow_PlagueCloud",       name="疫病远爆",
              desc="传染与血液沸腾改为以 30 码远程目标为中心释放；凋零缠绕命中双病目标提前结算 1 跳疾病急跳（等量扣除剩余时间并带单目标内置冷却）。" },
            { id=605, slot=5, tier=2, col=3, maxRank=3, prereq=601, excl=0,   icon="Spell_DeathKnight_IceTouch",     name="碎骨齐射",
              desc="每第 4 发死灵骨箭裂解 2 枚副骨片溅射周围 2 怪（零二次触发）；纯单体目标不溅射，改为返还少量符能。" },
            { id=606, slot=6, tier=2, col=4, maxRank=2, prereq=0,   excl=0,   icon="Spell_Shadow_AntiMagicShell",    name="巫妖结界",
              desc="展开「骸骨护盾」吸收伤害并在破裂时震退贴脸敌人 6 码（15 秒冷却，吸收按血量比例封顶，PVP 吃递减）。" },
            { id=607, slot=7, tier=3, col=2, maxRank=3, prereq=604, excl=0,   icon="Spell_Shadow_RaiseDead",         name="亡者主宰",
              desc="站在 15 码外施放死灵骨箭或凋零缠绕时，为主食尸鬼叠加「死灵狂热」，提升攻速并替你分担 8%/14%/20% 仇恨。" },
            { id=608, slot=8, tier=3, col=3, maxRank=2, prereq=605, excl=0,   icon="Spell_Frost_ArcticWinds",        name="寒霜魂火",
              desc="跨系桥梁：将冰霜系「杀戮机器 / 白霜」与鲜血系「符文分流」无缝适配至远程死灵骨箭，支持三系专精自由联动。" },
            { id=609, slot=9, tier=4, col=2, maxRank=1, prereq=607, excl=610, icon="Spell_DeathKnight_ArmyOfTheDead",name="霜骸领主",
              desc="终极二选一（与巫妖形态互斥）：60 秒冷却召唤 2 名精锐骸骨法师驻场 18 秒与你齐射暗影箭（禁嘲讽、不卡服、纳入爆发总账）。" },
            { id=610, slot=10,tier=4, col=3, maxRank=1, prereq=608, excl=609, icon="Spell_Shadow_Charm",             name="巫妖形态",
              desc="终极二选一（与霜骸领主互斥）：90 秒冷却化身漂浮巫妖 12 秒，骨箭与缠绕瞬发并免控；结束进入 6 秒魂力枯竭（移速降、暂停回符能）。" },
        },
    },
    [8] = {
        title = "时光编织者",
        shortTab = "时光",
        bgTexture = "MageArcane",
        subtitle = "纯输出法师 -> 青铜龙进攻型团队主治疗（保终极、舍副系）",
        themeColor = { 0.41, 0.80, 0.94 },
        nodes = {
            { id=801, slot=1, tier=1, col=2, maxRank=1, prereq=0,   excl=0,   icon="Spell_Holy_BorrowedTime",        name="青铜沙漏",
              desc="核心变身：获得「时光道标」（最多挂 2 名队友、分摊同一治疗池）与瞬发「时间缝合」；仅白名单核心技（奥冲/飞弹/弹幕/寒冰箭）真实命中伤害转为回溯治疗。\n|cffFF6666代价：对敌实际伤害 -45%，冰火纯输出 -50%，空窗期无免费群奶，冰箱期间暂停回溯。|r" },
            { id=802, slot=2, tier=1, col=1, maxRank=3, prereq=0,   excl=0,   icon="Spell_Arcane_ArcanePotency",     name="时流节律",
              desc="降低「时间缝合」蓝耗并提高伤害转治疗转化系数（严格遵守奥术专精控蓝规则，高蓝稳奶、低蓝同样吃惩罚）。" },
            { id=803, slot=3, tier=1, col=4, maxRank=2, prereq=0,   excl=0,   icon="Spell_Shadow_DetectLesserInvisibility", name="凝滞微盾",
              desc="续挂时光道标或施放时间缝合时附带 6 秒「时间滞缓微盾」（上限 ≤ 目标最大生命 15%），缓冲坦克平砍尖刺。" },
            { id=804, slot=4, tier=2, col=2, maxRank=3, prereq=801, excl=0,   icon="Spell_Arcane_StarFire",          name="时光涟漪",
              desc="奥术飞弹或奥术弹幕命中时，以主道标为中心向 15 码内血量最低的 3 名队友扩散青铜波纹（总池分摊治疗）。" },
            { id=805, slot=5, tier=2, col=3, maxRank=3, prereq=801, excl=0,   icon="Spell_Nature_TimeStop",          name="伤口倒带",
              desc="「时间缝合」读取目标过去 3 秒内刚承受的真实未吸收伤害，立即倒带回复 20%/35%/50%（8 秒内置冷却，单次封顶 ≤ 25% 血量，PVP 减半）。" },
            { id=806, slot=6, tier=2, col=4, maxRank=2, prereq=0,   excl=0,   icon="Spell_Nature_Purge",             name="秘法共鸣",
              desc="大幅缩短唤醒冷却，引导回蓝期间每秒向道标队友脉冲小幅回血（脉冲期间转疗效率减半，打断即停）。" },
            { id=807, slot=7, tier=3, col=2, maxRank=3, prereq=804, excl=0,   icon="Spell_Nature_EnchantArmor",      name="加速沙漏",
              desc="开启气定神闲或冰冷血脉时，顺带赋予道标队友 6 秒短暂急速（PVP 折半）与小幅受疗提升。" },
            { id=808, slot=8, tier=3, col=3, maxRank=2, prereq=805, excl=0,   icon="Spell_Nature_RemoveCurse",       name="时空驱散",
              desc="解除诅咒升级为「时序净化」（6 秒冷却）：1/2 额外驱散中毒，2/2 额外驱散 1 个魔法或中毒，满足团本主奶驱散门槛。" },
            { id=809, slot=9, tier=4, col=2, maxRank=1, prereq=807, excl=810, icon="Spell_Arcane_MassDispel",        name="时光回溯领域",
              desc="终极二选一（与永恒时空锚点互斥）：2 分钟冷却展开 6 秒青铜法阵，每秒群回并在结束返还期间团队所受真实伤 25%。" },
            { id=810, slot=10,tier=4, col=3, maxRank=1, prereq=808, excl=809, icon="Spell_Holy_GuardianSpirit",      name="永恒时空锚点",
              desc="终极二选一（与时光回溯领域互斥）：2 分钟冷却刻下 8 秒防死锚点，阻断致死并倒带回 35% 血量（触发后挂 60 秒时序疲惫，与冰箱共享防连命锁）。" },
        },
    },
    [7] = {
        title = "大地守护者",
        shortTab = "大地",
        bgTexture = "ShamanEnhancement",
        subtitle = "锁甲输出 -> 团本元素盾牌坦克（保终极、舍副系）",
        themeColor = { 0.00, 0.44, 0.87 },
        nodes = {
            { id=701, slot=1, tier=1, col=2, maxRank=1, prereq=0,   excl=0,   icon="Spell_Nature_RockBiter",         name="磐石盟誓",
              desc="核心变身（强制单手+盾牌，脱盾失效）：石化武器转为盾坦附魔，补满副本 83 级首领近战 5.6% 免暴（不防法术/远程与 PVP）、高护甲/格挡/仇恨，并解锁独立 30 码 8 秒硬嘲讽「大地怒吼」。\n|cffFF6666代价：总输出封顶 ≤ 输出萨 60%，纯输出专精增伤折算为仇恨与格挡盾。|r" },
            { id=702, slot=2, tier=1, col=1, maxRank=3, prereq=0,   excl=0,   icon="Spell_Nature_StoneSkinTotem",    name="岩肤图腾脉",
              desc="脚下插有任意大地系图腾时，获得额外最大生命与 3%/6%/9% 物理减伤（并入非护甲总减伤硬帽；离开或被拆即失）。" },
            { id=703, slot=3, tier=1, col=4, maxRank=2, prereq=0,   excl=0,   icon="Spell_Nature_LightningShield",   name="盾脉雷震",
              desc="成功格挡物理攻击回复少量法力（1.5 秒内置间隔并受每分钟回蓝总帽约束）并弹出自然雷电反仇。" },
            { id=704, slot=4, tier=2, col=2, maxRank=3, prereq=701, excl=0,   icon="Spell_Fire_SealOfFire",          name="地裂震荡",
              desc="火焰新星与闪电链引发 8 码岩震，施加高群拉仇恨（受目标数与仇恨倍率上限约束）及 10% 攻速减缓（不与雷霆叠加）。" },
            { id=705, slot=5, tier=2, col=3, maxRank=3, prereq=701, excl=0,   icon="Spell_Nature_SkinofEarth",       name="自护大地盾",
              desc="专属 8 层自身「磐石大地之盾」，挨打回血并减伤 4%/7%/10%（与奶萨大地盾取高互斥，受每分钟自疗总帽约束）。" },
            { id=706, slot=6, tier=2, col=4, maxRank=2, prereq=0,   excl=0,   icon="Spell_Nature_StoneClawTotem",    name="石爪壁垒",
              desc="石爪图腾重做为 20 秒主动手牌：插下即套厚实「岩石吸收盾」（上限 ≤ 最大生命 22%），专接首领读条重击。" },
            { id=707, slot=7, tier=3, col=2, maxRank=3, prereq=704, excl=0,   icon="Spell_Shaman_MaelstromWeapon",   name="漩涡磐石桥",
              desc="挨打亦稳步叠漩涡；满层瞬发闪电链=大范围群拉，瞬发治疗波=0 蓝耗急救自奶（吃坦克自疗缩放）并附 4 秒护甲提升。" },
            { id=708, slot=8, tier=3, col=3, maxRank=2, prereq=705, excl=0,   icon="Spell_Nature_Cyclone",           name="震地拉扯",
              desc="风剪成功打断后：1/2 额外沉默 2 秒，2/2 对非首领可控远程怪施加大地牵引近身（PVP 仅保留基础打断）。" },
            { id=709, slot=9, tier=4, col=2, maxRank=1, prereq=707, excl=710, icon="Spell_Nature_EarthElemental_Totem", name="泰坦岩躯",
              desc="终极二选一（与灵界土元互斥）：2 分钟冷却化身岩石巨人 10 秒，承伤 -35%（受总减伤硬帽封顶）、免击退/晕，期间移速 -15%。" },
            { id=710, slot=10,tier=4, col=3, maxRank=1, prereq=708, excl=709, icon="Spell_Nature_ElementalShields",  name="灵界土元",
              desc="终极二选一（与泰坦岩躯互斥）：2 分钟冷却唤出禁嘲讽精锐土元素护主 15 秒分摊 25% 伤（PVP 折半），每 3 秒为队友刷大地微盾。" },
        },
    },
}

_G.SoulcorePage4Config = C
if type(_G.SoulcorePage4OnConfigReady) == "function" then
    pcall(_G.SoulcorePage4OnConfigReady)
end
