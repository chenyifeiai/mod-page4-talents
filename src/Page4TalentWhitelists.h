/*
 * Soulcore Page 4 Talents — Verified Exact Spell ID Whitelists (Step 2b-1)
 *
 * ZERO core dependencies (safe for standalone C++17 compilation & static probes).
 * Split from Page4TalentCoefficients.h so Page4TalentDefs.h can reuse the Shaman
 * arrays as a single source of truth without pulling in coefficient math.
 *
 * Sources:
 *   - step2_draft/03-id-flags-whitelist-registry.md §3.1 (Mage), §3.2 (DK), §3.3 (Shaman)
 *   - step2/03-shaman-whitelist-expanded.md (Shaman exact rank-by-rank expansion, #948/#950/#953)
 *
 * RULES:
 *   - Range checks MUST NOT enter code; whitelists match explicit spell IDs only.
 *   - All arrays are strictly ascending and searched via constexpr binary search.
 *
 * PERMANENTLY EXCLUDED (#956 finalized — MUST NOT enter any whitelist array):
 *   - 38115: 已排除定版 — 石肤图腾同名 Rank 2 杂项（参数与玩家链 8154 成套不同：
 *            ManaCostPercentage=0 vs 10, SchoolMask=8 vs 1, EffectMiscValue[0]=21994 vs 5919,
 *            AttributesEx6/7=0）
 *   - 55277: 已排除定版 — 石爪图腾无 Rank 杂项（不属于玩家 Rank 1–10 技能链 5730..58582）
 *   - 31751, 32224: 法师奥术飞弹 NPC 杂项
 *   - 5143..42846: 法师奥术飞弹引导母法术（不直接造成伤害；转疗仅认子飞弹 13 个 ID）
 *   - 28763, 30254, 30935, 30972, 45052, 51602, 52869: 法师唤醒同名杂项（仅认玩家版 12051）
 */

#ifndef PAGE4_TALENT_WHITELISTS_H
#define PAGE4_TALENT_WHITELISTS_H

#include <array>
#include <cstddef>
#include <cstdint>

namespace Page4Talents
{
    // Compile-time check: array is strictly ascending (guarantees sorted & duplicate-free).
    template <std::size_t N>
    constexpr bool IsStrictlySorted(std::array<std::uint32_t, N> const& ids)
    {
        for (std::size_t i = 1; i < N; ++i)
        {
            if (ids[i] <= ids[i - 1])
                return false;
        }
        return true;
    }

    // C++17 constexpr binary search on a strictly ascending explicit ID array.
    template <std::size_t N>
    constexpr bool ContainsSpellIdBinary(std::array<std::uint32_t, N> const& sortedIds, std::uint32_t spellId)
    {
        std::size_t left = 0;
        std::size_t right = N;
        while (left < right)
        {
            std::size_t const mid = left + (right - left) / 2;
            if (sortedIds[mid] == spellId)
                return true;
            if (sortedIds[mid] < spellId)
                left = mid + 1;
            else
                right = mid;
        }
        return false;
    }

    // Linear scan helper (convenient for very small arrays or cross-checking).
    template <std::size_t N>
    constexpr bool ContainsSpellIdLinear(std::array<std::uint32_t, N> const& ids, std::uint32_t spellId)
    {
        for (std::size_t i = 0; i < N; ++i)
        {
            if (ids[i] == spellId)
                return true;
        }
        return false;
    }

    // =========================================================================
    // Mage · Timeweaver Healing Conversion Whitelist (36 exact IDs, 03 §3.1)
    // =========================================================================

    // 奥术冲击 (Arcane Blast, 4 ranks)
    inline constexpr std::array<std::uint32_t, 4> MAGE_ARCANE_BLAST_SPELL_IDS = {
        30451, 42894, 42896, 42897
    };

    // 奥术飞弹子飞弹 (Arcane Missiles real damage projectiles, 13 ranks; SpellFamilyFlags[0]=0x200000)
    // NOTE: Channeling parent spells (5143..42846) and NPC variants (31751, 32224) are excluded.
    inline constexpr std::array<std::uint32_t, 13> MAGE_ARCANE_MISSILES_TRIGGER_SPELL_IDS = {
        7268, 7269, 7270, 8418, 8419, 10273, 10274, 25346, 27076, 38700, 38703, 42844, 42845
    };

    // 奥术弹幕 (Arcane Barrage, 3 ranks)
    inline constexpr std::array<std::uint32_t, 3> MAGE_ARCANE_BARRAGE_SPELL_IDS = {
        44425, 44780, 44781
    };

    // 寒冰箭 (Frostbolt, 16 ranks; Frost spec Icicle sub-projectiles strictly excluded)
    inline constexpr std::array<std::uint32_t, 16> MAGE_FROSTBOLT_SPELL_IDS = {
        116, 205, 837, 7322, 8406, 8407, 8408, 10179, 10180, 10181, 25304, 27071, 27072, 38697, 42841, 42842
    };

    // 火球术 (Fireball, 16 ranks), 火焰冲击 (Fire Blast, 11 ranks), 灼烧 (Scorch, 11 ranks), 炎爆术 (Pyroblast, 12 ranks)
    inline constexpr std::array<std::uint32_t, 11> MAGE_FIRE_BLAST_SPELL_IDS = {
        2136, 2137, 2138, 8412, 8413, 10197, 10199, 27078, 27079, 42872, 42873
    };
    inline constexpr std::array<std::uint32_t, 11> MAGE_SCORCH_SPELL_IDS = {
        2948, 8444, 8445, 8446, 10205, 10206, 10207, 27073, 27074, 42858, 42859
    };

    // Combined strictly sorted Mage conversion whitelist (36 Arcane/Frost + 50 Fire = 86 exact IDs)
    inline constexpr std::array<std::uint32_t, 86> MAGE_HEAL_CONV_WHITELIST_SPELL_IDS = {
        116, 133, 143, 145, 205, 837,
        2136, 2137, 2138, 2948, 3140,
        7268, 7269, 7270, 7322,
        8400, 8401, 8402, 8406, 8407, 8408, 8412, 8413, 8418, 8419,
        8444, 8445, 8446,
        10148, 10149, 10150, 10151, 10179, 10180, 10181,
        10197, 10199, 10205, 10206, 10207, 10273, 10274,
        11366, 12505, 12522, 12523, 12524, 12525, 12526, 18809,
        25304, 25306, 25346,
        27070, 27071, 27072, 27073, 27074, 27076, 27078, 27079, 27132,
        30451, 33938, 38692, 38697, 38700, 38703,
        42832, 42833, 42841, 42842, 42844, 42845,
        42858, 42859, 42872, 42873, 42890, 42891, 42894, 42896, 42897,
        44425, 44780, 44781
    };

    // P0 Per-Spell Weave Budget Weight: fixes Arcane Missiles 5x over-healing!
    // Each Arcane Missiles sub-missile gets 20% of one cast budget (5 ticks = 1.00 total).
    // Instant/short spells (Barrage, Fire Blast, Scorch) get 75%; standard casted spells get 100%.
    constexpr double GetMageWeaveBudgetWeight(std::uint32_t spellId)
    {
        if (ContainsSpellIdBinary(MAGE_ARCANE_MISSILES_TRIGGER_SPELL_IDS, spellId))
            return 0.20;
        if (ContainsSpellIdBinary(MAGE_ARCANE_BARRAGE_SPELL_IDS, spellId)
            || ContainsSpellIdBinary(MAGE_FIRE_BLAST_SPELL_IDS, spellId)
            || ContainsSpellIdBinary(MAGE_SCORCH_SPELL_IDS, spellId))
            return 0.75;
        return 1.00;
    }

    // 唤醒玩家版 (Evocation, step2b-3 verified from live Spell.dbc 49,971 rows,
    // sha256 1e91cbe101e36bc1e5dc11d8aaa5f8798c310f7b976e06cd94fd725b5b00fdfb):
    //   SpellFamilyName=3, RecoveryTime=240000, DurationIndex=31,
    //   Aura 21+20, ChannelInterruptFlags=31756.
    // EXCLUDED homonym misc spells (NOT player Evocation, MUST NOT match):
    //   28763, 30254, 30935, 30972, 45052, 51602, 52869
    inline constexpr std::uint32_t MAGE_EVOCATION_SPELL_ID = 12051;

    // =========================================================================
    // Death Knight · Necromancer 3-Spec Bridge Whitelist (23 exact IDs, 03 §3.2)
    // =========================================================================

    // 死灵骨箭 (New Page 4 skill)
    inline constexpr std::array<std::uint32_t, 1> DK_BONE_BOLT_SPELL_IDS = {
        83021
    };

    // 凋零缠绕 (Death Coil, 5 ranks)
    inline constexpr std::array<std::uint32_t, 5> DK_DEATH_COIL_SPELL_IDS = {
        47541, 49892, 49893, 49894, 49895
    };

    // 冰冷触摸 (Icy Touch, 5 ranks)
    inline constexpr std::array<std::uint32_t, 5> DK_ICY_TOUCH_SPELL_IDS = {
        45477, 49896, 49903, 49904, 49909
    };

    // 寒冰锁链 (Chains of Ice, 1 rank)
    inline constexpr std::array<std::uint32_t, 1> DK_CHAINS_OF_ICE_SPELL_IDS = {
        45524
    };

    // 传染 (Pestilence, 1 rank)
    inline constexpr std::array<std::uint32_t, 1> DK_PESTILENCE_SPELL_IDS = {
        50842
    };

    // 血液沸腾 (Blood Boil, 4 ranks)
    inline constexpr std::array<std::uint32_t, 4> DK_BLOOD_BOIL_SPELL_IDS = {
        48721, 49939, 49940, 49941
    };

    // 凛风冲击 (Howling Blast, 4 ranks)
    inline constexpr std::array<std::uint32_t, 4> DK_HOWLING_BLAST_SPELL_IDS = {
        49184, 51409, 51410, 51411
    };

    // 反魔法护罩 (Anti-Magic Shell, 1 rank)
    inline constexpr std::array<std::uint32_t, 1> DK_ANTI_MAGIC_SHELL_SPELL_IDS = {
        48707
    };

    // 符文分流 (Rune Tap, 1 rank)
    inline constexpr std::array<std::uint32_t, 1> DK_RUNE_TAP_SPELL_IDS = {
        48982
    };

    // Combined strictly sorted DK bridge whitelist (1 + 5 + 5 + 1 + 1 + 4 + 4 + 1 + 1 = 23 exact IDs)
    inline constexpr std::array<std::uint32_t, 23> DK_BRIDGE_WHITELIST_SPELL_IDS = {
        45477, 45524, 47541, 48707, 48721, 48982, 49184,
        49892, 49893, 49894, 49895, 49896, 49903, 49904, 49909,
        49939, 49940, 49941, 50842,
        51409, 51410, 51411, 83021
    };

    // =========================================================================
    // Shaman · Earthwarden Tank Whitelist (56 exact IDs, 03 §3.3 + step2/03)
    // =========================================================================

    // 石化武器 (Rockbiter Weapon, 4 ranks)
    inline constexpr std::array<std::uint32_t, 4> SHAMAN_ROCKBITER_WEAPON_SPELL_IDS = {
        8017, 8018, 8019, 10399
    };

    // 石化武器精确临时附魔 EnchantID（8 个，升序；step2b-3 实查接线）
    // 玩家法术 8017/8018/8019/10399 -> core SpellEffects.cpp:3140-3177,3250-3257 子法术映射:
    //   36744->29, 36753->6, 36751->3025, 36754->1,
    //   36755->3027, 36761->3032, 36758->503, 36760->3031
    // 现网证据:
    //   - Spell.dbc (49,971 行, 234 字段, 行宽 936, 字符串块 2,363,525 B,
    //     sha256 1e91cbe101e36bc1e5dc11d8aaa5f8798c310f7b976e06cd94fd725b5b00fdfb)
    //     子法术 EffectMiscValue = 上述 8 个 EnchantID
    //   - SpellItemEnchantment.dbc (2,656 行, 38 字段,
    //     sha256 6c8e8c7d6bc2030500a0687a2975e7f81eb1dc2a1da6939f7ddc64e55ce964de)
    inline constexpr std::array<std::uint32_t, 8> SHAMAN_ROCKBITER_ENCHANT_IDS = {
        1, 6, 29, 503, 3025, 3027, 3031, 3032
    };

    // 火焰新星 (Fire Nova, 9 ranks)
    inline constexpr std::array<std::uint32_t, 9> SHAMAN_FIRE_NOVA_SPELL_IDS = {
        1535, 8498, 8499, 11314, 11315, 25546, 25547, 61649, 61657
    };

    // 闪电链 (Chain Lightning, 8 ranks)
    inline constexpr std::array<std::uint32_t, 8> SHAMAN_CHAIN_LIGHTNING_SPELL_IDS = {
        421, 930, 2860, 10605, 25439, 25442, 49270, 49271
    };

    // 风剪 (Wind Shear, 1 rank)
    inline constexpr std::array<std::uint32_t, 1> SHAMAN_WIND_SHEAR_SPELL_IDS = {
        57994
    };

    // 石爪图腾 (Stoneclaw Totem, 10 ranks; step2/03-shaman-whitelist-expanded.md)
    // EXCLUDED (已排除定版 #956): 55277 (无 Rank 杂项，NOT in whitelist)
    inline constexpr std::array<std::uint32_t, 10> SHAMAN_STONECLAW_TOTEM_SPELL_IDS = {
        5730, 6390, 6391, 6392, 10427, 10428, 25525, 58580, 58581, 58582
    };

    // 治疗波 (Healing Wave, 14 ranks; step2/03-shaman-whitelist-expanded.md)
    inline constexpr std::array<std::uint32_t, 14> SHAMAN_HEALING_WAVE_SPELL_IDS = {
        331, 332, 547, 913, 939, 959, 8005, 10395, 10396, 25357, 25391, 25396, 49272, 49273
    };

    // 石肤图腾 (Stoneskin Totem, 10 ranks; step2/03-shaman-whitelist-expanded.md)
    // EXCLUDED (已排除定版 #956): 38115 (同名 Rank 2 杂项，参数成套不同，NOT in whitelist)
    inline constexpr std::array<std::uint32_t, 10> SHAMAN_STONESKIN_TOTEM_SPELL_IDS = {
        8071, 8154, 8155, 10406, 10407, 10408, 25508, 25509, 58751, 58753
    };

    // Combined strictly sorted Shaman tank whitelist (4 + 9 + 8 + 1 + 10 + 14 + 10 = 56 exact IDs)
    inline constexpr std::array<std::uint32_t, 56> SHAMAN_TANK_WHITELIST_SPELL_IDS = {
        331, 332, 421, 547, 913, 930, 939, 959,
        1535, 2860, 5730, 6390, 6391, 6392,
        8005, 8017, 8018, 8019, 8071, 8154, 8155,
        8498, 8499,
        10395, 10396, 10399, 10406, 10407, 10408, 10427, 10428,
        10605, 11314, 11315,
        25357, 25391, 25396, 25439, 25442, 25508, 25509, 25525, 25546, 25547,
        49270, 49271, 49272, 49273,
        57994, 58580, 58581, 58582, 58751, 58753,
        61649, 61657
    };

    // =========================================================================
    // Pure Lookup Functions
    // =========================================================================

    constexpr bool IsMageHealConvSpell(std::uint32_t spellId)
    {
        return ContainsSpellIdBinary(MAGE_HEAL_CONV_WHITELIST_SPELL_IDS, spellId);
    }

    constexpr bool IsMageEvocationSpell(std::uint32_t spellId)
    {
        return spellId == MAGE_EVOCATION_SPELL_ID;
    }

    constexpr bool IsMageRippleTriggerSpell(std::uint32_t spellId)
    {
        return ContainsSpellIdBinary(MAGE_ARCANE_MISSILES_TRIGGER_SPELL_IDS, spellId)
            || ContainsSpellIdBinary(MAGE_ARCANE_BARRAGE_SPELL_IDS, spellId);
    }

    constexpr bool IsDkBridgeSpell(std::uint32_t spellId)
    {
        return ContainsSpellIdBinary(DK_BRIDGE_WHITELIST_SPELL_IDS, spellId);
    }

    constexpr bool IsShamanTankSpell(std::uint32_t spellId)
    {
        return ContainsSpellIdBinary(SHAMAN_TANK_WHITELIST_SPELL_IDS, spellId);
    }

    constexpr bool IsShamanRockbiterEnchantId(std::uint32_t enchantId)
    {
        return ContainsSpellIdBinary(SHAMAN_ROCKBITER_ENCHANT_IDS, enchantId);
    }

    constexpr bool IsShamanAoeShockTriggerSpell(std::uint32_t spellId)
    {
        return ContainsSpellIdBinary(SHAMAN_FIRE_NOVA_SPELL_IDS, spellId)
            || ContainsSpellIdBinary(SHAMAN_CHAIN_LIGHTNING_SPELL_IDS, spellId);
    }

    // =========================================================================
    // Compile-Time Integrity & Permanent Exclusion Checks
    // =========================================================================

    static_assert(IsStrictlySorted(MAGE_ARCANE_BLAST_SPELL_IDS), "Mage AB whitelist must be sorted");
    static_assert(IsStrictlySorted(MAGE_ARCANE_MISSILES_TRIGGER_SPELL_IDS), "Mage AM whitelist must be sorted");
    static_assert(IsStrictlySorted(MAGE_ARCANE_BARRAGE_SPELL_IDS), "Mage ABar whitelist must be sorted");
    static_assert(IsStrictlySorted(MAGE_FROSTBOLT_SPELL_IDS), "Mage FB whitelist must be sorted");
    static_assert(IsStrictlySorted(MAGE_HEAL_CONV_WHITELIST_SPELL_IDS), "Mage combined whitelist must be sorted");

    static_assert(IsStrictlySorted(DK_BONE_BOLT_SPELL_IDS), "DK Bone Bolt whitelist must be sorted");
    static_assert(IsStrictlySorted(DK_DEATH_COIL_SPELL_IDS), "DK Death Coil whitelist must be sorted");
    static_assert(IsStrictlySorted(DK_ICY_TOUCH_SPELL_IDS), "DK Icy Touch whitelist must be sorted");
    static_assert(IsStrictlySorted(DK_CHAINS_OF_ICE_SPELL_IDS), "DK Chains of Ice whitelist must be sorted");
    static_assert(IsStrictlySorted(DK_PESTILENCE_SPELL_IDS), "DK Pestilence whitelist must be sorted");
    static_assert(IsStrictlySorted(DK_BLOOD_BOIL_SPELL_IDS), "DK Blood Boil whitelist must be sorted");
    static_assert(IsStrictlySorted(DK_HOWLING_BLAST_SPELL_IDS), "DK Howling Blast whitelist must be sorted");
    static_assert(IsStrictlySorted(DK_ANTI_MAGIC_SHELL_SPELL_IDS), "DK AMS whitelist must be sorted");
    static_assert(IsStrictlySorted(DK_RUNE_TAP_SPELL_IDS), "DK Rune Tap whitelist must be sorted");
    static_assert(IsStrictlySorted(DK_BRIDGE_WHITELIST_SPELL_IDS), "DK combined whitelist must be sorted");

    static_assert(IsStrictlySorted(SHAMAN_ROCKBITER_WEAPON_SPELL_IDS), "Shaman Rockbiter whitelist must be sorted");
    static_assert(SHAMAN_ROCKBITER_ENCHANT_IDS.size() == 8, "Shaman Rockbiter EnchantIDs must have 8 entries");
    static_assert(IsStrictlySorted(SHAMAN_ROCKBITER_ENCHANT_IDS), "Shaman Rockbiter EnchantIDs must be sorted");
    static_assert(IsShamanRockbiterEnchantId(1) && IsShamanRockbiterEnchantId(6)
        && IsShamanRockbiterEnchantId(29) && IsShamanRockbiterEnchantId(503)
        && IsShamanRockbiterEnchantId(3025) && IsShamanRockbiterEnchantId(3027)
        && IsShamanRockbiterEnchantId(3031) && IsShamanRockbiterEnchantId(3032)
        && !IsShamanRockbiterEnchantId(0),
        "Shaman Rockbiter EnchantID lookup integrity check failed");
    static_assert(IsMageEvocationSpell(12051)
        && !IsMageEvocationSpell(28763) && !IsMageEvocationSpell(30254)
        && !IsMageEvocationSpell(30935) && !IsMageEvocationSpell(30972)
        && !IsMageEvocationSpell(45052) && !IsMageEvocationSpell(51602)
        && !IsMageEvocationSpell(52869),
        "Mage Evocation must match player 12051 only and exclude homonym misc spells");
    static_assert(IsStrictlySorted(SHAMAN_FIRE_NOVA_SPELL_IDS), "Shaman Fire Nova whitelist must be sorted");
    static_assert(IsStrictlySorted(SHAMAN_CHAIN_LIGHTNING_SPELL_IDS), "Shaman CL whitelist must be sorted");
    static_assert(IsStrictlySorted(SHAMAN_WIND_SHEAR_SPELL_IDS), "Shaman Wind Shear whitelist must be sorted");
    static_assert(IsStrictlySorted(SHAMAN_STONECLAW_TOTEM_SPELL_IDS), "Shaman Stoneclaw whitelist must be sorted");
    static_assert(IsStrictlySorted(SHAMAN_HEALING_WAVE_SPELL_IDS), "Shaman Healing Wave whitelist must be sorted");
    static_assert(IsStrictlySorted(SHAMAN_STONESKIN_TOTEM_SPELL_IDS), "Shaman Stoneskin whitelist must be sorted");
    static_assert(IsStrictlySorted(SHAMAN_TANK_WHITELIST_SPELL_IDS), "Shaman combined whitelist must be sorted");

    // Permanent exclusions (#956 + 03 §3.1)
    static_assert(!IsMageHealConvSpell(38115) && !IsDkBridgeSpell(38115) && !IsShamanTankSpell(38115),
        "38115 (已排除定版) must not appear in any whitelist");
    static_assert(!IsMageHealConvSpell(55277) && !IsDkBridgeSpell(55277) && !IsShamanTankSpell(55277),
        "55277 (已排除定版) must not appear in any whitelist");
    static_assert(!IsMageHealConvSpell(31751) && !IsMageHealConvSpell(32224),
        "Mage AM NPC variants 31751/32224 must not appear in conversion whitelist");
    static_assert(!IsMageHealConvSpell(5143) && !IsMageHealConvSpell(42846),
        "Mage AM parent channeling spells 5143/42846 must not appear in conversion whitelist");

    // =========================================================================
    // Batch-2 All-7-Remaining-Classes Verified Exact Player Spell Whitelists
    // (All IDs verified from live Spell.dbc + acore_world.spell_ranks)
    // =========================================================================

    // ---- 1. Warrior · Gladiator ----
    inline constexpr std::array<std::uint32_t, 8> WARRIOR_SHIELD_SLAM_SPELL_IDS = {
        23922, 23923, 23924, 23925, 25258, 30356, 47487, 47488
    };
    inline constexpr std::array<std::uint32_t, 9> WARRIOR_REVENGE_SPELL_IDS = {
        6572, 6574, 7379, 11600, 11601, 25269, 25288, 30357, 57823
    };
    inline constexpr std::array<std::uint32_t, 5> WARRIOR_DEVASTATE_SPELL_IDS = {
        20243, 30016, 30022, 47497, 47498
    };
    inline constexpr std::array<std::uint32_t, 13> WARRIOR_HEROIC_STRIKE_SPELL_IDS = {
        78, 284, 285, 1608, 11564, 11565, 11566, 11567, 25286, 29707, 30324, 47449, 47450
    };
    inline constexpr std::array<std::uint32_t, 9> WARRIOR_THUNDER_CLAP_SPELL_IDS = {
        6343, 8198, 8204, 8205, 11580, 11581, 25264, 47501, 47502
    };
    inline constexpr std::uint32_t WARRIOR_SHOCKWAVE_SPELL_ID = 46968;

    // ---- 2. Paladin · Inquisition ----
    inline constexpr std::array<std::uint32_t, 3> PALADIN_JUDGEMENT_SPELL_IDS = {
        20271, 53407, 53408
    };
    inline constexpr std::array<std::uint32_t, 9> PALADIN_EXORCISM_SPELL_IDS = {
        879, 5614, 5615, 10312, 10313, 10314, 27138, 48800, 48801
    };
    inline constexpr std::array<std::uint32_t, 14> PALADIN_HOLY_SHOCK_DMG_SPELL_IDS = {
        20473, 20929, 20930, 25902, 25911, 25912, 27174, 27176, 33072, 33073, 48822, 48823, 48824, 48825
    };
    inline constexpr std::array<std::uint32_t, 6> PALADIN_HAMMER_OF_WRATH_SPELL_IDS = {
        24239, 24274, 24275, 27180, 48805, 48806
    };
    inline constexpr std::array<std::uint32_t, 2> PALADIN_MELEE_SIGNATURE_SPELL_IDS = {
        35395, 53385
    };
    inline constexpr std::uint32_t PALADIN_SACRED_SHIELD_SPELL_ID = 53601;
    inline constexpr std::uint32_t PALADIN_RIGHTEOUS_FURY_SPELL_ID = 25780;

    // ---- 3. Hunter · Beastmaster Ranger ----
    inline constexpr std::array<std::uint32_t, 11> HUNTER_RAPTOR_STRIKE_SPELL_IDS = {
        2973, 14260, 14261, 14262, 14263, 14264, 14265, 14266, 27014, 48995, 48996
    };
    inline constexpr std::array<std::uint32_t, 6> HUNTER_MONGOOSE_BITE_SPELL_IDS = {
        1495, 14269, 14270, 14271, 36916, 53339
    };
    inline constexpr std::uint32_t HUNTER_WING_CLIP_SPELL_ID = 2974;
    inline constexpr std::uint32_t HUNTER_KILL_COMMAND_SPELL_ID = 34026;
    inline constexpr std::uint32_t HUNTER_DETERRENCE_SPELL_ID = 19263;
    // All player ranged shots penalized -55% in melee Beastmaster stance (1+8+11+9+4+1+4 = 38 exact IDs)
    inline constexpr std::array<std::uint32_t, 38> HUNTER_RANGED_SHOT_SPELL_IDS = {
        75,
        2643, 3044,
        14281, 14282, 14283, 14284, 14285, 14286, 14287, 14288, 14289, 14290,
        19434, 20900, 20901, 20902, 20903, 20904,
        25294, 27019, 27021, 27065,
        34120, 49044, 49045, 49047, 49048, 49049, 49050, 49051, 49052,
        53209, 53301, 56641, 60051, 60052, 60053
    };

    // ---- 4. Rogue · Blade-Dancer Tank ----
    inline constexpr std::array<std::uint32_t, 36> ROGUE_COMBO_BUILDER_SPELL_IDS = {
        53, 1329, 1752, 1757, 1758, 1759, 1760,
        2589, 2590, 2591, 8621, 8721,
        11279, 11280, 11281, 11293, 11294,
        14278, 16511, 17347, 17348,
        25300, 26861, 26862, 26863, 26864,
        34411, 34412, 34413,
        48637, 48638, 48656, 48657, 48660, 48663, 48666
    };
    inline constexpr std::array<std::uint32_t, 25> ROGUE_FINISHER_SPELL_IDS = {
        1943, 2098, 6760, 6761, 6762,
        8623, 8624, 8639, 8640,
        11273, 11274, 11275, 11299, 11300,
        26865, 26867, 31016, 32645, 32684,
        48667, 48668, 48671, 48672, 57992, 57993
    };
    inline constexpr std::array<std::uint32_t, 8> ROGUE_FEINT_SPELL_IDS = {
        1966, 6768, 8637, 11303, 25302, 27448, 48658, 48659
    };
    inline constexpr std::uint32_t ROGUE_FAN_OF_KNIVES_SPELL_ID = 51723;
    inline constexpr std::uint32_t ROGUE_KICK_SPELL_ID = 1766;

    // ---- 5. Priest · Seraphim ----
    inline constexpr std::array<std::uint32_t, 12> PRIEST_SMITE_SPELL_IDS = {
        585, 591, 598, 984, 1004, 6060, 10933, 10934, 25363, 25364, 48122, 48123
    };
    inline constexpr std::array<std::uint32_t, 11> PRIEST_HOLY_FIRE_SPELL_IDS = {
        14914, 15261, 15262, 15263, 15264, 15265, 15266, 15267, 25384, 48134, 48135
    };
    inline constexpr std::array<std::uint32_t, 8> PRIEST_PENANCE_DMG_SPELL_IDS = {
        47540, 47666, 52998, 52999, 53000, 53005, 53006, 53007
    };
    inline constexpr std::array<std::uint32_t, 9> PRIEST_HOLY_NOVA_DMG_SPELL_IDS = {
        15237, 15430, 15431, 25331, 27799, 27800, 27801, 48077, 48078
    };
    inline constexpr std::array<std::uint32_t, 14> PRIEST_PW_SHIELD_SPELL_IDS = {
        17, 592, 600, 3747, 6065, 6066, 10898, 10899, 10900, 10901, 25217, 25218, 48065, 48066
    };
    inline constexpr std::uint32_t PRIEST_SHADOWFORM_SPELL_ID = 15473;

    // ---- 9. Warlock · Dark Apotheosis ----
    inline constexpr std::array<std::uint32_t, 10> WARLOCK_SEARING_PAIN_SPELL_IDS = {
        5676, 17919, 17920, 17921, 17922, 17923, 27210, 30459, 47814, 47815
    };
    inline constexpr std::array<std::uint32_t, 10> WARLOCK_CORRUPTION_SPELL_IDS = {
        172, 6222, 6223, 7648, 11671, 11672, 25311, 27216, 47812, 47813
    };
    inline constexpr std::array<std::uint32_t, 7> WARLOCK_AOE_THREAT_SPELL_IDS = {
        1949, 11683, 11684, 27213, 47823, 47897, 61290
    };
    inline constexpr std::array<std::uint32_t, 6> WARLOCK_SHADOW_WARD_SPELL_IDS = {
        6229, 11739, 11740, 28610, 47890, 47891
    };

    // ---- 11. Druid · Grovekeeper ----
    inline constexpr std::array<std::uint32_t, 12> DRUID_WRATH_SPELL_IDS = {
        5176, 5177, 5178, 5179, 5180, 6780, 8905, 9912, 26984, 26985, 48459, 48461
    };
    inline constexpr std::array<std::uint32_t, 14> DRUID_MOONFIRE_SPELL_IDS = {
        8921, 8924, 8925, 8926, 8927, 8928, 8929, 9833, 9834, 9835, 26987, 26988, 48462, 48463
    };
    inline constexpr std::array<std::uint32_t, 7> DRUID_INSECT_SWARM_SPELL_IDS = {
        5570, 24974, 24975, 24976, 24977, 27013, 48468
    };
    inline constexpr std::array<std::uint32_t, 8> DRUID_THORNS_SPELL_IDS = {
        467, 782, 1075, 8914, 9756, 9910, 26992, 53307
    };
    inline constexpr std::array<std::uint32_t, 24> DRUID_PENALIZED_DIRECT_SPELL_IDS = {
        2912, 5221, 6800, 8949, 8950, 8951, 8992, 9829, 9830, 9875, 9876,
        25298, 26986, 27001, 27002,
        33876, 33982, 33983,
        48464, 48465, 48565, 48566, 48571, 48572
    };
    inline constexpr std::uint32_t DRUID_BARKSKIN_SPELL_ID = 22812;
    inline constexpr std::uint32_t DRUID_FORCE_OF_NATURE_SPELL_ID = 33831;

    static_assert(IsStrictlySorted(WARRIOR_SHIELD_SLAM_SPELL_IDS), "Warrior Shield Slam sorted");
    static_assert(IsStrictlySorted(WARRIOR_REVENGE_SPELL_IDS), "Warrior Revenge sorted");
    static_assert(IsStrictlySorted(WARRIOR_DEVASTATE_SPELL_IDS), "Warrior Devastate sorted");
    static_assert(IsStrictlySorted(WARRIOR_HEROIC_STRIKE_SPELL_IDS), "Warrior Heroic Strike sorted");
    static_assert(IsStrictlySorted(WARRIOR_THUNDER_CLAP_SPELL_IDS), "Warrior Thunder Clap sorted");
    static_assert(IsStrictlySorted(PALADIN_JUDGEMENT_SPELL_IDS), "Paladin Judgement sorted");
    static_assert(IsStrictlySorted(PALADIN_EXORCISM_SPELL_IDS), "Paladin Exorcism sorted");
    static_assert(IsStrictlySorted(PALADIN_HOLY_SHOCK_DMG_SPELL_IDS), "Paladin Holy Shock sorted");
    static_assert(IsStrictlySorted(PALADIN_HAMMER_OF_WRATH_SPELL_IDS), "Paladin HoW sorted");
    static_assert(IsStrictlySorted(PALADIN_MELEE_SIGNATURE_SPELL_IDS), "Paladin Melee Sig sorted");
    static_assert(IsStrictlySorted(HUNTER_RAPTOR_STRIKE_SPELL_IDS), "Hunter Raptor Strike sorted");
    static_assert(IsStrictlySorted(HUNTER_MONGOOSE_BITE_SPELL_IDS), "Hunter Mongoose Bite sorted");
    static_assert(IsStrictlySorted(HUNTER_RANGED_SHOT_SPELL_IDS), "Hunter Ranged Shot sorted");
    static_assert(IsStrictlySorted(ROGUE_COMBO_BUILDER_SPELL_IDS), "Rogue Builders sorted");
    static_assert(IsStrictlySorted(ROGUE_FINISHER_SPELL_IDS), "Rogue Finishers sorted");
    static_assert(IsStrictlySorted(ROGUE_FEINT_SPELL_IDS), "Rogue Feint sorted");
    static_assert(IsStrictlySorted(PRIEST_SMITE_SPELL_IDS), "Priest Smite sorted");
    static_assert(IsStrictlySorted(PRIEST_HOLY_FIRE_SPELL_IDS), "Priest Holy Fire sorted");
    static_assert(IsStrictlySorted(PRIEST_PENANCE_DMG_SPELL_IDS), "Priest Penance sorted");
    static_assert(IsStrictlySorted(PRIEST_HOLY_NOVA_DMG_SPELL_IDS), "Priest Holy Nova sorted");
    static_assert(IsStrictlySorted(PRIEST_PW_SHIELD_SPELL_IDS), "Priest PWS sorted");
    static_assert(IsStrictlySorted(WARLOCK_SEARING_PAIN_SPELL_IDS), "Warlock Searing Pain sorted");
    static_assert(IsStrictlySorted(WARLOCK_CORRUPTION_SPELL_IDS), "Warlock Corruption sorted");
    static_assert(IsStrictlySorted(WARLOCK_AOE_THREAT_SPELL_IDS), "Warlock AoE sorted");
    static_assert(IsStrictlySorted(WARLOCK_SHADOW_WARD_SPELL_IDS), "Warlock Shadow Ward sorted");
    static_assert(IsStrictlySorted(DRUID_WRATH_SPELL_IDS), "Druid Wrath sorted");
    static_assert(IsStrictlySorted(DRUID_MOONFIRE_SPELL_IDS), "Druid Moonfire sorted");
    static_assert(IsStrictlySorted(DRUID_INSECT_SWARM_SPELL_IDS), "Druid Insect Swarm sorted");
    static_assert(IsStrictlySorted(DRUID_THORNS_SPELL_IDS), "Druid Thorns sorted");
    static_assert(IsStrictlySorted(DRUID_PENALIZED_DIRECT_SPELL_IDS), "Druid Penalized sorted");
}

#endif // PAGE4_TALENT_WHITELISTS_H
