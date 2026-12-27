/*
 * Soulcore Page 4 Talents — Exclusive Summon Scripts Declarations (83901 / 83902)
 *
 * ScriptName parity with data/sql/db-world/base/creature_template_page4_summons.sql:
 *   - 83901 -> "npc_page4_dk_elite_skeletal_mage"
 *   - 83902 -> "npc_page4_shaman_spirit_earth_elem"
 *
 * SCOPE & HONESTY NOTICE:
 *   - Staging implementation ONLY; full core compilation & live dummy tests deferred.
 *   - Sub-spell IDs 83911 / 83912 finalized & allocated per #1158 (live 49971 / draft 50027 zero occupancy).
 *     Runtime still gates on IsRegisteredSpell() fail-closed before Spell.dbc is built and loaded.
 */

#ifndef PAGE4_TALENT_SUMMONS_H
#define PAGE4_TALENT_SUMMONS_H

#include "Define.h"

namespace Page4Talents
{
    // Verified creature_template entries (#1108 zero conflict, #1110 finalized)
    inline constexpr uint32 PAGE4_CREATURE_ELITE_SKELETAL_MAGE = 83901;
    inline constexpr uint32 PAGE4_CREATURE_SPIRIT_EARTH_ELEM   = 83902;

    // Must match creature_template.ScriptName verbatim (asserted by static_probes.py)
    inline constexpr char const* PAGE4_SCRIPT_ELITE_SKELETAL_MAGE = "npc_page4_dk_elite_skeletal_mage";
    inline constexpr char const* PAGE4_SCRIPT_SPIRIT_EARTH_ELEM   = "npc_page4_shaman_spirit_earth_elem";

    // #1158 finalized allocation (live Spell.dbc 49971 & draft 50027 zero occupancy; 83001..83999 zero conflict).
    // 83911: Elite Skeletal Mage "Shadow Bolt Volley" (zero-proc Shadow direct damage).
    inline constexpr uint32 PAGE4_SUMMON_83901_SHADOW_BOLT_SPELL_ID = 83911;

    // 83912: Spirit Elite Earth Elemental "Earth Micro-Shield" (SPELL_AURA_SCHOOL_ABSORB, 6% MaxHP / 3s).
    inline constexpr uint32 PAGE4_SUMMON_83902_MICRO_SHIELD_SPELL_ID = 83912;
}

void AddSC_mod_page4_talent_summons();

#endif // PAGE4_TALENT_SUMMONS_H
