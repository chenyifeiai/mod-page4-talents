/*
 * Soulcore 100 Dual-Edged Major Glyphs — Runtime Effect Engine Header
 */

#ifndef PAGE4_GLYPH_EFFECTS_H
#define PAGE4_GLYPH_EFFECTS_H

#include "Define.h"

class Player;

namespace Page4Glyphs
{
    // Authoritative activation gate (BOSS Ruling #2):
    // Returns true ONLY when the player is a real human client with BOTH the glyph aura
    // socketed AND the matching Page 4 node / Spec Style passive aura currently active.
    bool IsGlyphActive(Player* player, uint32 glyphAuraId);

    // Per-player ICD helper (zero global locks, zero DB access).
    bool ConsumePlayerGlyphIcd(Player* player, uint32 glyphAuraId, uint32 icdMs);

    // Clears runtime ICD/reflect budgets for a player (logout / spec switch).
    void ClearPlayerGlyphState(uint32 guidLow);
}

void AddSC_mod_page4_glyph_effects();

#endif // PAGE4_GLYPH_EFFECTS_H
