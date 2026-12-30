/*
 * Soulcore Page 4 Talents — All-10-Class Authoritative Effect & Stance Engine
 */

#ifndef PAGE4_TALENT_EFFECTS_H
#define PAGE4_TALENT_EFFECTS_H

#include "Define.h"
#include "ObjectGuid.h"
#include "Page4TalentCoefficients.h"
#include "Page4TalentDefs.h"
#include "SharedDefines.h"

#include <array>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

class Creature;
class Item;
class Player;
class Spell;
class Unit;
struct SpellModifier;

namespace Page4Talents
{
    namespace Page4SpellIds
    {
        // ---- Verified Vanilla Spell IDs ----
        inline constexpr uint32 DK_FROST_FEVER  = 55095;
        inline constexpr uint32 DK_BLOOD_PLAGUE = 55078;

        // ---- 1. Warrior · Gladiator (83301..83310 passive, 83321..83327 active/stance/proc) ----
        inline constexpr std::array<uint32, 10> WARRIOR_PASSIVE_AURA_IDS = {
            83301, 83302, 83303, 83304, 83305, 83306, 83307, 83308, 83309, 83310
        };
        inline constexpr uint32 WARRIOR_GLADIATOR_STANCE   = 83321;
        inline constexpr uint32 WARRIOR_SHIELD_CHARGE      = 83322;
        inline constexpr uint32 WARRIOR_SHIELDBREAKER_SLAM = 83323;
        inline constexpr uint32 WARRIOR_SPARTAN_BATTLE_CRY = 83324;
        inline constexpr uint32 WARRIOR_GLADIATOR_BANNER   = 83325;
        inline constexpr uint32 WARRIOR_GLADIATOR_ONSLAUGHT= 83326;
        inline constexpr uint32 WARRIOR_SHATTERED_GUARD    = 83327;

        // ---- 2. Paladin · Inquisition (83401..83410 passive, 83421..83428 active/proc) ----
        inline constexpr std::array<uint32, 10> PALADIN_PASSIVE_AURA_IDS = {
            83401, 83402, 83403, 83404, 83405, 83406, 83407, 83408, 83409, 83410
        };
        inline constexpr uint32 PALADIN_HOLY_VERDICT_BOLT   = 83421;
        inline constexpr uint32 PALADIN_DAWNBREAKER_LANCE   = 83422;
        inline constexpr uint32 PALADIN_HEAVENS_BOMBARDMENT = 83423;
        inline constexpr uint32 PALADIN_INQUISITOR_FORM     = 83424;
        inline constexpr uint32 PALADIN_HOLY_BRAND          = 83425;
        inline constexpr uint32 PALADIN_RADIANT_OVERLOAD    = 83426;
        inline constexpr uint32 PALADIN_AEGIS_OF_LIGHT      = 83427;
        inline constexpr uint32 PALADIN_PRISMATIC_SHARD     = 83428;

        // ---- 3. Hunter · Beastmaster Ranger (83501..83510 passive, 83521..83527 active/stance/proc) ----
        inline constexpr std::array<uint32, 10> HUNTER_PASSIVE_AURA_IDS = {
            83501, 83502, 83503, 83504, 83505, 83506, 83507, 83508, 83509, 83510
        };
        inline constexpr uint32 HUNTER_BEASTMASTER_STANCE = 83521;
        inline constexpr uint32 HUNTER_FLANKING_STRIKE    = 83522;
        inline constexpr uint32 HUNTER_WILD_AXES_CLEAVE   = 83523;
        inline constexpr uint32 HUNTER_MOKNATHAL_ROAR     = 83524;
        inline constexpr uint32 HUNTER_WILD_STAMPEDE      = 83525;
        inline constexpr uint32 HUNTER_BEAST_SYNERGY      = 83526;
        inline constexpr uint32 HUNTER_WILD_WARD          = 83527;

        // ---- 4. Rogue · Blade-Dancer Tank (83601..83610 passive, 83621..83627 active/stance/proc) ----
        inline constexpr std::array<uint32, 10> ROGUE_PASSIVE_AURA_IDS = {
            83601, 83602, 83603, 83604, 83605, 83606, 83607, 83608, 83609, 83610
        };
        inline constexpr uint32 ROGUE_BLADEDANCER_STANCE = 83621;
        inline constexpr uint32 ROGUE_SHADOWSTEP_PROVOKE = 83622;
        inline constexpr uint32 ROGUE_BLADE_CURTAIN_WARD = 83623;
        inline constexpr uint32 ROGUE_PHANTOM_MIRAGE     = 83624;
        inline constexpr uint32 ROGUE_CRIMSON_DOMAIN     = 83625;
        inline constexpr uint32 ROGUE_RAZOR_TEMPEST      = 83626;
        inline constexpr uint32 ROGUE_SHADOW_STAGGER     = 83627;

        // ---- 5. Priest · Seraphim (83701..83710 passive, 83721..83727 active/stance/proc) ----
        inline constexpr std::array<uint32, 10> PRIEST_PASSIVE_AURA_IDS = {
            83701, 83702, 83703, 83704, 83705, 83706, 83707, 83708, 83709, 83710
        };
        inline constexpr uint32 PRIEST_SERAPHIM_RADIANCE = 83721;
        inline constexpr uint32 PRIEST_SERAPHIC_SPEAR    = 83722;
        inline constexpr uint32 PRIEST_CHASTISE_NOVA     = 83723;
        inline constexpr uint32 PRIEST_SIX_WINGED_FORM   = 83724;
        inline constexpr uint32 PRIEST_PILLAR_OF_FLAME   = 83725;
        inline constexpr uint32 PRIEST_SACRED_FLAME_SEAR = 83726;
        inline constexpr uint32 PRIEST_FEATHERLIGHT_WARD = 83727;

        // ---- 6. Death Knight · Necromancer (83001..83010 passive, 83021..83028 active/proc) ----
        inline constexpr std::array<uint32, 10> DK_PASSIVE_AURA_IDS = {
            83001, 83002, 83003, 83004, 83005, 83006, 83007, 83008, 83009, 83010
        };
        inline constexpr uint32 DK_BONE_BOLT                = 83021;
        inline constexpr uint32 DK_SHATTER_SPLINTER         = 83022;
        inline constexpr uint32 DK_LICH_BONE_SHIELD         = 83023;
        inline constexpr uint32 DK_FROSTBONE_LORD           = 83024;
        inline constexpr uint32 DK_LICH_FORM                = 83025;
        inline constexpr uint32 DK_SOUL_EXHAUSTION          = 83026;
        inline constexpr uint32 DK_BRITTLE_BONE             = 83027;
        inline constexpr uint32 DK_NECRO_FRENZY             = 83028;
        inline constexpr uint32 DK_SUMMON_83901_SHADOW_BOLT = 83911;

        // ---- 7. Shaman · Earthwarden (83201..83210 passive, 83221..83228 active/proc) ----
        inline constexpr std::array<uint32, 10> SHAMAN_PASSIVE_AURA_IDS = {
            83201, 83202, 83203, 83204, 83205, 83206, 83207, 83208, 83209, 83210
        };
        inline constexpr uint32 SHAMAN_EARTHWARDEN_STANCE        = 83221;
        inline constexpr uint32 SHAMAN_EARTH_HOWL_TAUNT          = 83222;
        inline constexpr uint32 SHAMAN_SHIELD_PULSE              = 83223;
        inline constexpr uint32 SHAMAN_EARTH_SHATTER             = 83224;
        inline constexpr uint32 SHAMAN_SELF_EARTH_SHIELD         = 83225;
        inline constexpr uint32 SHAMAN_STONECLAW_BULWARK         = 83226;
        inline constexpr uint32 SHAMAN_TITAN_ROCK                = 83227;
        inline constexpr uint32 SHAMAN_SPIRIT_EARTH_ELEM         = 83228;
        inline constexpr uint32 SHAMAN_SUMMON_83902_MICRO_SHIELD = 83912;

        // ---- 8. Mage · Timeweaver (83101..83110 passive, 83121..83130 active/proc) ----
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

        // ---- 9. Warlock · Dark Apotheosis (83801..83810 passive, 83821..83827 active/stance/proc) ----
        inline constexpr std::array<uint32, 10> WARLOCK_PASSIVE_AURA_IDS = {
            83801, 83802, 83803, 83804, 83805, 83806, 83807, 83808, 83809, 83810
        };
        inline constexpr uint32 WARLOCK_DARK_APOTHEOSIS    = 83821;
        inline constexpr uint32 WARLOCK_DEMONIC_PROVOKE    = 83822;
        inline constexpr uint32 WARLOCK_DEMONIC_SLASH      = 83823;
        inline constexpr uint32 WARLOCK_FEL_SOUL_WARD      = 83824;
        inline constexpr uint32 WARLOCK_ABYSSAL_BULWARK    = 83825;
        inline constexpr uint32 WARLOCK_VOIDLORD_PACT      = 83826;
        inline constexpr uint32 WARLOCK_DEMONSCALE_BARRIER = 83827;

        // ---- 11. Druid · Grovekeeper (84101..84110 passive, 84121..84126 + 83913 active/summon/proc) ----
        // Note: 840xx is intentionally left empty (matching unused WotLK classId=10), while 839xx is
        // reserved exclusively for Page 4 summon creature entries (83901..83903) and summon sub-spells (83911..83913).
        inline constexpr std::array<uint32, 10> DRUID_PASSIVE_AURA_IDS = {
            84101, 84102, 84103, 84104, 84105, 84106, 84107, 84108, 84109, 84110
        };
        inline constexpr uint32 DRUID_CALL_ANCIENT_GROVE         = 84121;
        inline constexpr uint32 DRUID_EXPLOSIVE_BRAMBLES         = 84122;
        inline constexpr uint32 DRUID_AVATAR_NORDRASSIL          = 84123;
        inline constexpr uint32 DRUID_IRONBARK_SANCTUARY         = 84124;
        inline constexpr uint32 DRUID_SPORE_DETONATION           = 84125;
        inline constexpr uint32 DRUID_VERDANT_SAP                = 84126;
        inline constexpr uint32 DRUID_SUMMON_83903_BRAMBLE_THORN = 83913;
    }

    // Compile-time single-source-of-truth check: all 100 PAGE4_NODES::effectSpellId
    // entries must match Page4SpellIds::*_PASSIVE_AURA_IDS verbatim (0 drift).
    constexpr bool VerifyNodePassiveAuraParity()
    {
        if (PAGE4_NODES.size() != 100)
            return false;

        for (std::size_t i = 0; i < PAGE4_NODES.size(); ++i)
        {
            Page4NodeDef const& node = PAGE4_NODES[i];
            if (node.slotIndex == 0 || node.slotIndex > 10 || node.effectSpellId == 0)
                return false;

            std::size_t const idx = static_cast<std::size_t>(node.slotIndex - 1);
            uint32 expected = 0;
            switch (node.classId)
            {
                case CLASS_WARRIOR:      expected = Page4SpellIds::WARRIOR_PASSIVE_AURA_IDS[idx]; break;
                case CLASS_PALADIN:      expected = Page4SpellIds::PALADIN_PASSIVE_AURA_IDS[idx]; break;
                case CLASS_HUNTER:       expected = Page4SpellIds::HUNTER_PASSIVE_AURA_IDS[idx];  break;
                case CLASS_ROGUE:        expected = Page4SpellIds::ROGUE_PASSIVE_AURA_IDS[idx];   break;
                case CLASS_PRIEST:       expected = Page4SpellIds::PRIEST_PASSIVE_AURA_IDS[idx];  break;
                case CLASS_DEATH_KNIGHT: expected = Page4SpellIds::DK_PASSIVE_AURA_IDS[idx];      break;
                case CLASS_SHAMAN:       expected = Page4SpellIds::SHAMAN_PASSIVE_AURA_IDS[idx];  break;
                case CLASS_MAGE:         expected = Page4SpellIds::MAGE_PASSIVE_AURA_IDS[idx];    break;
                case CLASS_WARLOCK:      expected = Page4SpellIds::WARLOCK_PASSIVE_AURA_IDS[idx]; break;
                case CLASS_DRUID:        expected = Page4SpellIds::DRUID_PASSIVE_AURA_IDS[idx];   break;
                default:                 return false;
            }

            if (node.effectSpellId != expected)
                return false;
        }
        return true;
    }
    static_assert(VerifyNodePassiveAuraParity(),
        "PAGE4_NODES::effectSpellId must match Page4SpellIds::*_PASSIVE_AURA_IDS verbatim for all 100 nodes");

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
        std::unordered_map<uint64, uint32> mageWoundRewindTargetIcdMs;
        std::unordered_set<uint64> mageRewindFieldActiveAllies;
        std::unordered_map<uint64, uint32> mageRewindFieldRecordedDmg;
        uint32 mageEvocationLastTickMs = 0;
        int32 mageDispelHasteRating = 0;
        uint32 mageDispelHasteStartMs = 0;
        Spell const* mageChronoPurifySpell = nullptr;
        uint32 mageChronoPurifyPreCurseCount = 0;

        // DK · Necromancer runtime state
        RollingWindowCapTracker dkRpCapTracker{ RollingWindowCapTracker::DEFAULT_WINDOW_MS };
        std::unordered_map<uint64, uint32> dkPlagueTargetIcdMs;
        uint32 dkBoneBoltCastCount = 0;
        bool dkSoulInfusionReady = false;
        uint32 dkSoulInfusionLastMs = 0;
        int32 dkAppliedSpellCritRating = 0;
        int32 dkAppliedSpellHasteRating = 0;
        int32 dkLichFormHasteRating = 0;
        SpellModifier* dkLichFormCastMod = nullptr;
        SpellModifier* dkLichFormRpCostMod = nullptr;
        SpellModifier* dkSoulInfusionCostMod = nullptr;
        ObjectGuid dkGhoulFrenzyPetGuid;
        float dkGhoulFrenzyPct = 0.0f;
        uint32 dkGhoulFrenzyStartMs = 0;
        uint32 dkGhoulLungeLastMs = 0;
        int32 dk85054PendingMicroShield = 0;
        bool dk85054MicroShieldActive = false;
        std::vector<ObjectGuid> dkFrostboneSummons;

        // Shaman · Earthwarden runtime state
        bool shamanStanceActive = false;
        bool shamanEarthTotemActive = false;
        float shamanAppliedMailArmorFlat = 0.0f;
        float shamanAppliedBlockValueFlat = 0.0f;
        float shamanAppliedMaelstromArmorFlat = 0.0f;
        uint32 shamanMaelstromArmorStartMs = 0;
        float shamanAppliedBlockArmorFlat = 0.0f;
        uint8 shamanBlockArmorStacks = 0;
        uint32 shamanBlockBuffStartMs = 0;
        uint32 shamanEarthShatterManaLastMs = 0;
        uint32 shamanTremorSilenceLastMs = 0;
        Spell const* shamanMaelstromPendingSpell = nullptr;
        uint32 shamanMaelstrom5StackPendingMs = 0;
        uint32 shamanSelfEarthShieldLastMs = 0;
        uint32 shamanMaelstromHitLastMs = 0;
        uint32 shamanTitanSpikeLastMs = 0;
        RollingWindowCapTracker shamanManaCapTracker{ RollingWindowCapTracker::DEFAULT_WINDOW_MS };
        RollingWindowCapTracker shamanSelfHealCapTracker{ RollingWindowCapTracker::DEFAULT_WINDOW_MS };
        std::vector<ObjectGuid> shamanEarthElemSummons;

        // Warrior · Gladiator runtime state
        bool warriorStanceActive = false;
        uint32 warriorComboResetLastMs = 0;
        bool warriorR3NextShieldSlamEmpowered = false;
        uint32 warriorBloodsandLastMs = 0;

        // Paladin · Inquisition runtime state
        uint32 paladinAegisLastMs = 0;

        // Hunter · Beastmaster Ranger runtime state
        bool hunterStanceActive = false;
        uint32 hunterManaLastMs = 0;
        uint32 hunterPackEchoLastMs = 0;

        // Rogue · Blade-Dancer Tank runtime state
        bool rogueStanceActive = false;
        float rogueAppliedLeatherArmorFlat = 0.0f;
        uint32 rogueRiposteLastMs = 0;
        uint32 rogueBloodDanceLastMs = 0;
        uint32 rogueThroatSealStartMs = 0;
        RollingWindowCapTracker rogueSelfHealCapTracker{ RollingWindowCapTracker::DEFAULT_WINDOW_MS };

        // Priest · Seraphim runtime state
        uint32 priestCanticleLastMs = 0;
        uint32 priestFeatherLastMs = 0;
        bool priestSurgeReady = false;
        uint8 priestSanctityStacks = 0;
        uint32 priestSanctityLastMs = 0;
        uint32 priestSanctityEmpowerUntilMs = 0;

        // Warlock · Dark Apotheosis Tank runtime state
        bool warlockStanceActive = false;
        float warlockAppliedClothArmorFlat = 0.0f;
        uint32 warlockFelbloodLastMs = 0;
        uint32 warlockFelbloodDrStartMs = 0;
        uint32 warlockNetherfireEmpowerStartMs = 0;
        uint32 warlockSoulLeechLastMs = 0;
        uint32 warlockSlashCastCount = 0;
        RollingWindowCapTracker warlockManaCapTracker{ RollingWindowCapTracker::DEFAULT_WINDOW_MS };
        RollingWindowCapTracker warlockSelfHealCapTracker{ RollingWindowCapTracker::DEFAULT_WINDOW_MS };

        // Druid · Grovekeeper runtime state
        uint32 druidSporeLastMs = 0;
        uint32 druidVerdantSapLastMs = 0;
        uint32 druidSymbiosisManaLastMs = 0;
        uint32 druidIronbarkReflectLastMs = 0;
        uint32 druidBrambleReflectLastMs = 0;
        uint32 druidFreeBramblesLastMs = 0;
        uint8 druidWrathCount = 0;
        uint8 druidSporeProcCount = 0;
        bool druidFreeBramblesReady = false;
        SpellModifier* druidFreeBramblesCostMod = nullptr;
        std::unordered_map<uint64, uint8> druidTreantVulnStacks;
        uint32 druidTreantFrenzyStartMs = 0;
        uint32 druidTreantFrenzyDurationMs = 0;
        std::vector<ObjectGuid> druidAncientTreantSummons;
        std::unordered_set<uint64> druidSaplingSummonGuids;
    };

    class Page4EffectStateMgr
    {
    public:
        static Page4EffectStateMgr* instance();

        [[nodiscard]] static bool IsRegisteredSpell(uint32 spellId);
        [[nodiscard]] static bool CheckEffectGuard(Player* player, Classes expectedClass, uint16 nodeId, uint8& outRank);

        void MountActiveSpecEffects(Player* player);
        void RemoveSpecEffects(Player* player, uint8 spec);
        void OnNodeLearned(Player* player, Page4NodeDef const& node, uint8 newRank);

        void CleanupPlayerRuntimeState(Player* player, Page4CleanupReason reason);

        void OnPlayerEquip(Player* player, Item* item);
        void OnPlayerUnequip(Player* player, Item* item);

        void RefreshClassStance(Player* player);
        void RefreshShamanEarthwardenStance(Player* player);
        void ClearShamanEarthwardenStance(Player* player);
        void RefreshWarriorGladiatorStance(Player* player);
        void ClearWarriorGladiatorStance(Player* player);
        void RefreshHunterBeastmasterStance(Player* player);
        void ClearHunterBeastmasterStance(Player* player);
        void RefreshRogueBladeDancerStance(Player* player);
        void ClearRogueBladeDancerStance(Player* player);
        void RefreshPriestSeraphimStance(Player* player);
        void ClearPriestSeraphimStance(Player* player);
        void RefreshWarlockApotheosisStance(Player* player);
        void ClearWarlockApotheosisStance(Player* player);

        [[nodiscard]] bool IsShamanStanceActive(uint32 guidLow) const;
        [[nodiscard]] bool IsWarriorStanceActive(uint32 guidLow) const;
        [[nodiscard]] bool IsHunterStanceActive(uint32 guidLow) const;
        [[nodiscard]] bool IsRogueStanceActive(uint32 guidLow) const;
        [[nodiscard]] bool IsWarlockStanceActive(uint32 guidLow) const;

        void SetStancePollIntervalMs(uint32 intervalMs);
        [[nodiscard]] uint32 GetStancePollIntervalMs() const { return _stancePollIntervalMs; }
        void SetStancePollMaxPerTick(uint32 maxPerTick);
        [[nodiscard]] uint32 GetStancePollMaxPerTick() const { return _stancePollMaxPerTick; }
        void OnWorldUpdate(uint32 diff);
        [[nodiscard]] std::size_t GetActiveShamanStanceCount() const { return _activeShamanStanceGuids.size(); }

        void OnPlayerSpellCast(Player* player, Spell* spell);
        void OnPlayerResurrect(Player* player, float restorePercent = 0.0f);
        void OnPlayerLevelChanged(Player* player);
        void OnPlayerAfterUpdateMaxHealth(Player* player, float& value);

        // Batch-1 & Wave-2 stat & mechanic synchronization helpers
        void SyncDkSoulInfusionStats(Player* player);
        void ClearDkSoulInfusionStats(Player* player);
        void SetDkLichFormCastMod(Player* player, bool apply);
        void SetDkSoulInfusionCostMod(Player* player, uint8 rank, bool apply);
        void SyncDkGhoulFrenzy(Player* dk, Unit* pet, uint8 rank);
        void ClearDkGhoulFrenzy(Player* dk);
        void ApplyDk85054MicroShield(Player* dk);
        bool ConsumeDk85054PendingMicroShield(uint32 guidLow, int32& outAmount);
        bool ConsumeDk85054MicroShieldActive(uint32 guidLow);
        void SyncShamanTankStatMods(Player* player);
        void ClearShamanTankStatMods(Player* player);
        void SyncShamanMaelstromArmor(Player* player, bool apply, uint8 rank = 5);
        void OnShamanShieldBlockBuff(Player* player, uint8 rank);
        void ClearShamanShieldBlockBuff(Player* player);
        void SyncRogueTankStatMods(Player* player);
        void ClearRogueTankStatMods(Player* player);
        void SyncWarlockTankStatMods(Player* player);
        void ClearWarlockTankStatMods(Player* player);
        void SyncMageDispelHaste(Player* player, bool apply);
        void SetDruidFreeBramblesCostMod(Player* druid, bool apply);
        void OnDruidTreantThornHit(Player* druid, Unit* victim);
        [[nodiscard]] double GetDruidTreantVulnBonus(uint32 druidGuidLow, ObjectGuid targetGuid) const;
        void MarkShamanMaelstromWavePending(uint32 guidLow, Spell const* spell);
        bool ConsumeShamanMaelstromWavePending(uint32 guidLow, Spell const* spell);
        void RegisterMageEvocationChannel(Player* mage);
        void BeginMageRewindField(uint32 mageGuidLow);
        void RefreshMageRewindFieldAllies(uint32 mageGuidLow, std::vector<Player*> const& allies);
        std::unordered_map<uint64, uint32> FinishMageRewindField(uint32 mageGuidLow);
        void RecordPlayerIncomingDamage(Player* victim, uint32 damage, uint32 nowMs);
        [[nodiscard]] uint32 GetPlayerRecentIncomingDamage(uint32 guidLow, uint32 windowMs, uint32 nowMs);
        void RecordMageRewindFieldDamage(Player* victim, uint32 damage);
        [[nodiscard]] static bool HasActiveEarthTotem(Player const* shaman);
        [[nodiscard]] bool IsDruidTreantFrenzyActive(uint32 guidLow) const;
        void TriggerDruidTreantFrenzy(Player* druid, uint32 durationMs);
        void MarkDruidSaplingSummon(Player* druid, ObjectGuid summonGuid);
        [[nodiscard]] bool IsDruidSaplingSummon(uint32 druidGuidLow, ObjectGuid summonGuid) const;

        void RegisterMageBeacon(Player* mage, ObjectGuid targetGuid);
        void UnregisterMageBeacon(uint32 mageGuidLow, ObjectGuid targetGuid);
        [[nodiscard]] std::vector<Player*> GetLiveMageBeacons(Player* mage);
        void ClearMageBeacons(Player* mage);

        void RegisterFrostboneSummon(Player* dk, ObjectGuid summonGuid);
        void RegisterEarthElemSummon(Player* shaman, ObjectGuid summonGuid);
        void RegisterAncientTreantSummon(Player* druid, ObjectGuid summonGuid);
        Creature* FindActiveSpiritEarthElem(Player* shaman);
        [[nodiscard]] std::size_t CountLiveAncientTreants(Player* druid);
        void TrimAncientTreantsToCap(Player* druid, std::size_t keepCount);
        void DespawnTrackedSummons(Player* owner, std::vector<ObjectGuid>& guids);

        Page4PlayerRuntimeState& GetOrCreateState(uint32 guidLow);
        [[nodiscard]] Page4PlayerRuntimeState const* FindState(uint32 guidLow) const;

        [[nodiscard]] static ShamanBossCritIsolationInput BuildCritIsolationInput(
            Unit const* attacker, Unit const* victim, Page4CritAttackKind attackKind);

    private:
        Page4EffectStateMgr() = default;

        static uint32 PassiveAuraIdForNode(Page4NodeDef const& node);
        [[nodiscard]] static bool HasValidShamanTankWeapons(Player const* player);
        [[nodiscard]] static bool HasValidWarriorGladiatorWeapons(Player const* player);
        [[nodiscard]] static bool HasValidDualWieldMeleeWeapons(Player const* player);

        mutable std::recursive_mutex _stateMutex;
        std::map<uint32, Page4PlayerRuntimeState> _states;
        std::set<uint32> _activeShamanStanceGuids;
        std::unordered_set<uint32> _pendingRockbiterRecheckGuids;
        std::unordered_set<uint32> _activeEvocationMageGuids;
        std::unordered_set<uint32> _activeMaelstromArmorGuids;
        std::unordered_set<uint32> _activeShamanBlockBuffGuids;
        std::unordered_set<uint32> _activeMageDispelHasteGuids;
        std::unordered_set<uint32> _activeDkGhoulFrenzyGuids;
        std::unordered_set<uint32> _activeRewindFieldMageGuids;
        std::unordered_map<uint32, std::deque<std::pair<uint32, uint32>>> _recentDamageHistory;
        uint32 _stancePollIntervalMs = PAGE4_DEFAULT_SHAMAN_STANCE_POLL_INTERVAL_MS;
        uint32 _stancePollAccumMs = 0;
        uint32 _stancePollMaxPerTick = PAGE4_DEFAULT_SHAMAN_STANCE_POLL_MAX_PER_TICK;
        uint32 _stancePollCursorGuid = 0;
    };
}

#define sPage4EffectState Page4Talents::Page4EffectStateMgr::instance()

void AddSC_mod_page4_talent_effects();

#endif // PAGE4_TALENT_EFFECTS_H
