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

    // Combined strictly sorted Mage conversion whitelist (4 + 13 + 3 + 16 = 36 exact IDs)
    inline constexpr std::array<std::uint32_t, 36> MAGE_HEAL_CONV_WHITELIST_SPELL_IDS = {
        116, 205, 837,
        7268, 7269, 7270, 7322,
        8406, 8407, 8408, 8418, 8419,
        10179, 10180, 10181, 10273, 10274,
        25304, 25346, 27071, 27072, 27076,
        30451, 38697, 38700, 38703,
        42841, 42842, 42844, 42845,
        42894, 42896, 42897,
        44425, 44780, 44781
    };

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
}

#endif // PAGE4_TALENT_WHITELISTS_H
