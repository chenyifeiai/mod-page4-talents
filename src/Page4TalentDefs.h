/*
 * Soulcore Page 4 Talents — Node Definitions & Error Codes (Step 1 skeleton)
 *
 * All 30 template nodes are transcribed verbatim from:
 *   soulcore-work/wave1/page4-talents/02-coefficient-skeleton.md (#932 / #937)
 *
 * RED LINE: No spell IDs or unverified coefficients are fabricated here.
 *           effectSpellId is backfilled strictly 1:1 with each node's passive tracking
 *           aura ID from step2/05-spell-registry.md & step2/05-spell-dbc-spec.json:
 *             - Death Knight 601..610 -> 83001..83010 (10 passive auras)
 *             - Shaman       701..710 -> 83201..83210 (10 passive auras)
 *             - Mage         801..810 -> 83101..83110 (10 passive auras)
 *           The remaining 26 functional/active/proc/debuff sub-spells (83021..83028,
 *           83121..83130, 83221..83228) are 1:N or span nodes (e.g. 801->83121/83122/83123,
 *           610->83025/83026, 701->83221/83222, 810->83128/83129, 83122 spans 801/805,
 *           and 8 nodes have no active sub-spell), so they stay centralized in
 *           Page4TalentEffects.h::Page4SpellIds and MUST NOT be forced into this 1:1 slot.
 */

#ifndef PAGE4_TALENT_DEFS_H
#define PAGE4_TALENT_DEFS_H

#include "Define.h"
#include "Page4TalentWhitelists.h"
#include "SharedDefines.h"

#include <array>
#include <cstddef>

namespace Page4Talents
{
    // Aligned with core MAX_TALENT_SPECS (2)
    constexpr uint8 PAGE4_MAX_SPEC_SLOTS = 2;
    // Per-spec total Page 4 point cap (#932 / #937)
    constexpr uint8 PAGE4_MAX_TOTAL_POINTS = 20;
    // Regular class preview / unlock levels (all 9 regular classes at 15/20; Fusion 2.0 full rollout)
    constexpr uint8 PAGE4_REGULAR_PREVIEW_LEVEL = 15;
    constexpr uint8 PAGE4_REGULAR_UNLOCK_LEVEL = 20;
    // Death Knight birth unlock level (#937)
    constexpr uint8 PAGE4_DK_UNLOCK_LEVEL = 55;
    // Tier unlock thresholds: T1=0, T2=5, T3=10, T4=15 (#932 / #937)
    constexpr std::array<uint8, 4> PAGE4_TIER_REQ = { 0, 5, 10, 15 };

    // Full-Roster Unlock Helpers (All 9 regular classes 15/20; Death Knight 55/55)
    constexpr uint8 GetPage4PreviewLevel(uint8 classId)
    {
        if (classId == CLASS_DEATH_KNIGHT)
            return PAGE4_DK_UNLOCK_LEVEL;
        return PAGE4_REGULAR_PREVIEW_LEVEL;
    }

    constexpr uint8 GetPage4UnlockLevel(uint8 classId)
    {
        if (classId == CLASS_DEATH_KNIGHT)
            return PAGE4_DK_UNLOCK_LEVEL;
        return PAGE4_REGULAR_UNLOCK_LEVEL;
    }

    // Stable node_id encoding: classId * 100 + slotIndex (slotIndex 1..10)
    // Class IDs verified from core SharedDefines.h:131-133:
    //   CLASS_DEATH_KNIGHT = 6 (601..610)
    //   CLASS_SHAMAN       = 7 (701..710)
    //   CLASS_MAGE         = 8 (801..810)
    constexpr uint16 MakeNodeId(uint8 classId, uint8 slotIndex)
    {
        return uint16(classId) * 100u + uint16(slotIndex);
    }

    struct Page4NodeDef
    {
        uint16 nodeId;
        uint8 classId;
        uint8 slotIndex;          // 1..10
        uint8 tier;               // 1..4
        uint8 tierRequiredPoints; // T1=0, T2=5, T3=10, T4=15
        uint8 maxRank;            // from 02-coefficient-skeleton.md (#932)
        uint16 prereqNodeId;      // 0 if none
        uint8 prereqMinRank;      // Finalized (#944/#945): minRank=1 for all prereqs; pacing enforced by tier thresholds (T2=5, T3=10, T4=15)
        uint16 exclusiveNodeId;   // ⑨ <-> ⑩ mutual exclusion, 0 otherwise
        char const* name;         // #932 canonical Chinese name
        uint32 effectSpellId;     // 1:1 passive tracking aura ID (step2/05-spell-registry.md & 05-spell-dbc-spec.json); 26 1:N active/proc sub-spells stay in Page4TalentEffects.h::Page4SpellIds
    };

    enum class Page4LearnError : uint8
    {
        OK = 0,
        MODULE_DISABLED,
        INVALID_PLAYER,
        RANDOM_BOT_DENIED,
        HEADLESS_WRITE_DENIED,
        UNKNOWN_NODE,
        WRONG_CLASS,
        LEVEL_LOCKED,
        LEVEL_LOCKED_PREVIEW,
        INACTIVE_SPEC_DENIED,
        SPEC_FROZEN,
        COOLDOWN_ACTIVE,
        OVER_CAP_LOCKED,
        NO_FREE_POINTS,
        PAGE4_CAP_REACHED,
        NODE_MAX_RANK,
        TIER_THRESHOLD_NOT_MET,
        PREREQ_NOT_MET,
        EXCLUSIVE_CONFLICT,
        DB_COMMIT_FAILED
    };

    inline char const* ToString(Page4LearnError err)
    {
        switch (err)
        {
            case Page4LearnError::OK:                     return "OK";
            case Page4LearnError::MODULE_DISABLED:        return "MODULE_DISABLED";
            case Page4LearnError::INVALID_PLAYER:         return "INVALID_PLAYER";
            case Page4LearnError::RANDOM_BOT_DENIED:      return "RANDOM_BOT_DENIED";
            case Page4LearnError::HEADLESS_WRITE_DENIED:  return "HEADLESS_WRITE_DENIED";
            case Page4LearnError::UNKNOWN_NODE:           return "UNKNOWN_NODE";
            case Page4LearnError::WRONG_CLASS:            return "WRONG_CLASS";
            case Page4LearnError::LEVEL_LOCKED:           return "LEVEL_LOCKED";
            case Page4LearnError::LEVEL_LOCKED_PREVIEW:   return "LEVEL_LOCKED_PREVIEW";
            case Page4LearnError::INACTIVE_SPEC_DENIED:   return "INACTIVE_SPEC_DENIED";
            case Page4LearnError::SPEC_FROZEN:            return "SPEC_FROZEN";
            case Page4LearnError::COOLDOWN_ACTIVE:        return "COOLDOWN_ACTIVE";
            case Page4LearnError::OVER_CAP_LOCKED:        return "OVER_CAP_LOCKED";
            case Page4LearnError::NO_FREE_POINTS:         return "NO_FREE_POINTS";
            case Page4LearnError::PAGE4_CAP_REACHED:      return "PAGE4_CAP_REACHED";
            case Page4LearnError::NODE_MAX_RANK:          return "NODE_MAX_RANK";
            case Page4LearnError::TIER_THRESHOLD_NOT_MET: return "TIER_THRESHOLD_NOT_MET";
            case Page4LearnError::PREREQ_NOT_MET:         return "PREREQ_NOT_MET";
            case Page4LearnError::EXCLUSIVE_CONFLICT:     return "EXCLUSIVE_CONFLICT";
            case Page4LearnError::DB_COMMIT_FAILED:       return "DB_COMMIT_FAILED";
            default:                                      return "UNKNOWN_ERROR";
        }
    }

    // 100 nodes across all 10 playable classes (10 per class).
    // Note: prereqMinRank is finalized at 1 for all prereqs (#944/#945); pacing enforced by tier thresholds (T2=5, T3=10, T4=15).
    // Note: effectSpellId backfilled 100/100 with 1:1 passive tracking aura IDs (compile-time checked against Page4SpellIds).
    inline constexpr std::array<Page4NodeDef, 100> PAGE4_NODES = { {
        // ---- Warrior (CLASS_WARRIOR = 1): 角斗士 (Fusion 2.0: 7+9+10+2 = 28-choose-20, dual capstone excl!) ----
        { 101, CLASS_WARRIOR,  1, 1,  0, 1,   0, 0,   0, "角斗誓约",     83301 },
        { 102, CLASS_WARRIOR,  2, 1,  0, 3, 101, 1,   0, "重盾专精",     83302 },
        { 103, CLASS_WARRIOR,  3, 1,  0, 3, 101, 1,   0, "铁血步法",     83303 },
        { 104, CLASS_WARRIOR,  4, 2,  5, 3, 101, 1,   0, "连环盾击",     83304 },
        { 105, CLASS_WARRIOR,  5, 2,  5, 3, 101, 1,   0, "裂甲盾缘",     83305 },
        { 106, CLASS_WARRIOR,  6, 2,  5, 3, 101, 1,   0, "碎盾重击",     83306 },
        { 107, CLASS_WARRIOR,  7, 3, 10, 5, 104, 1,   0, "血沙斗气",     83307 },
        { 108, CLASS_WARRIOR,  8, 3, 10, 5, 105, 1,   0, "震荡盾波",     83308 },
        { 109, CLASS_WARRIOR,  9, 4, 15, 1, 107, 1, 110, "斯巴达战吼",   83309 },
        { 110, CLASS_WARRIOR, 10, 4, 15, 1, 108, 1, 109, "决斗旌旗",     83310 },

        // ---- Paladin (CLASS_PALADIN = 2): 神圣裁决 (Fusion 2.0: 7+9+10+2 = 28-choose-20, dual capstone excl!) ----
        { 201, CLASS_PALADIN,  1, 1,  0, 1,   0, 0,   0, "裁决圣典",     83401 },
        { 202, CLASS_PALADIN,  2, 1,  0, 3, 201, 1,   0, "圣火箭弦",     83402 },
        { 203, CLASS_PALADIN,  3, 1,  0, 3, 201, 1,   0, "光棱折射",     83403 },
        { 204, CLASS_PALADIN,  4, 2,  5, 3, 201, 1,   0, "远距审判官",   83404 },
        { 205, CLASS_PALADIN,  5, 2,  5, 3, 201, 1,   0, "烙印贯通",     83405 },
        { 206, CLASS_PALADIN,  6, 2,  5, 3, 201, 1,   0, "破晓圣枪",     83406 },
        { 207, CLASS_PALADIN,  7, 3, 10, 5, 204, 1,   0, "圣辉共鸣",     83407 },
        { 208, CLASS_PALADIN,  8, 3, 10, 5, 205, 1,   0, "光盾护体",     83408 },
        { 209, CLASS_PALADIN,  9, 4, 15, 1, 207, 1, 210, "天罚光炮",     83409 },
        { 210, CLASS_PALADIN, 10, 4, 15, 1, 208, 1, 209, "大审判官形态", 83410 },

        // ---- Hunter (CLASS_HUNTER = 3): 兽王游侠 (Fusion 2.0: 7+9+10+2 = 28-choose-20, dual capstone excl!) ----
        { 301, CLASS_HUNTER,  1, 1,  0, 1,   0, 0,   0, "莫克纳萨双刃", 83501 },
        { 302, CLASS_HUNTER,  2, 1,  0, 3, 301, 1,   0, "野性合击",     83502 },
        { 303, CLASS_HUNTER,  3, 1,  0, 3, 301, 1,   0, "游侠韧皮",     83503 },
        { 304, CLASS_HUNTER,  4, 2,  5, 3, 301, 1,   0, "撕裂双爪",     83504 },
        { 305, CLASS_HUNTER,  5, 2,  5, 3, 301, 1,   0, "兽群呼应",     83505 },
        { 306, CLASS_HUNTER,  6, 2,  5, 3, 301, 1,   0, "荒野旋斩",     83506 },
        { 307, CLASS_HUNTER,  7, 3, 10, 5, 304, 1,   0, "血脉狂猎",     83507 },
        { 308, CLASS_HUNTER,  8, 3, 10, 5, 305, 1,   0, "猎手反击",     83508 },
        { 309, CLASS_HUNTER,  9, 4, 15, 1, 307, 1, 310, "雷克萨战嚎",   83509 },
        { 310, CLASS_HUNTER, 10, 4, 15, 1, 308, 1, 309, "荒野奔袭",     83510 },

        // ---- Rogue (CLASS_ROGUE = 4): 影剑客 (Fusion 2.0: 7+9+10+2 = 28-choose-20, dual capstone excl!) ----
        { 401, CLASS_ROGUE,  1, 1,  0, 1,   0, 0,   0, "影剑盟约",     83601 },
        { 402, CLASS_ROGUE,  2, 1,  0, 3, 401, 1,   0, "剑心铁骨",     83602 },
        { 403, CLASS_ROGUE,  3, 1,  0, 3, 401, 1,   0, "借力回气",     83603 },
        { 404, CLASS_ROGUE,  4, 2,  5, 3, 401, 1,   0, "旋刃群嘲",     83604 },
        { 405, CLASS_ROGUE,  5, 2,  5, 3, 401, 1,   0, "剑幕护盾",     83605 },
        { 406, CLASS_ROGUE,  6, 2,  5, 3, 401, 1,   0, "影步卸力",     83606 },
        { 407, CLASS_ROGUE,  7, 3, 10, 5, 404, 1,   0, "饮血剑舞",     83607 },
        { 408, CLASS_ROGUE,  8, 3, 10, 5, 405, 1,   0, "封喉截脉",     83608 },
        { 409, CLASS_ROGUE,  9, 4, 15, 1, 407, 1, 410, "幻影残像",     83609 },
        { 410, CLASS_ROGUE, 10, 4, 15, 1, 408, 1, 409, "赤红剑域",     83610 },

        // ---- Priest (CLASS_PRIEST = 5): 炽天使 (Fusion 2.0: 7+9+10+2 = 28-choose-20, dual capstone excl!) ----
        { 501, CLASS_PRIEST,  1, 1,  0, 1,   0, 0,   0, "炽天圣约",     83701 },
        { 502, CLASS_PRIEST,  2, 1,  0, 3, 501, 1,   0, "圣言咏唱",     83702 },
        { 503, CLASS_PRIEST,  3, 1,  0, 3, 501, 1,   0, "光羽护身",     83703 },
        { 504, CLASS_PRIEST,  4, 2,  5, 3, 501, 1,   0, "净火燎原",     83704 },
        { 505, CLASS_PRIEST,  5, 2,  5, 3, 501, 1,   0, "苦修审讯",     83705 },
        { 506, CLASS_PRIEST,  6, 2,  5, 3, 501, 1,   0, "圣罚新星",     83706 },
        { 507, CLASS_PRIEST,  7, 3, 10, 5, 504, 1,   0, "光涌瞬击",     83707 },
        { 508, CLASS_PRIEST,  8, 3, 10, 5, 505, 1,   0, "圣洁烙印",     83708 },
        { 509, CLASS_PRIEST,  9, 4, 15, 1, 507, 1, 510, "六翼炽天使",   83709 },
        { 510, CLASS_PRIEST, 10, 4, 15, 1, 508, 1, 509, "圣焰天降",     83710 },

        // ---- Death Knight (CLASS_DEATH_KNIGHT = 6): 死灵法师 (Fusion 2.0: 7+9+10+2 = 28-choose-20, dual capstone excl!) ----
        { 601, CLASS_DEATH_KNIGHT,  1, 1,  0, 1,   0, 0,   0, "死灵法典",     83001 },
        { 602, CLASS_DEATH_KNIGHT,  2, 1,  0, 3, 601, 1,   0, "魂力转注",     83002 },
        { 603, CLASS_DEATH_KNIGHT,  3, 1,  0, 3, 601, 1,   0, "冰骸缚足",     83003 },
        { 604, CLASS_DEATH_KNIGHT,  4, 2,  5, 3, 601, 1,   0, "疫病远爆",     83004 },
        { 605, CLASS_DEATH_KNIGHT,  5, 2,  5, 3, 601, 1,   0, "碎骨齐射",     83005 },
        { 606, CLASS_DEATH_KNIGHT,  6, 2,  5, 3, 601, 1,   0, "巫妖结界",     83006 },
        { 607, CLASS_DEATH_KNIGHT,  7, 3, 10, 5, 604, 1,   0, "亡者主宰",     83007 },
        { 608, CLASS_DEATH_KNIGHT,  8, 3, 10, 5, 605, 1,   0, "寒霜魂火",     83008 },
        { 609, CLASS_DEATH_KNIGHT,  9, 4, 15, 1, 607, 1, 610, "霜骸领主",     83009 },
        { 610, CLASS_DEATH_KNIGHT, 10, 4, 15, 1, 608, 1, 609, "巫妖形态",     83010 },

        // ---- Shaman (CLASS_SHAMAN = 7): 大地守护者 (Fusion 2.0: 7+9+10+2 = 28-choose-20, dual capstone excl!) ----
        { 701, CLASS_SHAMAN,  1, 1,  0, 1,   0, 0,   0, "磐石盟誓",     83201 },
        { 702, CLASS_SHAMAN,  2, 1,  0, 3, 701, 1,   0, "岩肤图腾脉",   83202 },
        { 703, CLASS_SHAMAN,  3, 1,  0, 3, 701, 1,   0, "盾脉雷震",     83203 },
        { 704, CLASS_SHAMAN,  4, 2,  5, 3, 701, 1,   0, "地裂震荡",     83204 },
        { 705, CLASS_SHAMAN,  5, 2,  5, 3, 701, 1,   0, "自护大地盾",   83205 },
        { 706, CLASS_SHAMAN,  6, 2,  5, 3, 701, 1,   0, "石爪壁垒",     83206 },
        { 707, CLASS_SHAMAN,  7, 3, 10, 5, 704, 1,   0, "漩涡磐石桥",   83207 },
        { 708, CLASS_SHAMAN,  8, 3, 10, 5, 705, 1,   0, "震地拉扯",     83208 },
        { 709, CLASS_SHAMAN,  9, 4, 15, 1, 707, 1, 710, "泰坦岩躯",     83209 },
        { 710, CLASS_SHAMAN, 10, 4, 15, 1, 708, 1, 709, "灵界土元",     83210 },

        // ---- Mage (CLASS_MAGE = 8): 时光编织者 (Fusion 2.0: 7+9+10+2 = 28-choose-20, dual capstone excl!) ----
        { 801, CLASS_MAGE,  1, 1,  0, 1,   0, 0,   0, "青铜沙漏",     83101 },
        { 802, CLASS_MAGE,  2, 1,  0, 3, 801, 1,   0, "时流节律",     83102 },
        { 803, CLASS_MAGE,  3, 1,  0, 3, 801, 1,   0, "凝滞微盾",     83103 },
        { 804, CLASS_MAGE,  4, 2,  5, 3, 801, 1,   0, "时光涟漪",     83104 },
        { 805, CLASS_MAGE,  5, 2,  5, 3, 801, 1,   0, "伤口倒带",     83105 },
        { 806, CLASS_MAGE,  6, 2,  5, 3, 801, 1,   0, "秘法共鸣",     83106 },
        { 807, CLASS_MAGE,  7, 3, 10, 5, 804, 1,   0, "加速沙漏",     83107 },
        { 808, CLASS_MAGE,  8, 3, 10, 5, 805, 1,   0, "时空驱散",     83108 },
        { 809, CLASS_MAGE,  9, 4, 15, 1, 807, 1, 810, "时光回溯领域", 83109 },
        { 810, CLASS_MAGE, 10, 4, 15, 1, 808, 1, 809, "永恒时空锚点", 83110 },

        // ---- Warlock (CLASS_WARLOCK = 9): 黑暗神格 (Fusion 2.0: 7+9+10+2 = 28-choose-20, dual capstone excl!) ----
        { 901, CLASS_WARLOCK,  1, 1,  0, 1,   0, 0,   0, "黑暗神格",     83801 },
        { 902, CLASS_WARLOCK,  2, 1,  0, 3, 901, 1,   0, "深渊魔甲",     83802 },
        { 903, CLASS_WARLOCK,  3, 1,  0, 3, 901, 1,   0, "邪血沸腾",     83803 },
        { 904, CLASS_WARLOCK,  4, 2,  5, 3, 901, 1,   0, "冥火震爆",     83804 },
        { 905, CLASS_WARLOCK,  5, 2,  5, 3, 901, 1,   0, "噬魂回春",     83805 },
        { 906, CLASS_WARLOCK,  6, 2,  5, 3, 901, 1,   0, "邪能魂盾",     83806 },
        { 907, CLASS_WARLOCK,  7, 3, 10, 5, 904, 1,   0, "恶魔共生壁垒", 83807 },
        { 908, CLASS_WARLOCK,  8, 3, 10, 5, 905, 1,   0, "虚空震慑",     83808 },
        { 909, CLASS_WARLOCK,  9, 4, 15, 1, 907, 1, 910, "深渊魔躯",     83809 },
        { 910, CLASS_WARLOCK, 10, 4, 15, 1, 908, 1, 909, "虚空领主盟约", 83810 },

        // ---- Druid (CLASS_DRUID = 11): 古树守卫 (Fusion 2.0: 7+9+10+2 = 28-choose-20, dual capstone excl!) ----
        { 1101, CLASS_DRUID,  1, 1,  0, 1,    0, 0,    0, "古树之种",   84101 },
        { 1102, CLASS_DRUID,  2, 1,  0, 3, 1101, 1,    0, "蔓生根须",   84102 },
        { 1103, CLASS_DRUID,  3, 1,  0, 3, 1101, 1,    0, "荆棘甲胄",   84103 },
        { 1104, CLASS_DRUID,  4, 2,  5, 3, 1101, 1,    0, "孢子爆裂",   84104 },
        { 1105, CLASS_DRUID,  5, 2,  5, 3, 1101, 1,    0, "树灵共生",   84105 },
        { 1106, CLASS_DRUID,  6, 2,  5, 3, 1101, 1,    0, "爆裂荆棘",   84106 },
        { 1107, CLASS_DRUID,  7, 3, 10, 5, 1104, 1,    0, "林海卫队",   84107 },
        { 1108, CLASS_DRUID,  8, 3, 10, 5, 1105, 1,    0, "翠绿回馈",   84108 },
        { 1109, CLASS_DRUID,  9, 4, 15, 1, 1107, 1, 1110, "世界树化身", 84109 },
        { 1110, CLASS_DRUID, 10, 4, 15, 1, 1108, 1, 1109, "铁木圣域",   84110 },
    } };

    inline std::array<Page4NodeDef, 100> const& GetAllPage4Nodes()
    {
        return PAGE4_NODES;
    }

    inline Page4NodeDef const* FindPage4Node(uint16 nodeId)
    {
        for (Page4NodeDef const& def : PAGE4_NODES)
        {
            if (def.nodeId == nodeId)
                return &def;
        }
        return nullptr;
    }

    // Exact spell ID whitelists are centralized in Page4TalentWhitelists.h (zero core dependencies,
    // single source of truth shared across Mage/DK/Shaman).
    // Authoritative Shaman expansion (Spell.dbc 49971 rows, SpellName[136]/Rank[153]/SpellFamilyName[208]=11):
    //   soulcore-work/wave1/page4-talents/step2/03-shaman-whitelist-expanded.md
    // RULE: Range checks MUST NOT enter code; whitelists match explicit spell IDs only.
    // PERMANENTLY EXCLUDED (已排除定版, #956):
    //   - 38115: 石肤图腾同名 Rank 2 杂项（参数与玩家链 8154 成套不同，永久排除，严禁进白名单）
    //   - 55277: 石爪图腾无 Rank 杂项（不属于玩家 Rank 1–10 技能链，永久排除，严禁进白名单）
}

#endif // PAGE4_TALENT_DEFS_H
