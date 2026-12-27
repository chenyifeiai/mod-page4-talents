/*
 * Soulcore Page 4 Talents — Three-Template Effect Mounting Skeleton (Step 2b-2)
 *
 * SCOPE & HONESTY NOTICE:
 *   - Staging skeleton ONLY under soulcore-work/wave1/page4-talents/step1/.
 *   - The 58 allocated 83xxx spells (56 core + 2 summon sub-spells #1158) are NOT yet in Spell.dbc (step2b-3);
 *     every mount/cast path checks IsRegisteredSpell() (sSpellMgr->GetSpellInfo)
 *     and safely no-ops when missing. This file does NOT claim runtime activation.
 *   - All 19 tuned balance coefficients are read exclusively from
 *     Page4Talents::GetRuntimeCoefficients() (loaded in WorldScript::OnAfterConfigLoad).
 *   - Missing core hooks / undocumented values are explicitly marked 待确认
 *     and summarized in STEP1-README.md §10 (no core patch expansion in this step).
 *
 * Verified core API anchors (core HEAD 6975ef2a1cb24e4da8fc1b7557dcad6f438260b3):
 *   - SpellMgr::GetSpellInfo(uint32)                : SpellMgr.h:744
 *   - UnitScript hooks                              : UnitScript.h:71-77, Unit.cpp:1581,1832,8275 (OnBeforeRollMeleeOutcomeAgainst retired in step2b-4)
 *   - WorldScript::OnUpdate                         : WorldScript.h:35,69; World.cpp:1358
 *   - ObjectAccessor::FindPlayerByLowGUID           : ObjectAccessor.h:79
 *   - PlayerScript hooks                            : PlayerScript.h:42,56,58,77,79,81,108,109,250,293,299,355,361,367,449,452
 *   - Player::GetItemByPos / EQUIPMENT_SLOT_*       : Player.h:666-667,1262,1389
 *   - ITEM_CLASS_ARMOR / ITEM_SUBCLASS_ARMOR_SHIELD : ItemTemplate.h:295,396
 *   - Item::GetEnchantmentId(TEMP_ENCHANTMENT_SLOT) : Item.h:170,304
 *   - Rockbiter sub-spell enchant mapping           : SpellEffects.cpp:3140-3177,3250-3257
 *   - Unit::GetCurrentSpell/CURRENT_CHANNELED_SPELL : Unit.h:564,1592; Unit.cpp:1016-1017,4112-4113
 *   - Spell::getState/SPELL_STATE_FINISHED/GetSpellInfo : Spell.h:240,497,609
 *   - ObjectAccessor::GetCreature                   : ObjectAccessor.h:70
 *   - Unit::ToTempSummon / TempSummon::UnSummon     : Unit.h:737, TemporarySummon.h:57
 *   - WorldObject::FindMap / Map::IsDungeon/IsRaid  : Object.h:638, Map.h:300-308
 *   - Creature::isWorldBoss / IsDungeonBoss         : Creature.h:123,131
 *   - Unit::getLevelForTarget / IsPvP / IsControlledByPlayer : Unit.h:1058,1118,1328, Creature.cpp:3120-3131
 *   - SpellScript / AuraScript / RegisterSpellScript: SpellScriptLoader.h:88, SpellScript.h:324-858
 */

#ifndef PAGE4_TALENT_EFFECTS_H
#define PAGE4_TALENT_EFFECTS_H

#include "Define.h"
#include "ObjectGuid.h"
#include "Page4TalentCoefficients.h"
#include "Page4TalentDefs.h"
#include "SharedDefines.h"

#include <array>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class Creature;
class Item;
class Player;
class Spell;
class Unit;

namespace Page4Talents
{
    // Verified allocated spell IDs from step2/05-spell-registry.md (58 total: 56 core + 2 summon sub-spells #1158)
    // plus verified vanilla DK disease IDs from core spell_dk.cpp:54,69.
    // Zero fabricated IDs.
    namespace Page4SpellIds
    {
        // ---- Verified Vanilla Spell IDs (core/src/server/scripts/Spells/spell_dk.cpp:54,69) ----
        inline constexpr uint32 DK_FROST_FEVER  = 55095;
        inline constexpr uint32 DK_BLOOD_PLAGUE = 55078;

        // ---- Death Knight · Necromancer (83001..83010 passive, 83021..83028 active/proc) ----
        inline constexpr std::array<uint32, 10> DK_PASSIVE_AURA_IDS = {
            83001, 83002, 83003, 83004, 83005, 83006, 83007, 83008, 83009, 83010
        };
        inline constexpr uint32 DK_BONE_BOLT           = 83021;
        inline constexpr uint32 DK_SHATTER_SPLINTER    = 83022;
        inline constexpr uint32 DK_LICH_BONE_SHIELD    = 83023;
        inline constexpr uint32 DK_FROSTBONE_LORD      = 83024;
        inline constexpr uint32 DK_LICH_FORM           = 83025;
        inline constexpr uint32 DK_SOUL_EXHAUSTION     = 83026;
        inline constexpr uint32 DK_BRITTLE_BONE        = 83027;
        inline constexpr uint32 DK_NECRO_FRENZY        = 83028;
        inline constexpr uint32 DK_SUMMON_83901_SHADOW_BOLT = 83911; // #1158 allocated

        // ---- Mage · Timeweaver (83101..83110 passive, 83121..83130 active/proc) ----
        inline constexpr std::array<uint32, 10> MAGE_PASSIVE_AURA_IDS = {
            83101, 83102, 83103, 83104, 83105, 83106, 83107, 83108, 83109, 83110
        };
        inline constexpr uint32 MAGE_TIME_BEACON          = 83121;
        inline constexpr uint32 MAGE_TIME_STITCH          = 83122;
        inline constexpr uint32 MAGE_CONV_HEAL_TRIGGER    = 83123;
        inline constexpr uint32 MAGE_STASIS_SHIELD        = 83124;
        inline constexpr uint32 MAGE_TIME_RIPPLE          = 83125;
        inline constexpr uint32 MAGE_CHRONO_PURIFY        = 83126;
        inline constexpr uint32 MAGE_REWIND_FIELD         = 83127;
        inline constexpr uint32 MAGE_ETERNAL_ANCHOR       = 83128;
        inline constexpr uint32 MAGE_TEMPORAL_EXHAUSTION  = 83129;
        inline constexpr uint32 MAGE_ARCANE_RESONANCE_TIC = 83130;

        // ---- Shaman · Earthwarden (83201..83210 passive, 83221..83228 active/proc) ----
        inline constexpr std::array<uint32, 10> SHAMAN_PASSIVE_AURA_IDS = {
            83201, 83202, 83203, 83204, 83205, 83206, 83207, 83208, 83209, 83210
        };
        inline constexpr uint32 SHAMAN_EARTHWARDEN_STANCE = 83221;
        inline constexpr uint32 SHAMAN_EARTH_HOWL_TAUNT   = 83222;
        inline constexpr uint32 SHAMAN_SHIELD_PULSE       = 83223;
        inline constexpr uint32 SHAMAN_EARTH_SHATTER      = 83224;
        inline constexpr uint32 SHAMAN_SELF_EARTH_SHIELD  = 83225;
        inline constexpr uint32 SHAMAN_STONECLAW_BULWARK  = 83226;
        inline constexpr uint32 SHAMAN_TITAN_ROCK         = 83227;
        inline constexpr uint32 SHAMAN_SPIRIT_EARTH_ELEM  = 83228;
        inline constexpr uint32 SHAMAN_SUMMON_83902_MICRO_SHIELD = 83912; // #1158 allocated
    }

    // Compile-time single-source-of-truth check: all 30 PAGE4_NODES::effectSpellId
    // entries must match Page4SpellIds::*_PASSIVE_AURA_IDS verbatim (0 drift).
    constexpr bool VerifyNodePassiveAuraParity()
    {
        for (std::size_t i = 0; i < PAGE4_NODES.size(); ++i)
        {
            Page4NodeDef const& node = PAGE4_NODES[i];
            if (node.slotIndex == 0 || node.slotIndex > 10 || node.effectSpellId == 0)
                return false;

            std::size_t const idx = static_cast<std::size_t>(node.slotIndex - 1);
            uint32 expected = 0;
            if (node.classId == CLASS_DEATH_KNIGHT)
                expected = Page4SpellIds::DK_PASSIVE_AURA_IDS[idx];
            else if (node.classId == CLASS_MAGE)
                expected = Page4SpellIds::MAGE_PASSIVE_AURA_IDS[idx];
            else if (node.classId == CLASS_SHAMAN)
                expected = Page4SpellIds::SHAMAN_PASSIVE_AURA_IDS[idx];
            else
                return false;

            if (node.effectSpellId != expected)
                return false;
        }
        return true;
    }
    static_assert(VerifyNodePassiveAuraParity(),
        "PAGE4_NODES::effectSpellId must match Page4SpellIds::*_PASSIVE_AURA_IDS verbatim for all 30 nodes");

    // Low-frequency Rockbiter temp-enchant expiry poll interval (ms) and per-tick scan cap
    // for stance-active Shamans ONLY.
    // Engineering throttle baseline (待确认, NOT a gameplay balance value; matches
    // Page4Talents.ShamanStancePollIntervalMs / Page4Talents.ShamanStancePollMaxPerTick).
    inline constexpr uint32 PAGE4_DEFAULT_SHAMAN_STANCE_POLL_INTERVAL_MS = 2000;
    inline constexpr uint32 PAGE4_DEFAULT_SHAMAN_STANCE_POLL_MAX_PER_TICK = 64;
    inline constexpr uint32 PAGE4_SHAMAN_STANCE_POLL_MAX_PER_TICK_MIN = 1;
    inline constexpr uint32 PAGE4_SHAMAN_STANCE_POLL_MAX_PER_TICK_MAX = 4096;

    enum class Page4CleanupReason : uint8
    {
        UNEQUIP      = 0,
        DEATH        = 1,
        LOGOUT       = 2,
        SPEC_CHANGE  = 3,
        TALENT_RESET = 4
    };

    struct Page4PlayerRuntimeState
    {
        // Mage · Timeweaver runtime state
        std::vector<ObjectGuid> mageBeacons;

        // DK · Necromancer runtime state
        RollingWindowCapTracker dkRpCapTracker{ RollingWindowCapTracker::DEFAULT_WINDOW_MS };
        std::unordered_map<uint64, uint32> dkPlagueTargetIcdMs;
        uint32 dkBoneBoltCastCount = 0;
        std::vector<ObjectGuid> dkFrostboneSummons;

        // Shaman · Earthwarden runtime state
        bool shamanStanceActive = false;
        RollingWindowCapTracker shamanManaCapTracker{ RollingWindowCapTracker::DEFAULT_WINDOW_MS };
        RollingWindowCapTracker shamanSelfHealCapTracker{ RollingWindowCapTracker::DEFAULT_WINDOW_MS };
        std::vector<ObjectGuid> shamanEarthElemSummons;
    };

    class Page4EffectStateMgr
    {
    public:
        static Page4EffectStateMgr* instance();

        // Returns true only when `spellId` is loaded in Spell.dbc / SpellMgr.
        // All 83xxx spells safely return false until step2b-3 DBC build lands.
        [[nodiscard]] static bool IsRegisteredSpell(uint32 spellId);

        // Universal guardrail: module enabled + in-world + bot guard + class match + active node rank > 0.
        [[nodiscard]] static bool CheckEffectGuard(Player* player, Classes expectedClass, uint16 nodeId, uint8& outRank);

        // Lifecycle mounting / removal (safe no-ops when 83xxx spells are unregistered)
        void MountActiveSpecEffects(Player* player);
        void RemoveSpecEffects(Player* player, uint8 spec);
        void OnNodeLearned(Player* player, Page4NodeDef const& node, uint8 newRank);

        // Unified runtime cleanup for unequip / death / logout / spec change / talent reset
        void CleanupPlayerRuntimeState(Player* player, Page4CleanupReason reason);

        // Equipment hooks (Shaman Earthwarden joint "main-hand + shield" check)
        void OnPlayerEquip(Player* player, Item* item);
        void OnPlayerUnequip(Player* player, Item* item);
        void RefreshShamanEarthwardenStance(Player* player);
        void ClearShamanEarthwardenStance(Player* player);
        [[nodiscard]] bool IsShamanStanceActive(uint32 guidLow) const;

        // Low-frequency Rockbiter temp-enchant expiry polling (active stance GUIDs ONLY; no full-server scan)
        void SetStancePollIntervalMs(uint32 intervalMs);
        [[nodiscard]] uint32 GetStancePollIntervalMs() const { return _stancePollIntervalMs; }
        void SetStancePollMaxPerTick(uint32 maxPerTick);
        [[nodiscard]] uint32 GetStancePollMaxPerTick() const { return _stancePollMaxPerTick; }
        void OnWorldUpdate(uint32 diff);
        [[nodiscard]] std::size_t GetActiveShamanStanceCount() const { return _activeShamanStanceGuids.size(); }

        // Spell cast hook (Shaman exact-ID Stoneclaw / Stoneskin linkage; 38115/55277 strictly excluded)
        void OnPlayerSpellCast(Player* player, Spell* spell);

        // Mage dual-beacon tracking (max 2 targets; cleaned on death/logout/spec/reset)
        void RegisterMageBeacon(Player* mage, ObjectGuid targetGuid);
        void UnregisterMageBeacon(uint32 mageGuidLow, ObjectGuid targetGuid);
        [[nodiscard]] std::vector<Player*> GetLiveMageBeacons(Player* mage);
        void ClearMageBeacons(Player* mage);

        // Summon lifecycle tracking & active lookup (83901 / 83902)
        void RegisterFrostboneSummon(Player* dk, ObjectGuid summonGuid);
        void RegisterEarthElemSummon(Player* shaman, ObjectGuid summonGuid);
        Creature* FindActiveSpiritEarthElem(Player* shaman);
        void DespawnTrackedSummons(Player* owner, std::vector<ObjectGuid>& guids);

        // Mutable runtime state accessor (caps / counters / ICD maps)
        Page4PlayerRuntimeState& GetOrCreateState(uint32 guidLow);
        [[nodiscard]] Page4PlayerRuntimeState const* FindState(uint32 guidLow) const;

        // Helper for Aura 187 (-6) PVP isolation evaluation
        [[nodiscard]] static ShamanBossCritIsolationInput BuildCritIsolationInput(
            Unit const* attacker, Unit const* victim, Page4CritAttackKind attackKind);

    private:
        Page4EffectStateMgr() = default;

        static uint32 PassiveAuraIdForNode(Page4NodeDef const& node);
        [[nodiscard]] static bool HasValidShamanTankWeapons(Player const* player);

        std::unordered_map<uint32, Page4PlayerRuntimeState> _states;
        std::set<uint32> _activeShamanStanceGuids;
        std::unordered_set<uint32> _pendingRockbiterRecheckGuids;
        uint32 _stancePollIntervalMs = PAGE4_DEFAULT_SHAMAN_STANCE_POLL_INTERVAL_MS;
        uint32 _stancePollAccumMs = 0;
        uint32 _stancePollMaxPerTick = PAGE4_DEFAULT_SHAMAN_STANCE_POLL_MAX_PER_TICK;
        uint32 _stancePollCursorGuid = 0;
    };
}

#define sPage4EffectState Page4Talents::Page4EffectStateMgr::instance()

void AddSC_mod_page4_talent_effects();

#endif // PAGE4_TALENT_EFFECTS_H
