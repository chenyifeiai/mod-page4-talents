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
    // Regular class preview / unlock levels (#932 / #937)
    constexpr uint8 PAGE4_REGULAR_PREVIEW_LEVEL = 20;
    constexpr uint8 PAGE4_REGULAR_UNLOCK_LEVEL = 30;
    // Death Knight birth unlock level (#937)
    constexpr uint8 PAGE4_DK_UNLOCK_LEVEL = 55;
    // Tier unlock thresholds: T1=0, T2=5, T3=10, T4=15 (#932 / #937)
    constexpr std::array<uint8, 4> PAGE4_TIER_REQ = { 0, 5, 10, 15 };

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

    // 30 template nodes across 3 classes (10 per class).
    // Note: prereqMinRank is finalized at 1 for all prereqs (#944/#945); pacing enforced by tier thresholds (T2=5, T3=10, T4=15).
    // Note: effectSpellId backfilled 30/30 with 1:1 passive tracking aura IDs (0 kept at 0):
    //       DK 601..610 -> 83001..83010; Shaman 701..710 -> 83201..83210; Mage 801..810 -> 83101..83110.
    //       Aligned verbatim with Page4TalentEffects.h::Page4SpellIds::*_PASSIVE_AURA_IDS (compile-time checked).
    //       26 functional/active/proc/debuff sub-spells (83021..83028, 83121..83130, 83221..83228) are 1:N and stay in Page4SpellIds.
    inline constexpr std::array<Page4NodeDef, 30> PAGE4_NODES = { {
        // ---- Death Knight (CLASS_DEATH_KNIGHT = 6): 死灵法师 ----
        { 601, CLASS_DEATH_KNIGHT,  1, 1,  0, 1,   0, 0,   0, "死灵法典",     83001 },
        { 602, CLASS_DEATH_KNIGHT,  2, 1,  0, 3,   0, 0,   0, "魂力转注",     83002 },
        { 603, CLASS_DEATH_KNIGHT,  3, 1,  0, 2,   0, 0,   0, "冰骸缚足",     83003 },
        { 604, CLASS_DEATH_KNIGHT,  4, 2,  5, 3, 601, 1,   0, "疫病远爆",     83004 },
        { 605, CLASS_DEATH_KNIGHT,  5, 2,  5, 3, 601, 1,   0, "碎骨齐射",     83005 },
        { 606, CLASS_DEATH_KNIGHT,  6, 2,  5, 2,   0, 0,   0, "巫妖结界",     83006 },
        { 607, CLASS_DEATH_KNIGHT,  7, 3, 10, 3, 604, 1,   0, "亡者主宰",     83007 },
        { 608, CLASS_DEATH_KNIGHT,  8, 3, 10, 2, 605, 1,   0, "寒霜魂火",     83008 },
        { 609, CLASS_DEATH_KNIGHT,  9, 4, 15, 1, 607, 1, 610, "霜骸领主",     83009 },
        { 610, CLASS_DEATH_KNIGHT, 10, 4, 15, 1, 608, 1, 609, "巫妖形态",     83010 },

        // ---- Shaman (CLASS_SHAMAN = 7): 大地守护者 ----
        { 701, CLASS_SHAMAN,  1, 1,  0, 1,   0, 0,   0, "磐石盟誓",     83201 },
        { 702, CLASS_SHAMAN,  2, 1,  0, 3,   0, 0,   0, "岩肤图腾脉",   83202 },
        { 703, CLASS_SHAMAN,  3, 1,  0, 2,   0, 0,   0, "盾脉雷震",     83203 },
        { 704, CLASS_SHAMAN,  4, 2,  5, 3, 701, 1,   0, "地裂震荡",     83204 },
        { 705, CLASS_SHAMAN,  5, 2,  5, 3, 701, 1,   0, "自护大地盾",   83205 },
        { 706, CLASS_SHAMAN,  6, 2,  5, 2,   0, 0,   0, "石爪壁垒",     83206 },
        { 707, CLASS_SHAMAN,  7, 3, 10, 3, 704, 1,   0, "漩涡磐石桥",   83207 },
        { 708, CLASS_SHAMAN,  8, 3, 10, 2, 705, 1,   0, "震地拉扯",     83208 },
        { 709, CLASS_SHAMAN,  9, 4, 15, 1, 707, 1, 710, "泰坦岩躯",     83209 },
        { 710, CLASS_SHAMAN, 10, 4, 15, 1, 708, 1, 709, "灵界土元",     83210 },

        // ---- Mage (CLASS_MAGE = 8): 时光编织者 ----
        { 801, CLASS_MAGE,  1, 1,  0, 1,   0, 0,   0, "青铜沙漏",     83101 },
        { 802, CLASS_MAGE,  2, 1,  0, 3,   0, 0,   0, "时流节律",     83102 },
        { 803, CLASS_MAGE,  3, 1,  0, 2,   0, 0,   0, "凝滞微盾",     83103 },
        { 804, CLASS_MAGE,  4, 2,  5, 3, 801, 1,   0, "时光涟漪",     83104 },
        { 805, CLASS_MAGE,  5, 2,  5, 3, 801, 1,   0, "伤口倒带",     83105 },
        { 806, CLASS_MAGE,  6, 2,  5, 2,   0, 0,   0, "秘法共鸣",     83106 },
        { 807, CLASS_MAGE,  7, 3, 10, 3, 804, 1,   0, "加速沙漏",     83107 },
        { 808, CLASS_MAGE,  8, 3, 10, 2, 805, 1,   0, "时空驱散",     83108 },
        { 809, CLASS_MAGE,  9, 4, 15, 1, 807, 1, 810, "时光回溯领域", 83109 },
        { 810, CLASS_MAGE, 10, 4, 15, 1, 808, 1, 809, "永恒时空锚点", 83110 },
    } };

    inline std::array<Page4NodeDef, 30> const& GetAllPage4Nodes()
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
