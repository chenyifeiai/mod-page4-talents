/*
 * Soulcore 100 Dual-Edged Major Glyphs — Runtime Effect Engine Header
 */

#ifndef PAGE4_GLYPH_EFFECTS_H
#define PAGE4_GLYPH_EFFECTS_H

#include "Define.h"
#include "ObjectGuid.h"

class Player;
class Unit;

namespace Page4Glyphs
{
    // Authoritative activation gate (BOSS Ruling #2):
    // Returns true ONLY when the player is a real human client with BOTH the glyph aura
    // socketed AND the matching Page 4 node / Spec Style passive aura currently active.
    bool IsGlyphActive(Player* player, uint32 glyphAuraId);

    // Thread-safe per-player ICD helper (zero DB access).
    bool ConsumePlayerGlyphIcd(Player* player, uint32 glyphAuraId, uint32 icdMs);

    // Deals non-proc reflect/riposte sub-damage strictly bounded by the player's rolling <=3% MaxHP/s cap.
    void DealCappedReflectSubDamage(Player* victim, Unit* attacker, uint32 subSpellId, uint32 rawDmg);

    // Clears runtime ICD/reflect/zone/spellmod budgets for a player (logout / spec switch).
    void ClearPlayerGlyphState(uint32 guidLow);

    // Per-tick driver for timed glyph ground zones & aura pulses (85061 / 85083 / 85088 / 85092).
    void OnGlyphWorldUpdate(uint32 diff);

    // Spawns a non-proc periodic direct-damage ground zone tied to caster (85061 quicksand / 85092 spore mist).
    void SpawnGlyphGroundZone(Player* caster, uint32 glyphAuraId, uint32 subSpellId,
        float x, float y, float z, float radius, uint32 maxTargets,
        uint32 totalTicks, uint32 tickDamage, bool addHighThreat, bool applySlow);

    // True strictly while executing a proportional-to-parent-damage glyph sub-spell (e.g. 85066/85012/85041)
    // whose parent hit already passed PreLogTankCap (+ target DR when victimGuid == primaryTargetGuid).
    bool IsInGlyphProportionalSubSpell(ObjectGuid victimGuid, bool& outSkipTargetMitigation);
}

void AddSC_mod_page4_glyph_effects();

#endif // PAGE4_GLYPH_EFFECTS_H
