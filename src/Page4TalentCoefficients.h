/*
 * Soulcore Page 4 Talents — Initial Coefficients & Pure Cap Logic Skeleton (Step 2b-1)
 *
 * ZERO core dependencies (NO Player.h / Define.h / SharedDefines.h).
 * Safe for standalone C++17 compilation, unit tests, and static probes.
 *
 * Source:
 *   soulcore-work/wave1/page4-talents/step2_draft/04-proposed-initial-coefficients.md
 *   (Approved by #948 as staging implementation baseline.)
 *
 * BASELINE DISCLAIMER:
 *   所有系数均为「初始基线非定版」；上线前须跑完同装备木桩/副本 Boss/PVP 对照表，
 *   任何一项超线直接下调系数、不改玩法。
 *
 * SCOPE:
 *   Pure constants, runtime coefficient container, Shaman Aura 187 PVP isolation
 *   predicate, cap functions, and 60s rolling-window cap tracker ONLY.
 *   Gameplay effect hooks are mounted in Page4TalentEffects.h/.cpp (Step 2b-2).
 */

#ifndef PAGE4_TALENT_COEFFICIENTS_H
#define PAGE4_TALENT_COEFFICIENTS_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>

namespace Page4Talents
{
    // =========================================================================
    // Mage · Timeweaver Initial Baseline Coefficients (04 §1.1 / §1.2, TBD-12/15)
    // 初始基线非定版，超线下调系数不改玩法。
    // =========================================================================
    namespace MageTimeweaver
    {
        // §1.1 HandleProc conversion & soft/hard cap constants
        inline constexpr double R_DMG_CUT = 0.45;                // 对敌实际伤害 -45% (0.55x) (04 §1.1)
        inline constexpr double K_CONV_BASE = 0.97;              // Wave-2 unbind: folded half of 802 (+0.12) into root 801!
        inline constexpr double TIME_STITCH_BASE_MANA_CUT = 0.10;// Wave-2 unbind: baseline -10% Time Stitch mana cost in 801!
        inline constexpr double C_BASE = 2200.0;                 // 软封顶基础常数 (04 §1.1)
        inline constexpr double C_SP = 1.60;                     // 软封顶法强斜率 (SP=2800 -> 6680) (04 §1.1)
        inline constexpr double K_SOFT_SLOPE = 0.25;             // 超软封顶后边际递增斜率 (04 §1.1)
        inline constexpr double CAP_HARD_SINGLE = 11000.0;       // 单次触发绝对硬帽 (双道标各<=5500) (04 §1.1)
        inline constexpr bool CONV_HEAL_CAN_CRIT = false;        // 转疗禁暴击 (#936/#937, 03 §1.2)
        inline constexpr double CONV_HEAL_BONUS_MULT = 0.0;      // 转疗零二次法强加成 (#936/#937, 03 §1.2)
        inline constexpr std::uint32_t DOWNTIME_WINDOW_SEC = 15; // 空窗期验收窗口 (04 §1.1)
        inline constexpr double DOWNTIME_FLOOR_HPS_MIN = 1800.0; // 空窗期最低 HPS 门槛 (04 §1.1)
        inline constexpr double F_EVO = 0.50;                    // 唤醒引导期转疗倍率 (04 §1.2 ⑥)

        // §1.2 Node ① 时间缝合 (83122)
        inline constexpr std::uint32_t TIME_STITCH_CD_MS = 4500;
        inline constexpr double TIME_STITCH_MANA_PCT_BASE = 0.11;
        inline constexpr double TIME_STITCH_BASE_HEAL = 1400.0;
        inline constexpr double TIME_STITCH_SP_COEFF = 0.55;
        inline constexpr std::uint8_t BEACON_MAX_TARGETS = 2;    // (03 §1.2)
        inline constexpr std::uint32_t BEACON_DURATION_SEC = 30; // (03 §1.2)

        // §1.2 Node ② 时流节律 (0/3 — Wave-2 unbind: upgrade branch after 801 baseline fold)
        inline constexpr std::array<double, 3> FLOW_RHYTHM_MANA_COST_REDUCTION = { 0.06, 0.12, 0.18 };
        inline constexpr std::array<double, 3> FLOW_RHYTHM_K_CONV_BONUS = { 0.04, 0.08, 0.12 };

        // §1.2 Node ③ 凝滞微盾 (0/3, 83124 — redistributed for 28-choose-20)
        inline constexpr std::uint32_t STASIS_SHIELD_DURATION_SEC = 6;
        inline constexpr std::array<double, 3> STASIS_SHIELD_SP_COEFF = { 0.24, 0.47, 0.70 };
        inline constexpr double STASIS_SHIELD_MAX_HP_PCT_PVE = 0.15;
        inline constexpr double STASIS_SHIELD_MAX_HP_PCT_PVP = 0.10;

        // §1.2 Node ④ 时光涟漪 (0/3, 83125)
        inline constexpr double RIPPLE_RADIUS_YARDS = 15.0;
        inline constexpr std::uint8_t RIPPLE_MAX_TARGETS = 3;
        inline constexpr std::array<double, 3> RIPPLE_POOL_SHARE = { 0.25, 0.40, 0.55 };

        // §1.2 Node ⑤ 伤口倒带 (0/3)
        inline constexpr std::uint32_t WOUND_REWIND_WINDOW_SEC = 3;
        inline constexpr std::array<double, 3> WOUND_REWIND_RATIO = { 0.20, 0.35, 0.50 };
        inline constexpr std::uint32_t WOUND_REWIND_ICD_SEC = 8;
        inline constexpr double WOUND_REWIND_CAP_MAX_HP_PCT_PVE = 0.25;
        inline constexpr double WOUND_REWIND_CAP_MAX_HP_PCT_PVP = 0.125;

        // §1.2 Node ⑥ 秘法共鸣 (0/3, 83130 — redistributed for 28-choose-20)
        inline constexpr std::array<std::uint32_t, 3> EVOCATION_CD_REDUCTION_SEC = { 30, 60, 90 };
        inline constexpr std::array<double, 3> EVOCATION_PULSE_MAX_HP_PCT = { 0.02, 0.04, 0.06 };

        // §1.2 Node ⑦ 加速沙漏 (0/5 — Wave-2 Rework: Time Stitch bounces extra echo heal to nearby injured ally!)
        inline constexpr std::uint32_t HASTE_HOURGLASS_DURATION_SEC = 6;
        inline constexpr std::array<double, 5> HASTE_HOURGLASS_HASTE_PVE = { 0.024, 0.048, 0.072, 0.096, 0.12 };
        inline constexpr double HASTE_HOURGLASS_PVP_HASTE_MULT = 0.50;
        inline constexpr std::array<double, 5> HASTE_HOURGLASS_HEALING_TAKEN = { 0.03, 0.06, 0.09, 0.12, 0.15 };
        inline constexpr std::array<double, 5> HASTE_HOURGLASS_ECHO_RATIO = { 0.25, 0.35, 0.45, 0.55, 0.65 };

        // §1.2 Node ⑧ 时空驱散 (0/5 — Wave-2 Rework: shorter CD, up to 3 dispels, +10% spell haste for 6s on dispel!)
        inline constexpr std::uint32_t CHRONO_DISPEL_CD_MS = 6000;
        inline constexpr std::array<std::uint32_t, 5> CHRONO_DISPEL_CD_REDUCTION_MS = { 500, 1000, 1500, 2000, 2500 };
        inline constexpr std::uint8_t CHRONO_DISPEL_MAX_REMOVALS = 3;
        inline constexpr double CHRONO_DISPEL_HASTE_BONUS = 0.10;
        inline constexpr std::uint32_t CHRONO_DISPEL_HASTE_DUR_MS = 6000;

        // §1.2 Node ⑨ 时光回溯领域 (1/1, 83127)
        inline constexpr std::uint32_t REWIND_FIELD_CD_SEC = 120;
        inline constexpr std::uint32_t REWIND_FIELD_DURATION_SEC = 6;
        inline constexpr double REWIND_FIELD_TICK_SP_COEFF = 0.35;
        inline constexpr std::uint8_t REWIND_FIELD_MAX_TARGETS = 5;
        inline constexpr double REWIND_FIELD_DAMAGE_RETURN_RATIO = 0.25;
        inline constexpr double REWIND_FIELD_RETURN_CAP_MAX_HP_PCT = 0.25;

        // §1.2 Node ⑩ 永恒时空锚点 (1/1, 83128 / 83129)
        inline constexpr std::uint32_t ETERNAL_ANCHOR_CD_SEC = 120;
        inline constexpr std::uint32_t ETERNAL_ANCHOR_DURATION_SEC = 8;
        inline constexpr double ETERNAL_ANCHOR_RESTORE_HP_PCT = 0.35;
        inline constexpr std::uint32_t TEMPORAL_EXHAUSTION_DURATION_SEC = 60;
        inline constexpr std::uint32_t WOUND_REWIND_EXHAUSTED_ICD_SEC = 16;
    }

    // =========================================================================
    // Death Knight · Necromancer Initial Baseline Coefficients (04 §2, TBD-13)
    // 初始基线非定版，超线下调系数不改玩法。
    // =========================================================================
    namespace DkNecromancer
    {
        // §2 Node ① 死灵法典 (1/1, 83021)
        inline constexpr double BONE_BOLT_SP_COEFF = 0.72;       // EffectBonusMultiplier (04 §2)
        inline constexpr double K_STR2SP = 0.85;                 // Aura 174: 1 STR -> 0.85 SP (04 §2)
        inline constexpr double CAP_RP_60S = 260.0;              // 符能每分钟收益帽 RP/min (04 §2)
        inline constexpr double T_CONSUME_SEC = 3.0;             // 疫病远爆严格扣除疾病剩余秒数 (04 §2 ④)
        inline constexpr double ICD_PLAGUE_TARGET_SEC = 6.0;     // 疫病远爆每目标 ICD 秒数 (04 §2 ④)
        inline constexpr double BONE_BOLT_RANGE_YARDS = 30.0;
        inline constexpr std::uint32_t BONE_BOLT_CAST_MS = 1500;
        inline constexpr double BONE_BOLT_BASE_DMG_MIN = 480.0;
        inline constexpr double BONE_BOLT_BASE_DMG_MAX = 560.0;
        inline constexpr double BONE_BOLT_RP_GAIN = 10.0;
        inline constexpr double MELEE_WHITE_DMG_PENALTY = 0.55;  // 近战白字 -55% (04 §2 ①)
        inline constexpr double PARRY_PENALTY = 0.08;            // 招架率 -8% (04 §2 ①)
        inline constexpr double DEATH_STRIKE_HEAL_PENALTY = 0.40;// 灵界打击自疗 -40% (04 §2 ①)
        inline constexpr double PVP_TOTAL_DMG_PENALTY = 0.10;    // PVP 总伤 -10% (04 §2 ①)

        // §2 Node ② 魂力转注 (0/3)
        inline constexpr std::array<double, 3> SOUL_INFUSION_SPELL_HASTE = { 0.02, 0.04, 0.06 };
        inline constexpr std::array<double, 3> SOUL_INFUSION_SPELL_CRIT = { 0.02, 0.04, 0.06 };
        inline constexpr std::array<double, 3> SOUL_INFUSION_COIL_PROC_CHANCE = { 0.20, 0.35, 0.50 };
        inline constexpr std::array<double, 3> SOUL_INFUSION_COIL_RP_DISCOUNT = { 0.15, 0.30, 0.45 };
        inline constexpr std::uint32_t SOUL_INFUSION_ICD_MS = 3000;

        // §2 Node ③ 冰骸缚足 (0/3 — Wave-2 Rework: triggers on Frost Fever OR Brittle Bone, 100% Boss-usable!)
        inline constexpr std::uint32_t BRITTLE_BONE_DURATION_SEC = 8;
        inline constexpr std::array<double, 3> BRITTLE_BONE_BONUS_DMG = { 0.05, 0.10, 0.15 };

        // §2 Node ④ 疫病远爆 (0/3 — Wave-2 Rework: NO disease duration strip + 5 RP refund!)
        inline constexpr double PLAGUE_DETONATE_RANGE_YARDS = 30.0;
        inline constexpr std::array<double, 3> PLAGUE_DETONATE_TICK_MULT = { 0.65, 0.85, 1.00 };
        inline constexpr double PLAGUE_DETONATE_RP_REFUND = 5.0;

        // §2 Node ⑤ 碎骨齐射 (0/3, 83022 — Wave-2 Rework: stronger splinters + 4th Bone Bolt crit-equivalent burst!)
        inline constexpr std::uint32_t SHATTER_VOLLEY_EVERY_N = 4;
        inline constexpr std::uint8_t SHATTER_VOLLEY_SPLINTER_COUNT = 2;
        inline constexpr std::array<double, 3> SHATTER_VOLLEY_PVE_MULT = { 0.50, 0.75, 1.00 };
        inline constexpr std::uint8_t SHATTER_VOLLEY_PVP_MAX_TARGETS = 1;
        inline constexpr double SHATTER_VOLLEY_PVP_MULT = 0.45;
        inline constexpr std::array<double, 3> SHATTER_VOLLEY_ST_RP_REFUND = { 6.0, 9.0, 12.0 };
        inline constexpr std::array<double, 3> SHATTER_VOLLEY_ST_CRIT_BONUS = { 0.25, 0.40, 0.50 };

        // §2 Node ⑥ 巫妖结界 (0/3, 83023 — redistributed for 28-choose-20)
        inline constexpr std::uint32_t LICH_WARD_CD_SEC = 15;
        inline constexpr double LICH_WARD_RP_COST = 30.0;        // (03 §1.1)
        inline constexpr std::array<double, 3> LICH_WARD_SP_COEFF = { 0.37, 0.73, 1.10 };
        inline constexpr double LICH_WARD_MAX_HP_PCT_PVE = 0.18;
        inline constexpr double LICH_WARD_MAX_HP_PCT_PVP = 0.12;
        inline constexpr double LICH_WARD_KNOCKBACK_YARDS = 6.0;

        // §2 Node ⑦ 亡者主宰 (0/5 — Wave-2 Rework: 10..50% ghoul aspd + 5s ICD ghoul lunge strike!)
        inline constexpr std::array<double, 5> MASTER_DEAD_GHOUL_ASPD = { 0.10, 0.20, 0.30, 0.40, 0.50 };
        inline constexpr std::array<double, 5> MASTER_DEAD_THREAT_SHARE = { 0.04, 0.08, 0.12, 0.16, 0.20 };
        inline constexpr std::uint32_t MASTER_DEAD_LUNGE_ICD_MS = 5000;
        inline constexpr double MASTER_DEAD_LUNGE_SP_PER_RANK = 0.12;
        inline constexpr std::uint32_t MASTER_DEAD_FRENZY_DUR_MS = 12000;

        // §2 Node ⑨ 霜骸领主 (1/1, 83024)
        inline constexpr std::uint32_t FROSTBONE_LORD_CD_SEC = 60;
        inline constexpr std::uint8_t FROSTBONE_LORD_SUMMON_COUNT = 2;
        inline constexpr std::uint32_t FROSTBONE_LORD_DURATION_SEC = 18;
        inline constexpr double FROSTBONE_LORD_CAST_INTERVAL_SEC = 2.0;
        inline constexpr std::uint32_t FROSTBONE_LORD_VOLLEY_INTERVAL_MS = 2000;
        inline constexpr double FROSTBONE_LORD_TOTAL_DMG_SHARE_CAP = 0.07;
        inline constexpr double FROSTBONE_LORD_BURST_5S_CAP = 0.10;
        inline constexpr bool FROSTBONE_LORD_ALLOW_TAUNT = false;
        inline constexpr bool FROSTBONE_LORD_ALLOW_PROCS = false;
        inline constexpr double FROSTBONE_LORD_VOLLEY_DMG_SCALE = 1.0;

        // §2 Node ⑩ 巫妖形态 (1/1, 83025 / 83026 — Wave-2 Rework: +25% spell haste + -30% RP cost + instant Bone Bolt!)
        inline constexpr std::uint32_t LICH_FORM_CD_SEC = 90;
        inline constexpr std::uint32_t LICH_FORM_DURATION_SEC = 12;
        inline constexpr std::uint32_t LICH_FORM_GCD_MS = 1000;
        inline constexpr double LICH_FORM_HASTE_BONUS = 0.25;
        inline constexpr double LICH_FORM_RP_DISCOUNT = 0.30;
        inline constexpr std::uint32_t SOUL_EXHAUSTION_DURATION_SEC = 6;
        inline constexpr double SOUL_EXHAUSTION_SPEED_PENALTY = 0.08;
    }

    // =========================================================================
    // Shaman · Earthwarden Initial Baseline Coefficients (04 §3, TBD-14)
    // 初始基线非定版，超线下调系数不改玩法。
    // =========================================================================
    namespace ShamanEarthwarden
    {
        // §3 Core tank caps & multipliers
        inline constexpr double R_NON_ARMOR_CAP = 0.45;          // 非护甲总减伤硬帽 (04 §3 ①)
        inline constexpr double R_NON_ARMOR_NORMAL_CAP = 0.22;   // 常规态非护甲上限 (04 §3 ①)
        inline constexpr double M_THREAT_CAP = 2.60;             // 仇恨倍率上限 (04 §3 ①)
        inline constexpr double THREAT_MULT_BASE = 2.05;         // 磐石盟誓基础仇恨倍率 (04 §3 ①)
        inline constexpr std::uint32_t N_AOE_CAP = 6;            // 群拉目标数上限 (04 §3 ④)
        inline constexpr double CAP_MANA_60S_PCT = 0.28;         // 每分钟回蓝硬帽 28% MaxMana/min (04 §3 ③)
        inline constexpr double CAP_SELFHEAL_60S_PCT = 0.45;     // 每分钟自疗总帽 45% MaxHP/min (04 §3 ⑤/⑦)
        inline constexpr double F_TANK_HEAL = 0.65;              // 坦克态治疗波缩放 (04 §3 ⑦)
        inline constexpr double F_TANK_HEAL_PVP_MULT = 0.75;     // PVP 叠加缩放 (04 §3 ⑦)

        // §3 Node ① 磐石盟誓 (1/1, 83221 / 83222)
        inline constexpr std::int32_t BOSS_CRIT_AURA_187_MOD = -6;
        inline constexpr double BOSS_CRIT_REDUCTION_TOTAL_CAP = 0.056; // 5.6%
        inline constexpr double MAIL_ARMOR_BONUS = 0.65;
        inline constexpr double STANCE_MAX_HP_BONUS = 0.15;            // Wave-2 EHP parity with Prot Warrior (~37k HP w/ 702)
        inline constexpr double SHIELD_BLOCK_VALUE_BONUS = 0.35;
        inline constexpr double TANK_DPS_RATIO_CAP = 0.55;
        inline constexpr double EARTH_HOWL_RANGE_YARDS = 30.0;
        inline constexpr std::uint32_t EARTH_HOWL_CD_SEC = 8;

        // §3 Node ② 岩肤图腾脉 (0/3)
        inline constexpr std::array<double, 3> STONESKIN_PULSE_MAX_HP = { 0.04, 0.08, 0.12 };
        inline constexpr std::array<double, 3> STONESKIN_PULSE_PHYS_DR = { 0.03, 0.06, 0.09 };

        // §3 Node ③ 盾脉雷震 (0/3, 83223 — Wave-2 Rework: block stacks armor + short DR!)
        inline constexpr std::uint32_t SHIELD_PULSE_ICD_MS = 1500;
        inline constexpr std::array<double, 3> SHIELD_PULSE_MANA_PCT = { 0.010, 0.020, 0.030 };
        inline constexpr double SHIELD_PULSE_ARMOR_PER_STACK = 0.03;
        inline constexpr std::uint8_t SHIELD_PULSE_MAX_STACKS = 5;
        inline constexpr std::array<double, 3> SHIELD_PULSE_BLOCK_DR = { 0.02, 0.04, 0.06 };
        inline constexpr std::uint32_t SHIELD_PULSE_BUFF_DUR_MS = 4000;

        // §3 Node ④ 地裂震荡 (0/3, 83224 — Wave-2 Rework: +1.5s non-boss stun + 2% mana!)
        inline constexpr double EARTH_SHATTER_RADIUS_YARDS = 8.0;
        inline constexpr double EARTH_SHATTER_BASE_DMG_MIN = 220.0;
        inline constexpr double EARTH_SHATTER_BASE_DMG_MAX = 260.0;
        inline constexpr double EARTH_SHATTER_AP_COEFF = 0.35;
        inline constexpr double EARTH_SHATTER_DMG_TUNE_SCALE = 1.0;
        inline constexpr std::array<double, 3> EARTH_SHATTER_EXTRA_THREAT = { 0.20, 0.35, 0.50 };
        inline constexpr double EARTH_SHATTER_ATTACK_SPEED_SLOW = 0.10;
        inline constexpr std::int32_t EARTH_SHATTER_ATTACK_SPEED_SLOW_PCT = -10;
        inline constexpr std::uint32_t EARTH_SHATTER_STUN_MS = 1500;
        inline constexpr double EARTH_SHATTER_MANA_PCT = 0.02;
        inline constexpr std::uint32_t EARTH_SHATTER_MANA_ICD_MS = 3000;

        // §3 Node ⑤ 自护大地盾 (0/3, 83225)
        inline constexpr std::uint8_t SELF_EARTH_SHIELD_CHARGES = 8;
        inline constexpr std::array<double, 3> SELF_EARTH_SHIELD_DR = { 0.04, 0.07, 0.10 };
        inline constexpr std::array<double, 3> SELF_EARTH_SHIELD_HEAL_COEFF = { 0.35, 0.55, 0.75 };
        inline constexpr double SELF_EARTH_SHIELD_AP_RATIO = 0.30;
        inline constexpr std::uint32_t SELF_EARTH_SHIELD_ICD_MS = 3500;

        // §3 Node ⑥ 石爪壁垒 (0/3, 83226)
        inline constexpr std::uint32_t STONECLAW_BULWARK_CD_SEC = 20;
        inline constexpr std::array<double, 3> STONECLAW_BULWARK_AP_COEFF = { 0.73, 1.47, 2.20 };
        inline constexpr double STONECLAW_BULWARK_MAX_HP_PCT_PVE = 0.22;
        inline constexpr double STONECLAW_BULWARK_MAX_HP_PCT_PVP = 0.12;

        // §3 Node ⑦ 漩涡磐石桥 (0/5 — Wave-2 Rework: guaranteed 1 Maelstrom stack every 2s on hit + free Healing Wave + rank-scaled armor!)
        inline constexpr std::array<double, 5> MAELSTROM_HIT_PROC_CHANCE = { 1.0, 1.0, 1.0, 1.0, 1.0 };
        inline constexpr std::uint32_t MAELSTROM_HIT_PROC_ICD_MS = 2000;
        inline constexpr std::uint8_t MAELSTROM_FULL_STACKS = 5;
        inline constexpr std::uint32_t MAELSTROM_WAVE_ARMOR_DURATION_SEC = 6;
        inline constexpr double MAELSTROM_WAVE_ARMOR_BONUS = 0.15;
        inline constexpr std::array<double, 5> MAELSTROM_WAVE_ARMOR_BY_RANK = { 0.06, 0.10, 0.14, 0.18, 0.22 };

        // §3 Node ⑧ 震地拉扯 (0/5 — Wave-2 Rework: 3-target AoE interrupt + 2s silence!)
        inline constexpr std::uint32_t TREMOR_PULL_SILENCE_SEC = 2;
        inline constexpr std::uint32_t TREMOR_PULL_TARGET_ICD_SEC = 8;
        inline constexpr std::uint8_t TREMOR_PULL_EXTRA_TARGETS = 2;

        // §3 Node ⑨ 泰坦岩躯 (1/1, 83227)
        inline constexpr std::uint32_t TITAN_ROCK_CD_SEC = 120;
        inline constexpr std::uint32_t TITAN_ROCK_DURATION_SEC = 10;
        inline constexpr double TITAN_ROCK_DR = 0.35;
        inline constexpr double TITAN_ROCK_SPEED_PENALTY = 0.15;

        // §3 Node ⑩ 灵界土元 (1/1, 83228 — Wave-2 Rework: equalized vs 709 Titan Rock: 12% share & 3% micro-shield!)
        inline constexpr std::uint32_t SPIRIT_EARTH_ELEM_CD_SEC = 120;
        inline constexpr std::uint32_t SPIRIT_EARTH_ELEM_DURATION_SEC = 15;
        inline constexpr double SPIRIT_EARTH_ELEM_SHARE_PVE = 0.12;
        inline constexpr double SPIRIT_EARTH_ELEM_SHARE_PVP = 0.06;
        inline constexpr std::uint32_t SPIRIT_EARTH_ELEM_SHIELD_INTERVAL_SEC = 3;
        inline constexpr std::uint32_t SPIRIT_EARTH_ELEM_SHIELD_INTERVAL_MS = 3000;
        inline constexpr double SPIRIT_EARTH_ELEM_SHIELD_RADIUS_YARDS = 15.0;
        inline constexpr std::uint8_t SPIRIT_EARTH_ELEM_SHIELD_MAX_TARGETS = 5;
        inline constexpr double SPIRIT_EARTH_ELEM_SHIELD_MAX_HP_PCT = 0.03;
        inline constexpr bool SPIRIT_EARTH_ELEM_ALLOW_TAUNT = false;
    }

    // =========================================================================
    // Batch-2 Remaining 7 Classes Initial Baseline Coefficients
    // =========================================================================

    namespace WarriorGladiator
    {
        // Live-binary calibrated (Gladiator was 5868.2 vs Fury 4561.9 = 128.6%; tuned to ~100% redline)
        inline constexpr double STANCE_SWORD_BOARD_DMG_BONUS = 0.14;
        inline constexpr double STANCE_THREAT_REDUCTION = 0.35;
        inline constexpr double STANCE_DMG_TAKEN_PENALTY = 0.05;
        inline constexpr double PVP_DMG_PENALTY = 0.08;
        inline constexpr double SHIELD_CHARGE_AP_COEFF = 0.40;
        inline constexpr double ONSLAUGHT_DMG_BONUS = 0.14;
        inline constexpr std::array<int32_t, 3> MASTERY_RAGE_REFUND_INTERNAL = { 20, 40, 60 }; // 2/4/6 Rage
        // Wave-2 Anti-Autopilot: 104 reset lowered 20/35/50 -> 15/25/30% (+20% next SS at R3); 109 no longer double-resets SS!
        inline constexpr std::array<double, 3> COMBO_RESET_CHANCE = { 0.15, 0.25, 0.30 };
        inline constexpr std::uint32_t COMBO_RESET_ICD_MS = 6000;
        inline constexpr int32_t COMBO_RESET_RAGE_GAIN_INTERNAL = 50; // 5 Rage
        inline constexpr double COMBO_R3_NEXT_SS_BONUS = 0.20;
        // Wave-2 Node 105 Rework: true Armor-Rend heavy-hit route distinct from 104 reset route
        inline constexpr std::array<double, 3> ARMOR_REND_AP_COEFF = { 0.20, 0.40, 0.60 };
        inline constexpr std::array<double, 3> ARMOR_REND_SHATTERED_BONUS = { 0.05, 0.10, 0.15 };
        // Wave-2 Unbind: 101 grants R1 Shieldbreaker Slam baseline (0.35 AP, 3% vuln); 106 upgrades
        inline constexpr double SHIELDBREAKER_BASE_AP_COEFF = 0.35;
        inline constexpr std::array<double, 3> SHIELDBREAKER_AP_COEFF = { 0.50, 0.65, 0.80 };
        inline constexpr double SHATTERED_GUARD_BASE_BONUS_DMG = 0.03;
        inline constexpr std::array<double, 3> SHATTERED_GUARD_BONUS_DMG = { 0.05, 0.07, 0.09 };
        inline constexpr std::array<double, 5> BLOODSAND_HEAL_MAX_HP_PCT = { 0.006, 0.012, 0.018, 0.024, 0.03 };
        inline constexpr std::array<int32_t, 5> BLOODSAND_RAGE_INTERNAL = { 12, 24, 36, 48, 60 };
        inline constexpr std::uint32_t BLOODSAND_ICD_MS = 3000;
        inline constexpr std::array<double, 5> SHIELDWAVE_BONUS_DMG = { 0.10, 0.20, 0.30, 0.40, 0.50 };
        inline constexpr double SPARTAN_CRY_DMG_BONUS = 0.18;
        inline constexpr double SPARTAN_CRY_DMG_TAKEN_PENALTY = 0.10;
        inline constexpr int32_t BANNER_INITIAL_RAGE_INTERNAL = 300; // 30 Rage
        inline constexpr double BANNER_BONUS_DMG = 0.12;
    }

    namespace PaladinInquisition
    {
        // Live-binary calibrated (Inquisition was 4300.5 vs Ret 3306.8 = 130.0%; tuned toward ~100%)
        inline constexpr double STR_TO_SP_RATIO = 0.72;
        inline constexpr double VERDICT_BOLT_SP_COEFF = 0.58;
        inline constexpr double JUDGEMENT_FAR_MANA_PCT = 0.03;
        inline constexpr double MELEE_WHITE_PENALTY = 0.55;
        inline constexpr double MELEE_SIGNATURE_PENALTY = 0.45;
        inline constexpr double PVP_HOLY_DMG_PENALTY = 0.08;
        inline constexpr std::array<double, 3> BOWSTRING_MANA_REFUND_PCT = { 0.01, 0.02, 0.03 };
        inline constexpr std::array<double, 3> PRISMATIC_SHARD_RATIO = { 0.15, 0.28, 0.42 };
        inline constexpr std::array<double, 3> DISTANT_JUDICATOR_DMG_BONUS = { 0.06, 0.12, 0.18 };
        // Wave-2 Anti-Autopilot: Exo reset lowered 35/70/100% -> 10/20/30%
        inline constexpr std::array<double, 3> DISTANT_JUDICATOR_EXO_RESET_CHANCE = { 0.10, 0.20, 0.30 };
        inline constexpr std::array<double, 3> BRAND_PER_STACK_BONUS = { 0.02, 0.04, 0.06 };
        // Wave-2 Unbind: 201 grants R1 Dawnbreaker Lance baseline (0.42 SP); 206 upgrades
        inline constexpr double DAWNBREAKER_BASE_SP_COEFF = 0.42;
        inline constexpr std::array<double, 3> DAWNBREAKER_SP_COEFF = { 0.58, 0.72, 0.86 };
        inline constexpr std::array<double, 3> DAWNBREAKER_MANA_RESTORE_PCT = { 0.02, 0.03, 0.04 };
        inline constexpr double DAWNBREAKER_3STACK_DETONATE_MULT = 0.38;
        inline constexpr std::array<double, 5> HALO_FAR_DMG_BONUS = { 0.02, 0.04, 0.06, 0.08, 0.10 };
        inline constexpr std::array<double, 5> AEGIS_SHIELD_SP_COEFF = { 0.18, 0.36, 0.54, 0.72, 0.90 };
        inline constexpr double AEGIS_SHIELD_MAX_HP_CAP = 0.16;
        inline constexpr std::uint32_t AEGIS_ICD_MS = 12000;
        inline constexpr double BOMBARDMENT_SP_COEFF = 0.85;
        inline constexpr double ASCENDANCE_HOLY_DMG_BONUS = 0.16;
    }

    namespace HunterBeastmaster
    {
        // Live-binary calibrated (Beastmaster Ranger was 3245.3 vs MM 2661.7 = 121.9%; tuned toward ~100% redline)
        inline constexpr double STANCE_MELEE_DMG_BONUS = 0.18;
        inline constexpr double RANGED_SHOT_PENALTY = 0.55;
        inline constexpr double PVP_DMG_PENALTY = 0.08;
        inline constexpr double MELEE_MANA_RESTORE_PCT = 0.02;
        inline constexpr std::uint32_t MELEE_MANA_ICD_MS = 3000;
        inline constexpr double FLANKING_AP_COEFF = 0.38;
        inline constexpr double FLANKING_PET_SYNERGY_BONUS = 0.12;
        inline constexpr std::array<double, 3> FERAL_SYNERGY_DMG_BONUS = { 0.04, 0.08, 0.12 };
        inline constexpr std::array<double, 3> FERAL_SYNERGY_HEAL_PCT = { 0.015, 0.030, 0.045 };
        inline constexpr std::array<double, 3> RANGER_HIDE_DR = { 0.035, 0.07, 0.10 };
        inline constexpr std::array<double, 3> RENDING_BONUS_AP_COEFF = { 0.10, 0.20, 0.30 };
        inline constexpr std::array<double, 3> PACK_ECHO_RESET_CHANCE = { 0.20, 0.35, 0.50 };
        inline constexpr std::uint32_t PACK_ECHO_ICD_MS = 4000;
        // Wave-2 Unbind: 301 grants R1 Wild Axes Cleave baseline (0.22 AP, 3% pet heal); 306 upgrades
        inline constexpr double WILD_CLEAVE_BASE_AP_COEFF = 0.22;
        inline constexpr std::array<double, 3> WILD_CLEAVE_AP_COEFF = { 0.32, 0.45, 0.58 };
        inline constexpr double WILD_CLEAVE_BASE_PET_HEAL_PCT = 0.03;
        inline constexpr std::array<double, 3> WILD_CLEAVE_PET_HEAL_PCT = { 0.05, 0.08, 0.11 };
        inline constexpr std::array<double, 5> BLOODLINE_NEAR_BONUS = { 0.02, 0.04, 0.06, 0.08, 0.10 };
        inline constexpr std::array<double, 5> COUNTERSTRIKE_SHIELD_MAX_HP_PCT = { 0.04, 0.08, 0.12, 0.16, 0.20 };
        inline constexpr double MOKNATHAL_ROAR_DMG_BONUS = 0.14;
        inline constexpr double STAMPEDE_AP_COEFF = 0.60;
    }

    namespace RogueBladeDancer
    {
        // Live-binary EHP parity fix: leather +240% armor (~25k) + +25% base MaxHP (+4/8/12% via 402) prevents ICC Boss 1-shots!
        inline constexpr double LEATHER_ARMOR_BONUS = 2.40;
        inline constexpr double STANCE_MAX_HP_BONUS = 0.25;
        inline constexpr double BASE_PHYS_DR = 0.20;
        inline constexpr double TANK_DPS_KEEP_MULT = 0.52; // <=55% DPS cap enforced PRE-LOG!
        inline constexpr double THREAT_MULT_BASE = 2.05;   // Wave-2 aligned with Shaman 2.05!
        inline constexpr double THREAT_MULT_CAP = 2.60;
        inline constexpr std::array<double, 3> SWORDHEART_EXTRA_DR = { 0.03, 0.06, 0.09 };
        inline constexpr std::array<double, 3> SWORDHEART_MAX_HP_BONUS = { 0.04, 0.08, 0.12 };
        inline constexpr std::array<double, 3> SWORDHEART_HEAL_TAKEN_BONUS = { 0.03, 0.06, 0.09 };
        inline constexpr std::array<int32_t, 3> RIPOSTE_ENERGY_GAIN = { 3, 7, 10 };
        inline constexpr std::uint32_t RIPOSTE_ICD_MS = 2000;
        inline constexpr std::array<int32_t, 3> WHIRLING_FOK_ENERGY_REFUND = { 5, 10, 15 };
        inline constexpr std::array<double, 3> WHIRLING_EXTRA_THREAT = { 0.20, 0.35, 0.50 };
        // Wave-2 Unbind: 401 grants R1 Blade Curtain Ward baseline (0.85 AP); 405 upgrades
        inline constexpr double BLADE_WARD_BASE_AP_COEFF = 0.85;
        inline constexpr std::array<double, 3> BLADE_WARD_AP_COEFF = { 1.15, 1.45, 1.75 };
        inline constexpr double BLADE_WARD_MAX_HP_CAP_PVE = 0.22;
        inline constexpr double BLADE_WARD_MAX_HP_CAP_PVP = 0.12;
        inline constexpr std::array<double, 3> FEINT_STAGGER_DR = { 0.053, 0.107, 0.16 };
        inline constexpr std::array<double, 5> THROAT_SEAL_SPELL_DR = { 0.03, 0.06, 0.09, 0.12, 0.15 };
        inline constexpr std::uint32_t THROAT_SEAL_DURATION_MS = 6000;
        // Wave-2 Anti-Autopilot: dampened passive spam self-heal
        inline constexpr std::array<double, 5> BLOOD_DANCE_HEAL_PCT = { 0.005, 0.010, 0.015, 0.020, 0.025 };
        inline constexpr std::uint32_t BLOOD_DANCE_ICD_MS = 4000;
        inline constexpr double SELFHEAL_CAP_60S_PCT = 0.40;
        inline constexpr double PHANTOM_MIRAGE_DR = 0.35;
        inline constexpr double CRIMSON_DOMAIN_INSTANT_HEAL_PVE = 0.20;
        inline constexpr double CRIMSON_DOMAIN_INSTANT_HEAL_PVP = 0.10;
    }

    namespace PriestSeraphim
    {
        // Live-binary calibrated (Seraphim was 5361.6 vs Shadow 5091.8 = 105.3% pre-Wave-2; tuned toward ~100% incl. 508 Nova proc)
        inline constexpr double HOLY_OFFENSIVE_DMG_BONUS = 0.22;
        inline constexpr double SPIRIT_TO_SP_RATIO = 0.55;
        inline constexpr double SHADOW_DMG_PENALTY = 0.40;
        inline constexpr double ALLY_HEAL_PENALTY = 0.40;
        inline constexpr double PVP_HOLY_DMG_PENALTY = 0.08;
        inline constexpr double SERAPHIC_SPEAR_SP_COEFF = 0.72;
        inline constexpr double SERAPHIC_SPEAR_HF_BURST_MULT = 0.35;
        inline constexpr std::array<double, 3> CANTICLE_MANA_PCT = { 0.01, 0.02, 0.03 };
        inline constexpr std::uint32_t CANTICLE_ICD_MS = 3000;
        inline constexpr std::array<double, 3> FEATHER_SHIELD_SP_COEFF = { 0.17, 0.33, 0.50 };
        inline constexpr std::uint32_t FEATHER_ICD_MS = 10000;
        // Wave-2 Unbind: 501 folds baseline Holy Fire extend + 0.15 SP burn; 504 upgrades
        inline constexpr double WILDFIRE_BASE_SP_COEFF = 0.15;
        inline constexpr std::array<double, 3> WILDFIRE_BURN_SP_COEFF = { 0.25, 0.38, 0.50 };
        inline constexpr std::array<double, 3> PENANCE_BONUS_DMG = { 0.12, 0.24, 0.36 };
        inline constexpr std::array<double, 3> PENANCE_RESET_SPEAR_CHANCE = { 0.35, 0.70, 1.00 };
        inline constexpr std::array<double, 3> CHASTISE_NOVA_SP_COEFF = { 0.27, 0.53, 0.80 };
        inline constexpr std::array<double, 5> SURGE_PROC_CHANCE = { 0.09, 0.18, 0.27, 0.36, 0.45 };
        inline constexpr double SURGE_NEXT_SMITE_BONUS = 0.25;
        // Wave-2 Node 508 Rework: Mark of Sanctity stacks every 4s -> at 3 stacks next Holy/Chastise Nova guaranteed crit (+50%) + 5% mana!
        inline constexpr std::array<double, 5> SANCTITY_EXECUTE_BONUS = { 0.06, 0.12, 0.18, 0.24, 0.30 };
        inline constexpr std::array<double, 5> SANCTITY_THREAT_REDUCTION = { 0.08, 0.16, 0.24, 0.32, 0.40 };
        inline constexpr std::uint32_t SANCTITY_STACK_ICD_MS = 4000;
        inline constexpr std::uint8_t SANCTITY_MAX_STACKS = 3;
        inline constexpr double SANCTITY_NOVA_CRIT_BONUS = 0.50;
        inline constexpr double SANCTITY_NOVA_MANA_PCT = 0.05;
        inline constexpr double SIX_WINGED_DMG_BONUS = 0.22;
        inline constexpr double PILLAR_SP_COEFF = 1.00;
        inline constexpr double PILLAR_MANA_RESTORE_PCT = 0.12;
        inline constexpr double PILLAR_VULN_BONUS = 0.15;
    }

    namespace WarlockApotheosis
    {
        // Live-binary EHP parity fix: cloth +700% armor (~19.5k) + +30% base MaxHP (+4/8/12% via 902) prevents ICC Boss 1-shots!
        inline constexpr double CLOTH_ARMOR_BONUS = 7.00;
        inline constexpr double STANCE_MAX_HP_BONUS = 0.30;
        inline constexpr double BASE_PHYS_DR = 0.32;
        inline constexpr double BASE_MAGIC_DR = 0.10;
        inline constexpr double TANK_DPS_KEEP_MULT = 0.52; // <=55% DPS cap enforced PRE-LOG!
        inline constexpr double THREAT_MULT_BASE = 2.05;   // Wave-2 aligned with Shaman 2.05!
        inline constexpr double THREAT_MULT_CAP = 2.60;
        inline constexpr double DEMONIC_SLASH_SP_COEFF = 0.38;
        inline constexpr std::array<double, 3> CARAPACE_EXTRA_DR = { 0.03, 0.06, 0.09 };
        inline constexpr std::array<double, 3> CARAPACE_MAX_HP_BONUS = { 0.04, 0.08, 0.12 };
        inline constexpr std::array<double, 3> CARAPACE_HEAL_TAKEN_BONUS = { 0.03, 0.06, 0.09 };
        // Wave-2 Node 903 Rework: on-hit mana + 3s 5% DR!
        inline constexpr std::array<double, 3> FELBLOOD_MANA_PCT = { 0.010, 0.020, 0.030 };
        inline constexpr double FELBLOOD_DR_BONUS = 0.05;
        inline constexpr std::uint32_t FELBLOOD_DR_DUR_MS = 3000;
        inline constexpr std::uint32_t FELBLOOD_ICD_MS = 2000;
        inline constexpr double MANA_CAP_60S_PCT = 0.28;
        // Wave-2 Node 904 Rework: Demonic Slash empowers next Shadowflame within 4s (+50/75/100%) + AoE taunt!
        inline constexpr std::array<double, 3> NETHERFIRE_EXTRA_THREAT = { 0.20, 0.35, 0.50 };
        inline constexpr std::array<double, 3> NETHERFIRE_SHADOWFLAME_BONUS = { 0.50, 0.75, 1.00 };
        inline constexpr std::uint32_t NETHERFIRE_WINDOW_MS = 4000;
        // Wave-2 Anti-Autopilot: dampened passive spam self-heal
        inline constexpr std::array<double, 3> SOUL_LEECH_HEAL_PCT = { 0.006, 0.012, 0.018 };
        inline constexpr std::uint32_t SOUL_LEECH_ICD_MS = 3500;
        inline constexpr double SELFHEAL_CAP_60S_PCT = 0.40;
        inline constexpr std::array<double, 3> FEL_WARD_SP_COEFF = { 0.45, 0.90, 1.35 };
        inline constexpr double FEL_WARD_MAX_HP_CAP_PVE = 0.22;
        inline constexpr double FEL_WARD_MAX_HP_CAP_PVP = 0.12;
        inline constexpr std::array<double, 5> SYMBIOSIS_PET_DR = { 0.024, 0.048, 0.072, 0.096, 0.12 };
        inline constexpr std::array<double, 5> DEMONSCALE_BARRIER_SP_COEFF = { 0.11, 0.22, 0.33, 0.44, 0.55 };
        inline constexpr double ABYSSAL_BULWARK_DR = 0.35;
        inline constexpr double VOIDLORD_INSTANT_HEAL_PVE = 0.25;
        inline constexpr double VOIDLORD_INSTANT_HEAL_PVP = 0.125;
        inline constexpr double VOIDLORD_EXTRA_DR = 0.20;
    }

    namespace DruidGrovekeeper
    {
        inline constexpr bool ANCIENT_TREANT_ALLOW_TAUNT = false;
        inline constexpr bool ANCIENT_TREANT_ALLOW_PROCS = false;
        inline constexpr std::uint32_t ANCIENT_TREANT_VOLLEY_INTERVAL_MS = 2000;
        inline constexpr std::uint8_t ANCIENT_TREANT_MAX_ACTIVE = 2;
        inline constexpr double TREANT_THORN_DMG_SCALE = 1.0;
        // Live-binary calibrated (Grovekeeper was 4774.8 vs Balance 4569.4 = 104.5% pre-Wave-2; trimmed for 1107/1108 buffs -> ~100%)
        inline constexpr double TREANT_OWNER_SP_COEFF = 0.24;
        inline constexpr double NATURE_CORE_DMG_BONUS = 0.14;
        inline constexpr double PENALIZED_DIRECT_CUT = 0.20; // Starfire / Shred / Mangle (Cat) -20%
        inline constexpr double PVP_DMG_PENALTY = 0.08;
        // Wave-2 Node 1102 Rework: every 3rd Wrath cuts remaining Call Ancient Grove CD by 30/40/50% + restores 2/3/4% mana!
        inline constexpr std::uint8_t ROOTS_WRATH_THRESHOLD = 3;
        inline constexpr std::array<double, 3> ROOTS_CD_REDUCE_PCT = { 0.30, 0.40, 0.50 };
        inline constexpr std::array<double, 3> ROOTS_MANA_PCT = { 0.02, 0.03, 0.04 };
        inline constexpr std::array<int32_t, 3> ROOTS_CD_REDUCE_MS = { 500, 1000, 1500 };
        // Wave-2 Node 1103 Rework: DR + 2x capped Thorns reflect + primes instant Spore proc!
        inline constexpr std::array<double, 3> BRAMBLE_BARK_DR = { 0.027, 0.053, 0.08 };
        inline constexpr std::array<double, 3> BRAMBLE_THORNS_SP_COEFF = { 0.20, 0.35, 0.50 };
        inline constexpr std::uint32_t BRAMBLE_REFLECT_ICD_MS = 1500;
        inline constexpr std::array<double, 3> SPORE_DETONATE_SP_COEFF = { 0.16, 0.28, 0.40 };
        inline constexpr std::uint32_t SPORE_ICD_MS = 3000;
        // Wave-2 Unbind: 1101 folds half of 1105 (+6% Nature dmg, 1% mana); 1105 upgrades
        inline constexpr double SYMBIOSIS_BASE_NATURE_BONUS = 0.06;
        inline constexpr double SYMBIOSIS_BASE_MANA_PCT = 0.01;
        inline constexpr std::array<double, 3> SYMBIOSIS_NATURE_BONUS = { 0.03, 0.06, 0.09 };
        inline constexpr std::array<double, 3> SYMBIOSIS_MANA_PCT = { 0.01, 0.02, 0.03 };
        inline constexpr std::array<double, 3> EXPLOSIVE_BRAMBLES_SP_COEFF = { 0.27, 0.53, 0.80 };
        inline constexpr std::array<double, 3> EXPLOSIVE_BRAMBLES_INSECT_BONUS = { 0.05, 0.10, 0.15 };
        // Wave-2 Node 1107 Rework: Treant hits stack 5x Nature Vuln (+2%/stack) -> detonate for 20..100% SP!
        inline constexpr std::array<double, 5> GROVE_PHALANX_TREANT_BONUS = { 0.09, 0.18, 0.27, 0.36, 0.45 };
        inline constexpr double TREANT_VULN_PER_STACK = 0.02;
        inline constexpr std::uint8_t TREANT_VULN_MAX_STACKS = 5;
        inline constexpr double TREANT_VULN_DETONATE_SP_PER_RANK = 0.20;
        // Wave-2 Node 1108 Rework: Verdant Sap + Spore hits grant free zero-CD Explosive Brambles (10s ICD)!
        inline constexpr std::array<double, 5> VERDANT_SAP_HEAL_SP_COEFF = { 0.10, 0.20, 0.30, 0.40, 0.50 };
        inline constexpr std::uint32_t VERDANT_SAP_ICD_MS = 4000;
        inline constexpr std::uint32_t FREE_BRAMBLES_ICD_MS = 10000;
        inline constexpr double AVATAR_NATURE_DMG_BONUS = 0.20;
        // Wave-2 Node 1110 Rework: 20s 50% DR + 0.55 SP Thorns (true defensive capstone vs 1109!)
        inline constexpr double IRONBARK_DR = 0.50;
        inline constexpr double IRONBARK_THORNS_SP_COEFF = 0.55;
        inline constexpr std::uint32_t IRONBARK_DURATION_MS = 20000;
    }

    // =========================================================================
    // Runtime Tunable Coefficient Container (19 conf keys, Step 2b-2)
    // Populated by WorldScript::OnAfterConfigLoad; effect layer reads ONLY this
    // struct via GetRuntimeCoefficients() instead of duplicating constants.
    // =========================================================================

    struct Page4RuntimeCoefficients
    {
        // ---- Mage: Timeweaver (7) ----
        double mageDmgCut = MageTimeweaver::R_DMG_CUT;
        double mageConvBase = MageTimeweaver::K_CONV_BASE;
        double mageSoftCapBase = MageTimeweaver::C_BASE;
        double mageSoftCapSpCoeff = MageTimeweaver::C_SP;
        double mageSoftCapSlope = MageTimeweaver::K_SOFT_SLOPE;
        double mageHardCapSingle = MageTimeweaver::CAP_HARD_SINGLE;
        double mageEvocationConvMult = MageTimeweaver::F_EVO;

        // ---- Death Knight: Necromancer (5) ----
        double dkBoneBoltSpCoeff = DkNecromancer::BONE_BOLT_SP_COEFF;
        double dkStrToSpRatio = DkNecromancer::K_STR2SP;
        double dkRpCap60s = DkNecromancer::CAP_RP_60S;
        double dkPlagueConsumeSec = DkNecromancer::T_CONSUME_SEC;
        double dkPlagueTargetIcdSec = DkNecromancer::ICD_PLAGUE_TARGET_SEC;

        // ---- Shaman: Earthwarden (7) ----
        double shamanNonArmorDrCap = ShamanEarthwarden::R_NON_ARMOR_CAP;
        double shamanThreatMultCap = ShamanEarthwarden::M_THREAT_CAP;
        std::uint32_t shamanAoeTargetCap = ShamanEarthwarden::N_AOE_CAP;
        double shamanManaCap60sPct = ShamanEarthwarden::CAP_MANA_60S_PCT;
        double shamanSelfHealCap60sPct = ShamanEarthwarden::CAP_SELFHEAL_60S_PCT;
        double shamanTankHealScale = ShamanEarthwarden::F_TANK_HEAL;
        double shamanTankHealPvpMult = ShamanEarthwarden::F_TANK_HEAL_PVP_MULT;
    };

    // =========================================================================
    // 19-Key Runtime Coefficient Validation & Fallback (#962 Guardrail 1)
    //
    // Zero core dependencies so standalone C++17 probes can test every rule.
    // Bounds follow each coefficient's semantic role:
    //   - Ratio / percentage caps (DmgCut, SoftCapSlope, NonArmorDrCap,
    //     ManaCap60sPct, SelfHealCap60sPct): closed [0, 1]
    //   - Multipliers (ConvBase, SoftCapSpCoeff, EvocationConvMult,
    //     BoneBoltSpCoeff, StrToSpRatio, ThreatMultCap, TankHealScale,
    //     TankHealPvpMult): strictly > 0 with generous tuning upper bounds
    //   - Target count cap (AoeTargetCap): [1, 100] (0 disables AOE, >100 absurd)
    //   - Flat caps / durations with uncertain long-term expansion ceiling
    //     (SoftCapBase, HardCapSingle, RpCap60s, PlagueConsumeSec,
    //     PlagueTargetIcdSec): reject only negative / NaN / inf
    // =========================================================================
    namespace CoefficientValidationBounds
    {
        inline constexpr double RATIO_MIN = 0.0;
        inline constexpr double RATIO_MAX = 1.0;
        inline constexpr double MAGE_CONV_BASE_MAX = 10.0;
        inline constexpr double MAGE_SOFT_CAP_SP_COEFF_MAX = 20.0;
        inline constexpr double MAGE_EVOCATION_CONV_MULT_MAX = 5.0;
        inline constexpr double DK_BONE_BOLT_SP_COEFF_MAX = 10.0;
        inline constexpr double DK_STR_TO_SP_RATIO_MAX = 10.0;
        inline constexpr double SHAMAN_THREAT_MULT_CAP_MAX = 20.0;
        inline constexpr double SHAMAN_TANK_HEAL_SCALE_MAX = 5.0;
        inline constexpr double SHAMAN_TANK_HEAL_PVP_MULT_MAX = 5.0;
        inline constexpr std::uint32_t SHAMAN_AOE_TARGET_CAP_MIN = 1;
        inline constexpr std::uint32_t SHAMAN_AOE_TARGET_CAP_MAX = 100;
    }

    template <typename T>
    struct CoefficientValidationResult
    {
        T value{};
        bool fellBack = false;
    };

    struct CoefficientFallbackRecord
    {
        char const* confKey = nullptr;
        double receivedValue = 0.0;
        double fallbackDefault = 0.0;
        char const* expectedRange = nullptr;
    };

    inline CoefficientValidationResult<double> ValidateFiniteClosedRange(
        double raw, double defaultVal, double minVal, double maxVal)
    {
        if (!std::isfinite(raw) || raw < minVal || raw > maxVal)
            return { defaultVal, true };
        return { raw, false };
    }

    inline CoefficientValidationResult<double> ValidatePositiveMultiplier(
        double raw, double defaultVal, double maxVal)
    {
        if (!std::isfinite(raw) || raw <= 0.0 || raw > maxVal)
            return { defaultVal, true };
        return { raw, false };
    }

    // For flat caps / durations where long-term expansion upper bound is uncertain:
    // reject only negative, NaN, or +/-inf values.
    inline CoefficientValidationResult<double> ValidateNonNegativeFinite(
        double raw, double defaultVal)
    {
        if (!std::isfinite(raw) || raw < 0.0)
            return { defaultVal, true };
        return { raw, false };
    }

    inline CoefficientValidationResult<std::uint32_t> ValidateUint32ClosedRange(
        std::uint32_t raw, std::uint32_t defaultVal, std::uint32_t minVal, std::uint32_t maxVal)
    {
        if (raw < minVal || raw > maxVal)
            return { defaultVal, true };
        return { raw, false };
    }

    template <typename OnFallbackFn>
    inline Page4RuntimeCoefficients SanitizeRuntimeCoefficients(
        Page4RuntimeCoefficients const& raw, OnFallbackFn&& onFallback)
    {
        Page4RuntimeCoefficients const defaults{};
        Page4RuntimeCoefficients out = raw;

        auto checkDouble = [&](char const* confKey,
                               double rawVal,
                               double defaultVal,
                               char const* expectedRange,
                               CoefficientValidationResult<double> res,
                               double& dest)
        {
            dest = res.value;
            if (res.fellBack)
                onFallback(CoefficientFallbackRecord{ confKey, rawVal, defaultVal, expectedRange });
        };

        auto checkUint32 = [&](char const* confKey,
                               std::uint32_t rawVal,
                               std::uint32_t defaultVal,
                               char const* expectedRange,
                               CoefficientValidationResult<std::uint32_t> res,
                               std::uint32_t& dest)
        {
            dest = res.value;
            if (res.fellBack)
            {
                onFallback(CoefficientFallbackRecord{
                    confKey,
                    static_cast<double>(rawVal),
                    static_cast<double>(defaultVal),
                    expectedRange
                });
            }
        };

        using namespace CoefficientValidationBounds;

        // ---- Mage: Timeweaver (7) ----
        // 伤害削减比例 [0, 1]（0=不削伤，1=全削伤且 ComputeMageBaseDamageFromActual 已防除零）
        checkDouble("Page4Talents.Mage.DmgCut", raw.mageDmgCut, defaults.mageDmgCut, "[0, 1]",
            ValidateFiniteClosedRange(raw.mageDmgCut, defaults.mageDmgCut, RATIO_MIN, RATIO_MAX),
            out.mageDmgCut);
        // 转疗起步倍率 (0, 10]（>0 防转疗失效，默认 0.85，上限 10 留足调平余量并拦截越界）
        checkDouble("Page4Talents.Mage.ConvBase", raw.mageConvBase, defaults.mageConvBase, "(0, 10]",
            ValidatePositiveMultiplier(raw.mageConvBase, defaults.mageConvBase, MAGE_CONV_BASE_MAX),
            out.mageConvBase);
        // 软封顶固定基数帽 >= 0（随版本属性膨胀可能调高，拿不准上限仅拦负数/NaN/inf）
        checkDouble("Page4Talents.Mage.SoftCapBase", raw.mageSoftCapBase, defaults.mageSoftCapBase, ">= 0 (finite)",
            ValidateNonNegativeFinite(raw.mageSoftCapBase, defaults.mageSoftCapBase),
            out.mageSoftCapBase);
        // 软封顶法强斜率倍率 (0, 20]（默认 1.60）
        checkDouble("Page4Talents.Mage.SoftCapSpCoeff", raw.mageSoftCapSpCoeff, defaults.mageSoftCapSpCoeff, "(0, 20]",
            ValidatePositiveMultiplier(raw.mageSoftCapSpCoeff, defaults.mageSoftCapSpCoeff, MAGE_SOFT_CAP_SP_COEFF_MAX),
            out.mageSoftCapSpCoeff);
        // 超软封顶边际斜率 [0, 1]（>1 违背边际递减）
        checkDouble("Page4Talents.Mage.SoftCapSlope", raw.mageSoftCapSlope, defaults.mageSoftCapSlope, "[0, 1]",
            ValidateFiniteClosedRange(raw.mageSoftCapSlope, defaults.mageSoftCapSlope, RATIO_MIN, RATIO_MAX),
            out.mageSoftCapSlope);
        // 单次触发绝对硬帽 >= 0（拿不准长期版本上限仅拦负数/NaN/inf）
        checkDouble("Page4Talents.Mage.HardCapSingle", raw.mageHardCapSingle, defaults.mageHardCapSingle, ">= 0 (finite)",
            ValidateNonNegativeFinite(raw.mageHardCapSingle, defaults.mageHardCapSingle),
            out.mageHardCapSingle);
        // 唤醒引导期转疗倍率 (0, 5]（默认 0.50）
        checkDouble("Page4Talents.Mage.EvocationConvMult", raw.mageEvocationConvMult, defaults.mageEvocationConvMult, "(0, 5]",
            ValidatePositiveMultiplier(raw.mageEvocationConvMult, defaults.mageEvocationConvMult, MAGE_EVOCATION_CONV_MULT_MAX),
            out.mageEvocationConvMult);

        // ---- Death Knight: Necromancer (5) ----
        // 死灵骨箭法强倍率 (0, 10]（默认 0.72）
        checkDouble("Page4Talents.DK.BoneBoltSpCoeff", raw.dkBoneBoltSpCoeff, defaults.dkBoneBoltSpCoeff, "(0, 10]",
            ValidatePositiveMultiplier(raw.dkBoneBoltSpCoeff, defaults.dkBoneBoltSpCoeff, DK_BONE_BOLT_SP_COEFF_MAX),
            out.dkBoneBoltSpCoeff);
        // 力量转法强倍率 (0, 10]（默认 0.85）
        checkDouble("Page4Talents.DK.StrToSpRatio", raw.dkStrToSpRatio, defaults.dkStrToSpRatio, "(0, 10]",
            ValidatePositiveMultiplier(raw.dkStrToSpRatio, defaults.dkStrToSpRatio, DK_STR_TO_SP_RATIO_MAX),
            out.dkStrToSpRatio);
        // 60s 符能收益帽 >= 0（拿不准长期版本上限仅拦负数/NaN/inf）
        checkDouble("Page4Talents.DK.RpCap60s", raw.dkRpCap60s, defaults.dkRpCap60s, ">= 0 (finite)",
            ValidateNonNegativeFinite(raw.dkRpCap60s, defaults.dkRpCap60s),
            out.dkRpCap60s);
        // 疫病远爆扣除秒数 >= 0（拿不准业务上限仅拦负数/NaN/inf）
        checkDouble("Page4Talents.DK.PlagueConsumeSec", raw.dkPlagueConsumeSec, defaults.dkPlagueConsumeSec, ">= 0 (finite)",
            ValidateNonNegativeFinite(raw.dkPlagueConsumeSec, defaults.dkPlagueConsumeSec),
            out.dkPlagueConsumeSec);
        // 疫病远爆每目标 ICD 秒数 >= 0（拿不准业务上限仅拦负数/NaN/inf）
        checkDouble("Page4Talents.DK.PlagueTargetIcdSec", raw.dkPlagueTargetIcdSec, defaults.dkPlagueTargetIcdSec, ">= 0 (finite)",
            ValidateNonNegativeFinite(raw.dkPlagueTargetIcdSec, defaults.dkPlagueTargetIcdSec),
            out.dkPlagueTargetIcdSec);

        // ---- Shaman: Earthwarden (7) ----
        // 非护甲总减伤硬帽比例 [0, 1]
        checkDouble("Page4Talents.Shaman.NonArmorDrCap", raw.shamanNonArmorDrCap, defaults.shamanNonArmorDrCap, "[0, 1]",
            ValidateFiniteClosedRange(raw.shamanNonArmorDrCap, defaults.shamanNonArmorDrCap, RATIO_MIN, RATIO_MAX),
            out.shamanNonArmorDrCap);
        // 仇恨倍率上限 (0, 20]（>0 防零仇恨，默认 2.60）
        checkDouble("Page4Talents.Shaman.ThreatMultCap", raw.shamanThreatMultCap, defaults.shamanThreatMultCap, "(0, 20]",
            ValidatePositiveMultiplier(raw.shamanThreatMultCap, defaults.shamanThreatMultCap, SHAMAN_THREAT_MULT_CAP_MAX),
            out.shamanThreatMultCap);
        // 群拉目标数上限 [1, 100]（0 令群拉清空失效，>100 失去上限意义）
        checkUint32("Page4Talents.Shaman.AoeTargetCap", raw.shamanAoeTargetCap, defaults.shamanAoeTargetCap, "[1, 100]",
            ValidateUint32ClosedRange(raw.shamanAoeTargetCap, defaults.shamanAoeTargetCap, SHAMAN_AOE_TARGET_CAP_MIN, SHAMAN_AOE_TARGET_CAP_MAX),
            out.shamanAoeTargetCap);
        // 60s 回蓝占 MaxMana 比例帽 [0, 1]
        checkDouble("Page4Talents.Shaman.ManaCap60sPct", raw.shamanManaCap60sPct, defaults.shamanManaCap60sPct, "[0, 1]",
            ValidateFiniteClosedRange(raw.shamanManaCap60sPct, defaults.shamanManaCap60sPct, RATIO_MIN, RATIO_MAX),
            out.shamanManaCap60sPct);
        // 60s 自疗占 MaxHP 比例帽 [0, 1]
        checkDouble("Page4Talents.Shaman.SelfHealCap60sPct", raw.shamanSelfHealCap60sPct, defaults.shamanSelfHealCap60sPct, "[0, 1]",
            ValidateFiniteClosedRange(raw.shamanSelfHealCap60sPct, defaults.shamanSelfHealCap60sPct, RATIO_MIN, RATIO_MAX),
            out.shamanSelfHealCap60sPct);
        // 坦克态治疗波缩放倍率 (0, 5]（默认 0.65）
        checkDouble("Page4Talents.Shaman.TankHealScale", raw.shamanTankHealScale, defaults.shamanTankHealScale, "(0, 5]",
            ValidatePositiveMultiplier(raw.shamanTankHealScale, defaults.shamanTankHealScale, SHAMAN_TANK_HEAL_SCALE_MAX),
            out.shamanTankHealScale);
        // 坦克态治疗波 PVP 叠加倍率 (0, 5]（默认 0.75）
        checkDouble("Page4Talents.Shaman.TankHealPvpMult", raw.shamanTankHealPvpMult, defaults.shamanTankHealPvpMult, "(0, 5]",
            ValidatePositiveMultiplier(raw.shamanTankHealPvpMult, defaults.shamanTankHealPvpMult, SHAMAN_TANK_HEAL_PVP_MULT_MAX),
            out.shamanTankHealPvpMult);

        return out;
    }

    inline Page4RuntimeCoefficients SanitizeRuntimeCoefficients(Page4RuntimeCoefficients const& raw)
    {
        return SanitizeRuntimeCoefficients(raw, [](CoefficientFallbackRecord const&) {});
    }

    inline Page4RuntimeCoefficients& MutableRuntimeCoefficients()
    {
        static Page4RuntimeCoefficients s_coeffs;
        return s_coeffs;
    }

    inline Page4RuntimeCoefficients const& GetRuntimeCoefficients()
    {
        return MutableRuntimeCoefficients();
    }

    inline void SetRuntimeCoefficients(Page4RuntimeCoefficients const& coeffs)
    {
        // Defense-in-depth: never let invalid values enter the runtime singleton.
        MutableRuntimeCoefficients() = SanitizeRuntimeCoefficients(coeffs);
    }

    inline void ResetRuntimeCoefficientsToDefaults()
    {
        MutableRuntimeCoefficients() = Page4RuntimeCoefficients{};
    }

    // =========================================================================
    // Shaman Aura 187 (-6) PVP Isolation Pure Logic (#959 / #960)
    //
    // Boss crit reduction cap (5.6% total from all sources) applies ONLY to
    // level-83 instance Boss MELEE attacks. PVP players, player-controlled pets,
    // spells, ranged attacks, non-instance targets, and non-83 attackers are
    // strictly rejected. Completely independent from TankHealPvpMult (0.75).
    // =========================================================================

    enum class Page4CritAttackKind : std::uint8_t
    {
        MELEE = 0,
        RANGED = 1,
        SPELL = 2
    };

    struct ShamanBossCritIsolationInput
    {
        bool attackerIsPlayer = false;
        bool attackerIsPlayerControlled = false;
        bool attackerIsCreatureBoss = false;
        bool victimInInstance = false;
        bool isPvpContext = false;
        std::uint8_t attackerEffectiveLevel = 0;
        Page4CritAttackKind attackKind = Page4CritAttackKind::MELEE;
    };

    inline constexpr bool ShouldApplyShamanBossMeleeCritCap(ShamanBossCritIsolationInput const& in)
    {
        if (in.attackerIsPlayer || in.attackerIsPlayerControlled || in.isPvpContext)
            return false;
        if (!in.victimInInstance || !in.attackerIsCreatureBoss)
            return false;
        if (in.attackerEffectiveLevel != 83)
            return false;
        return in.attackKind == Page4CritAttackKind::MELEE;
    }

    // Returns the effective crit reduction percentage contributed by Aura 187
    // AFTER capping (otherSources + aura187) at totalCapPct (default 5.6%).
    // Returns 0.0 whenever ShouldApplyShamanBossMeleeCritCap(in) is false.
    inline constexpr double ComputeShamanEffectiveCritReductionPct(
        ShamanBossCritIsolationInput const& in,
        double otherSourcesCritRedPct,
        double aura187CritRedPct = 6.0,
        double totalCapPct = ShamanEarthwarden::BOSS_CRIT_REDUCTION_TOTAL_CAP * 100.0)
    {
        if (!ShouldApplyShamanBossMeleeCritCap(in))
            return 0.0;

        double const safeOther = otherSourcesCritRedPct > 0.0 ? otherSourcesCritRedPct : 0.0;
        double const safeAura = aura187CritRedPct > 0.0 ? aura187CritRedPct : 0.0;
        double const safeCap = totalCapPct > 0.0 ? totalCapPct : 0.0;

        if (safeOther >= safeCap || safeAura <= 0.0)
            return 0.0;

        double const combined = safeOther + safeAura;
        double const cappedTotal = combined < safeCap ? combined : safeCap;
        return cappedTotal - safeOther;
    }

    // Shaman tank self-heal scaling multiplier (explicitly independent from Aura 187 PVP isolation).
    inline constexpr double ComputeShamanTankHealMultiplier(
        bool isPvp,
        Page4RuntimeCoefficients const& coeffs)
    {
        double const base = coeffs.shamanTankHealScale > 0.0 ? coeffs.shamanTankHealScale : 0.0;
        if (!isPvp)
            return base;
        double const pvpMult = coeffs.shamanTankHealPvpMult > 0.0 ? coeffs.shamanTankHealPvpMult : 0.0;
        return base * pvpMult;
    }

    // =========================================================================
    // Pure Cap Calculation Functions (Zero Core Dependencies)
    // =========================================================================

    struct DualBeaconHealSplit
    {
        double poolTotal = 0.0;
        double perBeaconHeal = 0.0;
        std::uint8_t activeBeacons = 0;
    };

    // Intentionally decouple healing conversion efficiency (K_CONV_BASE) from the
    // DPS trade-off knob (R_DMG_CUT) by reconstructing pre-cut damage base:
    // D_base = D_actual / (1 - R_DMG_CUT). Final balance tuning adjusts R_DMG_CUT alone.
    inline constexpr double ComputeMageBaseDamageFromActual(
        double actualDamage,
        double rDmgCut = MageTimeweaver::R_DMG_CUT)
    {
        if (actualDamage <= 0.0 || rDmgCut >= 1.0)
            return 0.0;
        double const denom = 1.0 - (rDmgCut > 0.0 ? rDmgCut : 0.0);
        return actualDamage / denom;
    }

    // Raw Timeweaver conversion pool before caps: H_raw = D_base * k_conv * f_evo.
    inline constexpr double ComputeMageRawConvHeal(
        double actualDamage,
        double kConv = MageTimeweaver::K_CONV_BASE,
        double fEvo = 1.0,
        double rDmgCut = MageTimeweaver::R_DMG_CUT)
    {
        if (actualDamage <= 0.0 || kConv <= 0.0 || fEvo <= 0.0)
            return 0.0;
        return ComputeMageBaseDamageFromActual(actualDamage, rDmgCut) * kConv * fEvo;
    }

    // Soft-cap threshold: Cap_soft = C_base + C_sp * max(0, SP).
    // Baseline check: at SP=2800, 2200 + 1.60 * 2800 = 6680.0.
    inline constexpr double ComputeMageSoftCapThreshold(
        double spellPower,
        double cBase = MageTimeweaver::C_BASE,
        double cSp = MageTimeweaver::C_SP)
    {
        double const safeSp = spellPower > 0.0 ? spellPower : 0.0;
        double const safeBase = cBase > 0.0 ? cBase : 0.0;
        double const safeCoeff = cSp > 0.0 ? cSp : 0.0;
        return safeBase + safeCoeff * safeSp;
    }

    // Soft cap + marginal slope + absolute hard cap.
    inline constexpr double ApplySoftAndHardCap(
        double rawHeal,
        double softCapThreshold,
        double softSlope = MageTimeweaver::K_SOFT_SLOPE,
        double hardCap = MageTimeweaver::CAP_HARD_SINGLE)
    {
        if (rawHeal <= 0.0 || hardCap <= 0.0)
            return 0.0;
        double const safeSoft = softCapThreshold > 0.0 ? softCapThreshold : 0.0;
        double const safeSlope = softSlope > 0.0 ? (softSlope < 1.0 ? softSlope : 1.0) : 0.0;

        double capped = rawHeal;
        if (rawHeal > safeSoft)
            capped = safeSoft + (rawHeal - safeSoft) * safeSlope;

        return capped < hardCap ? capped : hardCap;
    }

    // Dual-beacon single-pool split: ALWAYS cap the single pool FIRST, then divide evenly.
    // With hardCap=11000 and activeBeacons=2, each beacon receives at most 5500.
    inline constexpr DualBeaconHealSplit ComputeDualBeaconSplit(
        double rawHeal,
        double spellPower,
        std::uint8_t activeBeacons,
        double cBase = MageTimeweaver::C_BASE,
        double cSp = MageTimeweaver::C_SP,
        double softSlope = MageTimeweaver::K_SOFT_SLOPE,
        double hardCap = MageTimeweaver::CAP_HARD_SINGLE)
    {
        DualBeaconHealSplit result;
        if (rawHeal <= 0.0 || activeBeacons == 0)
            return result;

        std::uint8_t const effectiveBeacons = activeBeacons > MageTimeweaver::BEACON_MAX_TARGETS
            ? MageTimeweaver::BEACON_MAX_TARGETS
            : activeBeacons;

        double const softCap = ComputeMageSoftCapThreshold(spellPower, cBase, cSp);
        double const pool = ApplySoftAndHardCap(rawHeal, softCap, softSlope, hardCap);

        result.poolTotal = pool;
        result.activeBeacons = effectiveBeacons;
        result.perBeaconHeal = pool / static_cast<double>(effectiveBeacons);
        return result;
    }

    // Multiplicative stacking for non-armor damage reduction with hard cap (0.45 baseline).
    inline constexpr double ComputeNonArmorDrCapped(
        double existingDr,
        double additionalDr,
        double cap = ShamanEarthwarden::R_NON_ARMOR_CAP)
    {
        double const d1 = std::clamp(existingDr, 0.0, 1.0);
        double const d2 = std::clamp(additionalDr, 0.0, 1.0);
        double const safeCap = std::clamp(cap, 0.0, 1.0);
        double const combined = 1.0 - (1.0 - d1) * (1.0 - d2);
        return combined < safeCap ? combined : safeCap;
    }

    inline constexpr double ClampThreatMultiplier(
        double mult,
        double cap = ShamanEarthwarden::M_THREAT_CAP)
    {
        if (mult <= 0.0 || cap <= 0.0)
            return 0.0;
        return mult < cap ? mult : cap;
    }

    // =========================================================================
    // 83004 疫病远爆 / 83224 地裂震荡 / 83902 灵界土元 纯函数（零 core 依赖）
    // =========================================================================

    struct PlagueDetonateCalcResult
    {
        bool shouldTrigger = false;
        bool exhaustDisease = false;
        std::int32_t consumedMs = 0;
        std::int32_t newDurationMs = 0;
        double ratio = 0.0;
        double burstDamage = 0.0;
    };

    // 83004 疫病远爆单病计算：
    //   - remainingMs <= 0 或 consumeMs <= 0：不触发；
    //   - 0 < remainingMs <= consumeMs（<= 3.0s）：直接引爆耗尽全部剩余时间，按占比等比折算；
    //   - remainingMs > consumeMs（> 3.0s）：保持原路径，扣除 consumeMs，ratio = 1.0。
    inline constexpr PlagueDetonateCalcResult ComputePlagueDetonateForDisease(
        std::int32_t remainingMs,
        std::int32_t consumeMs,
        double snapshotTickDamage,
        double rankTickMult)
    {
        PlagueDetonateCalcResult out;
        if (remainingMs <= 0 || consumeMs <= 0)
            return out;

        double const safeSnap = snapshotTickDamage > 0.0 ? snapshotTickDamage : 0.0;
        double const safeMult = rankTickMult > 0.0 ? rankTickMult : 0.0;

        out.shouldTrigger = true;
        if (remainingMs <= consumeMs)
        {
            out.exhaustDisease = true;
            out.consumedMs = remainingMs;
            out.newDurationMs = 0;
            out.ratio = static_cast<double>(remainingMs) / static_cast<double>(consumeMs);
            out.burstDamage = safeSnap * safeMult * out.ratio;
        }
        else
        {
            out.exhaustDisease = false;
            out.consumedMs = consumeMs;
            out.newDurationMs = remainingMs - consumeMs;
            out.ratio = 1.0;
            out.burstDamage = safeSnap * safeMult;
        }
        return out;
    }

    // 83224 地裂震荡基础伤害：clamp(baseRoll, 220, 260) + 0.35 * AP，再乘单一可调缩放常量。
    inline constexpr double ComputeEarthShatterDamage(
        double baseRoll,
        double attackPower,
        double tuneScale = ShamanEarthwarden::EARTH_SHATTER_DMG_TUNE_SCALE)
    {
        double const clampedRoll = std::clamp(
            baseRoll,
            ShamanEarthwarden::EARTH_SHATTER_BASE_DMG_MIN,
            ShamanEarthwarden::EARTH_SHATTER_BASE_DMG_MAX);
        double const safeAp = attackPower > 0.0 ? attackPower : 0.0;
        double const safeScale = tuneScale > 0.0 ? tuneScale : 0.0;
        return (clampedRoll + safeAp * ShamanEarthwarden::EARTH_SHATTER_AP_COEFF) * safeScale;
    }

    // 83224 额外仇恨补足（经 AddThreat 补足）：
    //   rank 1/2/3 分别对应 +20%/35%/50%（Page4TalentDefs.h node 704 maxRank=3），
    //   受 M_threat_cap=2.60 封顶约束，返回应补足的额外仇恨值。
    inline constexpr double ComputeEarthShatterExtraThreat(
        double dealtDamage,
        std::uint8_t rank,
        double baseThreatMult = ShamanEarthwarden::THREAT_MULT_BASE,
        double threatCap = ShamanEarthwarden::M_THREAT_CAP)
    {
        if (dealtDamage <= 0.0 || rank == 0 || rank > ShamanEarthwarden::EARTH_SHATTER_EXTRA_THREAT.size())
            return 0.0;

        double const rankBonus = ShamanEarthwarden::EARTH_SHATTER_EXTRA_THREAT[rank - 1];
        double const clampedTotal = ClampThreatMultiplier(baseThreatMult + rankBonus, threatCap);
        double const effectiveExtraMult = clampedTotal > baseThreatMult ? (clampedTotal - baseThreatMult) : 0.0;
        return dealtDamage * effectiveExtraMult;
    }

    // 83224 减攻速与战士雷霆一击（spell_group 1059 / SPELL_AURA_MOD_MELEE_HASTE）互斥取高不叠加：
    //   双方均以负百分比表示（如 -10、-20），无减攻速时 existingSlowPct 为 0。
    //   若目标已存在等强或更强的减攻速，返回 0（让位不叠加）；否则返回 earthShatterSlowPct（-10）。
    inline constexpr std::int32_t ResolveAttackSpeedSlowExclusiveHighest(
        std::int32_t existingSlowPct,
        std::int32_t earthShatterSlowPct = ShamanEarthwarden::EARTH_SHATTER_ATTACK_SPEED_SLOW_PCT)
    {
        if (earthShatterSlowPct >= 0)
            return 0;
        if (existingSlowPct <= earthShatterSlowPct)
            return 0;
        return earthShatterSlowPct;
    }

    // 83902 灵界精锐土元分伤计算：PVE 25%，PVP 12.5%，受原始伤害与土元当前血量双重封顶。
    inline std::uint32_t ComputeSpiritEarthElemSplitDamage(
        std::uint32_t incomingDamage,
        bool isPvp,
        std::uint32_t elemCurrentHp)
    {
        if (incomingDamage == 0 || elemCurrentHp == 0)
            return 0;
        double const ratio = isPvp
            ? ShamanEarthwarden::SPIRIT_EARTH_ELEM_SHARE_PVP
            : ShamanEarthwarden::SPIRIT_EARTH_ELEM_SHARE_PVE;
        std::uint32_t const rawSplit = static_cast<std::uint32_t>(
            std::lround(static_cast<double>(incomingDamage) * ratio));
        std::uint32_t const capDmg = rawSplit < incomingDamage ? rawSplit : incomingDamage;
        return capDmg < elemCurrentHp ? capDmg : elemCurrentHp;
    }

    // 83902 灵界精锐土元大地微盾：目标 MaxHP * 6%。
    inline std::uint32_t ComputeSpiritEarthElemMicroShieldAmount(std::uint32_t targetMaxHp)
    {
        if (targetMaxHp == 0)
            return 0;
        return static_cast<std::uint32_t>(
            std::lround(static_cast<double>(targetMaxHp) * ShamanEarthwarden::SPIRIT_EARTH_ELEM_SHIELD_MAX_HP_PCT));
    }

    // =========================================================================
    // Generic 60s Rolling-Window Cap Tracker (RP / Mana / Self-Heal)
    // =========================================================================

    struct RollingWindowSample
    {
        std::uint64_t timestampMs = 0;
        double amount = 0.0;
    };

    class RollingWindowCapTracker
    {
    public:
        static constexpr std::uint64_t DEFAULT_WINDOW_MS = 60000ULL;

        explicit RollingWindowCapTracker(std::uint64_t windowMs = DEFAULT_WINDOW_MS)
            : _windowMs(windowMs > 0 ? windowMs : DEFAULT_WINDOW_MS)
        {
        }

        // Remove expired samples where (nowMs - sample.timestampMs) >= _windowMs.
        // Recomputes _windowSum on prune to prevent floating-point drift over long sessions.
        void Prune(std::uint64_t nowMs)
        {
            bool pruned = false;
            while (!_samples.empty())
            {
                std::uint64_t const ts = _samples.front().timestampMs;
                if (nowMs >= ts && (nowMs - ts) >= _windowMs)
                {
                    _samples.pop_front();
                    pruned = true;
                }
                else
                {
                    break;
                }
            }

            if (pruned)
            {
                double sum = 0.0;
                for (RollingWindowSample const& sample : _samples)
                    sum += sample.amount;
                _windowSum = sum;
            }
        }

        // Attempt to consume `requestedAmount` under `capAmount` inside the rolling window.
        // Returns the actual allowed amount (0 if already capped or invalid input).
        double TryConsume(std::uint64_t nowMs, double requestedAmount, double capAmount)
        {
            Prune(nowMs);
            if (requestedAmount <= 0.0 || capAmount <= 0.0)
                return 0.0;

            double const remaining = capAmount - _windowSum;
            if (remaining <= 0.0)
                return 0.0;

            double const allowed = requestedAmount < remaining ? requestedAmount : remaining;
            if (allowed > 0.0)
            {
                _samples.push_back(RollingWindowSample{ nowMs, allowed });
                _windowSum += allowed;
            }
            return allowed;
        }

        double GetUsedInWindow(std::uint64_t nowMs)
        {
            Prune(nowMs);
            return _windowSum;
        }

        double GetRemainingInWindow(std::uint64_t nowMs, double capAmount)
        {
            Prune(nowMs);
            if (capAmount <= 0.0)
                return 0.0;
            double const remaining = capAmount - _windowSum;
            return remaining > 0.0 ? remaining : 0.0;
        }

        void Reset()
        {
            _samples.clear();
            _windowSum = 0.0;
        }

        std::size_t SampleCount() const { return _samples.size(); }
        std::uint64_t WindowMs() const { return _windowMs; }

    private:
        std::uint64_t _windowMs = DEFAULT_WINDOW_MS;
        std::deque<RollingWindowSample> _samples;
        double _windowSum = 0.0;
    };
}

#endif // PAGE4_TALENT_COEFFICIENTS_H
