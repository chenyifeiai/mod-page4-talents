/*
 * Soulcore 100 Dual-Edged Major Glyphs — Authoritative Compile-Time Registry
 * Single source of truth mirrored from /srv/wow/staging/glyphs_100_v1/MATRIX_100_GLYPHS.json.
 * Zero core DB lookups needed at runtime: all 100 glyphs are checked via O(1) array/aura lookups.
 */

#ifndef PAGE4_GLYPH_DEFS_H
#define PAGE4_GLYPH_DEFS_H

#include "Define.h"

#include <array>
#include <cstddef>

namespace Page4Glyphs
{
    constexpr uint32 GLYPH_SUB_SPELL_MIN = 85301u;
    constexpr uint32 GLYPH_SUB_SPELL_MAX = 85500u;

    inline constexpr bool IsGlyphSubSpell(uint32 spellId)
    {
        return spellId >= GLYPH_SUB_SPELL_MIN && spellId <= GLYPH_SUB_SPELL_MAX;
    }

    struct GlyphDef
    {
        uint32 auraSpellId;    // 85001..85100
        uint32 gpId;           // 921..1020
        uint8  classId;        // 1..9, 11
        uint32 requiredAuraId; // Page 4 passive aura (83001..84110) or Spec Style aura (82001..82581)
        uint32 targetSpellId;  // Primary modified spell ID
        uint32 subSpellId;     // 85301..85500 or 0
        uint32 icdMs;          // Per-player ICD (0 = none)
        uint32 mutexVanillaGp; // Conflicting vanilla GlyphProperties ID or 0
        uint8  tier;           // 1, 2, or 3 (3 = Page 4 flagship)
    };

    inline constexpr std::array<GlyphDef, 100> GLYPHS_100 = { {
        // 1. Warrior (85001..85010)
        { 85001u, 921u, 1u, 83301u, 83322u, 85301u, 0u,    0u,   3u },
        { 85002u, 922u, 1u, 83306u, 83323u, 0u,     0u,    0u,   3u },
        { 85003u, 923u, 1u, 83309u, 83324u, 85302u, 0u,    0u,   3u },
        { 85004u, 924u, 1u, 83301u, 83321u, 85303u, 1500u, 0u,   3u },
        { 85005u, 925u, 1u, 82041u, 12294u, 85304u, 1500u, 489u, 2u },
        { 85006u, 926u, 1u, 82041u, 845u,   85305u, 0u,    0u,   1u },
        { 85007u, 927u, 1u, 82061u, 1680u,  85306u, 1000u, 509u, 2u },
        { 85008u, 928u, 1u, 82061u, 20252u, 0u,     0u,    0u,   1u },
        { 85009u, 929u, 1u, 82081u, 6343u,  85307u, 0u,    0u,   2u },
        { 85010u, 930u, 1u, 82081u, 2565u,  85308u, 1000u, 502u, 1u },
        // 2. Paladin (85011..85020)
        { 85011u, 931u, 2u, 83409u, 83423u, 85321u, 0u,    0u,   3u },
        { 85012u, 932u, 2u, 83401u, 83421u, 85322u, 0u,    0u,   3u },
        { 85013u, 933u, 2u, 83406u, 83422u, 0u,     0u,    0u,   3u },
        { 85014u, 934u, 2u, 83401u, 83421u, 0u,     0u,    0u,   3u },
        { 85015u, 935u, 2u, 82101u, 19750u, 85323u, 1000u, 195u, 2u },
        { 85016u, 936u, 2u, 82101u, 20473u, 85324u, 1000u, 706u, 2u },
        { 85017u, 937u, 2u, 82121u, 26573u, 85325u, 1000u, 189u, 2u },
        { 85018u, 938u, 2u, 82121u, 31935u, 85326u, 0u,    191u, 1u },
        { 85019u, 939u, 2u, 82021u, 20271u, 0u,     0u,    183u, 1u },
        { 85020u, 940u, 2u, 82021u, 53385u, 85327u, 1000u, 0u,   2u },
        // 3. Hunter (85021..85030)
        { 85021u, 941u, 3u, 83501u, 83522u, 85341u, 1000u, 0u,   3u },
        { 85022u, 942u, 3u, 83506u, 83523u, 0u,     0u,    0u,   3u },
        { 85023u, 943u, 3u, 83510u, 83525u, 85342u, 0u,    0u,   3u },
        { 85024u, 944u, 3u, 83501u, 83521u, 85343u, 1000u, 0u,   3u },
        { 85025u, 945u, 3u, 82141u, 19574u, 0u,     0u,    356u, 2u },
        { 85026u, 946u, 3u, 82141u, 34026u, 85344u, 1500u, 0u,   2u },
        { 85027u, 947u, 3u, 82161u, 56641u, 85345u, 1000u, 368u, 2u },
        { 85028u, 948u, 3u, 82161u, 19434u, 0u,     0u,    351u, 2u },
        { 85029u, 949u, 3u, 82181u, 13813u, 85346u, 0u,    0u,   1u },
        { 85030u, 950u, 3u, 82181u, 53301u, 85347u, 0u,    691u, 2u },
        // 4. Rogue (85031..85040)
        { 85031u, 951u, 4u, 83605u, 83623u, 85361u, 1000u, 0u,   3u },
        { 85032u, 952u, 4u, 83601u, 83625u, 0u,     0u,    0u,   3u },
        { 85033u, 953u, 4u, 83601u, 83622u, 0u,     0u,    0u,   3u },
        { 85034u, 954u, 4u, 83609u, 83624u, 0u,     0u,    0u,   3u },
        { 85035u, 955u, 4u, 82201u, 32645u, 85362u, 1000u, 0u,   2u },
        { 85036u, 956u, 4u, 82201u, 1943u,  0u,     0u,    406u, 1u },
        { 85037u, 957u, 4u, 82221u, 26679u, 85363u, 0u,    0u,   2u },
        { 85038u, 958u, 4u, 82221u, 51690u, 0u,     0u,    715u, 2u },
        { 85039u, 959u, 4u, 82241u, 1856u,  0u,     1000u, 0u,   2u },
        { 85040u, 960u, 4u, 82241u, 36554u, 0u,     1000u, 0u,   2u },
        // 5. Priest (85041..85050)
        { 85041u, 961u, 5u, 83701u, 83722u, 85381u, 0u,    0u,   3u },
        { 85042u, 962u, 5u, 83701u, 83721u, 0u,     0u,    0u,   3u },
        { 85043u, 963u, 5u, 83706u, 83723u, 85382u, 0u,    0u,   3u },
        { 85044u, 964u, 5u, 83710u, 83725u, 85383u, 1000u, 0u,   3u },
        { 85045u, 965u, 5u, 82261u, 47540u, 85384u, 0u,    710u, 2u },
        { 85046u, 966u, 5u, 82261u, 17u,    85385u, 1500u, 263u, 1u },
        { 85047u, 967u, 5u, 82281u, 34861u, 85386u, 1000u, 251u, 2u },
        { 85048u, 968u, 5u, 82281u, 596u,   0u,     0u,    264u, 2u },
        { 85049u, 969u, 5u, 82301u, 8092u,  85387u, 4000u, 0u,   2u },
        { 85050u, 970u, 5u, 82301u, 2944u,  85388u, 1000u, 0u,   1u },
        // 6. Death Knight (85051..85060)
        { 85051u, 971u, 6u, 83001u, 83021u, 85401u, 1000u, 0u,   3u },
        { 85052u, 972u, 6u, 83001u, 83022u, 85402u, 2000u, 0u,   3u },
        { 85053u, 973u, 6u, 83009u, 83024u, 85403u, 0u,    0u,   3u },
        { 85054u, 974u, 6u, 83006u, 83023u, 85404u, 6000u, 0u,   3u },
        { 85055u, 975u, 6u, 82321u, 48721u, 85405u, 1000u, 0u,   1u },
        { 85056u, 976u, 6u, 82321u, 49998u, 85406u, 1500u, 0u,   2u },
        { 85057u, 977u, 6u, 82341u, 45524u, 85407u, 0u,    516u, 2u },
        { 85058u, 978u, 6u, 82341u, 49020u, 0u,     0u,    525u, 2u },
        { 85059u, 979u, 6u, 82361u, 55090u, 85408u, 2000u, 529u, 2u },
        { 85060u, 980u, 6u, 82361u, 47541u, 85409u, 1500u, 276u, 1u },
        // 7. Shaman (85061..85070)
        { 85061u, 981u, 7u, 83204u, 83224u, 85421u, 1000u, 0u,   3u },
        { 85062u, 982u, 7u, 83205u, 83225u, 85422u, 1500u, 0u,   3u },
        { 85063u, 983u, 7u, 83201u, 83222u, 0u,     0u,    0u,   3u },
        { 85064u, 984u, 7u, 83210u, 83228u, 0u,     0u,    0u,   3u },
        { 85065u, 985u, 7u, 82381u, 403u,   0u,     0u,    226u, 2u },
        { 85066u, 986u, 7u, 82381u, 421u,   85423u, 3500u, 213u, 2u },
        { 85067u, 987u, 7u, 82401u, 1535u,  0u,     0u,    218u, 1u },
        { 85068u, 988u, 7u, 82401u, 53817u, 0u,     0u,    0u,   2u },
        { 85069u, 989u, 7u, 82421u, 1064u,  0u,     0u,    212u, 2u },
        { 85070u, 990u, 7u, 82421u, 61295u, 85424u, 1000u, 737u, 2u },
        // 8. Mage (85071..85080)
        { 85071u, 991u, 8u, 83101u, 83121u, 0u,     0u,    0u,   3u },
        { 85072u, 992u, 8u, 83101u, 83122u, 85441u, 1000u, 0u,   3u },
        { 85073u, 993u, 8u, 83101u, 83122u, 85442u, 1000u, 0u,   3u },
        { 85074u, 994u, 8u, 83109u, 83127u, 0u,     0u,    0u,   3u },
        { 85075u, 995u, 8u, 82441u, 30451u, 85443u, 0u,    651u, 2u },
        { 85076u, 996u, 8u, 82441u, 1953u,  0u,     0u,    314u, 1u },
        { 85077u, 997u, 8u, 82461u, 31661u, 85444u, 1500u, 0u,   2u },
        { 85078u, 998u, 8u, 82461u, 44457u, 85445u, 1000u, 697u, 2u },
        { 85079u, 999u, 8u, 82481u, 30455u, 85446u, 1000u, 0u,   2u },
        { 85080u, 1000u,8u, 82481u, 44614u, 85447u, 1000u, 591u, 2u },
        // 9. Warlock (85081..85090)
        { 85081u, 1001u,9u, 83801u, 83822u, 85461u, 0u,    0u,   3u },
        { 85082u, 1002u,9u, 83801u, 83823u, 85462u, 1000u, 0u,   3u },
        { 85083u, 1003u,9u, 83806u, 83824u, 85463u, 1000u, 0u,   3u },
        { 85084u, 1004u,9u, 83809u, 83825u, 0u,     0u,    0u,   3u },
        { 85085u, 1005u,9u, 82501u, 1454u,  0u,     7000u, 760u, 1u },
        { 85086u, 1006u,9u, 82501u, 27243u, 85464u, 0u,    0u,   2u },
        { 85087u, 1007u,9u, 82521u, 688u,   85465u, 0u,    0u,   2u },
        { 85088u, 1008u,9u, 82521u, 47193u, 85466u, 1000u, 0u,   2u },
        { 85089u, 1009u,9u, 82001u, 29722u, 0u,     0u,    272u, 2u },
        { 85090u, 1010u,9u, 82001u, 6353u,  0u,     0u,    0u,   1u },
        // 11. Druid (85091..85100)
        { 85091u, 1011u,11u,84101u, 84121u, 85481u, 0u,    0u,   3u },
        { 85092u, 1012u,11u,84101u, 84121u, 85482u, 1000u, 0u,   3u },
        { 85093u, 1013u,11u,84106u, 84122u, 85483u, 0u,    0u,   3u },
        { 85094u, 1014u,11u,84110u, 84124u, 0u,     0u,    0u,   3u },
        { 85095u, 1015u,11u,82541u, 48505u, 85484u, 0u,    178u, 2u },
        { 85096u, 1016u,11u,82541u, 2912u,  0u,     0u,    0u,   1u },
        { 85097u, 1017u,11u,82561u, 16979u, 0u,     0u,    0u,   1u },
        { 85098u, 1018u,11u,82561u, 22568u, 0u,     0u,    0u,   2u },
        { 85099u, 1019u,11u,82581u, 33763u, 0u,     0u,    174u, 2u },
        { 85100u, 1020u,11u,82581u, 48438u, 0u,     0u,    672u, 2u },
    } };

    constexpr bool VerifyGlyphRegistry()
    {
        for (std::size_t i = 0; i < GLYPHS_100.size(); ++i)
        {
            if (GLYPHS_100[i].auraSpellId != 85001u + static_cast<uint32>(i))
                return false;
            if (GLYPHS_100[i].gpId != 921u + static_cast<uint32>(i))
                return false;
            if (GLYPHS_100[i].subSpellId != 0u && !IsGlyphSubSpell(GLYPHS_100[i].subSpellId))
                return false;
            for (std::size_t j = i + 1; j < GLYPHS_100.size(); ++j)
            {
                if (GLYPHS_100[i].subSpellId != 0u && GLYPHS_100[i].subSpellId == GLYPHS_100[j].subSpellId)
                    return false;
            }
        }
        return true;
    }

    static_assert(VerifyGlyphRegistry(), "GLYPHS_100 registry must be 100/100 unique and in range 85001..85100 / sub 85301..85500");

    constexpr GlyphDef const* FindGlyphByAura(uint32 auraSpellId)
    {
        if (auraSpellId < 85001u || auraSpellId > 85100u)
            return nullptr;
        return &GLYPHS_100[auraSpellId - 85001u];
    }
}

#endif // PAGE4_GLYPH_DEFS_H
