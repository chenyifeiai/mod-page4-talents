/*
 * Soulcore Page 4 Talents — All-10-Class Authoritative Effect & Stance Engine
 */

#include "Page4TalentEffects.h"
#include "Page4GlyphEffects.h"
#include "Page4TalentSummons.h"

#include "Cell.h"
#include "CellImpl.h"
#include "Creature.h"
#include "DBCStores.h"
#include "GridNotifiers.h"
#include "GridNotifiersImpl.h"
#include "Item.h"
#include "ItemTemplate.h"
#include "Log.h"
#include "Map.h"
#include "MotionMaster.h"
#include "ObjectAccessor.h"
#include "Opcodes.h"
#include "Page4TalentLedger.h"
#include "Page4TalentWhitelists.h"
#include "Pet.h"
#include "Player.h"
#include "Random.h"
#include "ScriptMgr.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellDefines.h"
#include "SpellHistory.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SpellScript.h"
#include "SpellScriptLoader.h"
#include "TemporarySummon.h"
#include "Timer.h"
#include "Unit.h"
#include "UnitAI.h"
#include "WorldPacket.h"

#include <algorithm>
#include <cmath>
#include <list>

namespace Page4Talents
{
    namespace
    {
        template <typename T, std::size_t N>
        constexpr T LookupByRank(std::array<T, N> const& arr, uint8 rank)
        {
            static_assert(N > 0, "LookupByRank requires non-empty array");
            std::size_t const idx = (rank == 0) ? 0u : (std::min<std::size_t>(rank, N) - 1u);
            return arr[idx];
        }

        bool IsPvpCombatContext(Unit const* a, Unit const* b)
        {
            if (a && a->FindMap() && a->FindMap()->IsBattlegroundOrArena())
                return true;
            if (b && b->FindMap() && b->FindMap()->IsBattlegroundOrArena())
                return true;
            if (a && b && (a->IsControlledByPlayer() && b->IsControlledByPlayer()))
                return true;
            return (a && a->IsPvP()) && (b && b->IsPvP());
        }

        double GetPaladinEffectiveHolySpellPower(Player* paladin)
        {
            if (!paladin)
                return 0.0;
            double sp = static_cast<double>(std::max(0, paladin->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_HOLY)));
            uint8 r201 = 0;
            if (Page4EffectStateMgr::CheckEffectGuard(paladin, CLASS_PALADIN, 201, r201))
                sp += std::max(0.0f, paladin->GetStat(STAT_STRENGTH)) * PaladinInquisition::STR_TO_SP_RATIO;
            return sp;
        }

        double GetPriestEffectiveHolySpellPower(Player* priest)
        {
            if (!priest)
                return 0.0;
            double sp = static_cast<double>(std::max(0, priest->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_HOLY)));
            uint8 r501 = 0;
            if (Page4EffectStateMgr::CheckEffectGuard(priest, CLASS_PRIEST, 501, r501))
                sp += std::max(0.0f, priest->GetStat(STAT_SPIRIT)) * PriestSeraphim::SPIRIT_TO_SP_RATIO;
            return sp;
        }

        double GetDkEffectiveNecroSpellPower(Player* dk)
        {
            if (!dk)
                return 0.0;
            double sp = static_cast<double>(std::max(0, dk->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_SHADOW)));
            uint8 r601 = 0;
            if (Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 601, r601))
                sp += std::max(0.0f, dk->GetStat(STAT_STRENGTH)) * GetRuntimeCoefficients().dkStrToSpRatio;
            return sp;
        }

        float ComputeShamanMailArmorBonus(Player const* shaman)
        {
            if (!shaman)
                return 0.0f;
            float mailArmor = 0.0f;
            for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
            {
                if (Item const* item = shaman->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
                {
                    if (ItemTemplate const* proto = item->GetTemplate())
                    {
                        if (proto->Class == ITEM_CLASS_ARMOR && proto->SubClass == ITEM_SUBCLASS_ARMOR_MAIL)
                            mailArmor += static_cast<float>(proto->Armor);
                    }
                }
            }
            return mailArmor * static_cast<float>(ShamanEarthwarden::MAIL_ARMOR_BONUS);
        }

        float ComputeShamanShieldBlockBonus(Player const* shaman)
        {
            if (!shaman)
                return 0.0f;
            Item const* offHand = shaman->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
            if (!offHand)
                return 0.0f;
            ItemTemplate const* proto = offHand->GetTemplate();
            if (!proto || proto->Class != ITEM_CLASS_ARMOR || proto->SubClass != ITEM_SUBCLASS_ARMOR_SHIELD)
                return 0.0f;
            return static_cast<float>(proto->Block) * static_cast<float>(ShamanEarthwarden::SHIELD_BLOCK_VALUE_BONUS);
        }

        float ComputeRogueLeatherArmorBonus(Player const* rogue)
        {
            if (!rogue)
                return 0.0f;
            float leatherArmor = 0.0f;
            for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
            {
                if (Item const* item = rogue->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
                {
                    if (ItemTemplate const* proto = item->GetTemplate())
                    {
                        if (proto->Class == ITEM_CLASS_ARMOR && proto->SubClass == ITEM_SUBCLASS_ARMOR_LEATHER)
                            leatherArmor += static_cast<float>(proto->Armor);
                    }
                }
            }
            return leatherArmor * static_cast<float>(RogueBladeDancer::LEATHER_ARMOR_BONUS);
        }

        float ComputeWarlockClothArmorBonus(Player const* warlock)
        {
            if (!warlock)
                return 0.0f;
            float clothArmor = 0.0f;
            for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
            {
                if (Item const* item = warlock->GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
                {
                    if (ItemTemplate const* proto = item->GetTemplate())
                    {
                        if (proto->Class == ITEM_CLASS_ARMOR && proto->SubClass == ITEM_SUBCLASS_ARMOR_CLOTH)
                            clothArmor += static_cast<float>(proto->Armor);
                    }
                }
            }
            return clothArmor * static_cast<float>(WarlockApotheosis::CLOTH_ARMOR_BONUS);
        }

        bool IsShamanEarthTotemSpell(SpellInfo const* spellInfo)
        {
            if (!spellInfo)
                return false;
            SpellInfo const* first = spellInfo->GetFirstRankSpell();
            uint32 const baseId = first ? first->Id : spellInfo->Id;
            return baseId == 8071u  // Stoneskin Totem
                || baseId == 8075u  // Strength of Earth Totem
                || baseId == 5730u  // Stoneclaw Totem
                || baseId == 2484u  // Earthbind Totem
                || baseId == 8143u  // Tremor Totem
                || baseId == 2062u; // Earth Elemental Totem
        }

        std::vector<Player*> CollectGroupAlliesInRange(Player* caster, WorldObject* center, float radius, std::size_t maxTargets)
        {
            std::vector<Player*> eligible;
            if (!caster || !center || radius <= 0.0f || maxTargets == 0)
                return eligible;

            std::list<Unit*> candidates;
            Acore::AnyFriendlyUnitInObjectRangeCheck check(center, caster, radius, true);
            Acore::UnitListSearcher<Acore::AnyFriendlyUnitInObjectRangeCheck> searcher(center, candidates, check);
            Cell::VisitObjects(center, searcher, radius);

            eligible.reserve(candidates.size());
            for (Unit* u : candidates)
            {
                Player* ally = u ? u->ToPlayer() : nullptr;
                if (!ally || !ally->IsAlive())
                    continue;
                bool const sameGroup = (ally == caster) || (caster->GetGroup() && ally->IsInRaidWith(caster));
                if (sameGroup)
                    eligible.push_back(ally);
            }

            std::sort(eligible.begin(), eligible.end(), [](Player const* a, Player const* b)
            {
                float const pctA = a->GetHealthPct();
                float const pctB = b->GetHealthPct();
                if (pctA != pctB)
                    return pctA < pctB;
                return a->GetGUID() < b->GetGUID();
            });

            if (eligible.size() > maxTargets)
                eligible.resize(maxTargets);
            return eligible;
        }

        bool IsBossCreatureUnit(Unit const* u)
        {
            if (!u)
                return true;
            if (Creature const* c = u->ToCreature())
                return c->isWorldBoss() || c->IsDungeonBoss();
            return false;
        }

        // AzerothCore Unit::HealBySpell (Unit.cpp:8275) passes (healer, target), whereas
        // AuraEffect::HandlePeriodicHealAurasTick (SpellAuraEffects.cpp:6696) passes (target, caster).
        // Resolve the authoritative (target, healer) pair without modifying core hooks.
        void ResolveHealHookParticipants(Unit* arg1, Unit* arg2, SpellInfo const* spellInfo, Unit*& outTarget, Unit*& outHealer)
        {
            if (!arg1 || !arg2 || arg1 == arg2)
            {
                outTarget = arg1;
                outHealer = arg2;
                return;
            }
            bool isPeriodicTick = false;
            if (spellInfo && spellInfo->HasAura(SPELL_AURA_PERIODIC_HEAL))
            {
                bool const hasDirectHeal = spellInfo->HasEffect(SPELL_EFFECT_HEAL)
                    || spellInfo->HasEffect(SPELL_EFFECT_HEAL_MAX_HEALTH)
                    || spellInfo->HasEffect(SPELL_EFFECT_HEAL_PCT);
                if (!hasDirectHeal)
                    isPeriodicTick = true;
                else if (arg1->HasAura(spellInfo->Id, arg2->GetGUID()) && !arg2->HasAura(spellInfo->Id, arg1->GetGUID()))
                    isPeriodicTick = true;
            }
            if (isPeriodicTick)
            {
                outTarget = arg1;
                outHealer = arg2;
            }
            else
            {
                outHealer = arg1;
                outTarget = arg2;
            }
        }

        void ApplyPreLogOutgoingTankCap(Unit* attacker, Unit* victim, uint32& damage)
        {
            if (damage == 0 || !attacker || !victim)
                return;
            Player* atkPlayer = attacker->ToPlayer();
            if (!atkPlayer && attacker->GetOwner() && attacker->GetOwner()->IsPlayer())
            {
                Player* owner = attacker->GetOwner()->ToPlayer();
                if (owner && owner->IsInWorld() && owner->FindMap() == victim->FindMap())
                    atkPlayer = owner;
            }
            if (!atkPlayer)
                return;

            uint32 const atkGuid = atkPlayer->GetGUID().GetCounter();
            if (atkPlayer->getClass() == CLASS_SHAMAN && sPage4EffectState->IsShamanStanceActive(atkGuid))
                damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * ShamanEarthwarden::TANK_DPS_RATIO_CAP));
            else if (atkPlayer->getClass() == CLASS_ROGUE && sPage4EffectState->IsRogueStanceActive(atkGuid))
                damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * RogueBladeDancer::TANK_DPS_KEEP_MULT));
            else if (atkPlayer->getClass() == CLASS_WARLOCK && sPage4EffectState->IsWarlockStanceActive(atkGuid))
                damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * WarlockApotheosis::TANK_DPS_KEEP_MULT));
        }

        void ApplyPreLogIncomingMitigation(Unit* victim, uint32& damage, SpellSchoolMask schoolMask)
        {
            if (damage == 0 || !victim)
                return;

            uint32 const nowMs = getMSTime();

            // SpecStyle Wave-2 resto_deep: 6s -12% DR aura (82422) on rescued low-HP target
            if (victim->HasAura(82422u))
                damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * 0.88));

            // Druid 84124 Ironbark Sanctuary on ANY friendly victim (Wave-2: 50% DR; Glyph 85094 cuts self DR to 25%)
            if (Aura const* ironbark = victim->GetAura(Page4SpellIds::DRUID_IRONBARK_SANCTUARY))
            {
                double ironDr = DruidGrovekeeper::IRONBARK_DR;
                Player* casterDruid = ObjectAccessor::GetPlayer(*victim, ironbark->GetCasterGUID());
                bool const sameMapCaster = casterDruid && casterDruid->IsInWorld() && casterDruid->FindMap() == victim->FindMap();
                if (sameMapCaster && victim == casterDruid && Page4Glyphs::IsGlyphActive(casterDruid, 85094u))
                    ironDr *= 0.50;
                damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * (1.0 - ironDr)));
            }

            Player* vicPlayer = victim->ToPlayer();
            if (!vicPlayer || damage == 0)
                return;

            uint32 const vicGuid = vicPlayer->GetGUID().GetCounter();

            switch (vicPlayer->getClass())
            {
                case CLASS_SHAMAN:
                {
                    bool const stanceActive = sPage4EffectState->IsShamanStanceActive(vicGuid);
                    Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
                    bool const hasTitan = vicPlayer->HasAura(Page4SpellIds::SHAMAN_TITAN_ROCK);
                    double const drCap = hasTitan ? coeffs.shamanNonArmorDrCap : ShamanEarthwarden::R_NON_ARMOR_NORMAL_CAP;
                    double nonArmorDr = 0.0;

                    // Node 702: physical DR while any Earth Totem is active
                    uint8 r702 = 0;
                    if (stanceActive && (schoolMask & SPELL_SCHOOL_MASK_NORMAL) != 0
                        && Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_SHAMAN, 702, r702)
                        && Page4EffectStateMgr::HasActiveEarthTotem(vicPlayer))
                    {
                        nonArmorDr = ComputeNonArmorDrCapped(
                            nonArmorDr, LookupByRank(ShamanEarthwarden::STONESKIN_PULSE_PHYS_DR, r702), drCap);
                    }

                    // Node 703 Wave-2 Rework: 4s post-block DR (2/4/6%)
                    uint8 r703 = 0;
                    if (stanceActive && Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_SHAMAN, 703, r703))
                    {
                        if (Page4PlayerRuntimeState const* st = sPage4EffectState->FindState(vicGuid))
                        {
                            if (st->shamanBlockBuffStartMs != 0
                                && getMSTimeDiff(st->shamanBlockBuffStartMs, nowMs) < ShamanEarthwarden::SHIELD_PULSE_BUFF_DUR_MS)
                            {
                                nonArmorDr = ComputeNonArmorDrCapped(
                                    nonArmorDr, LookupByRank(ShamanEarthwarden::SHIELD_PULSE_BLOCK_DR, r703), drCap);
                            }
                        }
                    }

                    // Node 705: Self Earth Shield DR (4/7/10%)
                    uint8 r705 = 0;
                    if (vicPlayer->HasAura(Page4SpellIds::SHAMAN_SELF_EARTH_SHIELD)
                        && Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_SHAMAN, 705, r705))
                    {
                        nonArmorDr = ComputeNonArmorDrCapped(
                            nonArmorDr, LookupByRank(ShamanEarthwarden::SELF_EARTH_SHIELD_DR, r705), drCap);
                    }

                    // Node 709: Titan Rock (-35% DR capped at 0.45)
                    if (hasTitan)
                        nonArmorDr = ComputeNonArmorDrCapped(nonArmorDr, ShamanEarthwarden::TITAN_ROCK_DR, drCap);

                    if (nonArmorDr > 0.0)
                        damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * (1.0 - nonArmorDr)));
                    break;
                }

                case CLASS_WARRIOR:
                {
                    if (sPage4EffectState->IsWarriorStanceActive(vicGuid))
                    {
                        double mult = 1.0 + WarriorGladiator::STANCE_DMG_TAKEN_PENALTY;
                        if (vicPlayer->HasAura(Page4SpellIds::WARRIOR_SPARTAN_BATTLE_CRY))
                            mult += WarriorGladiator::SPARTAN_CRY_DMG_TAKEN_PENALTY;
                        damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * mult));
                    }
                    break;
                }

                case CLASS_HUNTER:
                {
                    if (sPage4EffectState->IsHunterStanceActive(vicGuid))
                    {
                        uint8 r303 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_HUNTER, 303, r303)
                            && r303 <= HunterBeastmaster::RANGER_HIDE_DR.size())
                        {
                            damage = static_cast<uint32>(std::lround(
                                static_cast<double>(damage) * (1.0 - HunterBeastmaster::RANGER_HIDE_DR[r303 - 1])));
                        }
                    }
                    break;
                }

                case CLASS_ROGUE:
                {
                    if (!sPage4EffectState->IsRogueStanceActive(vicGuid))
                        break;

                    double dr = RogueBladeDancer::BASE_PHYS_DR;
                    uint8 r402 = 0;
                    if (Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_ROGUE, 402, r402))
                        dr = ComputeNonArmorDrCapped(dr, LookupByRank(RogueBladeDancer::SWORDHEART_EXTRA_DR, r402), 0.65);

                    if (vicPlayer->HasAura(Page4SpellIds::ROGUE_SHADOW_STAGGER))
                    {
                        uint8 r406 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_ROGUE, 406, r406))
                            dr = ComputeNonArmorDrCapped(dr, LookupByRank(RogueBladeDancer::FEINT_STAGGER_DR, r406), 0.65);
                    }

                    if ((schoolMask & ~SPELL_SCHOOL_MASK_NORMAL) != 0)
                    {
                        uint8 r408 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_ROGUE, 408, r408))
                        {
                            if (Page4PlayerRuntimeState const* st = sPage4EffectState->FindState(vicGuid))
                            {
                                if (st->rogueThroatSealStartMs != 0
                                    && getMSTimeDiff(st->rogueThroatSealStartMs, nowMs) < RogueBladeDancer::THROAT_SEAL_DURATION_MS)
                                {
                                    dr = ComputeNonArmorDrCapped(dr, LookupByRank(RogueBladeDancer::THROAT_SEAL_SPELL_DR, r408), 0.65);
                                }
                            }
                        }
                    }

                    if (vicPlayer->HasAura(Page4SpellIds::ROGUE_PHANTOM_MIRAGE))
                        dr = ComputeNonArmorDrCapped(dr, RogueBladeDancer::PHANTOM_MIRAGE_DR, 0.70);

                    damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * (1.0 - dr)));
                    break;
                }

                case CLASS_WARLOCK:
                {
                    if (!sPage4EffectState->IsWarlockStanceActive(vicGuid))
                        break;

                    double dr = WarlockApotheosis::BASE_PHYS_DR;
                    uint8 r902 = 0;
                    if (Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_WARLOCK, 902, r902))
                        dr = ComputeNonArmorDrCapped(dr, LookupByRank(WarlockApotheosis::CARAPACE_EXTRA_DR, r902), 0.65);

                    // Node 903 Wave-2 Rework: 3s +5% DR after taking a hit
                    uint8 r903 = 0;
                    if (Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_WARLOCK, 903, r903))
                    {
                        if (Page4PlayerRuntimeState const* st = sPage4EffectState->FindState(vicGuid))
                        {
                            if (st->warlockFelbloodDrStartMs != 0
                                && getMSTimeDiff(st->warlockFelbloodDrStartMs, nowMs) < WarlockApotheosis::FELBLOOD_DR_DUR_MS)
                            {
                                dr = ComputeNonArmorDrCapped(dr, WarlockApotheosis::FELBLOOD_DR_BONUS, 0.65);
                            }
                        }
                    }

                    uint8 r907 = 0;
                    if (vicPlayer->GetPet() && vicPlayer->GetPet()->IsAlive()
                        && Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_WARLOCK, 907, r907))
                    {
                        dr = ComputeNonArmorDrCapped(dr, LookupByRank(WarlockApotheosis::SYMBIOSIS_PET_DR, r907), 0.65);
                    }
                    if (vicPlayer->HasAura(Page4SpellIds::WARLOCK_ABYSSAL_BULWARK))
                        dr = ComputeNonArmorDrCapped(dr, WarlockApotheosis::ABYSSAL_BULWARK_DR, 0.72);
                    if (vicPlayer->HasAura(Page4SpellIds::WARLOCK_VOIDLORD_PACT))
                        dr = ComputeNonArmorDrCapped(dr, WarlockApotheosis::VOIDLORD_EXTRA_DR, 0.72);

                    damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * (1.0 - dr)));
                    break;
                }

                case CLASS_DRUID:
                {
                    uint8 r1103 = 0;
                    if (Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_DRUID, 1103, r1103))
                    {
                        bool hasBarkOrThorns = vicPlayer->HasAura(DRUID_BARKSKIN_SPELL_ID);
                        if (!hasBarkOrThorns)
                        {
                            for (uint32 thId : DRUID_THORNS_SPELL_IDS)
                            {
                                if (vicPlayer->HasAura(thId))
                                {
                                    hasBarkOrThorns = true;
                                    break;
                                }
                            }
                        }
                        if (hasBarkOrThorns)
                        {
                            damage = static_cast<uint32>(std::lround(
                                static_cast<double>(damage) * (1.0 - LookupByRank(DruidGrovekeeper::BRAMBLE_BARK_DR, r1103))));
                        }
                    }
                    break;
                }

                default:
                    break;
            }
        }

        // All 42 player-castable active spells granted as PLAYERSPELL_TEMPORARY across all 10 classes.
        // Never persisted to character_spell; character_page4_talent remains single source of truth;
        // removed cleanly on spec change and talent reset.
        constexpr std::array<uint32, 42> ALL_PAGE4_ACTIVE_SPELL_IDS = {
            // 1. Warrior (4)
            Page4SpellIds::WARRIOR_SHIELD_CHARGE,      // 101 -> 83322
            Page4SpellIds::WARRIOR_SHIELDBREAKER_SLAM, // 106 -> 83323
            Page4SpellIds::WARRIOR_SPARTAN_BATTLE_CRY, // 109 -> 83324
            Page4SpellIds::WARRIOR_GLADIATOR_BANNER,   // 110 -> 83325
            // 2. Paladin (4)
            Page4SpellIds::PALADIN_HOLY_VERDICT_BOLT,   // 201 -> 83421
            Page4SpellIds::PALADIN_DAWNBREAKER_LANCE,   // 206 -> 83422
            Page4SpellIds::PALADIN_HEAVENS_BOMBARDMENT, // 209 -> 83423
            Page4SpellIds::PALADIN_INQUISITOR_FORM,     // 210 -> 83424
            // 3. Hunter (4)
            Page4SpellIds::HUNTER_FLANKING_STRIKE,    // 301 -> 83522
            Page4SpellIds::HUNTER_WILD_AXES_CLEAVE,   // 306 -> 83523
            Page4SpellIds::HUNTER_MOKNATHAL_ROAR,     // 309 -> 83524
            Page4SpellIds::HUNTER_WILD_STAMPEDE,      // 310 -> 83525
            // 4. Rogue (4)
            Page4SpellIds::ROGUE_SHADOWSTEP_PROVOKE, // 401 -> 83622
            Page4SpellIds::ROGUE_BLADE_CURTAIN_WARD, // 405 -> 83623
            Page4SpellIds::ROGUE_PHANTOM_MIRAGE,     // 409 -> 83624
            Page4SpellIds::ROGUE_CRIMSON_DOMAIN,     // 410 -> 83625
            // 5. Priest (4)
            Page4SpellIds::PRIEST_SERAPHIC_SPEAR,    // 501 -> 83722
            Page4SpellIds::PRIEST_CHASTISE_NOVA,     // 506 -> 83723
            Page4SpellIds::PRIEST_SIX_WINGED_FORM,   // 509 -> 83724
            Page4SpellIds::PRIEST_PILLAR_OF_FLAME,   // 510 -> 83725
            // 6. Death Knight (4)
            Page4SpellIds::DK_BONE_BOLT,              // 601 -> 83021
            Page4SpellIds::DK_LICH_BONE_SHIELD,       // 606 -> 83023
            Page4SpellIds::DK_FROSTBONE_LORD,         // 609 -> 83024
            Page4SpellIds::DK_LICH_FORM,              // 610 -> 83025
            // 7. Shaman (4)
            Page4SpellIds::SHAMAN_EARTH_HOWL_TAUNT,   // 701 -> 83222
            Page4SpellIds::SHAMAN_SELF_EARTH_SHIELD,  // 705 -> 83225
            Page4SpellIds::SHAMAN_TITAN_ROCK,         // 709 -> 83227
            Page4SpellIds::SHAMAN_SPIRIT_EARTH_ELEM,  // 710 -> 83228
            // 8. Mage (5)
            Page4SpellIds::MAGE_TIME_BEACON,          // 801 -> 83121
            Page4SpellIds::MAGE_TIME_STITCH,          // 801 -> 83122
            Page4SpellIds::MAGE_CHRONO_PURIFY,        // 808 -> 83126
            Page4SpellIds::MAGE_REWIND_FIELD,         // 809 -> 83127
            Page4SpellIds::MAGE_ETERNAL_ANCHOR,       // 810 -> 83128
            // 9. Warlock (5)
            Page4SpellIds::WARLOCK_DEMONIC_PROVOKE,   // 901 -> 83822
            Page4SpellIds::WARLOCK_DEMONIC_SLASH,     // 901 -> 83823
            Page4SpellIds::WARLOCK_FEL_SOUL_WARD,     // 906 -> 83824
            Page4SpellIds::WARLOCK_ABYSSAL_BULWARK,   // 909 -> 83825
            Page4SpellIds::WARLOCK_VOIDLORD_PACT,     // 910 -> 83826
            // 11. Druid (4)
            Page4SpellIds::DRUID_CALL_ANCIENT_GROVE,  // 1101 -> 84121
            Page4SpellIds::DRUID_EXPLOSIVE_BRAMBLES,  // 1106 -> 84122
            Page4SpellIds::DRUID_AVATAR_NORDRASSIL,   // 1109 -> 84123
            Page4SpellIds::DRUID_IRONBARK_SANCTUARY   // 1110 -> 84124
        };

        // Wave-2 Unbind: moved 4 mandatory T2 active spells into slot-1 roots (101, 201, 301, 401)
        constexpr std::array<uint32, 3> ActiveSpellIdsForNode(uint16 nodeId)
        {
            switch (nodeId)
            {
                // Warrior
                case 101: return { Page4SpellIds::WARRIOR_SHIELD_CHARGE,      Page4SpellIds::WARRIOR_SHIELDBREAKER_SLAM, 0 };
                case 109: return { Page4SpellIds::WARRIOR_SPARTAN_BATTLE_CRY, 0, 0 };
                case 110: return { Page4SpellIds::WARRIOR_GLADIATOR_BANNER,   0, 0 };
                // Paladin
                case 201: return { Page4SpellIds::PALADIN_HOLY_VERDICT_BOLT,   Page4SpellIds::PALADIN_DAWNBREAKER_LANCE, 0 };
                case 209: return { Page4SpellIds::PALADIN_HEAVENS_BOMBARDMENT, 0, 0 };
                case 210: return { Page4SpellIds::PALADIN_INQUISITOR_FORM,     0, 0 };
                // Hunter
                case 301: return { Page4SpellIds::HUNTER_FLANKING_STRIKE,    Page4SpellIds::HUNTER_WILD_AXES_CLEAVE, 0 };
                case 309: return { Page4SpellIds::HUNTER_MOKNATHAL_ROAR,     0, 0 };
                case 310: return { Page4SpellIds::HUNTER_WILD_STAMPEDE,      0, 0 };
                // Rogue
                case 401: return { Page4SpellIds::ROGUE_SHADOWSTEP_PROVOKE, Page4SpellIds::ROGUE_BLADE_CURTAIN_WARD, 0 };
                case 409: return { Page4SpellIds::ROGUE_PHANTOM_MIRAGE,     0, 0 };
                case 410: return { Page4SpellIds::ROGUE_CRIMSON_DOMAIN,     0, 0 };
                // Priest
                case 501: return { Page4SpellIds::PRIEST_SERAPHIC_SPEAR,    0, 0 };
                case 506: return { Page4SpellIds::PRIEST_CHASTISE_NOVA,     0, 0 };
                case 509: return { Page4SpellIds::PRIEST_SIX_WINGED_FORM,   0, 0 };
                case 510: return { Page4SpellIds::PRIEST_PILLAR_OF_FLAME,   0, 0 };
                // Death Knight
                case 601: return { Page4SpellIds::DK_BONE_BOLT,             0, 0 };
                case 606: return { Page4SpellIds::DK_LICH_BONE_SHIELD,      0, 0 };
                case 609: return { Page4SpellIds::DK_FROSTBONE_LORD,        0, 0 };
                case 610: return { Page4SpellIds::DK_LICH_FORM,             0, 0 };
                // Shaman
                case 701: return { Page4SpellIds::SHAMAN_EARTH_HOWL_TAUNT,  0, 0 };
                case 705: return { Page4SpellIds::SHAMAN_SELF_EARTH_SHIELD, 0, 0 };
                case 709: return { Page4SpellIds::SHAMAN_TITAN_ROCK,        0, 0 };
                case 710: return { Page4SpellIds::SHAMAN_SPIRIT_EARTH_ELEM, 0, 0 };
                // Mage
                case 801: return { Page4SpellIds::MAGE_TIME_BEACON,         Page4SpellIds::MAGE_TIME_STITCH, 0 };
                case 808: return { Page4SpellIds::MAGE_CHRONO_PURIFY,       0, 0 };
                case 809: return { Page4SpellIds::MAGE_REWIND_FIELD,        0, 0 };
                case 810: return { Page4SpellIds::MAGE_ETERNAL_ANCHOR,      0, 0 };
                // Warlock
                case 901: return { Page4SpellIds::WARLOCK_DEMONIC_PROVOKE,  Page4SpellIds::WARLOCK_DEMONIC_SLASH, 0 };
                case 906: return { Page4SpellIds::WARLOCK_FEL_SOUL_WARD,    0, 0 };
                case 909: return { Page4SpellIds::WARLOCK_ABYSSAL_BULWARK,  0, 0 };
                case 910: return { Page4SpellIds::WARLOCK_VOIDLORD_PACT,    0, 0 };
                // Druid
                case 1101: return { Page4SpellIds::DRUID_CALL_ANCIENT_GROVE, 0, 0 };
                case 1106: return { Page4SpellIds::DRUID_EXPLOSIVE_BRAMBLES, 0, 0 };
                case 1109: return { Page4SpellIds::DRUID_AVATAR_NORDRASSIL,  0, 0 };
                case 1110: return { Page4SpellIds::DRUID_IRONBARK_SANCTUARY, 0, 0 };
                default:   return { 0, 0, 0 };
            }
        }

        // Compile-time cleanup parity proof (#1211 Point 2):
        // Every active spell granted by ActiveSpellIdsForNode across all 100 nodes MUST be in
        // ALL_PAGE4_ACTIVE_SPELL_IDS (exact 42/42 bijection, zero duplicates, zero leaks).
        constexpr bool VerifyActiveSpellCleanupParity()
        {
            for (std::size_t i = 0; i < ALL_PAGE4_ACTIVE_SPELL_IDS.size(); ++i)
            {
                if (ALL_PAGE4_ACTIVE_SPELL_IDS[i] == 0)
                    return false;
                for (std::size_t j = i + 1; j < ALL_PAGE4_ACTIVE_SPELL_IDS.size(); ++j)
                {
                    if (ALL_PAGE4_ACTIVE_SPELL_IDS[i] == ALL_PAGE4_ACTIVE_SPELL_IDS[j])
                        return false;
                }
            }

            std::size_t mappedCount = 0;
            for (Page4NodeDef const& node : PAGE4_NODES)
            {
                for (uint32 sid : ActiveSpellIdsForNode(node.nodeId))
                {
                    if (sid == 0)
                        continue;
                    ++mappedCount;
                    if (!ContainsSpellIdLinear(ALL_PAGE4_ACTIVE_SPELL_IDS, sid))
                        return false;
                }
            }
            return mappedCount == ALL_PAGE4_ACTIVE_SPELL_IDS.size();
        }
        static_assert(VerifyActiveSpellCleanupParity(),
            "ALL_PAGE4_ACTIVE_SPELL_IDS must be a 1:1 bijection with ActiveSpellIdsForNode across all 100 nodes");

        constexpr uint16 Page4ClassSkillLineId(uint8 classId)
        {
            switch (classId)
            {
                case CLASS_WARRIOR:      return 901;
                case CLASS_PALADIN:      return 902;
                case CLASS_HUNTER:       return 903;
                case CLASS_ROGUE:        return 904;
                case CLASS_PRIEST:       return 905;
                case CLASS_DEATH_KNIGHT: return 906;
                case CLASS_SHAMAN:       return 907;
                case CLASS_MAGE:         return 908;
                case CLASS_WARLOCK:      return 909;
                case CLASS_DRUID:        return 910;
                default:                 return 0;
            }
        }

        void EnsurePage4ClassSkillLine(Player* player)
        {
            if (!player)
                return;

            uint16 const skillId = Page4ClassSkillLineId(player->getClass());
            if (skillId == 0 || !sSkillLineStore.LookupEntry(skillId))
                return;

            if (!player->HasSkill(skillId))
            {
                uint16 const maxVal = std::max<uint16>(1, player->GetMaxSkillValueForLevel());
                player->SetSkill(skillId, 0, maxVal, maxVal);
            }
        }
    }

    Page4EffectStateMgr* Page4EffectStateMgr::instance()
    {
        static Page4EffectStateMgr instance;
        return &instance;
    }

    bool Page4EffectStateMgr::IsRegisteredSpell(uint32 spellId)
    {
        return spellId != 0 && sSpellMgr->GetSpellInfo(spellId) != nullptr;
    }

    bool Page4EffectStateMgr::CheckEffectGuard(Player* player, Classes expectedClass, uint16 nodeId, uint8& outRank)
    {
        outRank = 0;
        if (!sPage4TalentLedger->IsEnabled() || !player || !player->IsInWorld())
            return false;

        if (!Page4TalentLedgerMgr::ShouldApplyEffects(player))
            return false;

        if (player->getClass() != expectedClass)
            return false;

        uint8 const rank = sPage4TalentLedger->GetActiveNodeRank(player, nodeId);
        if (rank == 0)
            return false;

        outRank = rank;
        return true;
    }

    uint32 Page4EffectStateMgr::PassiveAuraIdForNode(Page4NodeDef const& node)
    {
        return node.effectSpellId;
    }

    bool Page4EffectStateMgr::HasValidShamanTankWeapons(Player const* player)
    {
        if (!player || player->getClass() != CLASS_SHAMAN)
            return false;

        Item* mainHand = player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
        Item* offHand  = player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
        if (!mainHand || !offHand)
            return false;

        ItemTemplate const* offProto = offHand->GetTemplate();
        if (!offProto || offProto->Class != ITEM_CLASS_ARMOR || offProto->SubClass != ITEM_SUBCLASS_ARMOR_SHIELD)
            return false;

        uint32 const tempEnchantId = mainHand->GetEnchantmentId(TEMP_ENCHANTMENT_SLOT);
        return IsShamanRockbiterEnchantId(tempEnchantId);
    }

    bool Page4EffectStateMgr::HasValidWarriorGladiatorWeapons(Player const* player)
    {
        if (!player || player->getClass() != CLASS_WARRIOR)
            return false;

        Item* mainHand = player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
        Item* offHand  = player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
        if (!mainHand || !offHand)
            return false;

        ItemTemplate const* mainProto = mainHand->GetTemplate();
        ItemTemplate const* offProto  = offHand->GetTemplate();
        if (!mainProto || mainProto->Class != ITEM_CLASS_WEAPON)
            return false;
        // Enforce 1H main-hand + Shield off-hand (disallows Titan's Grip 2H + Shield)
        if (mainProto->InventoryType == INVTYPE_2HWEAPON)
            return false;
        return offProto && offProto->Class == ITEM_CLASS_ARMOR && offProto->SubClass == ITEM_SUBCLASS_ARMOR_SHIELD;
    }

    bool Page4EffectStateMgr::HasValidDualWieldMeleeWeapons(Player const* player)
    {
        if (!player)
            return false;

        Item* mainHand = player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
        Item* offHand  = player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
        if (!mainHand || !offHand)
            return false;

        ItemTemplate const* mainProto = mainHand->GetTemplate();
        ItemTemplate const* offProto  = offHand->GetTemplate();
        return mainProto && mainProto->Class == ITEM_CLASS_WEAPON
            && offProto  && offProto->Class == ITEM_CLASS_WEAPON;
    }

    Page4PlayerRuntimeState& Page4EffectStateMgr::GetOrCreateState(uint32 guidLow)
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        return _states[guidLow];
    }

    Page4PlayerRuntimeState const* Page4EffectStateMgr::FindState(uint32 guidLow) const
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        auto it = _states.find(guidLow);
        return it != _states.end() ? &it->second : nullptr;
    }

    void Page4EffectStateMgr::RefreshClassStance(Player* player)
    {
        if (!player)
            return;

        switch (player->getClass())
        {
            case CLASS_WARRIOR: RefreshWarriorGladiatorStance(player);  break;
            case CLASS_HUNTER:  RefreshHunterBeastmasterStance(player); break;
            case CLASS_ROGUE:   RefreshRogueBladeDancerStance(player);  break;
            case CLASS_PRIEST:  RefreshPriestSeraphimStance(player);    break;
            case CLASS_SHAMAN:  RefreshShamanEarthwardenStance(player); break;
            case CLASS_WARLOCK: RefreshWarlockApotheosisStance(player); break;
            default: break;
        }
    }

    void Page4EffectStateMgr::MountActiveSpecEffects(Player* player)
    {
        if (!sPage4TalentLedger->IsEnabled() || !player || !player->IsInWorld())
            return;

        if (!Page4TalentLedgerMgr::ShouldApplyEffects(player))
            return;

        for (Page4NodeDef const& node : GetAllPage4Nodes())
        {
            if (node.classId != player->getClass())
                continue;

            uint8 const rank = sPage4TalentLedger->GetActiveNodeRank(player, node.nodeId);
            if (rank == 0)
                continue;

            OnNodeLearned(player, node, rank);
        }

        RefreshClassStance(player);
        if (player->getClass() == CLASS_DEATH_KNIGHT)
            SyncDkSoulInfusionStats(player);
    }

    void Page4EffectStateMgr::RemoveSpecEffects(Player* player, uint8 /*spec*/)
    {
        if (!player)
            return;

        CleanupPlayerRuntimeState(player, Page4CleanupReason::SPEC_CHANGE);

        auto removePassiveSet = [player](std::array<uint32, 10> const& ids)
        {
            for (uint32 auraId : ids)
                player->RemoveAurasDueToSpell(auraId);
        };

        removePassiveSet(Page4SpellIds::WARRIOR_PASSIVE_AURA_IDS);
        removePassiveSet(Page4SpellIds::PALADIN_PASSIVE_AURA_IDS);
        removePassiveSet(Page4SpellIds::HUNTER_PASSIVE_AURA_IDS);
        removePassiveSet(Page4SpellIds::ROGUE_PASSIVE_AURA_IDS);
        removePassiveSet(Page4SpellIds::PRIEST_PASSIVE_AURA_IDS);
        removePassiveSet(Page4SpellIds::DK_PASSIVE_AURA_IDS);
        removePassiveSet(Page4SpellIds::SHAMAN_PASSIVE_AURA_IDS);
        removePassiveSet(Page4SpellIds::MAGE_PASSIVE_AURA_IDS);
        removePassiveSet(Page4SpellIds::WARLOCK_PASSIVE_AURA_IDS);
        removePassiveSet(Page4SpellIds::DRUID_PASSIVE_AURA_IDS);

        for (uint32 spellId : ALL_PAGE4_ACTIVE_SPELL_IDS)
        {
            if (IsRegisteredSpell(spellId))
                player->removeSpell(spellId, SPEC_MASK_ALL, true, true);
        }
    }

    void Page4EffectStateMgr::OnNodeLearned(Player* player, Page4NodeDef const& node, uint8 /*newRank*/)
    {
        if (!sPage4TalentLedger->IsEnabled() || !player || !player->IsInWorld())
            return;

        if (!Page4TalentLedgerMgr::ShouldApplyEffects(player) || node.classId != player->getClass())
            return;

        uint32 const passiveAuraId = PassiveAuraIdForNode(node);
        if (IsRegisteredSpell(passiveAuraId) && !player->HasAura(passiveAuraId))
            player->AddAura(passiveAuraId, player);

        EnsurePage4ClassSkillLine(player);

        for (uint32 activeSpellId : ActiveSpellIdsForNode(node.nodeId))
        {
            if (activeSpellId != 0 && IsRegisteredSpell(activeSpellId) && !player->HasActiveSpell(activeSpellId))
                player->addSpell(activeSpellId, SPEC_MASK_ALL, true, true, false);
        }

        if (node.slotIndex == 1)
            RefreshClassStance(player);
        if (node.nodeId == 602)
            SyncDkSoulInfusionStats(player);
        if (node.nodeId == 702 || node.nodeId == 402 || node.nodeId == 902)
            player->UpdateMaxHealth();
    }

    void Page4EffectStateMgr::DespawnTrackedSummons(Player* owner, std::vector<ObjectGuid>& guids)
    {
        if (!owner)
        {
            guids.clear();
            return;
        }

        for (ObjectGuid const& summonGuid : guids)
        {
            if (summonGuid.IsEmpty())
                continue;

            if (Creature* creature = ObjectAccessor::GetCreature(*owner, summonGuid))
            {
                if (TempSummon* tempSummon = creature->ToTempSummon())
                    tempSummon->UnSummon();
            }
        }
        guids.clear();
    }

    void Page4EffectStateMgr::CleanupPlayerRuntimeState(Player* player, Page4CleanupReason reason)
    {
        if (!player)
            return;

        uint32 const guidLow = player->GetGUID().GetCounter();

        if (reason == Page4CleanupReason::UNEQUIP)
        {
            RefreshClassStance(player);
            return;
        }

        ClearShamanEarthwardenStance(player);
        ClearShamanTankStatMods(player);
        SyncShamanMaelstromArmor(player, false);
        ClearShamanShieldBlockBuff(player);
        ClearDkSoulInfusionStats(player);
        SetDkLichFormCastMod(player, false);
        SetDkSoulInfusionCostMod(player, 0, false);
        ClearDkGhoulFrenzy(player);
        ClearWarriorGladiatorStance(player);
        ClearHunterBeastmasterStance(player);
        ClearRogueBladeDancerStance(player);
        ClearPriestSeraphimStance(player);
        ClearWarlockApotheosisStance(player);
        SyncMageDispelHaste(player, false);
        SetDruidFreeBramblesCostMod(player, false);
        ClearMageBeacons(player);

        std::vector<ObjectGuid> dkSummonsToDespawn;
        std::vector<ObjectGuid> shamanSummonsToDespawn;
        std::vector<ObjectGuid> druidSummonsToDespawn;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            _activeEvocationMageGuids.erase(guidLow);
            _activeRewindFieldMageGuids.erase(guidLow);
            auto it2 = _states.find(guidLow);
            if (it2 != _states.end())
            {
                dkSummonsToDespawn.swap(it2->second.dkFrostboneSummons);
                shamanSummonsToDespawn.swap(it2->second.shamanEarthElemSummons);
                druidSummonsToDespawn.swap(it2->second.druidAncientTreantSummons);
                it2->second.druidSaplingSummonGuids.clear();
                it2->second.druidTreantVulnStacks.clear();
                it2->second.dkPlagueTargetIcdMs.clear();
                it2->second.dkBoneBoltCastCount = 0;
                it2->second.dkSoulInfusionReady = false;
                it2->second.mageWoundRewindTargetIcdMs.clear();
                it2->second.mageRewindFieldActiveAllies.clear();
                it2->second.mageRewindFieldRecordedDmg.clear();
                it2->second.mageChronoPurifySpell = nullptr;
                it2->second.mageChronoPurifyPreCurseCount = 0;
                it2->second.shamanMaelstromPendingSpell = nullptr;
                it2->second.shamanMaelstrom5StackPendingMs = 0;
                it2->second.warriorR3NextShieldSlamEmpowered = false;
                it2->second.warlockSlashCastCount = 0;
                it2->second.warlockFelbloodDrStartMs = 0;
                it2->second.warlockNetherfireEmpowerStartMs = 0;
                it2->second.priestSurgeReady = false;
                it2->second.priestSanctityStacks = 0;
                it2->second.priestSanctityEmpowerUntilMs = 0;
                it2->second.druidWrathCount = 0;
                it2->second.druidSporeProcCount = 0;
                it2->second.druidFreeBramblesReady = false;
                it2->second.druidTreantFrenzyStartMs = 0;
                it2->second.druidTreantFrenzyDurationMs = 0;

                if (reason == Page4CleanupReason::LOGOUT
                    || reason == Page4CleanupReason::SPEC_CHANGE
                    || reason == Page4CleanupReason::TALENT_RESET)
                {
                    it2->second.dkRpCapTracker.Reset();
                    it2->second.shamanManaCapTracker.Reset();
                    it2->second.shamanSelfHealCapTracker.Reset();
                    it2->second.rogueSelfHealCapTracker.Reset();
                    it2->second.warlockManaCapTracker.Reset();
                    it2->second.warlockSelfHealCapTracker.Reset();
                }
            }
        }
        DespawnTrackedSummons(player, dkSummonsToDespawn);
        DespawnTrackedSummons(player, shamanSummonsToDespawn);
        DespawnTrackedSummons(player, druidSummonsToDespawn);

        // Remove temporary active forms / self-shield buffs across all 10 classes
        constexpr std::array<uint32, 20> TEMP_FORM_AND_SHIELD_AURAS = {
            Page4SpellIds::DK_LICH_FORM,
            Page4SpellIds::SHAMAN_TITAN_ROCK,
            Page4SpellIds::SHAMAN_SELF_EARTH_SHIELD,
            Page4SpellIds::WARRIOR_SPARTAN_BATTLE_CRY,
            Page4SpellIds::WARRIOR_GLADIATOR_BANNER,
            Page4SpellIds::WARRIOR_GLADIATOR_ONSLAUGHT,
            Page4SpellIds::PALADIN_INQUISITOR_FORM,
            Page4SpellIds::PALADIN_AEGIS_OF_LIGHT,
            Page4SpellIds::HUNTER_MOKNATHAL_ROAR,
            Page4SpellIds::HUNTER_BEAST_SYNERGY,
            Page4SpellIds::HUNTER_WILD_WARD,
            Page4SpellIds::ROGUE_BLADE_CURTAIN_WARD,
            Page4SpellIds::ROGUE_PHANTOM_MIRAGE,
            Page4SpellIds::ROGUE_CRIMSON_DOMAIN,
            Page4SpellIds::ROGUE_SHADOW_STAGGER,
            Page4SpellIds::PRIEST_SIX_WINGED_FORM,
            Page4SpellIds::PRIEST_FEATHERLIGHT_WARD,
            Page4SpellIds::WARLOCK_FEL_SOUL_WARD,
            Page4SpellIds::WARLOCK_ABYSSAL_BULWARK,
            Page4SpellIds::DRUID_AVATAR_NORDRASSIL
        };
        for (uint32 auraId : TEMP_FORM_AND_SHIELD_AURAS)
            player->RemoveAurasDueToSpell(auraId);

        // If player just died, non-equipment permanent stances (Priest / Warlock) re-evaluate on next action/login
        if (reason == Page4CleanupReason::LOGOUT)
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            _pendingRockbiterRecheckGuids.erase(guidLow);
            _activeShamanStanceGuids.erase(guidLow);
            _activeMaelstromArmorGuids.erase(guidLow);
            _activeShamanBlockBuffGuids.erase(guidLow);
            _activeMageDispelHasteGuids.erase(guidLow);
            _activeDkGhoulFrenzyGuids.erase(guidLow);
            _activeEvocationMageGuids.erase(guidLow);
            _activeRewindFieldMageGuids.erase(guidLow);
            _recentDamageHistory.erase(guidLow);
            _states.erase(guidLow);
        }
    }

    void Page4EffectStateMgr::OnPlayerEquip(Player* player, Item* /*item*/)
    {
        RefreshClassStance(player);
    }

    void Page4EffectStateMgr::OnPlayerUnequip(Player* player, Item* /*item*/)
    {
        RefreshClassStance(player);
    }

    void Page4EffectStateMgr::RefreshShamanEarthwardenStance(Player* player)
    {
        if (!player)
            return;

        uint8 rank = 0;
        bool const hasTalent = CheckEffectGuard(player, CLASS_SHAMAN, 701, rank);
        bool const shouldBeActive = hasTalent && HasValidShamanTankWeapons(player);

        if (!shouldBeActive)
        {
            ClearShamanEarthwardenStance(player);
            return;
        }

        uint32 const guidLow = player->GetGUID().GetCounter();
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& state = _states[guidLow];
            state.shamanStanceActive = true;
            _activeShamanStanceGuids.insert(guidLow);
        }

        if (IsRegisteredSpell(Page4SpellIds::SHAMAN_EARTHWARDEN_STANCE)
            && !player->HasAura(Page4SpellIds::SHAMAN_EARTHWARDEN_STANCE))
        {
            player->AddAura(Page4SpellIds::SHAMAN_EARTHWARDEN_STANCE, player);
        }

        SyncShamanTankStatMods(player);
        player->UpdateMaxHealth();
    }

    void Page4EffectStateMgr::ClearShamanEarthwardenStance(Player* player)
    {
        if (!player)
            return;

        uint32 const guidLow = player->GetGUID().GetCounter();
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            _activeShamanStanceGuids.erase(guidLow);
            auto it = _states.find(guidLow);
            if (it != _states.end())
                it->second.shamanStanceActive = false;
        }

        player->RemoveAurasDueToSpell(Page4SpellIds::SHAMAN_EARTHWARDEN_STANCE);
        ClearShamanTankStatMods(player);
        player->UpdateMaxHealth();
    }

    bool Page4EffectStateMgr::HasActiveEarthTotem(Player const* shaman)
    {
        if (!shaman || !shaman->IsInWorld())
            return false;
        ObjectGuid const& totemGuid = shaman->m_SummonSlot[SUMMON_SLOT_TOTEM_EARTH];
        if (totemGuid.IsEmpty())
            return false;
        Creature const* totem = ObjectAccessor::GetCreature(*shaman, totemGuid);
        return totem && totem->IsInWorld() && totem->IsAlive();
    }

    void Page4EffectStateMgr::SyncShamanTankStatMods(Player* player)
    {
        if (!player || player->getClass() != CLASS_SHAMAN)
            return;

        uint32 const guidLow = player->GetGUID().GetCounter();
        bool active = false;
        float oldArmor = 0.0f;
        float oldBlock = 0.0f;
        bool oldEarthTotem = false;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& state = _states[guidLow];
            active = state.shamanStanceActive;
            oldArmor = state.shamanAppliedMailArmorFlat;
            oldBlock = state.shamanAppliedBlockValueFlat;
            oldEarthTotem = state.shamanEarthTotemActive;
        }

        float const desiredArmor = active ? ComputeShamanMailArmorBonus(player) : 0.0f;
        float const desiredBlock = active ? ComputeShamanShieldBlockBonus(player) : 0.0f;
        bool const earthTotemNow = active && HasActiveEarthTotem(player);

        bool updateArmor = std::fabs(desiredArmor - oldArmor) > 0.01f;
        bool updateBlock = std::fabs(desiredBlock - oldBlock) > 0.01f;
        bool updateHp = (earthTotemNow != oldEarthTotem);
        if (updateArmor || updateBlock || updateHp)
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& state = _states[guidLow];
            if (updateArmor) state.shamanAppliedMailArmorFlat = desiredArmor;
            if (updateBlock) state.shamanAppliedBlockValueFlat = desiredBlock;
            if (updateHp)    state.shamanEarthTotemActive = earthTotemNow;
        }

        if (updateArmor)
        {
            if (oldArmor > 0.0f)
                player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, oldArmor, false);
            if (desiredArmor > 0.0f)
                player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, desiredArmor, true);
        }
        if (updateBlock)
        {
            if (oldBlock > 0.0f)
                player->HandleBaseModFlatValue(SHIELD_BLOCK_VALUE, oldBlock, false);
            if (desiredBlock > 0.0f)
                player->HandleBaseModFlatValue(SHIELD_BLOCK_VALUE, desiredBlock, true);
        }
        if (updateHp)
            player->UpdateMaxHealth();
    }

    void Page4EffectStateMgr::ClearShamanTankStatMods(Player* player)
    {
        if (!player)
            return;

        uint32 const guidLow = player->GetGUID().GetCounter();
        float oldArmor = 0.0f;
        float oldBlock = 0.0f;
        bool oldEarthTotem = false;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            auto it = _states.find(guidLow);
            if (it == _states.end())
                return;
            oldArmor = it->second.shamanAppliedMailArmorFlat;
            oldBlock = it->second.shamanAppliedBlockValueFlat;
            oldEarthTotem = it->second.shamanEarthTotemActive;
            it->second.shamanAppliedMailArmorFlat = 0.0f;
            it->second.shamanAppliedBlockValueFlat = 0.0f;
            it->second.shamanEarthTotemActive = false;
        }

        if (oldArmor > 0.0f)
            player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, oldArmor, false);
        if (oldBlock > 0.0f)
            player->HandleBaseModFlatValue(SHIELD_BLOCK_VALUE, oldBlock, false);
        if (oldEarthTotem)
            player->UpdateMaxHealth();
    }

    void Page4EffectStateMgr::SyncShamanMaelstromArmor(Player* player, bool apply, uint8 rank)
    {
        if (!player)
            return;

        uint32 const guidLow = player->GetGUID().GetCounter();
        if (!apply)
        {
            float oldFlat = 0.0f;
            {
                std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                _activeMaelstromArmorGuids.erase(guidLow);
                auto it = _states.find(guidLow);
                if (it != _states.end())
                {
                    oldFlat = it->second.shamanAppliedMaelstromArmorFlat;
                    it->second.shamanAppliedMaelstromArmorFlat = 0.0f;
                    it->second.shamanMaelstromArmorStartMs = 0;
                }
            }
            if (oldFlat > 0.0f)
                player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, oldFlat, false);
            return;
        }

        double const armorPct = LookupByRank(ShamanEarthwarden::MAELSTROM_WAVE_ARMOR_BY_RANK, rank);
        float oldFlat = 0.0f;
        float desiredFlat = 0.0f;
        bool doApply = false;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& state = _states[guidLow];
            state.shamanMaelstromArmorStartMs = getMSTime();
            _activeMaelstromArmorGuids.insert(guidLow);
            oldFlat = state.shamanAppliedMaelstromArmorFlat;
            // Exclude BOTH temporary armor buffs (703 + 707) from base so they never compound on each other!
            float const baseArmor = std::max(0.0f, static_cast<float>(player->GetArmor()) - oldFlat - state.shamanAppliedBlockArmorFlat);
            desiredFlat = std::max(0.0f, baseArmor * static_cast<float>(armorPct));
            if (std::fabs(desiredFlat - oldFlat) > 0.5f)
            {
                state.shamanAppliedMaelstromArmorFlat = desiredFlat;
                doApply = true;
            }
        }
        if (doApply)
        {
            if (oldFlat > 0.0f)
                player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, oldFlat, false);
            if (desiredFlat > 0.0f)
                player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, desiredFlat, true);
        }
    }

    void Page4EffectStateMgr::OnShamanShieldBlockBuff(Player* player, uint8 /*rank*/)
    {
        if (!player || player->getClass() != CLASS_SHAMAN)
            return;
        uint32 const guidLow = player->GetGUID().GetCounter();
        uint32 const nowMs = getMSTime();
        float oldFlat = 0.0f;
        float desiredFlat = 0.0f;
        bool doApply = false;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& state = _states[guidLow];
            if (state.shamanBlockBuffStartMs != 0
                && getMSTimeDiff(state.shamanBlockBuffStartMs, nowMs) < ShamanEarthwarden::SHIELD_PULSE_BUFF_DUR_MS)
            {
                if (state.shamanBlockArmorStacks < ShamanEarthwarden::SHIELD_PULSE_MAX_STACKS)
                    ++state.shamanBlockArmorStacks;
            }
            else
            {
                state.shamanBlockArmorStacks = 1;
            }
            state.shamanBlockBuffStartMs = nowMs;
            _activeShamanBlockBuffGuids.insert(guidLow);

            oldFlat = state.shamanAppliedBlockArmorFlat;
            float const baseArmor = std::max(0.0f, static_cast<float>(player->GetArmor()) - oldFlat - state.shamanAppliedMaelstromArmorFlat);
            desiredFlat = baseArmor * static_cast<float>(ShamanEarthwarden::SHIELD_PULSE_ARMOR_PER_STACK * state.shamanBlockArmorStacks);
            if (std::fabs(desiredFlat - oldFlat) > 0.5f)
            {
                state.shamanAppliedBlockArmorFlat = desiredFlat;
                doApply = true;
            }
        }
        if (doApply)
        {
            if (oldFlat > 0.0f)
                player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, oldFlat, false);
            if (desiredFlat > 0.0f)
                player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, desiredFlat, true);
        }
    }

    void Page4EffectStateMgr::ClearShamanShieldBlockBuff(Player* player)
    {
        if (!player)
            return;
        uint32 const guidLow = player->GetGUID().GetCounter();
        float oldFlat = 0.0f;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            _activeShamanBlockBuffGuids.erase(guidLow);
            auto it = _states.find(guidLow);
            if (it != _states.end())
            {
                oldFlat = it->second.shamanAppliedBlockArmorFlat;
                it->second.shamanAppliedBlockArmorFlat = 0.0f;
                it->second.shamanBlockArmorStacks = 0;
                it->second.shamanBlockBuffStartMs = 0;
            }
        }
        if (oldFlat > 0.0f)
            player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, oldFlat, false);
    }

    void Page4EffectStateMgr::SyncRogueTankStatMods(Player* player)
    {
        if (!player || player->getClass() != CLASS_ROGUE)
            return;
        uint32 const guidLow = player->GetGUID().GetCounter();
        bool active = false;
        float oldArmor = 0.0f;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& state = _states[guidLow];
            active = state.rogueStanceActive;
            oldArmor = state.rogueAppliedLeatherArmorFlat;
        }
        float const desiredArmor = active ? ComputeRogueLeatherArmorBonus(player) : 0.0f;
        if (std::fabs(desiredArmor - oldArmor) > 0.5f)
        {
            {
                std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                _states[guidLow].rogueAppliedLeatherArmorFlat = desiredArmor;
            }
            if (oldArmor > 0.0f)
                player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, oldArmor, false);
            if (desiredArmor > 0.0f)
                player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, desiredArmor, true);
        }
        player->UpdateMaxHealth();
    }

    void Page4EffectStateMgr::ClearRogueTankStatMods(Player* player)
    {
        if (!player)
            return;
        uint32 const guidLow = player->GetGUID().GetCounter();
        float oldArmor = 0.0f;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            auto it = _states.find(guidLow);
            if (it == _states.end())
                return;
            oldArmor = it->second.rogueAppliedLeatherArmorFlat;
            it->second.rogueAppliedLeatherArmorFlat = 0.0f;
        }
        if (oldArmor > 0.0f)
            player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, oldArmor, false);
        player->UpdateMaxHealth();
    }

    void Page4EffectStateMgr::SyncWarlockTankStatMods(Player* player)
    {
        if (!player || player->getClass() != CLASS_WARLOCK)
            return;
        uint32 const guidLow = player->GetGUID().GetCounter();
        bool active = false;
        float oldArmor = 0.0f;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& state = _states[guidLow];
            active = state.warlockStanceActive;
            oldArmor = state.warlockAppliedClothArmorFlat;
        }
        float const desiredArmor = active ? ComputeWarlockClothArmorBonus(player) : 0.0f;
        if (std::fabs(desiredArmor - oldArmor) > 0.5f)
        {
            {
                std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                _states[guidLow].warlockAppliedClothArmorFlat = desiredArmor;
            }
            if (oldArmor > 0.0f)
                player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, oldArmor, false);
            if (desiredArmor > 0.0f)
                player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, desiredArmor, true);
        }
        player->UpdateMaxHealth();
    }

    void Page4EffectStateMgr::ClearWarlockTankStatMods(Player* player)
    {
        if (!player)
            return;
        uint32 const guidLow = player->GetGUID().GetCounter();
        float oldArmor = 0.0f;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            auto it = _states.find(guidLow);
            if (it == _states.end())
                return;
            oldArmor = it->second.warlockAppliedClothArmorFlat;
            it->second.warlockAppliedClothArmorFlat = 0.0f;
        }
        if (oldArmor > 0.0f)
            player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, oldArmor, false);
        player->UpdateMaxHealth();
    }

    void Page4EffectStateMgr::SyncMageDispelHaste(Player* player, bool apply)
    {
        if (!player)
            return;
        uint32 const guidLow = player->GetGUID().GetCounter();
        if (!apply)
        {
            int32 oldRating = 0;
            {
                std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                _activeMageDispelHasteGuids.erase(guidLow);
                auto it = _states.find(guidLow);
                if (it != _states.end())
                {
                    oldRating = it->second.mageDispelHasteRating;
                    it->second.mageDispelHasteRating = 0;
                    it->second.mageDispelHasteStartMs = 0;
                }
            }
            if (oldRating != 0)
                player->ApplyRatingMod(CR_HASTE_SPELL, oldRating, false);
            return;
        }

        float const hasteMult = player->GetRatingMultiplier(CR_HASTE_SPELL);
        int32 const desiredRating = (hasteMult > 0.0f)
            ? static_cast<int32>(std::lround((MageTimeweaver::CHRONO_DISPEL_HASTE_BONUS * 100.0) / hasteMult))
            : 0;
        int32 oldRating = 0;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& st = _states[guidLow];
            oldRating = st.mageDispelHasteRating;
            st.mageDispelHasteRating = desiredRating;
            st.mageDispelHasteStartMs = getMSTime();
            _activeMageDispelHasteGuids.insert(guidLow);
        }
        if (desiredRating != oldRating)
        {
            if (oldRating != 0)
                player->ApplyRatingMod(CR_HASTE_SPELL, oldRating, false);
            if (desiredRating != 0)
                player->ApplyRatingMod(CR_HASTE_SPELL, desiredRating, true);
        }
    }

    void Page4EffectStateMgr::SetDruidFreeBramblesCostMod(Player* druid, bool apply)
    {
        if (!druid)
            return;
        uint32 const guidLow = druid->GetGUID().GetCounter();
        SpellModifier* oldMod = nullptr;
        SpellModifier* newMod = nullptr;

        if (!apply)
        {
            {
                std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                auto it = _states.find(guidLow);
                if (it != _states.end())
                {
                    oldMod = it->second.druidFreeBramblesCostMod;
                    it->second.druidFreeBramblesCostMod = nullptr;
                    it->second.druidFreeBramblesReady = false;
                }
            }
            if (oldMod)
                druid->AddSpellMod(oldMod, false);
            return;
        }

        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& st = _states[guidLow];
            st.druidFreeBramblesReady = true;
            if (st.druidFreeBramblesCostMod)
                return;
            newMod = new SpellModifier(nullptr);
            newMod->op = SPELLMOD_COST;
            newMod->type = SPELLMOD_PCT;
            newMod->value = -100;
            newMod->spellId = Page4SpellIds::DRUID_EXPLOSIVE_BRAMBLES;
            newMod->mask = flag96(0, 0, 0x40000000u);
            st.druidFreeBramblesCostMod = newMod;
        }
        druid->AddSpellMod(newMod, true);
    }

    void Page4EffectStateMgr::SyncDkGhoulFrenzy(Player* dk, Unit* pet, uint8 rank)
    {
        if (!dk || !pet || !pet->IsAlive() || rank == 0)
            return;
        uint32 const guidLow = dk->GetGUID().GetCounter();
        float const desiredPct = static_cast<float>(LookupByRank(DkNecromancer::MASTER_DEAD_GHOUL_ASPD, rank) * 100.0);
        ObjectGuid oldPetGuid;
        float oldPct = 0.0f;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& st = _states[guidLow];
            oldPetGuid = st.dkGhoulFrenzyPetGuid;
            oldPct = st.dkGhoulFrenzyPct;
            st.dkGhoulFrenzyPetGuid = pet->GetGUID();
            st.dkGhoulFrenzyPct = desiredPct;
            st.dkGhoulFrenzyStartMs = getMSTime();
            _activeDkGhoulFrenzyGuids.insert(guidLow);
        }
        if (oldPetGuid == pet->GetGUID())
        {
            if (std::fabs(desiredPct - oldPct) > 0.1f)
            {
                if (oldPct > 0.0f)
                    pet->ApplyAttackTimePercentMod(BASE_ATTACK, oldPct, false);
                if (desiredPct > 0.0f)
                    pet->ApplyAttackTimePercentMod(BASE_ATTACK, desiredPct, true);
            }
        }
        else
        {
            if (!oldPetGuid.IsEmpty() && oldPct > 0.0f)
            {
                if (Unit* oldPet = ObjectAccessor::GetUnit(*dk, oldPetGuid))
                    oldPet->ApplyAttackTimePercentMod(BASE_ATTACK, oldPct, false);
            }
            if (desiredPct > 0.0f)
                pet->ApplyAttackTimePercentMod(BASE_ATTACK, desiredPct, true);
        }
    }

    void Page4EffectStateMgr::ClearDkGhoulFrenzy(Player* dk)
    {
        if (!dk)
            return;
        uint32 const guidLow = dk->GetGUID().GetCounter();
        ObjectGuid oldPetGuid;
        float oldPct = 0.0f;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            _activeDkGhoulFrenzyGuids.erase(guidLow);
            auto it = _states.find(guidLow);
            if (it != _states.end())
            {
                oldPetGuid = it->second.dkGhoulFrenzyPetGuid;
                oldPct = it->second.dkGhoulFrenzyPct;
                it->second.dkGhoulFrenzyPetGuid.Clear();
                it->second.dkGhoulFrenzyPct = 0.0f;
                it->second.dkGhoulFrenzyStartMs = 0;
            }
        }
        if (!oldPetGuid.IsEmpty() && oldPct > 0.0f)
        {
            if (Unit* oldPet = ObjectAccessor::GetUnit(*dk, oldPetGuid))
                oldPet->ApplyAttackTimePercentMod(BASE_ATTACK, oldPct, false);
        }
    }

    void Page4EffectStateMgr::OnDruidTreantThornHit(Player* druid, Unit* victim)
    {
        if (!druid || !victim || !victim->IsAlive())
            return;
        uint8 r1107 = 0;
        if (!CheckEffectGuard(druid, CLASS_DRUID, 1107, r1107))
            return;

        bool triggerDetonate = false;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            auto& vulnMap = _states[druid->GetGUID().GetCounter()].druidTreantVulnStacks;
            if (vulnMap.size() > 64u)
                vulnMap.clear();
            uint8& stacks = vulnMap[victim->GetGUID().GetRawValue()];
            ++stacks;
            if (stacks >= DruidGrovekeeper::TREANT_VULN_MAX_STACKS)
            {
                stacks = 0;
                triggerDetonate = true;
            }
        }

        if (triggerDetonate && IsRegisteredSpell(Page4SpellIds::DRUID_SPORE_DETONATION))
        {
            double const sp = static_cast<double>(std::max(0, druid->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_NATURE)));
            int32 const detDmg = static_cast<int32>(std::lround(
                sp * DruidGrovekeeper::TREANT_VULN_DETONATE_SP_PER_RANK * static_cast<double>(r1107)));
            if (detDmg > 0)
            {
                CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                args.AddSpellBP0(detDmg);
                druid->CastSpell(victim, Page4SpellIds::DRUID_SPORE_DETONATION, args);
            }
        }
    }

    double Page4EffectStateMgr::GetDruidTreantVulnBonus(uint32 druidGuidLow, ObjectGuid targetGuid) const
    {
        if (targetGuid.IsEmpty())
            return 0.0;
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        auto it = _states.find(druidGuidLow);
        if (it == _states.end())
            return 0.0;
        auto vit = it->second.druidTreantVulnStacks.find(targetGuid.GetRawValue());
        if (vit == it->second.druidTreantVulnStacks.end() || vit->second == 0)
            return 0.0;
        return static_cast<double>(vit->second) * DruidGrovekeeper::TREANT_VULN_PER_STACK;
    }

    void Page4EffectStateMgr::MarkShamanMaelstromWavePending(uint32 guidLow, Spell const* spell)
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        auto& st = _states[guidLow];
        st.shamanMaelstromPendingSpell = spell;
        st.shamanMaelstrom5StackPendingMs = getMSTime();
    }

    bool Page4EffectStateMgr::ConsumeShamanMaelstromWavePending(uint32 guidLow, Spell const* spell)
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        auto it = _states.find(guidLow);
        if (it == _states.end() || it->second.shamanMaelstrom5StackPendingMs == 0)
            return false;
        Spell const* expected = it->second.shamanMaelstromPendingSpell;
        uint32 const ts = it->second.shamanMaelstrom5StackPendingMs;
        it->second.shamanMaelstromPendingSpell = nullptr;
        it->second.shamanMaelstrom5StackPendingMs = 0;
        return (expected != nullptr && expected == spell && getMSTimeDiff(ts, getMSTime()) <= 5000u);
    }

    void Page4EffectStateMgr::SyncDkSoulInfusionStats(Player* player)
    {
        if (!player || player->getClass() != CLASS_DEATH_KNIGHT)
            return;

        uint8 r602 = 0;
        if (!CheckEffectGuard(player, CLASS_DEATH_KNIGHT, 602, r602))
        {
            ClearDkSoulInfusionStats(player);
            return;
        }

        double const critPctPts  = LookupByRank(DkNecromancer::SOUL_INFUSION_SPELL_CRIT, r602) * 100.0;
        double const hastePctPts = LookupByRank(DkNecromancer::SOUL_INFUSION_SPELL_HASTE, r602) * 100.0;
        float const critMult  = player->GetRatingMultiplier(CR_CRIT_SPELL);
        float const hasteMult = player->GetRatingMultiplier(CR_HASTE_SPELL);
        int32 const desiredCritRating  = (critMult  > 0.0f) ? static_cast<int32>(std::lround(critPctPts / critMult)) : 0;
        int32 const desiredHasteRating = (hasteMult > 0.0f) ? static_cast<int32>(std::lround(hastePctPts / hasteMult)) : 0;

        int32 oldCrit = 0;
        int32 oldHaste = 0;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& state = _states[player->GetGUID().GetCounter()];
            oldCrit = state.dkAppliedSpellCritRating;
            oldHaste = state.dkAppliedSpellHasteRating;
            state.dkAppliedSpellCritRating = desiredCritRating;
            state.dkAppliedSpellHasteRating = desiredHasteRating;
        }

        if (desiredCritRating != oldCrit)
        {
            if (oldCrit != 0)
                player->ApplyRatingMod(CR_CRIT_SPELL, oldCrit, false);
            if (desiredCritRating != 0)
                player->ApplyRatingMod(CR_CRIT_SPELL, desiredCritRating, true);
        }
        if (desiredHasteRating != oldHaste)
        {
            if (oldHaste != 0)
                player->ApplyRatingMod(CR_HASTE_SPELL, oldHaste, false);
            if (desiredHasteRating != 0)
                player->ApplyRatingMod(CR_HASTE_SPELL, desiredHasteRating, true);
        }
    }

    void Page4EffectStateMgr::ClearDkSoulInfusionStats(Player* player)
    {
        if (!player)
            return;
        int32 oldCrit = 0;
        int32 oldHaste = 0;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            auto it = _states.find(player->GetGUID().GetCounter());
            if (it == _states.end())
                return;
            oldCrit = it->second.dkAppliedSpellCritRating;
            oldHaste = it->second.dkAppliedSpellHasteRating;
            it->second.dkAppliedSpellCritRating = 0;
            it->second.dkAppliedSpellHasteRating = 0;
        }
        if (oldCrit != 0)
            player->ApplyRatingMod(CR_CRIT_SPELL, oldCrit, false);
        if (oldHaste != 0)
            player->ApplyRatingMod(CR_HASTE_SPELL, oldHaste, false);
        SetDkSoulInfusionCostMod(player, 0, false);
    }

    void Page4EffectStateMgr::SetDkLichFormCastMod(Player* player, bool apply)
    {
        if (!player)
            return;
        uint32 const guidLow = player->GetGUID().GetCounter();
        if (!apply)
        {
            SpellModifier* castMod = nullptr;
            SpellModifier* costMod = nullptr;
            int32 oldHasteRating = 0;
            {
                std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                auto it = _states.find(guidLow);
                if (it != _states.end())
                {
                    castMod = it->second.dkLichFormCastMod;
                    it->second.dkLichFormCastMod = nullptr;
                    costMod = it->second.dkLichFormRpCostMod;
                    it->second.dkLichFormRpCostMod = nullptr;
                    oldHasteRating = it->second.dkLichFormHasteRating;
                    it->second.dkLichFormHasteRating = 0;
                }
            }
            if (castMod)
                player->AddSpellMod(castMod, false);
            if (costMod)
                player->AddSpellMod(costMod, false);
            if (oldHasteRating != 0)
                player->ApplyRatingMod(CR_HASTE_SPELL, oldHasteRating, false);
            return;
        }

        // Wave-2 Node 610 Rework: instant Bone Bolt + +25% Spell Haste + -30% RP cost on Death Coil & Lich Bone Shield!
        float const hasteMult = player->GetRatingMultiplier(CR_HASTE_SPELL);
        int32 const desiredHasteRating = (hasteMult > 0.0f)
            ? static_cast<int32>(std::lround((DkNecromancer::LICH_FORM_HASTE_BONUS * 100.0) / hasteMult))
            : 0;

        SpellModifier* castMod = nullptr;
        SpellModifier* costMod = nullptr;
        int32 applyHaste = 0;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& state = _states[guidLow];
            if (!state.dkLichFormCastMod)
            {
                castMod = new SpellModifier(nullptr);
                castMod->op = SPELLMOD_CASTING_TIME;
                castMod->type = SPELLMOD_PCT;
                castMod->value = -100;
                castMod->spellId = Page4SpellIds::DK_LICH_FORM;
                castMod->mask = flag96(0, 0, 0x40000000u);
                state.dkLichFormCastMod = castMod;
            }
            if (!state.dkLichFormRpCostMod)
            {
                costMod = new SpellModifier(nullptr);
                costMod->op = SPELLMOD_COST;
                costMod->type = SPELLMOD_PCT;
                costMod->value = -static_cast<int32>(std::lround(DkNecromancer::LICH_FORM_RP_DISCOUNT * 100.0));
                costMod->spellId = Page4SpellIds::DK_LICH_FORM;
                costMod->mask = flag96(0, 0, 0x40000000u);
                state.dkLichFormRpCostMod = costMod;
            }
            if (state.dkLichFormHasteRating == 0 && desiredHasteRating > 0)
            {
                state.dkLichFormHasteRating = desiredHasteRating;
                applyHaste = desiredHasteRating;
            }
        }
        if (castMod)
            player->AddSpellMod(castMod, true);
        if (costMod)
            player->AddSpellMod(costMod, true);
        if (applyHaste > 0)
            player->ApplyRatingMod(CR_HASTE_SPELL, applyHaste, true);
    }

    void Page4EffectStateMgr::SetDkSoulInfusionCostMod(Player* player, uint8 rank, bool apply)
    {
        if (!player)
            return;
        uint32 const guidLow = player->GetGUID().GetCounter();
        SpellModifier* oldMod = nullptr;
        SpellModifier* newMod = nullptr;

        if (!apply || rank == 0)
        {
            {
                std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                auto it = _states.find(guidLow);
                if (it != _states.end())
                {
                    oldMod = it->second.dkSoulInfusionCostMod;
                    it->second.dkSoulInfusionCostMod = nullptr;
                    it->second.dkSoulInfusionReady = false;
                }
            }
            if (oldMod)
                player->AddSpellMod(oldMod, false);
            return;
        }

        SpellInfo const* dcInfo = sSpellMgr->GetSpellInfo(47541u /* Death Coil */);
        if (!dcInfo)
            return;
        int32 const pctDiscount = -static_cast<int32>(std::lround(
            LookupByRank(DkNecromancer::SOUL_INFUSION_COIL_RP_DISCOUNT, rank) * 100.0));
        if (pctDiscount >= 0)
            return;

        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& st = _states[guidLow];
            oldMod = st.dkSoulInfusionCostMod;
            newMod = new SpellModifier(nullptr);
            newMod->op = SPELLMOD_COST;
            newMod->type = SPELLMOD_PCT;
            newMod->value = pctDiscount;
            newMod->spellId = 47541u; // SPELLFAMILY_DEATHKNIGHT (15)
            newMod->mask = dcInfo->SpellFamilyFlags; // matches ONLY Death Coil ranks natively!
            st.dkSoulInfusionCostMod = newMod;
            st.dkSoulInfusionReady = true;
        }
        if (oldMod)
            player->AddSpellMod(oldMod, false);
        player->AddSpellMod(newMod, true);
    }

    void Page4EffectStateMgr::RegisterMageEvocationChannel(Player* mage)
    {
        if (!mage)
            return;
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        uint32 const guidLow = mage->GetGUID().GetCounter();
        _states[guidLow].mageEvocationLastTickMs = getMSTime();
        _activeEvocationMageGuids.insert(guidLow);
    }

    void Page4EffectStateMgr::BeginMageRewindField(uint32 mageGuidLow)
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        Page4PlayerRuntimeState& st = _states[mageGuidLow];
        st.mageRewindFieldActiveAllies.clear();
        st.mageRewindFieldRecordedDmg.clear();
        _activeRewindFieldMageGuids.insert(mageGuidLow);
    }

    void Page4EffectStateMgr::RefreshMageRewindFieldAllies(uint32 mageGuidLow, std::vector<Player*> const& allies)
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        Page4PlayerRuntimeState& st = _states[mageGuidLow];
        st.mageRewindFieldActiveAllies.clear();
        for (Player* ally : allies)
        {
            if (!ally)
                continue;
            uint64 const raw = ally->GetGUID().GetRawValue();
            st.mageRewindFieldActiveAllies.insert(raw);
            st.mageRewindFieldRecordedDmg.try_emplace(raw, 0u);
        }
    }

    std::unordered_map<uint64, uint32> Page4EffectStateMgr::FinishMageRewindField(uint32 mageGuidLow)
    {
        std::unordered_map<uint64, uint32> out;
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _activeRewindFieldMageGuids.erase(mageGuidLow);
        auto it = _states.find(mageGuidLow);
        if (it != _states.end())
        {
            it->second.mageRewindFieldActiveAllies.clear();
            out.swap(it->second.mageRewindFieldRecordedDmg);
        }
        return out;
    }

    void Page4EffectStateMgr::RecordPlayerIncomingDamage(Player* victim, uint32 damage, uint32 nowMs)
    {
        if (!victim || damage == 0)
            return;
        // Track all eligible human/alt-bot players AND any grouped player (skips ~4500 random solo bots)
        if (!victim->GetGroup() && !Page4TalentLedgerMgr::ShouldApplyEffects(victim))
            return;

        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        uint32 const guidLow = victim->GetGUID().GetCounter();
        auto& q = _recentDamageHistory[guidLow];
        constexpr uint32 MAX_WINDOW_MS = 15000u; // Retained for 15s (Mage 805 queries 3s; Blood DK SpecStyle compatible)
        while (!q.empty() && getMSTimeDiff(q.front().first, nowMs) >= MAX_WINDOW_MS)
            q.pop_front();
        q.emplace_back(nowMs, damage);
    }

    uint32 Page4EffectStateMgr::GetPlayerRecentIncomingDamage(uint32 guidLow, uint32 windowMs, uint32 nowMs)
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        auto it = _recentDamageHistory.find(guidLow);
        if (it == _recentDamageHistory.end())
            return 0u;
        auto& q = it->second;
        constexpr uint32 MAX_WINDOW_MS = 15000u;
        while (!q.empty() && getMSTimeDiff(q.front().first, nowMs) >= MAX_WINDOW_MS)
            q.pop_front();
        uint64 total = 0;
        for (auto const& entry : q)
        {
            if (getMSTimeDiff(entry.first, nowMs) < windowMs)
                total += entry.second;
        }
        return static_cast<uint32>(std::min<uint64>(total, 0xFFFFFFFFULL));
    }

    void Page4EffectStateMgr::RecordMageRewindFieldDamage(Player* victim, uint32 damage)
    {
        if (!victim || damage == 0)
            return;
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        if (_activeRewindFieldMageGuids.empty())
            return;
        uint64 const vicRaw = victim->GetGUID().GetRawValue();
        for (uint32 mageGuid : _activeRewindFieldMageGuids)
        {
            auto stIt = _states.find(mageGuid);
            if (stIt == _states.end())
                continue;
            // Only accumulate damage while the ally is actively inside the 15-yd field!
            if (stIt->second.mageRewindFieldActiveAllies.find(vicRaw) == stIt->second.mageRewindFieldActiveAllies.end())
                continue;
            auto recIt = stIt->second.mageRewindFieldRecordedDmg.find(vicRaw);
            if (recIt != stIt->second.mageRewindFieldRecordedDmg.end())
                recIt->second = static_cast<uint32>(std::min<uint64>(static_cast<uint64>(recIt->second) + damage, 0xFFFFFFFFULL));
        }
    }

    void Page4EffectStateMgr::ApplyDk85054MicroShield(Player* dk)
    {
        if (!dk || !dk->IsAlive() || !IsRegisteredSpell(Page4SpellIds::DK_LICH_BONE_SHIELD))
            return;
        // Never overwrite a stronger Node 606 Lich Bone Shield already active on the DK
        if (dk->HasAura(Page4SpellIds::DK_LICH_BONE_SHIELD))
            return;

        Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
        double const sp = static_cast<double>(std::max(0, dk->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_SHADOW)))
            + std::max(0.0f, dk->GetStat(STAT_STRENGTH)) * coeffs.dkStrToSpRatio;
        bool const isPvp = (dk->FindMap() && dk->FindMap()->IsBattlegroundOrArena()) || dk->IsPvP();
        double const cap = static_cast<double>(dk->GetMaxHealth()) * (isPvp ? 0.04 : 0.06);
        int32 const microAmt = std::max<int32>(1, static_cast<int32>(std::lround(std::min(sp * 0.50 + 250.0, cap))));

        uint32 const guidLow = dk->GetGUID().GetCounter();
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            _states[guidLow].dk85054PendingMicroShield = microAmt;
        }
        dk->CastSpell(dk, Page4SpellIds::DK_LICH_BONE_SHIELD, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
        if (Aura* micro = dk->GetAura(Page4SpellIds::DK_LICH_BONE_SHIELD, dk->GetGUID()))
        {
            if (micro->GetDuration() > 6000)
                micro->SetDuration(6000);
        }
        // Clear pending slot in case cast was blocked/immune
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            auto it = _states.find(guidLow);
            if (it != _states.end())
                it->second.dk85054PendingMicroShield = 0;
        }
    }

    bool Page4EffectStateMgr::ConsumeDk85054PendingMicroShield(uint32 guidLow, int32& outAmount)
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        auto it = _states.find(guidLow);
        if (it == _states.end() || it->second.dk85054PendingMicroShield <= 0)
            return false;
        outAmount = it->second.dk85054PendingMicroShield;
        it->second.dk85054PendingMicroShield = 0;
        it->second.dk85054MicroShieldActive = true;
        return true;
    }

    bool Page4EffectStateMgr::ConsumeDk85054MicroShieldActive(uint32 guidLow)
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        auto it = _states.find(guidLow);
        if (it == _states.end() || !it->second.dk85054MicroShieldActive)
            return false;
        it->second.dk85054MicroShieldActive = false;
        return true;
    }

    void Page4EffectStateMgr::OnPlayerResurrect(Player* player, float restorePercent)
    {
        if (!player || !player->IsInWorld())
            return;
        if (!sPage4TalentLedger->IsEnabled() || !Page4TalentLedgerMgr::ShouldApplyEffects(player))
            return;

        // Immediately restore Page 4 stances, armor & HP bonuses after Battle-Rez / Spirit Healer resurrect!
        RefreshClassStance(player);
        if (player->getClass() == CLASS_DEATH_KNIGHT)
            SyncDkSoulInfusionStats(player);
        else if (player->getClass() == CLASS_SHAMAN || player->getClass() == CLASS_ROGUE || player->getClass() == CLASS_WARLOCK)
        {
            player->UpdateMaxHealth();
            // Core restores HP at Player.cpp:4554 before OnPlayerResurrect at :4575; scale HP up to preserve restorePercent on new Tank MaxHP!
            if (restorePercent > 0.0f && player->IsAlive())
            {
                float const pct = std::clamp(restorePercent, 0.0f, 1.0f);
                uint32 const targetHp = std::max<uint32>(1u, static_cast<uint32>(std::lround(
                    static_cast<double>(player->GetMaxHealth()) * static_cast<double>(pct))));
                if (player->GetHealth() < targetHp)
                    player->SetHealth(targetHp);
            }
        }
    }

    void Page4EffectStateMgr::OnPlayerLevelChanged(Player* player)
    {
        if (!player || !player->IsInWorld())
            return;
        if (player->getClass() == CLASS_DEATH_KNIGHT)
            SyncDkSoulInfusionStats(player);
        else if (player->getClass() == CLASS_SHAMAN)
            SyncShamanTankStatMods(player);
        else if (player->getClass() == CLASS_ROGUE)
            SyncRogueTankStatMods(player);
        else if (player->getClass() == CLASS_WARLOCK)
            SyncWarlockTankStatMods(player);
    }

    void Page4EffectStateMgr::OnPlayerAfterUpdateMaxHealth(Player* player, float& value)
    {
        if (!player || value <= 0.0f)
            return;
        uint32 const guidLow = player->GetGUID().GetCounter();

        switch (player->getClass())
        {
            case CLASS_SHAMAN:
            {
                if (!IsShamanStanceActive(guidLow))
                    return;
                double mult = 1.0 + ShamanEarthwarden::STANCE_MAX_HP_BONUS;
                uint8 r702 = 0;
                if (CheckEffectGuard(player, CLASS_SHAMAN, 702, r702) && HasActiveEarthTotem(player))
                    mult += LookupByRank(ShamanEarthwarden::STONESKIN_PULSE_MAX_HP, r702);
                value *= static_cast<float>(mult);
                break;
            }
            case CLASS_ROGUE:
            {
                if (!IsRogueStanceActive(guidLow))
                    return;
                double mult = 1.0 + RogueBladeDancer::STANCE_MAX_HP_BONUS;
                uint8 r402 = 0;
                if (CheckEffectGuard(player, CLASS_ROGUE, 402, r402))
                    mult += LookupByRank(RogueBladeDancer::SWORDHEART_MAX_HP_BONUS, r402);
                value *= static_cast<float>(mult);
                break;
            }
            case CLASS_WARLOCK:
            {
                if (!IsWarlockStanceActive(guidLow))
                    return;
                double mult = 1.0 + WarlockApotheosis::STANCE_MAX_HP_BONUS;
                uint8 r902 = 0;
                if (CheckEffectGuard(player, CLASS_WARLOCK, 902, r902))
                    mult += LookupByRank(WarlockApotheosis::CARAPACE_MAX_HP_BONUS, r902);
                value *= static_cast<float>(mult);
                break;
            }
            default:
                break;
        }
    }

    bool Page4EffectStateMgr::IsDruidTreantFrenzyActive(uint32 guidLow) const
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        auto it = _states.find(guidLow);
        if (it == _states.end() || it->second.druidTreantFrenzyDurationMs == 0)
            return false;
        return getMSTimeDiff(it->second.druidTreantFrenzyStartMs, getMSTime()) < it->second.druidTreantFrenzyDurationMs;
    }

    void Page4EffectStateMgr::TriggerDruidTreantFrenzy(Player* druid, uint32 durationMs)
    {
        if (!druid)
            return;
        uint32 const guidLow = druid->GetGUID().GetCounter();
        std::vector<ObjectGuid> treantsCopy;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            Page4PlayerRuntimeState& st = _states[guidLow];
            st.druidTreantFrenzyStartMs = getMSTime();
            st.druidTreantFrenzyDurationMs = durationMs;
            treantsCopy = st.druidAncientTreantSummons;
        }
        for (ObjectGuid const& treantGuid : treantsCopy)
        {
            if (treantGuid.IsEmpty())
                continue;
            if (Creature* treant = ObjectAccessor::GetCreature(*druid, treantGuid))
            {
                if (treant->IsInWorld() && treant->IsAlive())
                    treant->SetFullHealth();
            }
        }
    }

    void Page4EffectStateMgr::MarkDruidSaplingSummon(Player* druid, ObjectGuid summonGuid)
    {
        if (!druid || summonGuid.IsEmpty())
            return;
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        _states[druid->GetGUID().GetCounter()].druidSaplingSummonGuids.insert(summonGuid.GetRawValue());
    }

    bool Page4EffectStateMgr::IsDruidSaplingSummon(uint32 druidGuidLow, ObjectGuid summonGuid) const
    {
        if (summonGuid.IsEmpty())
            return false;
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        auto it = _states.find(druidGuidLow);
        if (it == _states.end())
            return false;
        return it->second.druidSaplingSummonGuids.find(summonGuid.GetRawValue()) != it->second.druidSaplingSummonGuids.end();
    }

    void Page4EffectStateMgr::RefreshWarriorGladiatorStance(Player* player)
    {
        if (!player)
            return;

        uint8 rank = 0;
        bool const shouldBeActive = CheckEffectGuard(player, CLASS_WARRIOR, 101, rank)
            && HasValidWarriorGladiatorWeapons(player);
        if (!shouldBeActive)
        {
            ClearWarriorGladiatorStance(player);
            return;
        }

        GetOrCreateState(player->GetGUID().GetCounter()).warriorStanceActive = true;
        if (IsRegisteredSpell(Page4SpellIds::WARRIOR_GLADIATOR_STANCE)
            && !player->HasAura(Page4SpellIds::WARRIOR_GLADIATOR_STANCE))
        {
            player->AddAura(Page4SpellIds::WARRIOR_GLADIATOR_STANCE, player);
        }
    }

    void Page4EffectStateMgr::ClearWarriorGladiatorStance(Player* player)
    {
        if (!player)
            return;

        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            auto it = _states.find(player->GetGUID().GetCounter());
            if (it != _states.end())
                it->second.warriorStanceActive = false;
        }
        player->RemoveAurasDueToSpell(Page4SpellIds::WARRIOR_GLADIATOR_STANCE);
    }

    void Page4EffectStateMgr::RefreshHunterBeastmasterStance(Player* player)
    {
        if (!player)
            return;

        uint8 rank = 0;
        bool const shouldBeActive = CheckEffectGuard(player, CLASS_HUNTER, 301, rank)
            && HasValidDualWieldMeleeWeapons(player);
        if (!shouldBeActive)
        {
            ClearHunterBeastmasterStance(player);
            return;
        }

        GetOrCreateState(player->GetGUID().GetCounter()).hunterStanceActive = true;
        if (IsRegisteredSpell(Page4SpellIds::HUNTER_BEASTMASTER_STANCE)
            && !player->HasAura(Page4SpellIds::HUNTER_BEASTMASTER_STANCE))
        {
            player->AddAura(Page4SpellIds::HUNTER_BEASTMASTER_STANCE, player);
        }
    }

    void Page4EffectStateMgr::ClearHunterBeastmasterStance(Player* player)
    {
        if (!player)
            return;

        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            auto it = _states.find(player->GetGUID().GetCounter());
            if (it != _states.end())
                it->second.hunterStanceActive = false;
        }
        player->RemoveAurasDueToSpell(Page4SpellIds::HUNTER_BEASTMASTER_STANCE);
    }

    void Page4EffectStateMgr::RefreshRogueBladeDancerStance(Player* player)
    {
        if (!player)
            return;

        uint8 rank = 0;
        bool const shouldBeActive = CheckEffectGuard(player, CLASS_ROGUE, 401, rank)
            && HasValidDualWieldMeleeWeapons(player);
        if (!shouldBeActive)
        {
            ClearRogueBladeDancerStance(player);
            return;
        }

        GetOrCreateState(player->GetGUID().GetCounter()).rogueStanceActive = true;
        if (IsRegisteredSpell(Page4SpellIds::ROGUE_BLADEDANCER_STANCE)
            && !player->HasAura(Page4SpellIds::ROGUE_BLADEDANCER_STANCE))
        {
            player->AddAura(Page4SpellIds::ROGUE_BLADEDANCER_STANCE, player);
        }
        SyncRogueTankStatMods(player);
    }

    void Page4EffectStateMgr::ClearRogueBladeDancerStance(Player* player)
    {
        if (!player)
            return;

        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            auto it = _states.find(player->GetGUID().GetCounter());
            if (it != _states.end())
                it->second.rogueStanceActive = false;
        }
        player->RemoveAurasDueToSpell(Page4SpellIds::ROGUE_BLADEDANCER_STANCE);
        ClearRogueTankStatMods(player);
    }

    void Page4EffectStateMgr::RefreshPriestSeraphimStance(Player* player)
    {
        if (!player)
            return;

        uint8 rank = 0;
        if (!CheckEffectGuard(player, CLASS_PRIEST, 501, rank))
        {
            ClearPriestSeraphimStance(player);
            return;
        }

        // Strict mutual exclusion with Shadowform (15473)
        player->RemoveAurasDueToSpell(PRIEST_SHADOWFORM_SPELL_ID);
        if (IsRegisteredSpell(Page4SpellIds::PRIEST_SERAPHIM_RADIANCE)
            && !player->HasAura(Page4SpellIds::PRIEST_SERAPHIM_RADIANCE))
        {
            player->AddAura(Page4SpellIds::PRIEST_SERAPHIM_RADIANCE, player);
        }
    }

    void Page4EffectStateMgr::ClearPriestSeraphimStance(Player* player)
    {
        if (!player)
            return;
        player->RemoveAurasDueToSpell(Page4SpellIds::PRIEST_SERAPHIM_RADIANCE);
    }

    void Page4EffectStateMgr::RefreshWarlockApotheosisStance(Player* player)
    {
        if (!player)
            return;

        uint8 rank = 0;
        if (!CheckEffectGuard(player, CLASS_WARLOCK, 901, rank))
        {
            ClearWarlockApotheosisStance(player);
            return;
        }

        GetOrCreateState(player->GetGUID().GetCounter()).warlockStanceActive = true;
        if (IsRegisteredSpell(Page4SpellIds::WARLOCK_DARK_APOTHEOSIS)
            && !player->HasAura(Page4SpellIds::WARLOCK_DARK_APOTHEOSIS))
        {
            player->AddAura(Page4SpellIds::WARLOCK_DARK_APOTHEOSIS, player);
        }
        SyncWarlockTankStatMods(player);
    }

    void Page4EffectStateMgr::ClearWarlockApotheosisStance(Player* player)
    {
        if (!player)
            return;

        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            auto it = _states.find(player->GetGUID().GetCounter());
            if (it != _states.end())
                it->second.warlockStanceActive = false;
        }
        player->RemoveAurasDueToSpell(Page4SpellIds::WARLOCK_DARK_APOTHEOSIS);
        ClearWarlockTankStatMods(player);
    }

    bool Page4EffectStateMgr::IsShamanStanceActive(uint32 guidLow) const
    {
        if (Page4PlayerRuntimeState const* state = FindState(guidLow))
            return state->shamanStanceActive;
        return false;
    }

    bool Page4EffectStateMgr::IsWarriorStanceActive(uint32 guidLow) const
    {
        if (Page4PlayerRuntimeState const* state = FindState(guidLow))
            return state->warriorStanceActive;
        return false;
    }

    bool Page4EffectStateMgr::IsHunterStanceActive(uint32 guidLow) const
    {
        if (Page4PlayerRuntimeState const* state = FindState(guidLow))
            return state->hunterStanceActive;
        return false;
    }

    bool Page4EffectStateMgr::IsRogueStanceActive(uint32 guidLow) const
    {
        if (Page4PlayerRuntimeState const* state = FindState(guidLow))
            return state->rogueStanceActive;
        return false;
    }

    bool Page4EffectStateMgr::IsWarlockStanceActive(uint32 guidLow) const
    {
        if (Page4PlayerRuntimeState const* state = FindState(guidLow))
            return state->warlockStanceActive;
        return false;
    }

    void Page4EffectStateMgr::SetStancePollIntervalMs(uint32 intervalMs)
    {
        _stancePollIntervalMs = intervalMs > 0
            ? intervalMs
            : PAGE4_DEFAULT_SHAMAN_STANCE_POLL_INTERVAL_MS;
    }

    void Page4EffectStateMgr::SetStancePollMaxPerTick(uint32 maxPerTick)
    {
        if (maxPerTick < PAGE4_SHAMAN_STANCE_POLL_MAX_PER_TICK_MIN
            || maxPerTick > PAGE4_SHAMAN_STANCE_POLL_MAX_PER_TICK_MAX)
        {
            _stancePollMaxPerTick = PAGE4_DEFAULT_SHAMAN_STANCE_POLL_MAX_PER_TICK;
            return;
        }
        _stancePollMaxPerTick = maxPerTick;
    }

    void Page4EffectStateMgr::OnWorldUpdate(uint32 diff)
    {
        if (!sPage4TalentLedger->IsEnabled())
        {
            // P1-3 fix: undo active temporary stats on in-world players; keep mid-teleport connected players
            // tracked so they are cleanly stripped as soon as IsInWorld() becomes true (only erase if offline)!
            std::vector<uint32> mGuids, bGuids, hGuids, fGuids;
            {
                std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                mGuids.assign(_activeMaelstromArmorGuids.begin(), _activeMaelstromArmorGuids.end());
                bGuids.assign(_activeShamanBlockBuffGuids.begin(), _activeShamanBlockBuffGuids.end());
                hGuids.assign(_activeMageDispelHasteGuids.begin(), _activeMageDispelHasteGuids.end());
                fGuids.assign(_activeDkGhoulFrenzyGuids.begin(), _activeDkGhoulFrenzyGuids.end());
                _stancePollAccumMs = 0;
                _stancePollCursorGuid = 0;
                _pendingRockbiterRecheckGuids.clear();
                _activeEvocationMageGuids.clear();
                _activeRewindFieldMageGuids.clear();
            }
            for (uint32 g : mGuids)
            {
                if (Player* p = ObjectAccessor::FindPlayerByLowGUID(g))
                    SyncShamanMaelstromArmor(p, false);
                else if (!ObjectAccessor::FindConnectedPlayer(ObjectGuid(HighGuid::Player, g)))
                {
                    std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                    _activeMaelstromArmorGuids.erase(g);
                }
            }
            for (uint32 g : bGuids)
            {
                if (Player* p = ObjectAccessor::FindPlayerByLowGUID(g))
                    ClearShamanShieldBlockBuff(p);
                else if (!ObjectAccessor::FindConnectedPlayer(ObjectGuid(HighGuid::Player, g)))
                {
                    std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                    _activeShamanBlockBuffGuids.erase(g);
                }
            }
            for (uint32 g : hGuids)
            {
                if (Player* p = ObjectAccessor::FindPlayerByLowGUID(g))
                    SyncMageDispelHaste(p, false);
                else if (!ObjectAccessor::FindConnectedPlayer(ObjectGuid(HighGuid::Player, g)))
                {
                    std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                    _activeMageDispelHasteGuids.erase(g);
                }
            }
            for (uint32 g : fGuids)
            {
                if (Player* p = ObjectAccessor::FindPlayerByLowGUID(g))
                    ClearDkGhoulFrenzy(p);
                else if (!ObjectAccessor::FindConnectedPlayer(ObjectGuid(HighGuid::Player, g)))
                {
                    std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                    _activeDkGhoulFrenzyGuids.erase(g);
                }
            }
            return;
        }

        uint32 const nowMs = getMSTime();

        // Expire temporary Shaman 707 (6s rank-scaled armor) buffs cleanly; preserve pending expiry while mid-map-transfer!
        std::vector<uint32> expiredMaelstrom;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            constexpr uint32 DURATION_MS = ShamanEarthwarden::MAELSTROM_WAVE_ARMOR_DURATION_SEC * IN_MILLISECONDS;
            for (uint32 guidLow : _activeMaelstromArmorGuids)
            {
                auto stIt = _states.find(guidLow);
                if (stIt == _states.end()
                    || stIt->second.shamanMaelstromArmorStartMs == 0
                    || getMSTimeDiff(stIt->second.shamanMaelstromArmorStartMs, nowMs) >= DURATION_MS)
                {
                    expiredMaelstrom.push_back(guidLow);
                }
            }
        }
        for (uint32 guidLow : expiredMaelstrom)
        {
            if (Player* p = ObjectAccessor::FindPlayerByLowGUID(guidLow))
                SyncShamanMaelstromArmor(p, false);
            else if (!ObjectAccessor::FindConnectedPlayer(ObjectGuid(HighGuid::Player, guidLow)))
            {
                std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                _activeMaelstromArmorGuids.erase(guidLow);
            }
        }

        // Expire temporary Shaman 703 (4s stacked block armor + DR) buffs; preserve across map transfer!
        std::vector<uint32> expiredBlockBuff;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            for (uint32 guidLow : _activeShamanBlockBuffGuids)
            {
                auto stIt = _states.find(guidLow);
                if (stIt == _states.end()
                    || stIt->second.shamanBlockBuffStartMs == 0
                    || getMSTimeDiff(stIt->second.shamanBlockBuffStartMs, nowMs) >= ShamanEarthwarden::SHIELD_PULSE_BUFF_DUR_MS)
                {
                    expiredBlockBuff.push_back(guidLow);
                }
            }
        }
        for (uint32 guidLow : expiredBlockBuff)
        {
            if (Player* p = ObjectAccessor::FindPlayerByLowGUID(guidLow))
                ClearShamanShieldBlockBuff(p);
            else if (!ObjectAccessor::FindConnectedPlayer(ObjectGuid(HighGuid::Player, guidLow)))
            {
                std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                _activeShamanBlockBuffGuids.erase(guidLow);
            }
        }

        // Expire temporary Mage 808 (6s +10% dispel spell haste) buffs; preserve across map transfer!
        std::vector<uint32> expiredDispelHaste;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            for (uint32 guidLow : _activeMageDispelHasteGuids)
            {
                auto stIt = _states.find(guidLow);
                if (stIt == _states.end()
                    || stIt->second.mageDispelHasteStartMs == 0
                    || getMSTimeDiff(stIt->second.mageDispelHasteStartMs, nowMs) >= MageTimeweaver::CHRONO_DISPEL_HASTE_DUR_MS)
                {
                    expiredDispelHaste.push_back(guidLow);
                }
            }
        }
        for (uint32 guidLow : expiredDispelHaste)
        {
            if (Player* p = ObjectAccessor::FindPlayerByLowGUID(guidLow))
                SyncMageDispelHaste(p, false);
            else if (!ObjectAccessor::FindConnectedPlayer(ObjectGuid(HighGuid::Player, guidLow)))
            {
                std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                _activeMageDispelHasteGuids.erase(guidLow);
            }
        }

        // Expire temporary DK 607 (12s Ghoul haste frenzy) buffs cleanly; preserve across map transfer!
        std::vector<uint32> expiredGhoulFrenzy;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            for (uint32 guidLow : _activeDkGhoulFrenzyGuids)
            {
                auto stIt = _states.find(guidLow);
                if (stIt == _states.end()
                    || stIt->second.dkGhoulFrenzyStartMs == 0
                    || getMSTimeDiff(stIt->second.dkGhoulFrenzyStartMs, nowMs) >= DkNecromancer::MASTER_DEAD_FRENZY_DUR_MS)
                {
                    expiredGhoulFrenzy.push_back(guidLow);
                }
            }
        }
        for (uint32 guidLow : expiredGhoulFrenzy)
        {
            if (Player* p = ObjectAccessor::FindPlayerByLowGUID(guidLow))
                ClearDkGhoulFrenzy(p);
            else if (!ObjectAccessor::FindConnectedPlayer(ObjectGuid(HighGuid::Player, guidLow)))
            {
                std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                _activeDkGhoulFrenzyGuids.erase(guidLow);
            }
        }

        // Tick Mage 806 (秘法共鸣) 1s beacon pulses while channeling Evocation (12051)
        std::vector<uint32> evoSnapshot;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            evoSnapshot.assign(_activeEvocationMageGuids.begin(), _activeEvocationMageGuids.end());
        }
        if (!evoSnapshot.empty())
        {
            std::vector<uint32> finished;
            for (uint32 guidLow : evoSnapshot)
            {
                Player* mage = ObjectAccessor::FindPlayerByLowGUID(guidLow);
                if (!mage || !mage->IsInWorld() || !mage->IsAlive())
                {
                    finished.push_back(guidLow);
                    continue;
                }
                Spell const* channeled = mage->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
                if (!channeled || channeled->getState() == SPELL_STATE_FINISHED
                    || !channeled->GetSpellInfo() || !IsMageEvocationSpell(channeled->GetSpellInfo()->Id))
                {
                    finished.push_back(guidLow);
                    continue;
                }
                uint8 r806 = 0;
                if (!CheckEffectGuard(mage, CLASS_MAGE, 806, r806))
                {
                    finished.push_back(guidLow);
                    continue;
                }
                bool tickDue = false;
                {
                    std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                    Page4PlayerRuntimeState& st = _states[guidLow];
                    if (getMSTimeDiff(st.mageEvocationLastTickMs, nowMs) >= 1000u)
                    {
                        st.mageEvocationLastTickMs = nowMs;
                        tickDue = true;
                    }
                }
                if (tickDue && IsRegisteredSpell(Page4SpellIds::MAGE_CONV_HEAL_TRIGGER))
                {
                    double const pct = LookupByRank(MageTimeweaver::EVOCATION_PULSE_MAX_HP_PCT, r806);
                    for (Player* beacon : GetLiveMageBeacons(mage))
                    {
                        int32 pulseHeal = static_cast<int32>(std::lround(static_cast<double>(beacon->GetMaxHealth()) * pct));
                        if (pulseHeal > 0)
                            mage->CastCustomSpell(beacon, Page4SpellIds::MAGE_CONV_HEAL_TRIGGER, &pulseHeal, nullptr, nullptr, true);
                    }
                }
            }
            if (!finished.empty())
            {
                std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                for (uint32 guidLow : finished)
                    _activeEvocationMageGuids.erase(guidLow);
            }
        }

        if (!_pendingRockbiterRecheckGuids.empty())
        {
            std::unordered_set<uint32> pending;
            pending.swap(_pendingRockbiterRecheckGuids);
            for (uint32 guidLow : pending)
            {
                if (Player* p = ObjectAccessor::FindPlayerByLowGUID(guidLow))
                {
                    if (p->IsInWorld())
                        RefreshShamanEarthwardenStance(p);
                }
            }
        }

        if (_activeShamanStanceGuids.empty())
        {
            _stancePollAccumMs = 0;
            _stancePollCursorGuid = 0;
            return;
        }

        uint32 const intervalMs = _stancePollIntervalMs > 0
            ? _stancePollIntervalMs
            : PAGE4_DEFAULT_SHAMAN_STANCE_POLL_INTERVAL_MS;

        _stancePollAccumMs += diff;
        if (_stancePollAccumMs < intervalMs)
            return;

        _stancePollAccumMs %= intervalMs;

        std::size_t const maxPerTick = (_stancePollMaxPerTick >= PAGE4_SHAMAN_STANCE_POLL_MAX_PER_TICK_MIN
            && _stancePollMaxPerTick <= PAGE4_SHAMAN_STANCE_POLL_MAX_PER_TICK_MAX)
            ? static_cast<std::size_t>(_stancePollMaxPerTick)
            : static_cast<std::size_t>(PAGE4_DEFAULT_SHAMAN_STANCE_POLL_MAX_PER_TICK);

        std::size_t const batchLimit = std::min(maxPerTick, _activeShamanStanceGuids.size());
        std::vector<uint32> batchGuids;
        batchGuids.reserve(batchLimit);

        auto it = _activeShamanStanceGuids.upper_bound(_stancePollCursorGuid);
        for (std::size_t scanned = 0; scanned < batchLimit; ++scanned)
        {
            if (it == _activeShamanStanceGuids.end())
                it = _activeShamanStanceGuids.begin();

            batchGuids.push_back(*it);
            _stancePollCursorGuid = *it;
            ++it;
        }

        for (uint32 guidLow : batchGuids)
        {
            Player* player = ObjectAccessor::FindPlayerByLowGUID(guidLow);
            if (!player || !player->IsInWorld())
            {
                _activeShamanStanceGuids.erase(guidLow);
                auto stateIt = _states.find(guidLow);
                if (stateIt != _states.end())
                    stateIt->second.shamanStanceActive = false;
                continue;
            }

            RefreshShamanEarthwardenStance(player);
        }

        if (_activeShamanStanceGuids.empty())
            _stancePollCursorGuid = 0;
    }

    void Page4EffectStateMgr::RegisterMageBeacon(Player* mage, ObjectGuid targetGuid)
    {
        if (!mage || targetGuid.IsEmpty())
            return;

        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        Page4PlayerRuntimeState& state = _states[mage->GetGUID().GetCounter()];
        auto& beacons = state.mageBeacons;
        if (std::find(beacons.begin(), beacons.end(), targetGuid) != beacons.end())
            return;

        // Glyph 85071 (独断回溯雕文): cap active Time Beacons strictly to 1
        std::size_t const maxBeacons = mage->HasAura(85071u) ? 1u : MageTimeweaver::BEACON_MAX_TARGETS;
        while (beacons.size() >= maxBeacons)
            beacons.erase(beacons.begin());

        beacons.push_back(targetGuid);
    }

    void Page4EffectStateMgr::UnregisterMageBeacon(uint32 mageGuidLow, ObjectGuid targetGuid)
    {
        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        auto it = _states.find(mageGuidLow);
        if (it == _states.end())
            return;

        auto& beacons = it->second.mageBeacons;
        beacons.erase(std::remove(beacons.begin(), beacons.end(), targetGuid), beacons.end());
    }

    std::vector<Player*> Page4EffectStateMgr::GetLiveMageBeacons(Player* mage)
    {
        std::vector<Player*> live;
        if (!mage)
            return live;

        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        auto it = _states.find(mage->GetGUID().GetCounter());
        if (it == _states.end())
            return live;

        auto& beacons = it->second.mageBeacons;
        for (auto guidIt = beacons.begin(); guidIt != beacons.end(); )
        {
            Player* target = ObjectAccessor::GetPlayer(*mage, *guidIt);
            bool const valid = target && target->IsInWorld() && target->IsAlive()
                && target->FindMap() == mage->FindMap();
            if (!valid)
            {
                guidIt = beacons.erase(guidIt);
                continue;
            }

            if (IsRegisteredSpell(Page4SpellIds::MAGE_TIME_BEACON)
                && !target->HasAura(Page4SpellIds::MAGE_TIME_BEACON, mage->GetGUID()))
            {
                guidIt = beacons.erase(guidIt);
                continue;
            }

            live.push_back(target);
            ++guidIt;
            if (live.size() >= MageTimeweaver::BEACON_MAX_TARGETS)
                break;
        }
        return live;
    }

    void Page4EffectStateMgr::ClearMageBeacons(Player* mage)
    {
        if (!mage)
            return;

        std::vector<ObjectGuid> beaconsCopy;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            auto it = _states.find(mage->GetGUID().GetCounter());
            if (it == _states.end())
                return;
            beaconsCopy.swap(it->second.mageBeacons);
        }

        for (ObjectGuid const& targetGuid : beaconsCopy)
        {
            if (Player* target = ObjectAccessor::GetPlayer(*mage, targetGuid))
                target->RemoveAurasDueToSpell(Page4SpellIds::MAGE_TIME_BEACON, mage->GetGUID());
        }
    }

    void Page4EffectStateMgr::RegisterFrostboneSummon(Player* dk, ObjectGuid summonGuid)
    {
        if (!dk || summonGuid.IsEmpty())
            return;
        GetOrCreateState(dk->GetGUID().GetCounter()).dkFrostboneSummons.push_back(summonGuid);
    }

    void Page4EffectStateMgr::RegisterEarthElemSummon(Player* shaman, ObjectGuid summonGuid)
    {
        if (!shaman || summonGuid.IsEmpty())
            return;
        GetOrCreateState(shaman->GetGUID().GetCounter()).shamanEarthElemSummons.push_back(summonGuid);
    }

    void Page4EffectStateMgr::RegisterAncientTreantSummon(Player* druid, ObjectGuid summonGuid)
    {
        if (!druid || summonGuid.IsEmpty())
            return;
        GetOrCreateState(druid->GetGUID().GetCounter()).druidAncientTreantSummons.push_back(summonGuid);
    }

    Creature* Page4EffectStateMgr::FindActiveSpiritEarthElem(Player* shaman)
    {
        if (!shaman || !shaman->IsInWorld())
            return nullptr;

        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        auto it = _states.find(shaman->GetGUID().GetCounter());
        if (it == _states.end())
            return nullptr;

        auto& guids = it->second.shamanEarthElemSummons;
        for (auto git = guids.begin(); git != guids.end(); )
        {
            if (git->IsEmpty())
            {
                git = guids.erase(git);
                continue;
            }
            Creature* elem = ObjectAccessor::GetCreature(*shaman, *git);
            if (!elem || !elem->IsInWorld() || !elem->IsAlive() || elem->FindMap() != shaman->FindMap())
            {
                git = guids.erase(git);
                continue;
            }
            return elem;
        }
        return nullptr;
    }

    std::size_t Page4EffectStateMgr::CountLiveAncientTreants(Player* druid)
    {
        if (!druid || !druid->IsInWorld())
            return 0;

        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
        auto it = _states.find(druid->GetGUID().GetCounter());
        if (it == _states.end())
            return 0;

        auto& guids = it->second.druidAncientTreantSummons;
        for (auto git = guids.begin(); git != guids.end(); )
        {
            Creature* treant = !git->IsEmpty() ? ObjectAccessor::GetCreature(*druid, *git) : nullptr;
            if (!treant || !treant->IsInWorld() || !treant->IsAlive() || treant->FindMap() != druid->FindMap())
            {
                it->second.druidSaplingSummonGuids.erase(git->GetRawValue());
                git = guids.erase(git);
            }
            else
                ++git;
        }
        return guids.size();
    }

    void Page4EffectStateMgr::TrimAncientTreantsToCap(Player* druid, std::size_t keepCount)
    {
        if (!druid)
            return;

        (void)CountLiveAncientTreants(druid);
        std::vector<ObjectGuid> toDespawn;
        {
            std::lock_guard<std::recursive_mutex> lock(_stateMutex);
            auto it = _states.find(druid->GetGUID().GetCounter());
            if (it == _states.end())
                return;

            auto& guids = it->second.druidAncientTreantSummons;
            while (guids.size() > keepCount)
            {
                ObjectGuid oldest = guids.front();
                guids.erase(guids.begin());
                it->second.druidSaplingSummonGuids.erase(oldest.GetRawValue());
                toDespawn.push_back(oldest);
            }
        }
        DespawnTrackedSummons(druid, toDespawn);
    }

    void Page4EffectStateMgr::OnPlayerSpellCast(Player* player, Spell* spell)
    {
        if (!player || !spell || !spell->GetSpellInfo())
            return;

        if (!Page4TalentLedgerMgr::ShouldApplyEffects(player))
            return;

        // Re-ensure Page 4 stances for all 6 stance classes on first cast after resurrection/reload
        if (player->IsAlive())
        {
            uint32 const gCheck = player->GetGUID().GetCounter();
            switch (player->getClass())
            {
                case CLASS_WARRIOR: if (!IsWarriorStanceActive(gCheck)) RefreshClassStance(player); break;
                case CLASS_HUNTER:  if (!IsHunterStanceActive(gCheck))  RefreshClassStance(player); break;
                case CLASS_ROGUE:   if (!IsRogueStanceActive(gCheck))   RefreshClassStance(player); break;
                case CLASS_SHAMAN:  if (!IsShamanStanceActive(gCheck))  RefreshClassStance(player); break;
                case CLASS_WARLOCK: if (!IsWarlockStanceActive(gCheck)) RefreshClassStance(player); break;
                case CLASS_PRIEST:  RefreshClassStance(player); break;
                default: break;
            }
        }

        uint32 const spellId = spell->GetSpellInfo()->Id;
        uint32 const guidLow = player->GetGUID().GetCounter();
        uint32 const nowMs   = getMSTime();

        switch (player->getClass())
        {
            case CLASS_SHAMAN:
            {
                if (ContainsSpellIdBinary(SHAMAN_ROCKBITER_WEAPON_SPELL_IDS, spellId))
                {
                    uint8 rank = 0;
                    if (CheckEffectGuard(player, CLASS_SHAMAN, 701, rank))
                    {
                        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                        _pendingRockbiterRecheckGuids.insert(guidLow);
                    }
                    return;
                }
                if (IsShamanEarthTotemSpell(spell->GetSpellInfo()))
                {
                    if (IsShamanStanceActive(guidLow))
                    {
                        SyncShamanTankStatMods(player);
                        player->UpdateMaxHealth();
                    }
                }
                // Node 707 pre-cast read-only snapshot: record if 5 stacks of Maelstrom Weapon (53817) exist
                // BEFORE core consumes charges & TakePower; actual mana refund + 4s armor execute post-TakePower in AllSpellScript::OnSpellCast!
                if (ContainsSpellIdBinary(SHAMAN_HEALING_WAVE_SPELL_IDS, spellId))
                {
                    uint8 r707 = 0;
                    if (IsShamanStanceActive(guidLow) && CheckEffectGuard(player, CLASS_SHAMAN, 707, r707))
                    {
                        if (Aura const* mw = player->GetAura(53817u))
                            if (mw->GetStackAmount() >= ShamanEarthwarden::MAELSTROM_FULL_STACKS)
                                MarkShamanMaelstromWavePending(guidLow, spell);
                    }
                    return;
                }
                if (ContainsSpellIdBinary(SHAMAN_STONECLAW_TOTEM_SPELL_IDS, spellId))
                {
                    uint8 rank = 0;
                    if (!CheckEffectGuard(player, CLASS_SHAMAN, 706, rank))
                        return;
                    if (IsRegisteredSpell(Page4SpellIds::SHAMAN_STONECLAW_BULWARK))
                    {
                        double const ap = std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK));
                        double const coeff = LookupByRank(ShamanEarthwarden::STONECLAW_BULWARK_AP_COEFF, rank);
                        double const capPct = ((player->FindMap() && player->FindMap()->IsBattlegroundOrArena()) || player->IsPvP())
                            ? ShamanEarthwarden::STONECLAW_BULWARK_MAX_HP_PCT_PVP
                            : ShamanEarthwarden::STONECLAW_BULWARK_MAX_HP_PCT_PVE;
                        int32 const absorb = static_cast<int32>(std::lround(std::min(
                            ap * coeff,
                            static_cast<double>(player->GetMaxHealth()) * capPct)));
                        if (absorb > 0)
                        {
                            CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                            args.AddSpellBP0(absorb);
                            player->CastSpell(player, Page4SpellIds::SHAMAN_STONECLAW_BULWARK, args);
                        }
                    }
                    return;
                }
                break;
            }

            case CLASS_WARRIOR:
            {
                if (!IsWarriorStanceActive(guidLow))
                    return;

                // Node 102: Heavy Shield Mastery Rage refund on Shield Slam / Devastate
                if (ContainsSpellIdBinary(WARRIOR_SHIELD_SLAM_SPELL_IDS, spellId)
                    || ContainsSpellIdBinary(WARRIOR_DEVASTATE_SPELL_IDS, spellId))
                {
                    uint8 r102 = 0;
                    if (CheckEffectGuard(player, CLASS_WARRIOR, 102, r102))
                    {
                        player->ModifyPower(POWER_RAGE, LookupByRank(WarriorGladiator::MASTERY_RAGE_REFUND_INTERNAL, r102));
                    }
                }

                // Node 103: Ironblood Footwork on Thunder Clap -> grant Gladiator Onslaught
                if (ContainsSpellIdBinary(WARRIOR_THUNDER_CLAP_SPELL_IDS, spellId))
                {
                    uint8 r103 = 0;
                    if (CheckEffectGuard(player, CLASS_WARRIOR, 103, r103)
                        && IsRegisteredSpell(Page4SpellIds::WARRIOR_GLADIATOR_ONSLAUGHT))
                    {
                        player->CastSpell(player, Page4SpellIds::WARRIOR_GLADIATOR_ONSLAUGHT, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                    }
                }

                // Node 104: Relentless Shield Combo on Devastate / Revenge -> reset Shield Slam CD + 5 Rage (6s ICD); R3 empowers next Shield Slam +20%
                if (ContainsSpellIdBinary(WARRIOR_DEVASTATE_SPELL_IDS, spellId)
                    || ContainsSpellIdBinary(WARRIOR_REVENGE_SPELL_IDS, spellId))
                {
                    uint8 r104 = 0;
                    if (CheckEffectGuard(player, CLASS_WARRIOR, 104, r104))
                    {
                        Page4PlayerRuntimeState& st = GetOrCreateState(guidLow);
                        if (getMSTimeDiff(st.warriorComboResetLastMs, nowMs) >= WarriorGladiator::COMBO_RESET_ICD_MS
                            && roll_chance_f(static_cast<float>(LookupByRank(WarriorGladiator::COMBO_RESET_CHANCE, r104) * 100.0)))
                        {
                            st.warriorComboResetLastMs = nowMs;
                            if (r104 >= 3)
                                st.warriorR3NextShieldSlamEmpowered = true;
                            for (uint32 ssId : WARRIOR_SHIELD_SLAM_SPELL_IDS)
                                player->GetSpellHistory()->ResetCooldown(ssId, true);
                            player->ModifyPower(POWER_RAGE, WarriorGladiator::COMBO_RESET_RAGE_GAIN_INTERNAL);
                        }
                    }
                }
                break;
            }

            case CLASS_PALADIN:
            {
                // Node 201 + 204: Judgement far mana restore + Exorcism cooldown reset
                if (ContainsSpellIdBinary(PALADIN_JUDGEMENT_SPELL_IDS, spellId))
                {
                    uint8 r201 = 0;
                    if (CheckEffectGuard(player, CLASS_PALADIN, 201, r201))
                    {
                        uint32 const maxMana = player->GetMaxPower(POWER_MANA);
                        if (maxMana > 0)
                            player->ModifyPower(POWER_MANA, static_cast<int32>(std::lround(maxMana * PaladinInquisition::JUDGEMENT_FAR_MANA_PCT)));
                    }

                    uint8 r204 = 0;
                    if (CheckEffectGuard(player, CLASS_PALADIN, 204, r204)
                        && roll_chance_f(static_cast<float>(LookupByRank(PaladinInquisition::DISTANT_JUDICATOR_EXO_RESET_CHANCE, r204) * 100.0)))
                    {
                        for (uint32 exoId : PALADIN_EXORCISM_SPELL_IDS)
                            player->GetSpellHistory()->ResetCooldown(exoId, true);
                    }
                }

                // Node 208: Aegis of Conviction on Sacred Shield
                if (spellId == PALADIN_SACRED_SHIELD_SPELL_ID)
                {
                    uint8 r208 = 0;
                    if (CheckEffectGuard(player, CLASS_PALADIN, 208, r208)
                        && IsRegisteredSpell(Page4SpellIds::PALADIN_AEGIS_OF_LIGHT))
                    {
                        Page4PlayerRuntimeState& st = GetOrCreateState(guidLow);
                        if (getMSTimeDiff(st.paladinAegisLastMs, nowMs) >= PaladinInquisition::AEGIS_ICD_MS)
                        {
                            st.paladinAegisLastMs = nowMs;
                            double const sp = GetPaladinEffectiveHolySpellPower(player);
                            int32 const absorb = static_cast<int32>(std::lround(std::min(
                                sp * LookupByRank(PaladinInquisition::AEGIS_SHIELD_SP_COEFF, r208),
                                static_cast<double>(player->GetMaxHealth()) * PaladinInquisition::AEGIS_SHIELD_MAX_HP_CAP)));
                            if (absorb > 0)
                            {
                                CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                                args.AddSpellBP0(absorb);
                                player->CastSpell(player, Page4SpellIds::PALADIN_AEGIS_OF_LIGHT, args);
                            }
                        }
                    }
                }
                break;
            }

            case CLASS_HUNTER:
            {
                if (!IsHunterStanceActive(guidLow))
                    return;

                // Node 305: Pack Echo on Raptor Strike / Mongoose Bite -> reset Kill Command & restore Pet Focus
                if (ContainsSpellIdBinary(HUNTER_RAPTOR_STRIKE_SPELL_IDS, spellId)
                    || ContainsSpellIdBinary(HUNTER_MONGOOSE_BITE_SPELL_IDS, spellId))
                {
                    uint8 r305 = 0;
                    if (CheckEffectGuard(player, CLASS_HUNTER, 305, r305)
                        && r305 <= HunterBeastmaster::PACK_ECHO_RESET_CHANCE.size())
                    {
                        Page4PlayerRuntimeState& st = GetOrCreateState(guidLow);
                        if (getMSTimeDiff(st.hunterPackEchoLastMs, nowMs) >= HunterBeastmaster::PACK_ECHO_ICD_MS
                            && roll_chance_f(static_cast<float>(HunterBeastmaster::PACK_ECHO_RESET_CHANCE[r305 - 1] * 100.0)))
                        {
                            st.hunterPackEchoLastMs = nowMs;
                            player->GetSpellHistory()->ResetCooldown(HUNTER_KILL_COMMAND_SPELL_ID, true);
                            player->GetSpellHistory()->ModifyCooldown(Page4SpellIds::HUNTER_FLANKING_STRIKE, -1500);
                            if (Pet* pet = player->GetPet())
                                pet->ModifyPower(POWER_FOCUS, 15);
                        }
                    }
                }

                // Node 308: Hunter's Counterstrike on Deterrence -> Wild Ward absorb shield + CD reduction
                if (spellId == HUNTER_DETERRENCE_SPELL_ID)
                {
                    uint8 r308 = 0;
                    if (CheckEffectGuard(player, CLASS_HUNTER, 308, r308)
                        && r308 <= HunterBeastmaster::COUNTERSTRIKE_SHIELD_MAX_HP_PCT.size()
                        && IsRegisteredSpell(Page4SpellIds::HUNTER_WILD_WARD))
                    {
                        int32 const absorb = static_cast<int32>(std::lround(
                            static_cast<double>(player->GetMaxHealth()) * HunterBeastmaster::COUNTERSTRIKE_SHIELD_MAX_HP_PCT[r308 - 1]));
                        if (absorb > 0)
                        {
                            CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                            args.AddSpellBP0(absorb);
                            player->CastSpell(player, Page4SpellIds::HUNTER_WILD_WARD, args);
                        }
                    }
                }
                break;
            }

            case CLASS_ROGUE:
            {
                if (!IsRogueStanceActive(guidLow))
                    return;

                // Node 404: Whirling Razor Threat on Fan of Knives -> refund Energy & trigger 83626 Razor Tempest
                if (spellId == ROGUE_FAN_OF_KNIVES_SPELL_ID)
                {
                    uint8 r404 = 0;
                    if (CheckEffectGuard(player, CLASS_ROGUE, 404, r404))
                    {
                        player->ModifyPower(POWER_ENERGY, LookupByRank(RogueBladeDancer::WHIRLING_FOK_ENERGY_REFUND, r404));
                        if (IsRegisteredSpell(Page4SpellIds::ROGUE_RAZOR_TEMPEST))
                            player->CastSpell(player, Page4SpellIds::ROGUE_RAZOR_TEMPEST, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                    }
                }

                // Node 401/405 Wave-2 Unbind: Blade Curtain Ward micro-shield on Finishing Moves (works at R0 baseline too!)
                if (ContainsSpellIdBinary(ROGUE_FINISHER_SPELL_IDS, spellId))
                {
                    uint8 r401 = 0;
                    if (CheckEffectGuard(player, CLASS_ROGUE, 401, r401)
                        && IsRegisteredSpell(Page4SpellIds::ROGUE_BLADE_CURTAIN_WARD))
                    {
                        player->CastSpell(player, Page4SpellIds::ROGUE_BLADE_CURTAIN_WARD, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                    }
                }

                // Node 408: Throat Seal — Kick interrupt or Blade Curtain Ward grants 6s magic DR
                if (spellId == Page4SpellIds::ROGUE_BLADE_CURTAIN_WARD || spellId == 1766u /* Kick */)
                {
                    uint8 r408 = 0;
                    if (CheckEffectGuard(player, CLASS_ROGUE, 408, r408))
                    {
                        bool const grantSeal = (spellId == Page4SpellIds::ROGUE_BLADE_CURTAIN_WARD)
                            || (player->GetVictim() && player->GetVictim()->IsNonMeleeSpellCast(false));
                        if (grantSeal)
                        {
                            Page4PlayerRuntimeState& st = GetOrCreateState(guidLow);
                            st.rogueThroatSealStartMs = nowMs;
                        }
                    }
                }

                // Node 406: Shadow-Step Stagger on Feint -> grant 83627 DR buff & add threat on victim
                if (ContainsSpellIdBinary(ROGUE_FEINT_SPELL_IDS, spellId))
                {
                    uint8 r406 = 0;
                    if (CheckEffectGuard(player, CLASS_ROGUE, 406, r406)
                        && IsRegisteredSpell(Page4SpellIds::ROGUE_SHADOW_STAGGER))
                    {
                        player->CastSpell(player, Page4SpellIds::ROGUE_SHADOW_STAGGER, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                        if (Unit* victim = player->GetVictim())
                            victim->AddThreat(player, 1800.0f, SPELL_SCHOOL_MASK_NORMAL, spell->GetSpellInfo());
                    }
                }

                // Node 407: Blood-Drinking Dance self-heal on Combo Builders (3s ICD, 45% MaxHP/min cap)
                if (ContainsSpellIdBinary(ROGUE_COMBO_BUILDER_SPELL_IDS, spellId))
                {
                    uint8 r407 = 0;
                    if (CheckEffectGuard(player, CLASS_ROGUE, 407, r407))
                    {
                        Page4PlayerRuntimeState& st = GetOrCreateState(guidLow);
                        if (getMSTimeDiff(st.rogueBloodDanceLastMs, nowMs) >= RogueBladeDancer::BLOOD_DANCE_ICD_MS)
                        {
                            uint32 const maxHp = player->GetMaxHealth();
                            if (maxHp > 0)
                            {
                                bool const isPvp = (player->FindMap() && player->FindMap()->IsBattlegroundOrArena()) || player->IsPvP();
                                double req = static_cast<double>(maxHp) * LookupByRank(RogueBladeDancer::BLOOD_DANCE_HEAL_PCT, r407) * (isPvp ? 0.75 : 1.0);
                                double const allowed = st.rogueSelfHealCapTracker.TryConsume(nowMs, req, static_cast<double>(maxHp) * RogueBladeDancer::SELFHEAL_CAP_60S_PCT);
                                if (allowed >= 1.0)
                                {
                                    st.rogueBloodDanceLastMs = nowMs;
                                    player->ModifyHealth(static_cast<int32>(std::lround(allowed)));
                                }
                            }
                        }
                    }
                }
                break;
            }

            case CLASS_PRIEST:
            {
                uint8 r501 = 0;
                if (!CheckEffectGuard(player, CLASS_PRIEST, 501, r501))
                    return;

                if (spellId == PRIEST_SHADOWFORM_SPELL_ID)
                {
                    player->RemoveAurasDueToSpell(PRIEST_SHADOWFORM_SPELL_ID);
                    return;
                }

                // Node 503: Featherlight Aegis on PW:Shield
                if (ContainsSpellIdBinary(PRIEST_PW_SHIELD_SPELL_IDS, spellId))
                {
                    uint8 r503 = 0;
                    if (CheckEffectGuard(player, CLASS_PRIEST, 503, r503)
                        && IsRegisteredSpell(Page4SpellIds::PRIEST_FEATHERLIGHT_WARD))
                    {
                        Page4PlayerRuntimeState& st = GetOrCreateState(guidLow);
                        if (getMSTimeDiff(st.priestFeatherLastMs, nowMs) >= PriestSeraphim::FEATHER_ICD_MS)
                        {
                            st.priestFeatherLastMs = nowMs;
                            int32 const absorb = static_cast<int32>(std::lround(
                                GetPriestEffectiveHolySpellPower(player) * LookupByRank(PriestSeraphim::FEATHER_SHIELD_SP_COEFF, r503)));
                            if (absorb > 0)
                            {
                                CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                                args.AddSpellBP0(absorb);
                                player->CastSpell(player, Page4SpellIds::PRIEST_FEATHERLIGHT_WARD, args);
                            }
                        }
                    }
                }

                // Node 505: Inquisitorial Penance resets Seraphic Spear CD
                if (ContainsSpellIdBinary(PRIEST_PENANCE_DMG_SPELL_IDS, spellId))
                {
                    uint8 r505 = 0;
                    if (CheckEffectGuard(player, CLASS_PRIEST, 505, r505)
                        && roll_chance_f(static_cast<float>(LookupByRank(PriestSeraphim::PENANCE_RESET_SPEAR_CHANCE, r505) * 100.0)))
                    {
                        player->GetSpellHistory()->ResetCooldown(Page4SpellIds::PRIEST_SERAPHIC_SPEAR, true);
                    }
                }
                break;
            }

            case CLASS_MAGE:
            {
                // P1-1 fix: snapshot dispellable Curse count strictly BEFORE core Spell::handle_immediate() (Spell.cpp:4243)
                // runs native 1-Curse EffectDispel on 83126, so OnSpellCast (:4296) knows exact native removals!
                if (spellId == Page4SpellIds::MAGE_CHRONO_PURIFY)
                {
                    uint8 r808 = 0;
                    if (CheckEffectGuard(player, CLASS_MAGE, 808, r808))
                    {
                        uint32 preCurses = 0;
                        if (Unit* dispelTarget = spell->m_targets.GetUnitTarget())
                        {
                            if (dispelTarget->IsAlive() && player->IsFriendlyTo(dispelTarget))
                            {
                                DispelChargesList preList;
                                dispelTarget->GetDispellableAuraList(
                                    player, SpellInfo::GetDispelMask(DISPEL_CURSE), preList, spell->GetSpellInfo());
                                for (auto const& entry : preList)
                                    preCurses += entry.second;
                            }
                        }
                        std::lock_guard<std::recursive_mutex> lock(_stateMutex);
                        Page4PlayerRuntimeState& st = _states[guidLow];
                        st.mageChronoPurifySpell = spell;
                        st.mageChronoPurifyPreCurseCount = preCurses;
                    }
                }
                break;
            }

            case CLASS_WARLOCK:
            {
                if (!IsWarlockStanceActive(guidLow))
                    return;

                // Node 906: Shadow Ward reduces Fel Soul Ward CD by 3s
                if (ContainsSpellIdBinary(WARLOCK_SHADOW_WARD_SPELL_IDS, spellId))
                {
                    uint8 r906 = 0;
                    if (CheckEffectGuard(player, CLASS_WARLOCK, 906, r906))
                        player->GetSpellHistory()->ModifyCooldown(Page4SpellIds::WARLOCK_FEL_SOUL_WARD, -3000);
                }
                break;
            }

            case CLASS_DRUID:
            {
                // Node 1102 Wave-2 Rework: Overgrown Roots — every 3rd Wrath cuts remaining Call Ancient Grove CD by 30/40/50% + restores 2/3/4% mana!
                if (ContainsSpellIdBinary(DRUID_WRATH_SPELL_IDS, spellId))
                {
                    uint8 r1102 = 0;
                    if (CheckEffectGuard(player, CLASS_DRUID, 1102, r1102))
                    {
                        Page4PlayerRuntimeState& st = GetOrCreateState(guidLow);
                        ++st.druidWrathCount;
                        if (st.druidWrathCount >= DruidGrovekeeper::ROOTS_WRATH_THRESHOLD)
                        {
                            st.druidWrathCount = 0;
                            uint32 const remCdMs = player->GetSpellHistory()->GetRemainingCooldown(Page4SpellIds::DRUID_CALL_ANCIENT_GROVE);
                            if (remCdMs > 0)
                            {
                                int32 const cutMs = static_cast<int32>(std::lround(
                                    static_cast<double>(remCdMs) * LookupByRank(DruidGrovekeeper::ROOTS_CD_REDUCE_PCT, r1102)));
                                if (cutMs > 0)
                                    player->GetSpellHistory()->ModifyCooldown(Page4SpellIds::DRUID_CALL_ANCIENT_GROVE, -cutMs);
                            }
                            uint32 const maxMana = player->GetMaxPower(POWER_MANA);
                            if (maxMana > 0)
                            {
                                player->ModifyPower(POWER_MANA, static_cast<int32>(std::lround(
                                    static_cast<double>(maxMana) * LookupByRank(DruidGrovekeeper::ROOTS_MANA_PCT, r1102))));
                            }
                        }
                    }
                }
                break;
            }

            default:
                break;
        }
    }

    ShamanBossCritIsolationInput Page4EffectStateMgr::BuildCritIsolationInput(
        Unit const* attacker, Unit const* victim, Page4CritAttackKind attackKind)
    {
        ShamanBossCritIsolationInput in;
        in.attackKind = attackKind;
        if (!attacker || !victim)
            return in;

        in.attackerIsPlayer = attacker->IsPlayer();
        in.attackerIsPlayerControlled = attacker->IsControlledByPlayer();
        in.attackerEffectiveLevel = attacker->getLevelForTarget(victim);

        if (Creature const* creature = attacker->ToCreature())
            in.attackerIsCreatureBoss = creature->isWorldBoss() || creature->IsDungeonBoss();

        if (Map const* map = victim->FindMap())
        {
            in.victimInInstance = map->IsDungeon() || map->IsRaid();
            in.isPvpContext = map->IsBattlegroundOrArena();
        }

        if (attacker->IsPlayer() || (attacker->IsPvP() && victim->IsPvP()))
            in.isPvpContext = true;

        return in;
    }

    // =========================================================================
    // UnitScript: All-10-Class Damage Mitigation, Trade-off Penalties, Threat & Healing
    // =========================================================================
    class Page4TalentUnitScript : public UnitScript
    {
    public:
        Page4TalentUnitScript()
            : UnitScript("Page4TalentUnitScript", true, {
                UNITHOOK_ON_DAMAGE,
                UNITHOOK_MODIFY_SPELL_DAMAGE_TAKEN,
                UNITHOOK_MODIFY_MELEE_DAMAGE,
                UNITHOOK_MODIFY_PERIODIC_DAMAGE_AURAS_TICK,
                UNITHOOK_MODIFY_HEAL_RECEIVED,
                UNITHOOK_ON_BEFORE_ROLL_MELEE_OUTCOME_AGAINST,
                UNITHOOK_ON_AURA_APPLY
            })
        {
        }

        uint32 DealDamage(Unit* attacker, Unit* target, uint32 damage, DamageEffectType damagetype) override
        {
            // P1-2 fix: Node 707 guaranteed 2s Maelstrom Weapon stack strictly on confirmed DIRECT_DAMAGE melee hits
            // (excludes Miss/Dodge/Parry AND excludes close-range spells / DoTs)!
            if (damage > 0 && damagetype == DIRECT_DAMAGE && attacker && target && attacker != target)
            {
                if (Player* vicShaman = target->ToPlayer())
                {
                    if (vicShaman->getClass() == CLASS_SHAMAN)
                    {
                        uint32 const vicGuid = vicShaman->GetGUID().GetCounter();
                        uint8 r707 = 0;
                        if (sPage4EffectState->IsShamanStanceActive(vicGuid)
                            && Page4EffectStateMgr::CheckEffectGuard(vicShaman, CLASS_SHAMAN, 707, r707))
                        {
                            uint32 const nowMs = getMSTime();
                            Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(vicGuid);
                            if (getMSTimeDiff(st.shamanMaelstromHitLastMs, nowMs) >= ShamanEarthwarden::MAELSTROM_HIT_PROC_ICD_MS)
                            {
                                st.shamanMaelstromHitLastMs = nowMs;
                                if (Aura* mw = vicShaman->GetAura(53817u))
                                {
                                    if (mw->GetStackAmount() < ShamanEarthwarden::MAELSTROM_FULL_STACKS)
                                        mw->ModStackAmount(1);
                                    else
                                        mw->RefreshDuration();
                                }
                                else
                                {
                                    vicShaman->AddAura(53817u, vicShaman);
                                }
                            }
                        }
                    }
                }
            }
            return damage;
        }

        void OnAuraApply(Unit* /*unit*/, Aura* aura) override
        {
            if (!aura)
                return;
            uint32 const auraId = aura->GetId();

            // Zero out unconditional DBC Aura 187 (-6% crit) on ALL 3 new tank stances (83221/83621/83821)
            // so PvP / open-world / non-83 attackers NEVER suffer crit distortion; Lv83 Boss melee -5.6% is enforced in OnBeforeRollMeleeOutcomeAgainst!
            if (auraId == Page4SpellIds::SHAMAN_EARTHWARDEN_STANCE
                || auraId == Page4SpellIds::ROGUE_BLADEDANCER_STANCE
                || auraId == Page4SpellIds::WARLOCK_DARK_APOTHEOSIS)
            {
                if (AuraEffect* eff0 = aura->GetEffect(EFFECT_0))
                    if (eff0->GetAuraType() == SPELL_AURA_MOD_ATTACKER_MELEE_CRIT_CHANCE && eff0->GetAmount() != 0)
                        eff0->ChangeAmount(0);
            }
            // Wave-2 Node 1110 Rework: extend Ironbark Sanctuary (84124) duration 10s -> 20s cleanly (zero DBC edit)
            else if (auraId == Page4SpellIds::DRUID_IRONBARK_SANCTUARY)
            {
                int32 const durMs = static_cast<int32>(DruidGrovekeeper::IRONBARK_DURATION_MS);
                if (aura->GetMaxDuration() < durMs)
                    aura->SetMaxDuration(durMs);
                if (aura->GetDuration() < durMs)
                    aura->SetDuration(durMs);
            }
            // Wave-2 Node 610 Rework: soften Soul Exhaustion (83026) slow from -15% to -8%
            else if (auraId == Page4SpellIds::DK_SOUL_EXHAUSTION)
            {
                if (AuraEffect* eff0 = aura->GetEffect(EFFECT_0))
                    if (eff0->GetAuraType() == SPELL_AURA_MOD_DECREASE_SPEED)
                        eff0->ChangeAmount(-static_cast<int32>(std::lround(DkNecromancer::SOUL_EXHAUSTION_SPEED_PENALTY * 100.0)));
            }
        }

        void OnBeforeRollMeleeOutcomeAgainst(Unit const* attacker, Unit const* victim, WeaponAttackType /*attType*/,
            int32& /*attackerMaxSkillValueForLevel*/, int32& /*victimMaxSkillValueForLevel*/,
            int32& /*attackerWeaponSkill*/, int32& /*victimDefenseSkill*/,
            int32& crit_chance, int32& /*miss_chance*/, int32& /*dodge_chance*/, int32& parry_chance, int32& /*block_chance*/) override
        {
            Player const* vicPlayer = victim ? victim->ToPlayer() : nullptr;
            if (!vicPlayer)
                return;

            // DK Node 601: Necromancer trade-off (-8% parry chance)
            if (vicPlayer->getClass() == CLASS_DEATH_KNIGHT && vicPlayer->HasAura(Page4SpellIds::DK_PASSIVE_AURA_IDS[0]))
            {
                int32 const penalty = static_cast<int32>(std::lround(DkNecromancer::PARRY_PENALTY * 10000.0));
                parry_chance = std::max<int32>(0, parry_chance - penalty);
            }

            // Unified Lv83 instance Boss MELEE crit isolation (-5.6%) across ALL 3 new tank stances:
            // Shaman 83221, Rogue 83621, Warlock 83821 (zero PvP / open-world / non-boss side effects!)
            uint32 const vicGuid = vicPlayer->GetGUID().GetCounter();
            bool const hasTankBossCritImmunity =
                (vicPlayer->getClass() == CLASS_SHAMAN
                    && vicPlayer->HasAura(Page4SpellIds::SHAMAN_EARTHWARDEN_STANCE)
                    && sPage4EffectState->IsShamanStanceActive(vicGuid))
                || (vicPlayer->getClass() == CLASS_ROGUE
                    && vicPlayer->HasAura(Page4SpellIds::ROGUE_BLADEDANCER_STANCE)
                    && sPage4EffectState->IsRogueStanceActive(vicGuid))
                || (vicPlayer->getClass() == CLASS_WARLOCK
                    && vicPlayer->HasAura(Page4SpellIds::WARLOCK_DARK_APOTHEOSIS)
                    && sPage4EffectState->IsWarlockStanceActive(vicGuid));

            if (hasTankBossCritImmunity)
            {
                ShamanBossCritIsolationInput const in = Page4EffectStateMgr::BuildCritIsolationInput(
                    attacker, victim, Page4CritAttackKind::MELEE);
                double const allowedRedPct = ComputeShamanEffectiveCritReductionPct(in, 0.0, 6.0);
                if (allowedRedPct > 0.0)
                {
                    int32 const reduce = static_cast<int32>(std::lround(allowedRedPct * 100.0));
                    crit_chance = std::max<int32>(0, crit_chance - reduce);
                }
            }
        }

        void OnDamage(Unit* attacker, Unit* victim, uint32& damage) override
        {
            thread_local bool s_inPage4OnDamage = false;
            if (s_inPage4OnDamage || damage == 0 || !victim)
                return;

            struct ReentrancyReset
            {
                bool& flag;
                ~ReentrancyReset() { flag = false; }
            };

            // 1) Confirmed-hit player threat multipliers (outgoing tank DPS caps now applied PRE-LOG in ModifyMelee/Spell/Periodic!)
            Player* atkPlayer = attacker ? attacker->ToPlayer() : nullptr;
            if (atkPlayer && !victim->IsPlayer())
            {
                uint32 const atkGuid = atkPlayer->GetGUID().GetCounter();
                if (atkPlayer->getClass() == CLASS_SHAMAN && sPage4EffectState->IsShamanStanceActive(atkGuid))
                {
                    double const threatMult = ClampThreatMultiplier(
                        ShamanEarthwarden::THREAT_MULT_BASE,
                        GetRuntimeCoefficients().shamanThreatMultCap);
                    if (threatMult > 1.0)
                    {
                        float const extraThreat = static_cast<float>(damage * (threatMult - 1.0));
                        victim->AddThreat(atkPlayer, extraThreat, SPELL_SCHOOL_MASK_NORMAL, nullptr);
                    }
                }
                else if (atkPlayer->getClass() == CLASS_ROGUE && sPage4EffectState->IsRogueStanceActive(atkGuid))
                {
                    float const extraThreat = static_cast<float>(damage * (RogueBladeDancer::THREAT_MULT_BASE - 1.0));
                    victim->AddThreat(atkPlayer, extraThreat, SPELL_SCHOOL_MASK_NORMAL, nullptr);
                }
                else if (atkPlayer->getClass() == CLASS_WARLOCK && sPage4EffectState->IsWarlockStanceActive(atkGuid))
                {
                    float const extraThreat = static_cast<float>(damage * (WarlockApotheosis::THREAT_MULT_BASE - 1.0));
                    victim->AddThreat(atkPlayer, extraThreat, SPELL_SCHOOL_MASK_SHADOW, nullptr);
                }
                else if (atkPlayer->getClass() == CLASS_WARRIOR && sPage4EffectState->IsWarriorStanceActive(atkGuid))
                {
                    // Gladiator Warrior relinquishes tank threat (-35% threat)
                    float const reduceThreat = -static_cast<float>(damage * WarriorGladiator::STANCE_THREAT_REDUCTION);
                    victim->AddThreat(atkPlayer, reduceThreat, SPELL_SCHOOL_MASK_NORMAL, nullptr);
                }
            }

            // 2) Druid 84124 Ironbark Sanctuary thorns reflection on confirmed hits (50% DR already applied PRE-LOG!)
            if (Aura const* ironbark = victim->GetAura(Page4SpellIds::DRUID_IRONBARK_SANCTUARY))
            {
                Player* casterDruid = ObjectAccessor::GetPlayer(*victim, ironbark->GetCasterGUID());
                bool const sameMapCaster = casterDruid && casterDruid->IsInWorld() && casterDruid->FindMap() == victim->FindMap();
                if (sameMapCaster && attacker && attacker != victim && attacker->IsAlive())
                {
                    uint32 const nowMs = getMSTime();
                    Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(casterDruid->GetGUID().GetCounter());
                    if (getMSTimeDiff(st.druidIronbarkReflectLastMs, nowMs) >= 1000
                        && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::DRUID_SPORE_DETONATION))
                    {
                        st.druidIronbarkReflectLastMs = nowMs;
                        int32 const thornsDmg = static_cast<int32>(std::lround(
                            std::max(0, casterDruid->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_NATURE))
                            * DruidGrovekeeper::IRONBARK_THORNS_SP_COEFF));
                        if (thornsDmg > 0)
                        {
                            s_inPage4OnDamage = true;
                            ReentrancyReset guard{ s_inPage4OnDamage };
                            CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                            args.AddSpellBP0(thornsDmg);
                            casterDruid->CastSpell(attacker, Page4SpellIds::DRUID_SPORE_DETONATION, args);
                        }
                    }
                }
            }

            Player* vicPlayer = victim->ToPlayer();
            if (!vicPlayer || damage == 0)
                return;

            uint32 const vicGuid = vicPlayer->GetGUID().GetCounter();
            uint32 const nowMs   = getMSTime();

            switch (vicPlayer->getClass())
            {
                case CLASS_SHAMAN:
                {
                    bool const stanceActive = sPage4EffectState->IsShamanStanceActive(vicGuid);
                    Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
                    bool const hasTitan = vicPlayer->HasAura(Page4SpellIds::SHAMAN_TITAN_ROCK);

                    // Node 705: Self Earth Shield on-hit self-heal (DR already applied PRE-LOG!)
                    uint8 r705 = 0;
                    if (vicPlayer->HasAura(Page4SpellIds::SHAMAN_SELF_EARTH_SHIELD)
                        && Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_SHAMAN, 705, r705))
                    {
                        Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(vicGuid);
                        if (getMSTimeDiff(st.shamanSelfEarthShieldLastMs, nowMs) >= ShamanEarthwarden::SELF_EARTH_SHIELD_ICD_MS)
                        {
                            uint32 const maxHp = vicPlayer->GetMaxHealth();
                            if (maxHp > 0)
                            {
                                double const sp = static_cast<double>(std::max(0, vicPlayer->SpellBaseHealingBonusDone(SPELL_SCHOOL_MASK_NATURE)));
                                double const ap = static_cast<double>(std::max(0.0f, vicPlayer->GetTotalAttackPowerValue(BASE_ATTACK)));
                                double rawHeal = (sp + ap * ShamanEarthwarden::SELF_EARTH_SHIELD_AP_RATIO)
                                    * LookupByRank(ShamanEarthwarden::SELF_EARTH_SHIELD_HEAL_COEFF, r705);
                                // Glyph 85062 (大地反刺雕文 Wave-2 3x scale): -20% Self Earth Shield heal in exchange for 45% reflect + 5% mana
                                if (Page4Glyphs::IsGlyphActive(vicPlayer, 85062u))
                                    rawHeal *= 0.80;
                                if (IsPvpCombatContext(attacker, vicPlayer))
                                    rawHeal *= coeffs.shamanTankHealPvpMult;
                                double const cap60s = static_cast<double>(maxHp) * coeffs.shamanSelfHealCap60sPct;
                                double const allowed = st.shamanSelfHealCapTracker.TryConsume(nowMs, rawHeal, cap60s);
                                if (allowed >= 1.0)
                                {
                                    st.shamanSelfEarthShieldLastMs = nowMs;
                                    vicPlayer->ModifyHealth(static_cast<int32>(std::lround(allowed)));
                                }
                            }
                        }
                    }

                    // Node 709: Titan Rock rock-spike retaliation threat (DR already applied PRE-LOG!)
                    if (hasTitan && stanceActive)
                    {
                        Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(vicGuid);
                        if (getMSTimeDiff(st.shamanTitanSpikeLastMs, nowMs) >= 1500u)
                        {
                            st.shamanTitanSpikeLastMs = nowMs;
                            std::list<Unit*> enemies;
                            Acore::AnyUnfriendlyUnitInObjectRangeCheck check(vicPlayer, vicPlayer, 8.0f);
                            Acore::UnitListSearcher<Acore::AnyUnfriendlyUnitInObjectRangeCheck> searcher(vicPlayer, enemies, check);
                            Cell::VisitObjects(vicPlayer, searcher, 8.0f);
                            uint32 hitCount = 0;
                            float const spikeThreat = static_cast<float>((450.0 + std::max(0.0f, vicPlayer->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.25)
                                * ShamanEarthwarden::TANK_DPS_RATIO_CAP * 2.0);
                            for (Unit* e : enemies)
                            {
                                if (!e || !e->IsAlive() || e->IsPlayer())
                                    continue;
                                e->AddThreat(vicPlayer, spikeThreat, SPELL_SCHOOL_MASK_NATURE, nullptr);
                                if (++hitCount >= coeffs.shamanAoeTargetCap)
                                    break;
                            }
                        }
                    }

                    uint8 rank = 0;
                    if (!Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_SHAMAN, 710, rank))
                        break;

                    Creature* elem = sPage4EffectState->FindActiveSpiritEarthElem(vicPlayer);
                    if (!elem || !elem->IsAlive() || elem == victim)
                        break;

                    bool const isPvp = IsPvpCombatContext(attacker, vicPlayer);
                    uint32 const split = ComputeSpiritEarthElemSplitDamage(damage, isPvp, elem->GetHealth());
                    if (split > 0)
                    {
                        damage -= split;
                        s_inPage4OnDamage = true;
                        ReentrancyReset guard{ s_inPage4OnDamage };
                        Unit::DealDamage(attacker, elem, split, nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL, nullptr, false);
                    }
                    break;
                }

                case CLASS_ROGUE:
                {
                    if (!sPage4EffectState->IsRogueStanceActive(vicGuid))
                        break;

                    // Node 403: Riposte Flow Energy restore + threat on incoming hit (2s ICD)
                    uint8 r403 = 0;
                    if (Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_ROGUE, 403, r403))
                    {
                        Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(vicGuid);
                        if (getMSTimeDiff(st.rogueRiposteLastMs, nowMs) >= RogueBladeDancer::RIPOSTE_ICD_MS)
                        {
                            st.rogueRiposteLastMs = nowMs;
                            vicPlayer->ModifyPower(POWER_ENERGY, LookupByRank(RogueBladeDancer::RIPOSTE_ENERGY_GAIN, r403));
                            if (attacker && !attacker->IsPlayer())
                                attacker->AddThreat(vicPlayer, 650.0f, SPELL_SCHOOL_MASK_NORMAL, nullptr);
                        }
                    }
                    break;
                }

                case CLASS_WARLOCK:
                {
                    if (!sPage4EffectState->IsWarlockStanceActive(vicGuid))
                        break;

                    // Node 903 Wave-2 Rework: Felblood Surge — mana restore (2s ICD) + 3s +5% DR window!
                    uint8 r903 = 0;
                    if (Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_WARLOCK, 903, r903))
                    {
                        Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(vicGuid);
                        st.warlockFelbloodDrStartMs = nowMs;
                        if (getMSTimeDiff(st.warlockFelbloodLastMs, nowMs) >= WarlockApotheosis::FELBLOOD_ICD_MS)
                        {
                            uint32 const maxMana = vicPlayer->GetMaxPower(POWER_MANA);
                            if (maxMana > 0)
                            {
                                double const req = static_cast<double>(maxMana) * LookupByRank(WarlockApotheosis::FELBLOOD_MANA_PCT, r903);
                                double const allowed = st.warlockManaCapTracker.TryConsume(nowMs, req, static_cast<double>(maxMana) * WarlockApotheosis::MANA_CAP_60S_PCT);
                                if (allowed >= 1.0)
                                {
                                    st.warlockFelbloodLastMs = nowMs;
                                    vicPlayer->ModifyPower(POWER_MANA, static_cast<int32>(std::lround(allowed)));
                                }
                            }
                        }
                    }
                    break;
                }

                case CLASS_DRUID:
                {
                    // Node 1103 Wave-2 Rework: melee hit under Barkskin/Thorns reflects 20/35/50% SP (capped <=3% MaxHP/s, 1.5s ICD) & resets Spore ICD!
                    uint8 r1103 = 0;
                    if (attacker && attacker != vicPlayer && attacker->IsAlive() && attacker->IsWithinMeleeRange(vicPlayer)
                        && Page4EffectStateMgr::CheckEffectGuard(vicPlayer, CLASS_DRUID, 1103, r1103))
                    {
                        bool hasBarkOrThorns = vicPlayer->HasAura(DRUID_BARKSKIN_SPELL_ID);
                        if (!hasBarkOrThorns)
                        {
                            for (uint32 thId : DRUID_THORNS_SPELL_IDS)
                            {
                                if (vicPlayer->HasAura(thId))
                                {
                                    hasBarkOrThorns = true;
                                    break;
                                }
                            }
                        }
                        if (hasBarkOrThorns)
                        {
                            Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(vicGuid);
                            if (getMSTimeDiff(st.druidBrambleReflectLastMs, nowMs) >= DruidGrovekeeper::BRAMBLE_REFLECT_ICD_MS)
                            {
                                st.druidBrambleReflectLastMs = nowMs;
                                st.druidSporeLastMs = 0; // primes instant Spore Detonation on next Wrath!
                                uint32 const rawReflect = static_cast<uint32>(std::lround(
                                    std::max(0, vicPlayer->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_NATURE))
                                    * LookupByRank(DruidGrovekeeper::BRAMBLE_THORNS_SP_COEFF, r1103)));
                                if (rawReflect > 0)
                                {
                                    s_inPage4OnDamage = true;
                                    ReentrancyReset guard{ s_inPage4OnDamage };
                                    Page4Glyphs::DealCappedReflectSubDamage(vicPlayer, attacker, 85482u, rawReflect);
                                }
                            }
                        }
                    }
                    break;
                }

                default:
                    break;
            }

            // 3) Mage Node 810 (永恒时空锚点 83128): Fatal damage cheat-death -> restore to 35% MaxHP & apply 60s 83129 Temporal Exhaustion
            if (damage > 0 && damage >= vicPlayer->GetHealth()
                && vicPlayer->HasAura(Page4SpellIds::MAGE_ETERNAL_ANCHOR)
                && !vicPlayer->HasAura(Page4SpellIds::MAGE_TEMPORAL_EXHAUSTION))
            {
                damage = 0;
                uint32 const restoreHp = std::max<uint32>(1u, static_cast<uint32>(std::lround(
                    static_cast<double>(vicPlayer->GetMaxHealth()) * MageTimeweaver::ETERNAL_ANCHOR_RESTORE_HP_PCT)));
                if (vicPlayer->GetHealth() < restoreHp)
                    vicPlayer->SetHealth(restoreHp);
                vicPlayer->RemoveAurasDueToSpell(Page4SpellIds::MAGE_ETERNAL_ANCHOR);
                if (Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::MAGE_TEMPORAL_EXHAUSTION))
                    vicPlayer->CastSpell(vicPlayer, Page4SpellIds::MAGE_TEMPORAL_EXHAUSTION, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                return;
            }

            // 4) Record post-mitigation player damage for Mage 805 (Wound Rewind) & 809 (Rewind Field)
            if (damage > 0)
            {
                sPage4EffectState->RecordPlayerIncomingDamage(vicPlayer, damage, nowMs);
                sPage4EffectState->RecordMageRewindFieldDamage(vicPlayer, damage);
            }
        }

        void ModifyPeriodicDamageAurasTick(Unit* target, Unit* attacker, uint32& damage, SpellInfo const* spellInfo) override
        {
            if (damage == 0 || !target || !spellInfo)
                return;
            // AzerothCore HandlePeriodicHealAurasTick also invokes ModifyPeriodicDamageAurasTick — strictly reject HoTs!
            bool const isPeriodicDamageSpell = spellInfo->HasAura(SPELL_AURA_PERIODIC_DAMAGE)
                || spellInfo->HasAura(SPELL_AURA_PERIODIC_DAMAGE_PERCENT)
                || spellInfo->HasAura(SPELL_AURA_PERIODIC_LEECH);
            if (!isPeriodicDamageSpell)
                return;
            if ((spellInfo->HasAura(SPELL_AURA_PERIODIC_HEAL) || spellInfo->HasAura(SPELL_AURA_OBS_MOD_HEALTH))
                && (!attacker || attacker == target || attacker->IsFriendlyTo(target)))
                return;

            ApplyPreLogOutgoingTankCap(attacker, target, damage);
            ApplyPreLogIncomingMitigation(target, damage, spellInfo->GetSchoolMask());
        }

        void ModifySpellDamageTaken(Unit* target, Unit* attacker, int32& damage, SpellInfo const* spellInfo) override
        {
            if (damage <= 0 || !attacker || !spellInfo)
                return;

            // Guaranteed pre-log / pre-absorb Tank DPS Cap & Incoming DR finalizer across ALL early returns & pet/NPC attackers!
            // Respects Page4Glyphs::IsInGlyphProportionalSubSpell so proportional-to-parent-damage glyph sub-spells
            // (e.g. 85066 Chain Lightning overload) NEVER get double-capped by 0.55 or double-mitigated on the same target!
            struct PreLogSpellDamageFinalizer
            {
                Unit* attacker;
                Unit* target;
                int32& damage;
                SpellSchoolMask schoolMask;
                ~PreLogSpellDamageFinalizer()
                {
                    if (damage > 0 && target)
                    {
                        uint32 uDmg = static_cast<uint32>(damage);
                        bool skipTargetMit = false;
                        bool const isPropSub = Page4Glyphs::IsInGlyphProportionalSubSpell(target->GetGUID(), skipTargetMit);
                        if (!isPropSub)
                            ApplyPreLogOutgoingTankCap(attacker, target, uDmg);
                        if (!(isPropSub && skipTargetMit))
                            ApplyPreLogIncomingMitigation(target, uDmg, schoolMask);
                        damage = static_cast<int32>(uDmg);
                    }
                }
            } finalizer{ attacker, target, damage, spellInfo->GetSchoolMask() };

            Player* player = attacker->ToPlayer();
            if (!player)
                return;

            uint32 const spellId = spellInfo->Id;
            uint32 const guidLow = player->GetGUID().GetCounter();
            uint32 const nowMs   = getMSTime();

            switch (player->getClass())
            {
                case CLASS_DEATH_KNIGHT:
                {
                    uint8 r601 = 0;
                    if (!Page4EffectStateMgr::CheckEffectGuard(player, CLASS_DEATH_KNIGHT, 601, r601))
                        return;

                    // Node 601 PvP total spell damage trade-off (-10%)
                    if (IsPvpCombatContext(player, target))
                        damage = static_cast<int32>(std::lround(static_cast<double>(damage) * (1.0 - DkNecromancer::PVP_TOTAL_DMG_PENALTY)));

                    bool const isBoneOrCoil = (spellId == Page4SpellIds::DK_BONE_BOLT)
                        || ContainsSpellIdBinary(DK_DEATH_COIL_SPELL_IDS, spellId);
                    if (!isBoneOrCoil)
                        return;

                    double mult = 1.0;

                    // Node 603 Wave-2 Rework: Brittle Bone (+5%/10%/15% dmg on Frost Fever OR Brittle Bone OR impaired — 100% Boss-usable!)
                    uint8 r603 = 0;
                    if (target && Page4EffectStateMgr::CheckEffectGuard(player, CLASS_DEATH_KNIGHT, 603, r603))
                    {
                        bool const eligible = target->HasAura(Page4SpellIds::DK_BRITTLE_BONE, player->GetGUID())
                            || target->HasAura(Page4SpellIds::DK_FROST_FEVER, player->GetGUID())
                            || target->HasUnitState(UNIT_STATE_ROOT)
                            || target->HasAuraType(SPELL_AURA_MOD_DECREASE_SPEED);
                        if (eligible)
                            mult *= (1.0 + LookupByRank(DkNecromancer::BRITTLE_BONE_BONUS_DMG, r603));
                    }

                    // Node 608: Frost Soulfire (+2%/4%/6%/9%/12% Bone Bolt & Death Coil damage)
                    uint8 r608 = 0;
                    if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_DEATH_KNIGHT, 608, r608))
                    {
                        constexpr std::array<double, 5> DK_SOULFIRE_DMG_BONUS = { 0.02, 0.04, 0.06, 0.09, 0.12 };
                        mult *= (1.0 + LookupByRank(DK_SOULFIRE_DMG_BONUS, r608));
                    }

                    if (mult != 1.0)
                        damage = static_cast<int32>(std::lround(static_cast<double>(damage) * mult));

                    // Node 607 Wave-2 Rework: Master of the Dead — 10..50% Ghoul haste (zero Errors.log!) + 5s ICD Ghoul shadow lunge + threat transfer!
                    uint8 r607 = 0;
                    if (target && Page4EffectStateMgr::CheckEffectGuard(player, CLASS_DEATH_KNIGHT, 607, r607))
                    {
                        if (Pet* pet = player->GetPet())
                        {
                            if (pet->IsAlive())
                            {
                                sPage4EffectState->SyncDkGhoulFrenzy(player, pet, r607);
                                Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(guidLow);
                                if (getMSTimeDiff(st.dkGhoulLungeLastMs, nowMs) >= DkNecromancer::MASTER_DEAD_LUNGE_ICD_MS
                                    && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::DK_SHATTER_SPLINTER))
                                {
                                    st.dkGhoulLungeLastMs = nowMs;
                                    int32 const lungeDmg = static_cast<int32>(std::lround(
                                        GetDkEffectiveNecroSpellPower(player)
                                        * DkNecromancer::MASTER_DEAD_LUNGE_SP_PER_RANK
                                        * static_cast<double>(r607)));
                                    if (lungeDmg > 0)
                                    {
                                        CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                                        args.AddSpellBP0(lungeDmg);
                                        player->CastSpell(target, Page4SpellIds::DK_SHATTER_SPLINTER, args);
                                    }
                                }
                                if (!target->IsPlayer() && damage > 0)
                                {
                                    float const share = static_cast<float>(damage * LookupByRank(DkNecromancer::MASTER_DEAD_THREAT_SHARE, r607));
                                    if (share > 0.0f)
                                    {
                                        target->AddThreat(player, -share, spellInfo->GetSchoolMask(), spellInfo);
                                        target->AddThreat(pet, share, spellInfo->GetSchoolMask(), spellInfo);
                                    }
                                }
                            }
                        }
                    }
                    break;
                }

                case CLASS_MAGE:
                {
                    uint8 rank = 0;
                    if (!Page4EffectStateMgr::CheckEffectGuard(player, CLASS_MAGE, 801, rank))
                        return;
                    if (!IsMageHealConvSpell(spellId))
                        return;

                    // P0 Never cut damage when Mage has no active Time Beacon (protects solo leveling!)
                    if (sPage4EffectState->GetLiveMageBeacons(player).empty())
                        return;

                    Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
                    double const keepMult = std::clamp(1.0 - coeffs.mageDmgCut, 0.0, 1.0);
                    damage = static_cast<int32>(std::lround(static_cast<double>(damage) * keepMult));
                    break;
                }

                case CLASS_WARRIOR:
                {
                    if (!sPage4EffectState->IsWarriorStanceActive(guidLow))
                        return;

                    bool const isCoreSwordBoard = ContainsSpellIdBinary(WARRIOR_SHIELD_SLAM_SPELL_IDS, spellId)
                        || ContainsSpellIdBinary(WARRIOR_REVENGE_SPELL_IDS, spellId)
                        || ContainsSpellIdBinary(WARRIOR_DEVASTATE_SPELL_IDS, spellId)
                        || ContainsSpellIdBinary(WARRIOR_HEROIC_STRIKE_SPELL_IDS, spellId)
                        || spellId == Page4SpellIds::WARRIOR_SHIELD_CHARGE
                        || spellId == Page4SpellIds::WARRIOR_SHIELDBREAKER_SLAM;

                    double mult = 1.0;
                    if (isCoreSwordBoard)
                    {
                        mult *= (1.0 + WarriorGladiator::STANCE_SWORD_BOARD_DMG_BONUS);
                        if (player->HasAura(Page4SpellIds::WARRIOR_GLADIATOR_ONSLAUGHT))
                            mult *= (1.0 + WarriorGladiator::ONSLAUGHT_DMG_BONUS);
                        if (target && target->HasAura(Page4SpellIds::WARRIOR_SHATTERED_GUARD, player->GetGUID()))
                        {
                            uint8 r106 = sPage4TalentLedger->GetActiveNodeRank(player, 106);
                            double const sgBonus = r106 > 0
                                ? LookupByRank(WarriorGladiator::SHATTERED_GUARD_BONUS_DMG, r106)
                                : WarriorGladiator::SHATTERED_GUARD_BASE_BONUS_DMG;
                            mult *= (1.0 + sgBonus);
                        }

                        // Node 104 R3 Wave-2: consume empowered next Shield Slam (+20%)
                        if (ContainsSpellIdBinary(WARRIOR_SHIELD_SLAM_SPELL_IDS, spellId))
                        {
                            Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(guidLow);
                            if (st.warriorR3NextShieldSlamEmpowered)
                            {
                                st.warriorR3NextShieldSlamEmpowered = false;
                                mult *= (1.0 + WarriorGladiator::COMBO_R3_NEXT_SS_BONUS);
                            }
                        }

                        // Node 105 Wave-2 Rework: Armor-Rend Rim heavy AP hit (20/40/60% AP) + 5/10/15% armor-piercing vs Shattered Guard
                        if (ContainsSpellIdBinary(WARRIOR_SHIELD_SLAM_SPELL_IDS, spellId)
                            || spellId == Page4SpellIds::WARRIOR_SHIELDBREAKER_SLAM)
                        {
                            uint8 r105 = 0;
                            if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_WARRIOR, 105, r105))
                            {
                                damage += static_cast<int32>(std::lround(
                                    std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK))
                                    * LookupByRank(WarriorGladiator::ARMOR_REND_AP_COEFF, r105)));
                                if (target && target->HasAura(Page4SpellIds::WARRIOR_SHATTERED_GUARD, player->GetGUID()))
                                    mult *= (1.0 + LookupByRank(WarriorGladiator::ARMOR_REND_SHATTERED_BONUS, r105));
                            }
                        }

                        // Node 107: Bloodsand Momentum sustain
                        uint8 r107 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_WARRIOR, 107, r107))
                        {
                            Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(guidLow);
                            if (getMSTimeDiff(st.warriorBloodsandLastMs, nowMs) >= WarriorGladiator::BLOODSAND_ICD_MS)
                            {
                                st.warriorBloodsandLastMs = nowMs;
                                player->ModifyHealth(static_cast<int32>(std::lround(
                                    player->GetMaxHealth() * LookupByRank(WarriorGladiator::BLOODSAND_HEAL_MAX_HP_PCT, r107))));
                                player->ModifyPower(POWER_RAGE, LookupByRank(WarriorGladiator::BLOODSAND_RAGE_INTERNAL, r107));
                            }
                        }
                    }

                    // Node 108: Concussive Shieldwave on Thunder Clap / Shockwave
                    if (ContainsSpellIdBinary(WARRIOR_THUNDER_CLAP_SPELL_IDS, spellId) || spellId == WARRIOR_SHOCKWAVE_SPELL_ID)
                    {
                        uint8 r108 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_WARRIOR, 108, r108))
                        {
                            mult *= (1.0 + LookupByRank(WarriorGladiator::SHIELDWAVE_BONUS_DMG, r108));
                        }
                    }

                    if (player->HasAura(Page4SpellIds::WARRIOR_SPARTAN_BATTLE_CRY))
                        mult *= (1.0 + WarriorGladiator::SPARTAN_CRY_DMG_BONUS);
                    if (player->HasAura(Page4SpellIds::WARRIOR_GLADIATOR_BANNER))
                        mult *= (1.0 + WarriorGladiator::BANNER_BONUS_DMG);
                    if (target && target->GetAffectingPlayer())
                        mult *= (1.0 - WarriorGladiator::PVP_DMG_PENALTY);

                    damage = static_cast<int32>(std::lround(static_cast<double>(damage) * mult));
                    break;
                }

                case CLASS_PALADIN:
                {
                    uint8 r201 = 0;
                    if (!Page4EffectStateMgr::CheckEffectGuard(player, CLASS_PALADIN, 201, r201))
                        return;

                    // Trade-off penalty: Crusader Strike & Divine Storm -45%
                    if (ContainsSpellIdBinary(PALADIN_MELEE_SIGNATURE_SPELL_IDS, spellId))
                    {
                        damage = static_cast<int32>(std::lround(static_cast<double>(damage) * (1.0 - PaladinInquisition::MELEE_SIGNATURE_PENALTY)));
                        return;
                    }

                    if ((spellInfo->GetSchoolMask() & SPELL_SCHOOL_MASK_HOLY) == 0)
                        return;

                    double mult = 1.0;
                    // Node 204: Distant Judicator on Judgements & Hammer of Wrath
                    if (ContainsSpellIdBinary(PALADIN_JUDGEMENT_SPELL_IDS, spellId)
                        || ContainsSpellIdBinary(PALADIN_HAMMER_OF_WRATH_SPELL_IDS, spellId))
                    {
                        uint8 r204 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_PALADIN, 204, r204))
                        {
                            mult *= (1.0 + LookupByRank(PaladinInquisition::DISTANT_JUDICATOR_DMG_BONUS, r204));
                        }
                    }

                    // Node 205: Brand Penetration per Holy Brand stack
                    if (target)
                    {
                        if (Aura const* brand = target->GetAura(Page4SpellIds::PALADIN_HOLY_BRAND, player->GetGUID()))
                        {
                            uint8 r205 = 0;
                            if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_PALADIN, 205, r205))
                            {
                                mult *= (1.0 + LookupByRank(PaladinInquisition::BRAND_PER_STACK_BONUS, r205) * brand->GetStackAmount());
                            }
                        }
                    }

                    // Node 207: Halo Resonance beyond 12 yds
                    if (target && player->GetDistance(target) >= 12.0f)
                    {
                        uint8 r207 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_PALADIN, 207, r207))
                        {
                            mult *= (1.0 + LookupByRank(PaladinInquisition::HALO_FAR_DMG_BONUS, r207));
                        }
                    }

                    if (player->HasAura(Page4SpellIds::PALADIN_INQUISITOR_FORM))
                        mult *= (1.0 + PaladinInquisition::ASCENDANCE_HOLY_DMG_BONUS);
                    if (IsPvpCombatContext(player, target))
                        mult *= (1.0 - PaladinInquisition::PVP_HOLY_DMG_PENALTY);

                    damage = static_cast<int32>(std::lround(static_cast<double>(damage) * mult));
                    break;
                }

                case CLASS_HUNTER:
                {
                    uint8 r301 = 0;
                    if (!Page4EffectStateMgr::CheckEffectGuard(player, CLASS_HUNTER, 301, r301))
                        return;

                    // Trade-off penalty: all 38 ranged bow/gun/crossbow shots -55%
                    if (ContainsSpellIdBinary(HUNTER_RANGED_SHOT_SPELL_IDS, spellId))
                    {
                        damage = static_cast<int32>(std::lround(static_cast<double>(damage) * (1.0 - HunterBeastmaster::RANGED_SHOT_PENALTY)));
                        return;
                    }

                    if (!sPage4EffectState->IsHunterStanceActive(guidLow))
                        return;

                    bool const isCoreMelee = ContainsSpellIdBinary(HUNTER_RAPTOR_STRIKE_SPELL_IDS, spellId)
                        || ContainsSpellIdBinary(HUNTER_MONGOOSE_BITE_SPELL_IDS, spellId)
                        || spellId == Page4SpellIds::HUNTER_FLANKING_STRIKE;

                    double mult = 1.0;
                    if (isCoreMelee)
                    {
                        mult *= (1.0 + HunterBeastmaster::STANCE_MELEE_DMG_BONUS);
                        uint8 r302 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_HUNTER, 302, r302)
                            && r302 <= HunterBeastmaster::FERAL_SYNERGY_DMG_BONUS.size())
                        {
                            mult *= (1.0 + HunterBeastmaster::FERAL_SYNERGY_DMG_BONUS[r302 - 1]);
                        }
                        uint8 r304 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_HUNTER, 304, r304)
                            && r304 <= HunterBeastmaster::RENDING_BONUS_AP_COEFF.size())
                        {
                            damage += static_cast<int32>(std::lround(
                                std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK))
                                * HunterBeastmaster::RENDING_BONUS_AP_COEFF[r304 - 1]));
                        }
                    }

                    if (Pet* pet = player->GetPet())
                    {
                        uint8 r307 = 0;
                        if (pet->IsAlive() && player->GetDistance(pet) <= 15.0f
                            && Page4EffectStateMgr::CheckEffectGuard(player, CLASS_HUNTER, 307, r307)
                            && r307 <= HunterBeastmaster::BLOODLINE_NEAR_BONUS.size())
                        {
                            mult *= (1.0 + HunterBeastmaster::BLOODLINE_NEAR_BONUS[r307 - 1]);
                        }
                    }

                    if (player->HasAura(Page4SpellIds::HUNTER_MOKNATHAL_ROAR))
                        mult *= (1.0 + HunterBeastmaster::MOKNATHAL_ROAR_DMG_BONUS);
                    if (target && target->GetAffectingPlayer())
                        mult *= (1.0 - HunterBeastmaster::PVP_DMG_PENALTY);

                    damage = static_cast<int32>(std::lround(static_cast<double>(damage) * mult));
                    break;
                }

                case CLASS_PRIEST:
                {
                    uint8 r501 = 0;
                    if (!Page4EffectStateMgr::CheckEffectGuard(player, CLASS_PRIEST, 501, r501))
                        return;

                    // Trade-off penalty: Shadow damage -40%
                    if ((spellInfo->GetSchoolMask() & SPELL_SCHOOL_MASK_SHADOW) != 0)
                    {
                        damage = static_cast<int32>(std::lround(static_cast<double>(damage) * (1.0 - PriestSeraphim::SHADOW_DMG_PENALTY)));
                        return;
                    }

                    if ((spellInfo->GetSchoolMask() & SPELL_SCHOOL_MASK_HOLY) == 0)
                        return;

                    double mult = 1.0 + PriestSeraphim::HOLY_OFFENSIVE_DMG_BONUS;

                    // Node 502: Sacred Canticle Mana restore
                    uint8 r502 = 0;
                    if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_PRIEST, 502, r502))
                    {
                        Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(guidLow);
                        if (getMSTimeDiff(st.priestCanticleLastMs, nowMs) >= PriestSeraphim::CANTICLE_ICD_MS)
                        {
                            st.priestCanticleLastMs = nowMs;
                            player->ModifyPower(POWER_MANA, static_cast<int32>(std::lround(
                                player->GetMaxPower(POWER_MANA) * LookupByRank(PriestSeraphim::CANTICLE_MANA_PCT, r502))));
                        }
                    }

                    // Node 501/504 Wave-2 Unbind: Smite on Holy Fire target ALWAYS extends +2s & adds baseline 0.15 SP burn; 504 upgrades to 0.25/0.38/0.50 SP!
                    if (target && ContainsSpellIdBinary(PRIEST_SMITE_SPELL_IDS, spellId))
                    {
                        Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(guidLow);
                        if (st.priestSurgeReady)
                        {
                            st.priestSurgeReady = false;
                            mult *= (1.0 + PriestSeraphim::SURGE_NEXT_SMITE_BONUS);
                        }

                        uint8 r504 = 0;
                        bool const has504 = Page4EffectStateMgr::CheckEffectGuard(player, CLASS_PRIEST, 504, r504);
                        double const burnCoeff = has504
                            ? LookupByRank(PriestSeraphim::WILDFIRE_BURN_SP_COEFF, r504)
                            : PriestSeraphim::WILDFIRE_BASE_SP_COEFF;
                        for (uint32 hfId : PRIEST_HOLY_FIRE_SPELL_IDS)
                        {
                            if (Aura* hfAura = target->GetAura(hfId, player->GetGUID()))
                            {
                                hfAura->SetDuration(std::min<int32>(hfAura->GetDuration() + 2000, 12000));
                                damage += static_cast<int32>(std::lround(GetPriestEffectiveHolySpellPower(player) * burnCoeff));
                                break;
                            }
                        }
                    }

                    // Node 505: Inquisitorial Penance bonus damage
                    if (ContainsSpellIdBinary(PRIEST_PENANCE_DMG_SPELL_IDS, spellId))
                    {
                        uint8 r505 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_PRIEST, 505, r505))
                        {
                            mult *= (1.0 + LookupByRank(PriestSeraphim::PENANCE_BONUS_DMG, r505));
                        }
                    }

                    // Node 507: Surge of Radiance proc on Holy Fire
                    if (ContainsSpellIdBinary(PRIEST_HOLY_FIRE_SPELL_IDS, spellId))
                    {
                        uint8 r507 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_PRIEST, 507, r507)
                            && roll_chance_f(static_cast<float>(LookupByRank(PriestSeraphim::SURGE_PROC_CHANCE, r507) * 100.0)))
                        {
                            sPage4EffectState->GetOrCreateState(guidLow).priestSurgeReady = true;
                        }
                    }

                    if (target && target->HasAura(Page4SpellIds::PRIEST_SACRED_FLAME_SEAR, player->GetGUID()))
                        mult *= (1.0 + PriestSeraphim::PILLAR_VULN_BONUS);
                    if (player->HasAura(Page4SpellIds::PRIEST_SIX_WINGED_FORM))
                        mult *= (1.0 + PriestSeraphim::SIX_WINGED_DMG_BONUS);
                    if (IsPvpCombatContext(player, target))
                        mult *= (1.0 - PriestSeraphim::PVP_HOLY_DMG_PENALTY);

                    // Node 508 Wave-2 Rework (P2-2 fix): Mark of Sanctity — stacks every 4s on Holy casts -> at 3 stacks empowers ALL targets of next Holy/Chastise Nova (+50%) & +5% mana ONCE!
                    uint8 r508 = 0;
                    if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_PRIEST, 508, r508))
                    {
                        Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(guidLow);
                        bool const isNova = (spellId == Page4SpellIds::PRIEST_CHASTISE_NOVA)
                            || ContainsSpellIdBinary(PRIEST_HOLY_NOVA_DMG_SPELL_IDS, spellId);
                        if (isNova)
                        {
                            if (st.priestSanctityStacks >= PriestSeraphim::SANCTITY_MAX_STACKS)
                            {
                                st.priestSanctityStacks = 0;
                                st.priestSanctityEmpowerUntilMs = nowMs + 250u;
                                mult *= (1.0 + PriestSeraphim::SANCTITY_NOVA_CRIT_BONUS);
                                uint32 const maxMana = player->GetMaxPower(POWER_MANA);
                                if (maxMana > 0)
                                    player->ModifyPower(POWER_MANA, static_cast<int32>(std::lround(maxMana * PriestSeraphim::SANCTITY_NOVA_MANA_PCT)));
                            }
                            else if (st.priestSanctityEmpowerUntilMs != 0 && getMSTimeDiff(nowMs, st.priestSanctityEmpowerUntilMs) <= 250u)
                            {
                                mult *= (1.0 + PriestSeraphim::SANCTITY_NOVA_CRIT_BONUS);
                            }
                        }
                        else if (getMSTimeDiff(st.priestSanctityLastMs, nowMs) >= PriestSeraphim::SANCTITY_STACK_ICD_MS)
                        {
                            st.priestSanctityLastMs = nowMs;
                            if (st.priestSanctityStacks < PriestSeraphim::SANCTITY_MAX_STACKS)
                                ++st.priestSanctityStacks;
                        }
                    }

                    damage = static_cast<int32>(std::lround(static_cast<double>(damage) * mult));

                    // Node 508: Mark of Sanctity threat reduction
                    if (target && !target->IsPlayer() && r508 > 0)
                    {
                        float const reduceRatio = static_cast<float>(LookupByRank(PriestSeraphim::SANCTITY_THREAT_REDUCTION, r508));
                        target->AddThreat(player, -static_cast<float>(damage) * reduceRatio, SPELL_SCHOOL_MASK_HOLY, spellInfo);
                    }
                    break;
                }

                case CLASS_WARLOCK:
                {
                    if (!sPage4EffectState->IsWarlockStanceActive(guidLow))
                        return;

                    // Node 905: Soul-Gorged Leech on Searing Pain & Corruption (2.5s ICD, 45% MaxHP/min cap)
                    if (ContainsSpellIdBinary(WARLOCK_SEARING_PAIN_SPELL_IDS, spellId)
                        || ContainsSpellIdBinary(WARLOCK_CORRUPTION_SPELL_IDS, spellId))
                    {
                        uint8 r905 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_WARLOCK, 905, r905))
                        {
                            Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(guidLow);
                            if (getMSTimeDiff(st.warlockSoulLeechLastMs, nowMs) >= WarlockApotheosis::SOUL_LEECH_ICD_MS)
                            {
                                uint32 const maxHp = player->GetMaxHealth();
                                if (maxHp > 0)
                                {
                                    bool const isPvp = IsPvpCombatContext(player, target);
                                    double const req = static_cast<double>(maxHp) * LookupByRank(WarlockApotheosis::SOUL_LEECH_HEAL_PCT, r905) * (isPvp ? 0.75 : 1.0);
                                    double const allowed = st.warlockSelfHealCapTracker.TryConsume(nowMs, req, static_cast<double>(maxHp) * WarlockApotheosis::SELFHEAL_CAP_60S_PCT);
                                    if (allowed >= 1.0)
                                    {
                                        st.warlockSoulLeechLastMs = nowMs;
                                        player->ModifyHealth(static_cast<int32>(std::lround(allowed)));
                                    }
                                }
                            }
                        }
                    }

                    // Node 904 Wave-2 Rework: Demonic Slash empowers Shadowflame (47897/61290) within 4s (+50/75/100% dmg + non-boss AoE taunt) + extra AoE threat!
                    if (target && ContainsSpellIdBinary(WARLOCK_AOE_THREAT_SPELL_IDS, spellId))
                    {
                        uint8 r904 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_WARLOCK, 904, r904)
                            && r904 <= WarlockApotheosis::NETHERFIRE_EXTRA_THREAT.size())
                        {
                            if (spellId == 47897u || spellId == 61290u)
                            {
                                Page4PlayerRuntimeState const& st = sPage4EffectState->GetOrCreateState(guidLow);
                                if (st.warlockNetherfireEmpowerStartMs != 0
                                    && getMSTimeDiff(st.warlockNetherfireEmpowerStartMs, nowMs) < WarlockApotheosis::NETHERFIRE_WINDOW_MS)
                                {
                                    damage = static_cast<int32>(std::lround(
                                        static_cast<double>(damage) * (1.0 + LookupByRank(WarlockApotheosis::NETHERFIRE_SHADOWFLAME_BONUS, r904))));
                                    if (!target->IsPlayer() && !IsBossCreatureUnit(target))
                                        player->CastSpell(target, 355u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                                }
                            }
                            if (!target->IsPlayer())
                            {
                                // P2-3 fix: compute extra AoE threat on post-0.52 tank-capped damage so it never inflates above THREAT_MULT_CAP!
                                double const postCapDmg = static_cast<double>(damage) * WarlockApotheosis::TANK_DPS_KEEP_MULT;
                                double const extraThreat = ComputeEarthShatterExtraThreat(
                                    postCapDmg, r904, WarlockApotheosis::THREAT_MULT_BASE, WarlockApotheosis::THREAT_MULT_CAP);
                                if (extraThreat > 0.0)
                                    target->AddThreat(player, static_cast<float>(extraThreat), spellInfo->GetSchoolMask(), spellInfo);
                            }
                        }
                    }
                    break;
                }

                case CLASS_DRUID:
                {
                    uint8 r1101 = 0;
                    if (!Page4EffectStateMgr::CheckEffectGuard(player, CLASS_DRUID, 1101, r1101))
                        return;

                    // Trade-off penalty: Starfire / Shred / Mangle (Cat) -20%
                    if (ContainsSpellIdBinary(DRUID_PENALIZED_DIRECT_SPELL_IDS, spellId))
                    {
                        damage = static_cast<int32>(std::lround(static_cast<double>(damage) * (1.0 - DruidGrovekeeper::PENALIZED_DIRECT_CUT)));
                        return;
                    }

                    if ((spellInfo->GetSchoolMask() & SPELL_SCHOOL_MASK_NATURE) == 0)
                        return;

                    double mult = 1.0;
                    if (ContainsSpellIdBinary(DRUID_WRATH_SPELL_IDS, spellId)
                        || ContainsSpellIdBinary(DRUID_INSECT_SWARM_SPELL_IDS, spellId)
                        || ContainsSpellIdBinary(DRUID_THORNS_SPELL_IDS, spellId))
                    {
                        mult *= (1.0 + DruidGrovekeeper::NATURE_CORE_DMG_BONUS);
                    }

                    // Node 1101/1105 Wave-2 Unbind: baseline +6% Nature dmg & 1% mana while Treant active; 1105 upgrades +3/6/9% & +1/2/3%
                    if (sPage4EffectState->CountLiveAncientTreants(player) > 0)
                    {
                        uint8 r1105 = 0;
                        bool const has1105 = Page4EffectStateMgr::CheckEffectGuard(player, CLASS_DRUID, 1105, r1105);
                        double const natBonus = DruidGrovekeeper::SYMBIOSIS_BASE_NATURE_BONUS
                            + (has1105 ? LookupByRank(DruidGrovekeeper::SYMBIOSIS_NATURE_BONUS, r1105) : 0.0);
                        double const manaPct = DruidGrovekeeper::SYMBIOSIS_BASE_MANA_PCT
                            + (has1105 ? LookupByRank(DruidGrovekeeper::SYMBIOSIS_MANA_PCT, r1105) : 0.0);
                        mult *= (1.0 + natBonus);
                        Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(guidLow);
                        if (getMSTimeDiff(st.druidSymbiosisManaLastMs, nowMs) >= 3000)
                        {
                            st.druidSymbiosisManaLastMs = nowMs;
                            player->ModifyPower(POWER_MANA, static_cast<int32>(std::lround(
                                player->GetMaxPower(POWER_MANA) * manaPct)));
                        }
                    }

                    // Node 1107 Wave-2 Rework: apply Treant Nature Vuln stacks (+2%/stack up to 5)
                    if (target)
                    {
                        double const vuln = sPage4EffectState->GetDruidTreantVulnBonus(guidLow, target->GetGUID());
                        if (vuln > 0.0)
                            mult *= (1.0 + vuln);
                    }

                    if (player->HasAura(Page4SpellIds::DRUID_AVATAR_NORDRASSIL))
                        mult *= (1.0 + DruidGrovekeeper::AVATAR_NATURE_DMG_BONUS);
                    if (target && target->GetAffectingPlayer())
                        mult *= (1.0 - DruidGrovekeeper::PVP_DMG_PENALTY);

                    damage = static_cast<int32>(std::lround(static_cast<double>(damage) * mult));

                    // Node 1104: Spore Detonation on Wrath hit against target with Insect Swarm or Moonfire
                    if (target && target->IsAlive() && ContainsSpellIdBinary(DRUID_WRATH_SPELL_IDS, spellId))
                    {
                        uint8 r1104 = 0;
                        if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_DRUID, 1104, r1104)
                            && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::DRUID_SPORE_DETONATION))
                        {
                            Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(guidLow);
                            bool const has85092 = Page4Glyphs::IsGlyphActive(player, 85092u);
                            uint32 const sporeIcdMs = has85092
                                ? (DruidGrovekeeper::SPORE_ICD_MS + 3000u)
                                : DruidGrovekeeper::SPORE_ICD_MS;
                            if (getMSTimeDiff(st.druidSporeLastMs, nowMs) >= sporeIcdMs)
                            {
                                bool hasNatureDot = false;
                                for (uint32 isId : DRUID_INSECT_SWARM_SPELL_IDS)
                                    if (target->HasAura(isId, player->GetGUID())) { hasNatureDot = true; break; }
                                if (!hasNatureDot)
                                {
                                    for (uint32 mfId : DRUID_MOONFIRE_SPELL_IDS)
                                        if (target->HasAura(mfId, player->GetGUID())) { hasNatureDot = true; break; }
                                }
                                if (hasNatureDot)
                                {
                                    st.druidSporeLastMs = nowMs;
                                    // Glyph 85092 (剧毒孢雾雕文): +3s Spore ICD (applied to threshold above), -25% direct dmg, spawn 6s toxic spore zone
                                    double const sp = std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_NATURE));
                                    double sporeRaw = sp * LookupByRank(DruidGrovekeeper::SPORE_DETONATE_SP_COEFF, r1104);
                                    if (has85092)
                                        sporeRaw *= 0.75;
                                    int32 const sporeDmg = static_cast<int32>(std::lround(sporeRaw));
                                    if (sporeDmg > 0)
                                    {
                                        CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                                        args.AddSpellBP0(sporeDmg);
                                        player->CastSpell(target, Page4SpellIds::DRUID_SPORE_DETONATION, args);
                                        if (has85092)
                                        {
                                            uint32 const tickDmg = std::max<uint32>(1u, static_cast<uint32>(std::lround(sp * 0.12)));
                                            Page4Glyphs::SpawnGlyphGroundZone(player, 85092u, 85482u,
                                                target->GetPositionX(), target->GetPositionY(), target->GetPositionZ(),
                                                6.0f, 5u, 6u, tickDmg, false, false);
                                        }
                                    }

                                    // Node 1108 Wave-2 Rework: Verdant Sap heal + every 3rd Spore proc resets Explosive Brambles CD & makes next cast free (10s ICD)!
                                    uint8 r1108 = 0;
                                    if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_DRUID, 1108, r1108))
                                    {
                                        if (getMSTimeDiff(st.druidVerdantSapLastMs, nowMs) >= DruidGrovekeeper::VERDANT_SAP_ICD_MS
                                            && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::DRUID_VERDANT_SAP))
                                        {
                                            st.druidVerdantSapLastMs = nowMs;
                                            int32 const sapHeal = static_cast<int32>(std::lround(
                                                sp * LookupByRank(DruidGrovekeeper::VERDANT_SAP_HEAL_SP_COEFF, r1108)));
                                            if (sapHeal > 0)
                                            {
                                                CastSpellExtraArgs hArgs(TRIGGERED_FULL_MASK);
                                                hArgs.AddSpellBP0(sapHeal);
                                                player->CastSpell(player, Page4SpellIds::DRUID_VERDANT_SAP, hArgs);
                                            }
                                        }
                                        ++st.druidSporeProcCount;
                                        if (st.druidSporeProcCount >= 3
                                            && getMSTimeDiff(st.druidFreeBramblesLastMs, nowMs) >= DruidGrovekeeper::FREE_BRAMBLES_ICD_MS)
                                        {
                                            st.druidSporeProcCount = 0;
                                            st.druidFreeBramblesLastMs = nowMs;
                                            // P2-5 fix: apply native -100% SPELLMOD_COST so even a 0-mana Druid can cast free Explosive Brambles!
                                            sPage4EffectState->SetDruidFreeBramblesCostMod(player, true);
                                            player->GetSpellHistory()->ResetCooldown(Page4SpellIds::DRUID_EXPLOSIVE_BRAMBLES, true);
                                        }
                                    }
                                }
                            }
                        }
                    }
                    break;
                }

                default:
                    break;
            }
        }

        void ModifyMeleeDamage(Unit* target, Unit* attacker, uint32& damage) override
        {
            if (damage == 0 || !attacker)
                return;

            // Guaranteed pre-log / pre-absorb Tank DPS Cap & Incoming DR finalizer across ALL early returns & pet/NPC attackers!
            struct PreLogMeleeDamageFinalizer
            {
                Unit* attacker;
                Unit* target;
                uint32& damage;
                ~PreLogMeleeDamageFinalizer()
                {
                    if (damage > 0 && target)
                    {
                        ApplyPreLogOutgoingTankCap(attacker, target, damage);
                        ApplyPreLogIncomingMitigation(target, damage, SPELL_SCHOOL_MASK_NORMAL);
                    }
                }
            } finalizer{ attacker, target, damage };

            Player* player = attacker->ToPlayer();
            if (!player)
                return;

            uint32 const guidLow = player->GetGUID().GetCounter();

            switch (player->getClass())
            {
                case CLASS_DEATH_KNIGHT:
                {
                    uint8 rank = 0;
                    if (!Page4EffectStateMgr::CheckEffectGuard(player, CLASS_DEATH_KNIGHT, 601, rank))
                        return;
                    double const keepMult = std::clamp(1.0 - DkNecromancer::MELEE_WHITE_DMG_PENALTY, 0.0, 1.0);
                    damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * keepMult));
                    break;
                }

                case CLASS_PALADIN:
                {
                    uint8 rank = 0;
                    if (!Page4EffectStateMgr::CheckEffectGuard(player, CLASS_PALADIN, 201, rank))
                        return;
                    double const keepMult = std::clamp(1.0 - PaladinInquisition::MELEE_WHITE_PENALTY, 0.0, 1.0);
                    damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * keepMult));
                    break;
                }

                case CLASS_HUNTER:
                {
                    if (!sPage4EffectState->IsHunterStanceActive(guidLow))
                        return;

                    double mult = 1.0 + HunterBeastmaster::STANCE_MELEE_DMG_BONUS;
                    if (Pet* pet = player->GetPet())
                    {
                        uint8 r307 = 0;
                        if (pet->IsAlive() && player->GetDistance(pet) <= 15.0f
                            && Page4EffectStateMgr::CheckEffectGuard(player, CLASS_HUNTER, 307, r307)
                            && r307 <= HunterBeastmaster::BLOODLINE_NEAR_BONUS.size())
                        {
                            mult *= (1.0 + HunterBeastmaster::BLOODLINE_NEAR_BONUS[r307 - 1]);
                        }
                    }
                    if (player->HasAura(Page4SpellIds::HUNTER_MOKNATHAL_ROAR))
                        mult *= (1.0 + HunterBeastmaster::MOKNATHAL_ROAR_DMG_BONUS);

                    damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * mult));

                    uint32 const nowMs = getMSTime();
                    Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(guidLow);
                    if (getMSTimeDiff(st.hunterManaLastMs, nowMs) >= HunterBeastmaster::MELEE_MANA_ICD_MS)
                    {
                        st.hunterManaLastMs = nowMs;
                        uint32 const maxMana = player->GetMaxPower(POWER_MANA);
                        if (maxMana > 0)
                            player->ModifyPower(POWER_MANA, static_cast<int32>(std::lround(maxMana * HunterBeastmaster::MELEE_MANA_RESTORE_PCT)));
                    }
                    break;
                }

                case CLASS_WARRIOR:
                {
                    if (!sPage4EffectState->IsWarriorStanceActive(guidLow))
                        return;
                    double mult = 1.0;
                    if (player->HasAura(Page4SpellIds::WARRIOR_SPARTAN_BATTLE_CRY))
                        mult *= (1.0 + WarriorGladiator::SPARTAN_CRY_DMG_BONUS);
                    if (player->HasAura(Page4SpellIds::WARRIOR_GLADIATOR_BANNER))
                        mult *= (1.0 + WarriorGladiator::BANNER_BONUS_DMG);
                    if (mult != 1.0)
                        damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * mult));
                    break;
                }

                default:
                    break;
            }
        }

        void ModifyHealReceived(Unit* arg1, Unit* arg2, uint32& heal, SpellInfo const* spellInfo) override
        {
            if (heal == 0 || !arg1 || !arg2 || !spellInfo)
                return;

            Unit* target = nullptr;
            Unit* healer = nullptr;
            ResolveHealHookParticipants(arg1, arg2, spellInfo, target, healer);
            if (!target || !healer)
                return;

            // 1) Healer-side hooks:
            //   - Priest 501 Seraphim trade-off: direct & HoT healing on allies reduced by 40%
            //   - DK 601 Necromancer trade-off: Death Strike self-heal (45470) reduced by 40%
            //   (Note: Mage 83122 Time Stitch +0.55 SP scaling is canonically applied via acore_world.spell_bonus_data)
            if (Player* healerPlayer = healer->ToPlayer())
            {
                if (healerPlayer->getClass() == CLASS_PRIEST && target != healer)
                {
                    uint8 r501 = 0;
                    if (Page4EffectStateMgr::CheckEffectGuard(healerPlayer, CLASS_PRIEST, 501, r501))
                        heal = static_cast<uint32>(std::lround(static_cast<double>(heal) * (1.0 - PriestSeraphim::ALLY_HEAL_PENALTY)));
                }
                else if (healerPlayer->getClass() == CLASS_DEATH_KNIGHT && target == healer && spellInfo->Id == 45470u)
                {
                    uint8 r601 = 0;
                    if (Page4EffectStateMgr::CheckEffectGuard(healerPlayer, CLASS_DEATH_KNIGHT, 601, r601))
                        heal = static_cast<uint32>(std::lround(static_cast<double>(heal) * (1.0 - DkNecromancer::DEATH_STRIKE_HEAL_PENALTY)));
                }
            }

            if (heal == 0)
                return;

            Player* targetPlayer = target->ToPlayer();
            if (!targetPlayer)
                return;

            uint32 const targetGuid = targetPlayer->GetGUID().GetCounter();

            // 2) Rogue 402 Swordheart Vitality & Warlock 902 Abyssal Carapace healing received bonus
            if (targetPlayer->getClass() == CLASS_ROGUE && sPage4EffectState->IsRogueStanceActive(targetGuid))
            {
                uint8 r402 = 0;
                if (Page4EffectStateMgr::CheckEffectGuard(targetPlayer, CLASS_ROGUE, 402, r402))
                {
                    heal = static_cast<uint32>(std::lround(
                        static_cast<double>(heal) * (1.0 + LookupByRank(RogueBladeDancer::SWORDHEART_HEAL_TAKEN_BONUS, r402))));
                }
                return;
            }

            if (targetPlayer->getClass() == CLASS_WARLOCK && sPage4EffectState->IsWarlockStanceActive(targetGuid))
            {
                uint8 r902 = 0;
                if (Page4EffectStateMgr::CheckEffectGuard(targetPlayer, CLASS_WARLOCK, 902, r902))
                {
                    heal = static_cast<uint32>(std::lround(
                        static_cast<double>(heal) * (1.0 + LookupByRank(WarlockApotheosis::CARAPACE_HEAL_TAKEN_BONUS, r902))));
                }
                return;
            }

            // 3) Shaman Node 707 self-heal scaling
            if (target == healer && targetPlayer->getClass() == CLASS_SHAMAN)
            {
                uint8 rank = 0;
                if (!Page4EffectStateMgr::CheckEffectGuard(targetPlayer, CLASS_SHAMAN, 707, rank))
                    return;
                if (!sPage4EffectState->IsShamanStanceActive(targetGuid))
                    return;
                if (!ContainsSpellIdBinary(SHAMAN_HEALING_WAVE_SPELL_IDS, spellInfo->Id))
                    return;

                Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
                bool const isPvp = (targetPlayer->FindMap() && targetPlayer->FindMap()->IsBattlegroundOrArena()) || targetPlayer->IsPvP();
                double const healMult = ComputeShamanTankHealMultiplier(isPvp, coeffs);
                double const scaled = static_cast<double>(heal) * healMult;

                uint32 const maxHp = targetPlayer->GetMaxHealth();
                if (maxHp == 0)
                {
                    heal = 0;
                    return;
                }

                double const cap60s = static_cast<double>(maxHp) * coeffs.shamanSelfHealCap60sPct;
                Page4PlayerRuntimeState& state = sPage4EffectState->GetOrCreateState(targetGuid);
                double const allowed = state.shamanSelfHealCapTracker.TryConsume(getMSTime(), scaled, cap60s);
                heal = static_cast<uint32>(std::lround(allowed));
            }
        }
    };

    // =========================================================================
    // Batch-1 Existing SpellScripts & AuraScripts (Mage / DK / Shaman)
    // =========================================================================

    class spell_page4_mage_timeweaver_proc : public AuraScript
    {
        PrepareAuraScript(spell_page4_mage_timeweaver_proc);

        bool CheckProc(ProcEventInfo& eventInfo)
        {
            // P0 Reject periodic/DoT ticks (e.g. Fireball / Pyroblast DoT) so they never claim full weave budgets
            if (eventInfo.GetTypeMask() & PROC_FLAG_DONE_PERIODIC)
                return false;

            SpellInfo const* procSpell = eventInfo.GetSpellInfo();
            if (!procSpell || !IsMageHealConvSpell(procSpell->Id))
                return false;

            DamageInfo* damageInfo = eventInfo.GetDamageInfo();
            if (!damageInfo || damageInfo->GetDamage() == 0)
                return false;

            Player* mage = eventInfo.GetActor() ? eventInfo.GetActor()->ToPlayer() : nullptr;
            uint8 rank = 0;
            return Page4EffectStateMgr::CheckEffectGuard(mage, CLASS_MAGE, 801, rank);
        }

        void HandleProc(AuraEffect const* aurEff, ProcEventInfo& eventInfo)
        {
            PreventDefaultAction();

            Unit* actor = eventInfo.GetActor();
            Player* mage = actor ? actor->ToPlayer() : nullptr;
            DamageInfo* damageInfo = eventInfo.GetDamageInfo();
            if (!mage || !damageInfo || damageInfo->GetDamage() == 0)
                return;

            if (!Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::MAGE_CONV_HEAL_TRIGGER))
                return;

            std::vector<Player*> beacons = sPage4EffectState->GetLiveMageBeacons(mage);
            if (beacons.empty())
                return;

            Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
            uint8 const flowRank = sPage4TalentLedger->GetActiveNodeRank(mage, 802);
            double kConv = coeffs.mageConvBase;
            if (flowRank > 0 && flowRank <= MageTimeweaver::FLOW_RHYTHM_K_CONV_BONUS.size())
                kConv += MageTimeweaver::FLOW_RHYTHM_K_CONV_BONUS[flowRank - 1];

            double fEvo = 1.0;
            if (Spell const* channeledSpell = mage->GetCurrentSpell(CURRENT_CHANNELED_SPELL))
            {
                if (channeledSpell->getState() != SPELL_STATE_FINISHED
                    && channeledSpell->GetSpellInfo()
                    && IsMageEvocationSpell(channeledSpell->GetSpellInfo()->Id))
                {
                    fEvo = coeffs.mageEvocationConvMult;
                }
            }

            // Glyph 85071 (独断回溯雕文 Wave-2 fake dual-edge fix): +22% -> +10% single-beacon efficiency (hard cap preserved)
            if (mage->HasAura(85071u) && beacons.size() > 1u)
                beacons.resize(1u);
            // Fusion 2.0: Independent Dual Reference Budget + Per-Spell Weight!
            // 1. Purely from mage level + spell power + node 802 bonus (ZERO Boss-vulnerability amplification!)
            // 2. Weighted by GetMageWeaveBudgetWeight(procSpellId) (Arcane Missiles sub-missiles = 0.20 each -> 5 ticks = 1.00!)
            uint32 const procSpellId = eventInfo.GetSpellInfo() ? eventInfo.GetSpellInfo()->Id : 0u;
            double const weaveWeight = GetMageWeaveBudgetWeight(procSpellId);
            double const spellPower = static_cast<double>(std::max(0, mage->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_ARCANE)));
            double const refWeaveBudget = (36.0 + static_cast<double>(mage->GetLevel()) * 15.0 + spellPower * 0.48) * fEvo * weaveWeight;
            double rawHeal = refWeaveBudget * kConv;
            // Node 807 (加速沙漏, 1..5): amplify beacon weave healing across all 5 ranks (still capped below)
            uint8 const r807 = sPage4TalentLedger->GetActiveNodeRank(mage, 807);
            if (r807 > 0)
            {
                std::size_t const idx807 = std::min<std::size_t>(r807, MageTimeweaver::HASTE_HOURGLASS_HEALING_TAKEN.size()) - 1;
                rawHeal *= (1.0 + MageTimeweaver::HASTE_HOURGLASS_HEALING_TAKEN[idx807]);
            }
            if (mage->HasAura(85071u) && beacons.size() == 1u)
                rawHeal *= 1.10;

            DualBeaconHealSplit const split = ComputeDualBeaconSplit(
                rawHeal,
                spellPower,
                static_cast<uint8>(beacons.size()),
                coeffs.mageSoftCapBase,
                coeffs.mageSoftCapSpCoeff,
                coeffs.mageSoftCapSlope,
                coeffs.mageHardCapSingle);

            int32 const perBeaconHeal = static_cast<int32>(std::lround(split.perBeaconHeal));
            if (perBeaconHeal <= 0)
                return;

            for (Player* beaconTarget : beacons)
                mage->CastCustomSpell(beaconTarget, Page4SpellIds::MAGE_CONV_HEAL_TRIGGER, &perBeaconHeal, nullptr, nullptr, true, nullptr, aurEff);

            // Node 804 (时光涟漪, 1..3): Arcane Missiles & Arcane Barrage ripple 25/40/55% of pool across up to 3 lowest-HP% allies within 15 yd of primary beacon
            uint8 r804 = 0;
            if (IsMageRippleTriggerSpell(procSpellId)
                && Page4EffectStateMgr::CheckEffectGuard(mage, CLASS_MAGE, 804, r804)
                && !beacons.empty())
            {
                double const ripplePool = split.poolTotal * LookupByRank(MageTimeweaver::RIPPLE_POOL_SHARE, r804);
                std::vector<Player*> rippleTargets = CollectGroupAlliesInRange(
                    mage, beacons.front(), static_cast<float>(MageTimeweaver::RIPPLE_RADIUS_YARDS), MageTimeweaver::RIPPLE_MAX_TARGETS);
                if (!rippleTargets.empty())
                {
                    int32 perRippleHeal = static_cast<int32>(std::lround(ripplePool / static_cast<double>(rippleTargets.size())));
                    if (perRippleHeal > 0)
                    {
                        for (Player* ally : rippleTargets)
                            mage->CastCustomSpell(ally, Page4SpellIds::MAGE_CONV_HEAL_TRIGGER, &perRippleHeal, nullptr, nullptr, true, nullptr, aurEff);
                    }
                }
            }
        }

        void Register() override
        {
            DoCheckProc += AuraCheckProcFn(spell_page4_mage_timeweaver_proc::CheckProc);
            OnEffectProc += AuraEffectProcFn(spell_page4_mage_timeweaver_proc::HandleProc, EFFECT_0, SPELL_AURA_DUMMY);
        }
    };

    class spell_page4_mage_time_beacon : public AuraScript
    {
        PrepareAuraScript(spell_page4_mage_time_beacon);

        void HandleApply(AuraEffect const* /*aurEff*/, AuraEffectHandleModes /*mode*/)
        {
            Player* mage = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetTarget();
            if (mage && target)
                sPage4EffectState->RegisterMageBeacon(mage, target->GetGUID());
        }

        void HandleRemove(AuraEffect const* /*aurEff*/, AuraEffectHandleModes /*mode*/)
        {
            ObjectGuid const casterGuid = GetCasterGUID();
            Unit* target = GetTarget();
            if (casterGuid.IsPlayer() && target)
                sPage4EffectState->UnregisterMageBeacon(casterGuid.GetCounter(), target->GetGUID());
        }

        void Register() override
        {
            AfterEffectApply += AuraEffectApplyFn(spell_page4_mage_time_beacon::HandleApply, EFFECT_0, SPELL_AURA_DUMMY, AURA_EFFECT_HANDLE_REAL);
            AfterEffectRemove += AuraEffectRemoveFn(spell_page4_mage_time_beacon::HandleRemove, EFFECT_0, SPELL_AURA_DUMMY, AURA_EFFECT_HANDLE_REAL);
        }
    };

    // 83127 - 时光回溯领域 (Node 809: 1s ticks heal up to 5 allies in 15 yd for 0.35*SP; on expire return 25% of damage taken while in field, capped at 25% MaxHP)
    class spell_page4_mage_rewind_field : public AuraScript
    {
        PrepareAuraScript(spell_page4_mage_rewind_field);

        void HandleApply(AuraEffect const* /*aurEff*/, AuraEffectHandleModes /*mode*/)
        {
            if (Player* mage = GetTarget() ? GetTarget()->ToPlayer() : nullptr)
                sPage4EffectState->BeginMageRewindField(mage->GetGUID().GetCounter());
        }

        void HandlePeriodic(AuraEffect const* /*aurEff*/)
        {
            Player* mage = GetTarget() ? GetTarget()->ToPlayer() : nullptr;
            uint8 r809 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(mage, CLASS_MAGE, 809, r809))
                return;
            if (!Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::MAGE_CONV_HEAL_TRIGGER))
                return;

            double const sp = static_cast<double>(std::max(0, mage->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_ARCANE)));
            int32 tickHeal = static_cast<int32>(std::lround(sp * MageTimeweaver::REWIND_FIELD_TICK_SP_COEFF));
            std::vector<Player*> allies = CollectGroupAlliesInRange(
                mage, mage, static_cast<float>(MageTimeweaver::RIPPLE_RADIUS_YARDS), MageTimeweaver::REWIND_FIELD_MAX_TARGETS);

            // Thread-safe locked refresh: only allies currently inside the 15-yd field accumulate damage
            sPage4EffectState->RefreshMageRewindFieldAllies(mage->GetGUID().GetCounter(), allies);
            if (tickHeal > 0)
            {
                for (Player* ally : allies)
                    mage->CastCustomSpell(ally, Page4SpellIds::MAGE_CONV_HEAL_TRIGGER, &tickHeal, nullptr, nullptr, true);
            }
        }

        void HandleRemove(AuraEffect const* /*aurEff*/, AuraEffectHandleModes /*mode*/)
        {
            Player* mage = GetTarget() ? GetTarget()->ToPlayer() : nullptr;
            if (!mage)
                return;

            // Atomically unregister and take ownership of recorded damage under _stateMutex before casting
            std::unordered_map<uint64, uint32> recorded = sPage4EffectState->FinishMageRewindField(mage->GetGUID().GetCounter());
            if (GetTargetApplication()->GetRemoveMode() == AURA_REMOVE_BY_EXPIRE
                && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::MAGE_CONV_HEAL_TRIGGER))
            {
                float const radius = static_cast<float>(MageTimeweaver::RIPPLE_RADIUS_YARDS);
                for (auto const& [rawGuid, dmgTaken] : recorded)
                {
                    if (dmgTaken == 0)
                        continue;
                    if (Player* ally = ObjectAccessor::GetPlayer(*mage, ObjectGuid(rawGuid)))
                    {
                        bool const sameGroup = (ally == mage) || (mage->GetGroup() && ally->IsInRaidWith(mage));
                        if (sameGroup && ally->IsInWorld() && ally->IsAlive() && mage->IsWithinDist(ally, radius))
                        {
                            double const retHeal = std::min(
                                static_cast<double>(dmgTaken) * MageTimeweaver::REWIND_FIELD_DAMAGE_RETURN_RATIO,
                                static_cast<double>(ally->GetMaxHealth()) * MageTimeweaver::REWIND_FIELD_RETURN_CAP_MAX_HP_PCT);
                            int32 healVal = static_cast<int32>(std::lround(retHeal));
                            if (healVal > 0)
                                mage->CastCustomSpell(ally, Page4SpellIds::MAGE_CONV_HEAL_TRIGGER, &healVal, nullptr, nullptr, true);
                        }
                    }
                }
            }
        }

        void Register() override
        {
            AfterEffectApply += AuraEffectApplyFn(spell_page4_mage_rewind_field::HandleApply, EFFECT_0, SPELL_AURA_PERIODIC_DUMMY, AURA_EFFECT_HANDLE_REAL);
            OnEffectPeriodic += AuraEffectPeriodicFn(spell_page4_mage_rewind_field::HandlePeriodic, EFFECT_0, SPELL_AURA_PERIODIC_DUMMY);
            AfterEffectRemove += AuraEffectRemoveFn(spell_page4_mage_rewind_field::HandleRemove, EFFECT_0, SPELL_AURA_PERIODIC_DUMMY, AURA_EFFECT_HANDLE_REAL);
        }
    };

    class spell_page4_dk_bone_bolt : public SpellScript
    {
        PrepareSpellScript(spell_page4_dk_bone_bolt);

        int32 _hitDamage = 0;

        void HandleOnHit()
        {
            Player* dk = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 r601 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 601, r601))
                return;

            // Guard: if Bone Bolt missed / was absorbed to 0 before OnHit, never inject STR damage!
            int32 const baseHit = GetHitDamage();
            if (baseHit <= 0)
            {
                _hitDamage = 0;
                return;
            }
            // Spell.dbc already applies EffectBonusMultiplier (0.72) to ShadowSP;
            // here we add ONLY the Strength->SP conversion so ShadowSP is never double-counted.
            Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
            double const strSp = std::max(0.0f, dk->GetStat(STAT_STRENGTH)) * coeffs.dkStrToSpRatio;
            int32 const finalDmg = baseHit + static_cast<int32>(std::lround(strSp * coeffs.dkBoneBoltSpCoeff));
            SetHitDamage(finalDmg);
            _hitDamage = finalDmg > 0 ? finalDmg : 0;
        }

        void HandleAfterHit()
        {
            Player* dk = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* primary = GetHitUnit();
            uint8 rank = 0;
            if (!primary || !Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 601, rank))
                return;

            uint32 const nowMs = getMSTime();
            Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
            Page4PlayerRuntimeState& state = sPage4EffectState->GetOrCreateState(dk->GetGUID().GetCounter());

            // Node 602 (魂力转注, 1..3): 20/35/50% chance on Bone Bolt hit (3s ICD) to discount next Death Coil RP cost by 15/30/45%
            // Applied as a native one-shot SPELLMOD_COST (matches ONLY Death Coil ranks) so miss-refund exploits are impossible!
            uint8 r602 = 0;
            if (Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 602, r602))
            {
                if (getMSTimeDiff(state.dkSoulInfusionLastMs, nowMs) >= DkNecromancer::SOUL_INFUSION_ICD_MS
                    && roll_chance_f(static_cast<float>(LookupByRank(DkNecromancer::SOUL_INFUSION_COIL_PROC_CHANCE, r602) * 100.0)))
                {
                    state.dkSoulInfusionLastMs = nowMs;
                    sPage4EffectState->SetDkSoulInfusionCostMod(dk, r602, true);
                }
            }

            // Node 605 Wave-2 Rework (碎骨齐射, 1..3): every 4th Bone Bolt splinters 50/75/100% OR on single-target deals +25/40/50% crit-equivalent burst + RP refund!
            uint8 volleyRank = 0;
            if (Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 605, volleyRank))
            {
                ++state.dkBoneBoltCastCount;
                if (state.dkBoneBoltCastCount >= DkNecromancer::SHATTER_VOLLEY_EVERY_N)
                {
                    state.dkBoneBoltCastCount = 0;
                    bool const primaryPvp = IsPvpCombatContext(dk, primary);
                    std::size_t const maxSplinters = primaryPvp
                        ? DkNecromancer::SHATTER_VOLLEY_PVP_MAX_TARGETS
                        : DkNecromancer::SHATTER_VOLLEY_SPLINTER_COUNT;
                    std::vector<Unit*> splinters;
                    std::list<Unit*> nearby;
                    Acore::AnyUnfriendlyUnitInObjectRangeCheck check(primary, dk, 10.0f);
                    Acore::UnitListSearcher<Acore::AnyUnfriendlyUnitInObjectRangeCheck> searcher(primary, nearby, check);
                    Cell::VisitObjects(primary, searcher, 10.0f);
                    for (Unit* e : nearby)
                    {
                        if (!e || !e->IsAlive() || e == primary || e == dk)
                            continue;
                        splinters.push_back(e);
                        if (splinters.size() >= maxSplinters)
                            break;
                    }

                    double const baseDmg = _hitDamage > 0
                        ? static_cast<double>(_hitDamage)
                        : (520.0 + GetDkEffectiveNecroSpellPower(dk) * coeffs.dkBoneBoltSpCoeff);

                    if (!splinters.empty() && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::DK_SHATTER_SPLINTER))
                    {
                        uint32 pvpHitCount = 0;
                        for (Unit* e : splinters)
                        {
                            bool const isPvp = IsPvpCombatContext(dk, e);
                            if (isPvp && pvpHitCount >= DkNecromancer::SHATTER_VOLLEY_PVP_MAX_TARGETS)
                                continue;
                            double const mult = isPvp
                                ? DkNecromancer::SHATTER_VOLLEY_PVP_MULT
                                : LookupByRank(DkNecromancer::SHATTER_VOLLEY_PVE_MULT, volleyRank);
                            int32 const splinterDmg = std::max<int32>(1, static_cast<int32>(std::lround(baseDmg * mult)));
                            CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                            args.AddSpellBP0(splinterDmg);
                            dk->CastSpell(e, Page4SpellIds::DK_SHATTER_SPLINTER, args);
                            if (isPvp)
                                ++pvpHitCount;
                        }
                    }
                    else
                    {
                        if (primary->IsAlive() && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::DK_SHATTER_SPLINTER))
                        {
                            double const stMult = LookupByRank(DkNecromancer::SHATTER_VOLLEY_ST_CRIT_BONUS, volleyRank)
                                * (primaryPvp ? 0.70 : 1.0);
                            int32 const stBurst = std::max<int32>(1, static_cast<int32>(std::lround(baseDmg * stMult)));
                            CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                            args.AddSpellBP0(stBurst);
                            dk->CastSpell(primary, Page4SpellIds::DK_SHATTER_SPLINTER, args);
                        }
                        double const rpRefund = LookupByRank(DkNecromancer::SHATTER_VOLLEY_ST_RP_REFUND, volleyRank);
                        double const allowedRp = state.dkRpCapTracker.TryConsume(nowMs, rpRefund, coeffs.dkRpCap60s);
                        if (allowedRp > 0.0)
                            dk->ModifyPower(POWER_RUNIC_POWER, static_cast<int32>(std::lround(allowedRp * 10.0)));
                    }
                }
            }
        }

        void HandleAfterCast()
        {
            Player* dk = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 601, rank))
                return;

            // Wave-2 Node 610: Soul Exhaustion no longer freezes RP generation!
            Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
            Page4PlayerRuntimeState& state = sPage4EffectState->GetOrCreateState(dk->GetGUID().GetCounter());
            double const allowedRp = state.dkRpCapTracker.TryConsume(
                getMSTime(), DkNecromancer::BONE_BOLT_RP_GAIN, coeffs.dkRpCap60s);
            if (allowedRp > 0.0)
            {
                int32 const rpInternal = static_cast<int32>(std::lround(allowedRp * 10.0));
                dk->ModifyPower(POWER_RUNIC_POWER, rpInternal);
            }
        }

        void Register() override
        {
            OnHit += SpellHitFn(spell_page4_dk_bone_bolt::HandleOnHit);
            AfterHit += SpellHitFn(spell_page4_dk_bone_bolt::HandleAfterHit);
            AfterCast += SpellCastFn(spell_page4_dk_bone_bolt::HandleAfterCast);
        }
    };

    class spell_page4_dk_plague_detonate : public AuraScript
    {
        PrepareAuraScript(spell_page4_dk_plague_detonate);

        bool CheckProc(ProcEventInfo& eventInfo)
        {
            SpellInfo const* procSpell = eventInfo.GetSpellInfo();
            if (!procSpell || !ContainsSpellIdBinary(DK_DEATH_COIL_SPELL_IDS, procSpell->Id))
                return false;

            Player* dk = eventInfo.GetActor() ? eventInfo.GetActor()->ToPlayer() : nullptr;
            uint8 rank = 0;
            return Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 604, rank);
        }

        void HandleProc(AuraEffect const* /*aurEff*/, ProcEventInfo& eventInfo)
        {
            PreventDefaultAction();

            Player* dk = eventInfo.GetActor() ? eventInfo.GetActor()->ToPlayer() : nullptr;
            Unit* target = eventInfo.GetActionTarget();
            if (!dk || !target)
                return;

            Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
            uint32 const nowMs = getMSTime();
            bool const has85052 = Page4Glyphs::IsGlyphActive(dk, 85052u);
            uint32 icdMs = static_cast<uint32>(std::lround(std::max(0.0, coeffs.dkPlagueTargetIcdSec) * 1000.0));
            if (has85052)
                icdMs += 3000u; // Glyph 85052 (尸毒连锁雕文): +3s cooldown

            Page4PlayerRuntimeState& state = sPage4EffectState->GetOrCreateState(dk->GetGUID().GetCounter());
            uint64 const key = target->GetGUID().GetRawValue();
            auto icdIt = state.dkPlagueTargetIcdMs.find(key);
            if (icdIt != state.dkPlagueTargetIcdMs.end() && getMSTimeDiff(icdIt->second, nowMs) < icdMs)
                return;

            Aura* bloodPlague = target->GetAura(Page4SpellIds::DK_BLOOD_PLAGUE, dk->GetGUID());
            Aura* frostFever  = target->GetAura(Page4SpellIds::DK_FROST_FEVER, dk->GetGUID());
            if (!bloodPlague && !frostFever)
                return;
            bool const hadBloodPlague = (bloodPlague != nullptr);
            bool const hadFrostFever  = (frostFever != nullptr);

            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 604, rank))
                return;

            int32 const consumeMs = static_cast<int32>(std::lround(std::max(0.0, coeffs.dkPlagueConsumeSec) * 1000.0));
            if (consumeMs <= 0)
                return;

            double const rankTickMult = LookupByRank(DkNecromancer::PLAGUE_DETONATE_TICK_MULT, rank);

            auto detonateDisease = [&](Aura* diseaseAura) -> bool
            {
                if (!diseaseAura || diseaseAura->GetDuration() <= 0)
                    return false;

                AuraEffect const* dotEff = diseaseAura->GetEffect(EFFECT_0);
                if (!dotEff || dotEff->GetAuraType() != SPELL_AURA_PERIODIC_DAMAGE)
                    return false;

                int32 const remainingMs = diseaseAura->GetDuration();
                double const snapshotTick = static_cast<double>(std::max(dotEff->GetAmount(), 0));
                PlagueDetonateCalcResult const calc = ComputePlagueDetonateForDisease(
                    remainingMs, consumeMs, snapshotTick, rankTickMult);
                if (!calc.shouldTrigger)
                    return false;

                SpellInfo const* diseaseSpell = dotEff->GetSpellInfo();
                uint32 burstDmg = static_cast<uint32>(std::lround(calc.burstDamage));
                if (has85052)
                    burstDmg = burstDmg * 75u / 100u; // Glyph 85052: -25% direct detonation burst
                if (diseaseSpell && burstDmg > 0 && target->IsAlive() && !target->IsImmunedToDamage(dk, diseaseSpell))
                {
                    burstDmg = target->SpellDamageBonusTaken(dk, diseaseSpell, burstDmg, DOT, diseaseAura->GetStackAmount());
                    bool const crit = roll_chance_f(dotEff->GetCritChance());
                    if (crit)
                        burstDmg = Unit::SpellCriticalDamageBonus(dk, diseaseSpell, burstDmg, target);

                    // P1-1 fix: route manual DealDamage detonation through pre-log Tank Cap & Incoming DR before CalcAbsorbResist!
                    ApplyPreLogOutgoingTankCap(dk, target, burstDmg);
                    ApplyPreLogIncomingMitigation(target, burstDmg, diseaseSpell->GetSchoolMask());

                    DamageInfo dmgInfo(dk, target, burstDmg, diseaseSpell, diseaseSpell->GetSchoolMask(), DOT);
                    Unit::CalcAbsorbResist(dmgInfo, false, dotEff->GetCasterLevel());
                    uint32 absorb = dmgInfo.GetAbsorb();
                    uint32 resist = dmgInfo.GetResist();
                    uint32 finalDmg = dmgInfo.GetDamage();
                    Unit::DealDamageMods(target, finalDmg, &absorb);
                    dk->SendSpellNonMeleeDamageLog(target, diseaseSpell, finalDmg, diseaseSpell->GetSchoolMask(), absorb, resist, false, 0, crit);
                    Unit::DealDamage(dk, target, finalDmg, nullptr, DOT, diseaseSpell->GetSchoolMask(), diseaseSpell, true);
                }

                // Wave-2 Node 604 Rework: Plague Detonation no longer strips disease duration!
                return true;
            };

            bool const bloodOk = detonateDisease(bloodPlague);
            bool const frostOk = detonateDisease(frostFever);
            if (bloodOk || frostOk)
            {
                state.dkPlagueTargetIcdMs[key] = nowMs;

                // Wave-2 Node 604 Rework: refund 5 RP on detonation (under 60s RP cap)
                double const allowedRp = state.dkRpCapTracker.TryConsume(nowMs, DkNecromancer::PLAGUE_DETONATE_RP_REFUND, coeffs.dkRpCap60s);
                if (allowedRp > 0.0)
                    dk->ModifyPower(POWER_RUNIC_POWER, static_cast<int32>(std::lround(allowedRp * 10.0)));

                // Glyph 85052 (尸毒连锁雕文): spread present diseases to up to 4 enemies within 8 yd (shared 2s ICD with 85059)
                if (has85052 && Page4Glyphs::ConsumePlayerGlyphIcd(dk, 85052u, 2000u))
                {
                    std::list<Unit*> nearby;
                    Acore::AnyUnfriendlyUnitInObjectRangeCheck check(target, dk, 8.0f);
                    Acore::UnitListSearcher<Acore::AnyUnfriendlyUnitInObjectRangeCheck> searcher(target, nearby, check);
                    Cell::VisitObjects(target, searcher, 8.0f);
                    uint32 spreadCount = 0;
                    for (Unit* e : nearby)
                    {
                        if (!e || e == target || !e->IsAlive() || !dk->IsValidAttackTarget(e))
                            continue;
                        if (hadBloodPlague)
                            dk->CastSpell(e, Page4SpellIds::DK_BLOOD_PLAGUE, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                        if (hadFrostFever)
                            dk->CastSpell(e, Page4SpellIds::DK_FROST_FEVER, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                        if (++spreadCount >= 4u)
                            break;
                    }
                }
            }
        }

        void Register() override
        {
            DoCheckProc += AuraCheckProcFn(spell_page4_dk_plague_detonate::CheckProc);
            OnEffectProc += AuraEffectProcFn(spell_page4_dk_plague_detonate::HandleProc, EFFECT_0, SPELL_AURA_DUMMY);
        }
    };

    // 83023 - 巫妖骸骨护盾 (Node 606: 37%/73%/110% SP, capped at 18% PVE / 12% PVP MaxHP)
    class spell_page4_dk_lich_bone_shield : public AuraScript
    {
        PrepareAuraScript(spell_page4_dk_lich_bone_shield);

        void CalculateAmount(AuraEffect const* /*aurEff*/, int32& amount, bool& /*canBeRecalculated*/)
        {
            Player* dk = GetUnitOwner() ? GetUnitOwner()->ToPlayer() : nullptr;
            if (!dk)
            {
                amount = 0;
                return;
            }
            int32 microAmt = 0;
            if (sPage4EffectState->ConsumeDk85054PendingMicroShield(dk->GetGUID().GetCounter(), microAmt))
            {
                amount = microAmt;
                return;
            }
            uint8 r606 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 606, r606))
            {
                amount = 0;
                return;
            }

            Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
            double const sp = static_cast<double>(std::max(0, dk->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_SHADOW)))
                + std::max(0.0f, dk->GetStat(STAT_STRENGTH)) * coeffs.dkStrToSpRatio;
            double const raw = sp * LookupByRank(DkNecromancer::LICH_WARD_SP_COEFF, r606);
            bool const isPvp = (dk->FindMap() && dk->FindMap()->IsBattlegroundOrArena()) || dk->IsPvP();
            double const cap = static_cast<double>(dk->GetMaxHealth())
                * (isPvp ? DkNecromancer::LICH_WARD_MAX_HP_PCT_PVP : DkNecromancer::LICH_WARD_MAX_HP_PCT_PVE);
            amount = static_cast<int32>(std::lround(std::min(raw, cap)));
        }

        void HandleRemove(AuraEffect const* aurEff, AuraEffectHandleModes /*mode*/)
        {
            Player* dk = GetTarget() ? GetTarget()->ToPlayer() : nullptr;
            if (!dk)
                return;
            // Micro bone shield spawned by Glyph 85054 already knocked back on hit; skip Node 606 break knockback
            if (sPage4EffectState->ConsumeDk85054MicroShieldActive(dk->GetGUID().GetCounter()))
                return;
            if (!dk->IsAlive())
                return;
            AuraRemoveMode const removeMode = GetTargetApplication()->GetRemoveMode();
            if (removeMode == AURA_REMOVE_BY_ENEMY_SPELL || (aurEff && aurEff->GetAmount() <= 0))
            {
                std::list<Unit*> enemies;
                float const radius = static_cast<float>(DkNecromancer::LICH_WARD_KNOCKBACK_YARDS);
                Acore::AnyUnfriendlyUnitInObjectRangeCheck check(dk, dk, radius);
                Acore::UnitListSearcher<Acore::AnyUnfriendlyUnitInObjectRangeCheck> searcher(dk, enemies, check);
                Cell::VisitObjects(dk, searcher, radius);
                for (Unit* e : enemies)
                {
                    if (!e || !e->IsAlive() || e == dk || IsBossCreatureUnit(e))
                        continue;
                    e->KnockbackFrom(dk->GetPositionX(), dk->GetPositionY(), 10.0f, 5.0f);
                }
            }
        }

        void Register() override
        {
            DoEffectCalcAmount += AuraEffectCalcAmountFn(spell_page4_dk_lich_bone_shield::CalculateAmount, EFFECT_0, SPELL_AURA_SCHOOL_ABSORB);
            AfterEffectRemove += AuraEffectRemoveFn(spell_page4_dk_lich_bone_shield::HandleRemove, EFFECT_0, SPELL_AURA_SCHOOL_ABSORB, AURA_EFFECT_HANDLE_REAL);
        }
    };

    // 83025 - 巫妖形态 (Node 610 Wave-2: instant Bone Bolt + 25% spell haste + -30% RP cost; applies mild -8% 83026 on expire)
    class spell_page4_dk_lich_form : public AuraScript
    {
        PrepareAuraScript(spell_page4_dk_lich_form);

        void HandleApply(AuraEffect const* /*aurEff*/, AuraEffectHandleModes /*mode*/)
        {
            if (Player* dk = GetTarget() ? GetTarget()->ToPlayer() : nullptr)
                sPage4EffectState->SetDkLichFormCastMod(dk, true);
        }

        void HandleRemove(AuraEffect const* /*aurEff*/, AuraEffectHandleModes /*mode*/)
        {
            Player* dk = GetTarget() ? GetTarget()->ToPlayer() : nullptr;
            if (!dk)
                return;
            sPage4EffectState->SetDkLichFormCastMod(dk, false);
            if (GetTargetApplication()->GetRemoveMode() == AURA_REMOVE_BY_EXPIRE
                && dk->IsAlive()
                && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::DK_SOUL_EXHAUSTION))
            {
                dk->CastSpell(dk, Page4SpellIds::DK_SOUL_EXHAUSTION, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
            }
        }

        void Register() override
        {
            AfterEffectApply += AuraEffectApplyFn(spell_page4_dk_lich_form::HandleApply, EFFECT_2, SPELL_AURA_DUMMY, AURA_EFFECT_HANDLE_REAL);
            AfterEffectRemove += AuraEffectRemoveFn(spell_page4_dk_lich_form::HandleRemove, EFFECT_2, SPELL_AURA_DUMMY, AURA_EFFECT_HANDLE_REAL);
        }
    };

    class spell_page4_dk_frostbone_lord : public SpellScript
    {
        PrepareSpellScript(spell_page4_dk_frostbone_lord);

        void HandleBeforeCast()
        {
            Player* dk = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 609, rank))
                return;

            Page4PlayerRuntimeState& state = sPage4EffectState->GetOrCreateState(dk->GetGUID().GetCounter());
            sPage4EffectState->DespawnTrackedSummons(dk, state.dkFrostboneSummons);

            // Glyph 85053 (双生骨弓雕文): +15s CD and spawn fragile companion skeletal archer
            if (dk->HasAura(85053u))
            {
                dk->GetSpellHistory()->ModifyCooldown(Page4SpellIds::DK_FROSTBONE_LORD, 15000);
                if (Creature* extra = dk->SummonCreature(
                    PAGE4_CREATURE_ELITE_SKELETAL_MAGE,
                    dk->GetPositionX() + 2.0f, dk->GetPositionY() + 2.0f, dk->GetPositionZ(),
                    dk->GetOrientation(), TEMPSUMMON_TIMED_DESPAWN,
                    DkNecromancer::FROSTBONE_LORD_DURATION_SEC * IN_MILLISECONDS))
                {
                    uint32 const halfHp = std::max<uint32>(1u, extra->GetMaxHealth() / 2u);
                    extra->SetMaxHealth(halfHp);
                    extra->SetHealth(halfHp);
                }
            }
        }

        void Register() override
        {
            BeforeCast += SpellCastFn(spell_page4_dk_frostbone_lord::HandleBeforeCast);
        }
    };

    class spell_page4_shaman_shield_pulse_proc : public AuraScript
    {
        PrepareAuraScript(spell_page4_shaman_shield_pulse_proc);

        bool CheckProc(ProcEventInfo& /*eventInfo*/)
        {
            Player* shaman = GetTarget() ? GetTarget()->ToPlayer() : nullptr;
            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(shaman, CLASS_SHAMAN, 703, rank))
                return false;
            return sPage4EffectState->IsShamanStanceActive(shaman->GetGUID().GetCounter());
        }

        void HandleProc(AuraEffect const* /*aurEff*/, ProcEventInfo& /*eventInfo*/)
        {
            PreventDefaultAction();
            Player* shaman = GetTarget() ? GetTarget()->ToPlayer() : nullptr;
            if (!shaman || !Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::SHAMAN_SHIELD_PULSE))
                return;
            shaman->CastSpell(shaman, Page4SpellIds::SHAMAN_SHIELD_PULSE, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
        }

        void Register() override
        {
            DoCheckProc += AuraCheckProcFn(spell_page4_shaman_shield_pulse_proc::CheckProc);
            OnEffectProc += AuraEffectProcFn(spell_page4_shaman_shield_pulse_proc::HandleProc, EFFECT_0, SPELL_AURA_DUMMY);
        }
    };

    class spell_page4_shaman_earth_shatter_proc : public AuraScript
    {
        PrepareAuraScript(spell_page4_shaman_earth_shatter_proc);

        bool CheckProc(ProcEventInfo& eventInfo)
        {
            SpellInfo const* procSpell = eventInfo.GetSpellInfo();
            if (!procSpell || !IsShamanAoeShockTriggerSpell(procSpell->Id))
                return false;

            Player* shaman = GetTarget() ? GetTarget()->ToPlayer() : nullptr;
            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(shaman, CLASS_SHAMAN, 704, rank))
                return false;
            return sPage4EffectState->IsShamanStanceActive(shaman->GetGUID().GetCounter());
        }

        void HandleProc(AuraEffect const* /*aurEff*/, ProcEventInfo& /*eventInfo*/)
        {
            PreventDefaultAction();
            Player* shaman = GetTarget() ? GetTarget()->ToPlayer() : nullptr;
            if (!shaman || !Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::SHAMAN_EARTH_SHATTER))
                return;
            // Glyph 85061 (余震裂地雕文 Wave-2 pure-trap fix): ICD 3s -> 1.5s, tick AP 0.14 -> 0.20!
            if (Page4Glyphs::IsGlyphActive(shaman, 85061u)
                && !Page4Glyphs::ConsumePlayerGlyphIcd(shaman, 85061u, 1500u))
            {
                return;
            }
            shaman->CastSpell(shaman, Page4SpellIds::SHAMAN_EARTH_SHATTER, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
            if (Page4Glyphs::IsGlyphActive(shaman, 85061u))
            {
                // Raw pre-cap base tick damage; ModifySpellDamageTaken applies Shaman 0.55 tank cap exactly once!
                uint32 const tickDmg = std::max<uint32>(1u, static_cast<uint32>(std::lround(
                    160.0 + std::max(0.0f, shaman->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.20)));
                Page4Glyphs::SpawnGlyphGroundZone(shaman, 85061u, 85421u,
                    shaman->GetPositionX(), shaman->GetPositionY(), shaman->GetPositionZ(),
                    static_cast<float>(ShamanEarthwarden::EARTH_SHATTER_RADIUS_YARDS),
                    GetRuntimeCoefficients().shamanAoeTargetCap, 6u, tickDmg, true, true);
            }
        }

        void Register() override
        {
            DoCheckProc += AuraCheckProcFn(spell_page4_shaman_earth_shatter_proc::CheckProc);
            OnEffectProc += AuraEffectProcFn(spell_page4_shaman_earth_shatter_proc::HandleProc, EFFECT_0, SPELL_AURA_DUMMY);
        }
    };

    class spell_page4_shaman_shield_pulse : public SpellScript
    {
        PrepareSpellScript(spell_page4_shaman_shield_pulse);

        void HandleAfterCast()
        {
            Player* shaman = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(shaman, CLASS_SHAMAN, 703, rank))
                return;
            if (!sPage4EffectState->IsShamanStanceActive(shaman->GetGUID().GetCounter()))
                return;

            uint32 const maxMana = shaman->GetMaxPower(POWER_MANA);
            if (maxMana == 0)
                return;

            Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
            double const requested = static_cast<double>(maxMana) * LookupByRank(ShamanEarthwarden::SHIELD_PULSE_MANA_PCT, rank);
            double const cap60s = static_cast<double>(maxMana) * coeffs.shamanManaCap60sPct;

            Page4PlayerRuntimeState& state = sPage4EffectState->GetOrCreateState(shaman->GetGUID().GetCounter());
            double const allowed = state.shamanManaCapTracker.TryConsume(getMSTime(), requested, cap60s);
            if (allowed > 0.0)
                shaman->ModifyPower(POWER_MANA, static_cast<int32>(std::lround(allowed)));

            // Wave-2 Node 703 Rework: stacking +3% armor (up to 5 stacks) + 4s 2/4/6% DR on block!
            sPage4EffectState->OnShamanShieldBlockBuff(shaman, rank);
        }

        void Register() override
        {
            AfterCast += SpellCastFn(spell_page4_shaman_shield_pulse::HandleAfterCast);
        }
    };

    class spell_page4_shaman_earth_shatter : public SpellScript
    {
        PrepareSpellScript(spell_page4_shaman_earth_shatter);

        void FilterTargets(std::list<WorldObject*>& targets)
        {
            uint32 const aoeCap = GetRuntimeCoefficients().shamanAoeTargetCap;
            if (aoeCap == 0)
            {
                targets.clear();
                return;
            }
            if (targets.size() > aoeCap)
                targets.resize(aoeCap);
        }

        void HandleOnHit()
        {
            Player* shaman = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetHitUnit();
            uint8 rank = 0;
            if (!target || !Page4EffectStateMgr::CheckEffectGuard(shaman, CLASS_SHAMAN, 704, rank))
                return;

            double const baseRoll = static_cast<double>(urand(
                static_cast<uint32>(ShamanEarthwarden::EARTH_SHATTER_BASE_DMG_MIN),
                static_cast<uint32>(ShamanEarthwarden::EARTH_SHATTER_BASE_DMG_MAX)));
            double const ap = static_cast<double>(std::max(0.0f, shaman->GetTotalAttackPowerValue(BASE_ATTACK)));
            double dmg = ComputeEarthShatterDamage(baseRoll, ap, ShamanEarthwarden::EARTH_SHATTER_DMG_TUNE_SCALE);
            // Glyph 85061 (余震裂地雕文 Wave-2 pure-trap fix): direct cut reduced -25% -> -10%
            if (Page4Glyphs::IsGlyphActive(shaman, 85061u))
                dmg *= 0.90;
            SetHitDamage(static_cast<int32>(std::lround(dmg)));
        }

        void HandleAfterHit()
        {
            Player* shaman = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetHitUnit();
            uint8 rank = 0;
            if (!target || !Page4EffectStateMgr::CheckEffectGuard(shaman, CLASS_SHAMAN, 704, rank))
                return;
            if (!sPage4EffectState->IsShamanStanceActive(shaman->GetGUID().GetCounter()))
                return;

            // Wave-2 Node 704 Rework: 1.5s non-boss shock stun + 2% MaxMana restore (3s ICD under 60s mana cap)!
            if (target->IsAlive() && !target->IsPlayer() && !IsBossCreatureUnit(target))
            {
                shaman->CastSpell(target, 20253u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                if (Aura* stun = target->GetAura(20253u, shaman->GetGUID()))
                    stun->SetDuration(static_cast<int32>(ShamanEarthwarden::EARTH_SHATTER_STUN_MS));
            }
            {
                uint32 const nowMs = getMSTime();
                uint32 const maxMana = shaman->GetMaxPower(POWER_MANA);
                Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(shaman->GetGUID().GetCounter());
                if (maxMana > 0 && getMSTimeDiff(st.shamanEarthShatterManaLastMs, nowMs) >= ShamanEarthwarden::EARTH_SHATTER_MANA_ICD_MS)
                {
                    st.shamanEarthShatterManaLastMs = nowMs;
                    Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
                    double const req = static_cast<double>(maxMana) * ShamanEarthwarden::EARTH_SHATTER_MANA_PCT;
                    double const allowed = st.shamanManaCapTracker.TryConsume(nowMs, req, static_cast<double>(maxMana) * coeffs.shamanManaCap60sPct);
                    if (allowed >= 1.0)
                        shaman->ModifyPower(POWER_MANA, static_cast<int32>(std::lround(allowed)));
                }
            }

            int32 const dealtDmg = GetHitDamage();
            if (dealtDmg <= 0)
                return;

            double const extraThreat = ComputeEarthShatterExtraThreat(
                static_cast<double>(dealtDmg),
                rank,
                ShamanEarthwarden::THREAT_MULT_BASE,
                GetRuntimeCoefficients().shamanThreatMultCap);
            if (extraThreat > 0.0)
                target->AddThreat(shaman, static_cast<float>(extraThreat), SPELL_SCHOOL_MASK_NATURE, GetSpellInfo());
        }

        void Register() override
        {
            OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(spell_page4_shaman_earth_shatter::FilterTargets, EFFECT_0, TARGET_UNIT_SRC_AREA_ENEMY);
            OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(spell_page4_shaman_earth_shatter::FilterTargets, EFFECT_1, TARGET_UNIT_SRC_AREA_ENEMY);
            OnHit += SpellHitFn(spell_page4_shaman_earth_shatter::HandleOnHit);
            AfterHit += SpellHitFn(spell_page4_shaman_earth_shatter::HandleAfterHit);
        }
    };

    class spell_page4_shaman_earth_shatter_aura : public AuraScript
    {
        PrepareAuraScript(spell_page4_shaman_earth_shatter_aura);

        void CalculateSlowAmount(AuraEffect const* aurEff, int32& amount, bool& /*canBeRecalculated*/)
        {
            Unit* target = GetUnitOwner();
            if (!target)
                return;

            int32 strongestExisting = 0;
            for (AuraEffect const* other : target->GetAuraEffectsByType(SPELL_AURA_MOD_MELEE_HASTE))
            {
                if (!other || other == aurEff || other->GetId() == aurEff->GetId())
                    continue;
                if (other->GetAmount() < strongestExisting)
                    strongestExisting = other->GetAmount();
            }

            amount = ResolveAttackSpeedSlowExclusiveHighest(
                strongestExisting, ShamanEarthwarden::EARTH_SHATTER_ATTACK_SPEED_SLOW_PCT);
        }

        void Register() override
        {
            DoEffectCalcAmount += AuraEffectCalcAmountFn(
                spell_page4_shaman_earth_shatter_aura::CalculateSlowAmount, EFFECT_1, SPELL_AURA_MOD_MELEE_HASTE);
        }
    };

    class spell_page4_shaman_spirit_earth_elem : public SpellScript
    {
        PrepareSpellScript(spell_page4_shaman_spirit_earth_elem);

        void HandleBeforeCast()
        {
            Player* shaman = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(shaman, CLASS_SHAMAN, 710, rank))
                return;

            Page4PlayerRuntimeState& state = sPage4EffectState->GetOrCreateState(shaman->GetGUID().GetCounter());
            sPage4EffectState->DespawnTrackedSummons(shaman, state.shamanEarthElemSummons);
        }

        void Register() override
        {
            BeforeCast += SpellCastFn(spell_page4_shaman_spirit_earth_elem::HandleBeforeCast);
        }
    };

    // =========================================================================
    // Batch-2 SpellScripts & AuraScripts: 1. Warrior · Gladiator
    // =========================================================================

    // 83322 - 盾牌冲锋
    class spell_page4_warrior_shield_charge : public SpellScript
    {
        PrepareSpellScript(spell_page4_warrior_shield_charge);

        void HandleBeforeCast()
        {
            Player* warrior = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetExplTargetUnit();
            if (!warrior || !target || warrior == target)
                return;

            if (warrior->GetDistance(target) >= 6.0f)
            {
                float x = 0.0f, y = 0.0f, z = 0.0f;
                target->GetContactPoint(warrior, x, y, z);
                warrior->GetMotionMaster()->MoveCharge(x, y, z, SPEED_CHARGE, EVENT_CHARGE, nullptr, true);
            }
        }

        void HandleOnHit()
        {
            Player* warrior = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            if (!warrior)
                return;

            int32 const bonus = static_cast<int32>(std::lround(
                std::max(0.0f, warrior->GetTotalAttackPowerValue(BASE_ATTACK)) * WarriorGladiator::SHIELD_CHARGE_AP_COEFF));
            SetHitDamage(GetHitDamage() + bonus);

            if (Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::WARRIOR_GLADIATOR_ONSLAUGHT))
                warrior->CastSpell(warrior, Page4SpellIds::WARRIOR_GLADIATOR_ONSLAUGHT, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
        }

        void Register() override
        {
            BeforeCast += SpellCastFn(spell_page4_warrior_shield_charge::HandleBeforeCast);
            OnHit += SpellHitFn(spell_page4_warrior_shield_charge::HandleOnHit);
        }
    };

    // 83323 - 碎盾重击 (Wave-2 Unbind: granted by 101 baseline at 0.35 AP; 106 upgrades to 0.50/0.65/0.80 AP)
    class spell_page4_warrior_shieldbreaker_slam : public SpellScript
    {
        PrepareSpellScript(spell_page4_warrior_shieldbreaker_slam);

        void HandleOnHit()
        {
            Player* warrior = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetHitUnit();
            uint8 r101 = 0;
            if (!target || !Page4EffectStateMgr::CheckEffectGuard(warrior, CLASS_WARRIOR, 101, r101))
                return;

            uint8 r106 = 0;
            bool const has106 = Page4EffectStateMgr::CheckEffectGuard(warrior, CLASS_WARRIOR, 106, r106);
            double const coeff = has106
                ? LookupByRank(WarriorGladiator::SHIELDBREAKER_AP_COEFF, r106)
                : WarriorGladiator::SHIELDBREAKER_BASE_AP_COEFF;
            int32 const bonus = static_cast<int32>(std::lround(
                std::max(0.0f, warrior->GetTotalAttackPowerValue(BASE_ATTACK)) * coeff));
            SetHitDamage(GetHitDamage() + bonus);

            if (Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::WARRIOR_SHATTERED_GUARD))
                warrior->CastSpell(target, Page4SpellIds::WARRIOR_SHATTERED_GUARD, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
        }

        void Register() override
        {
            OnHit += SpellHitFn(spell_page4_warrior_shieldbreaker_slam::HandleOnHit);
        }
    };

    // 83324 - 斯巴达战吼 (Wave-2 Anti-Autopilot: removed redundant Shield Slam reset overlapping 104; grants +20 Rage burst fuel!)
    class spell_page4_warrior_spartan_cry : public SpellScript
    {
        PrepareSpellScript(spell_page4_warrior_spartan_cry);

        void HandleAfterCast()
        {
            Player* warrior = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            if (!warrior)
                return;
            warrior->ModifyPower(POWER_RAGE, 200);
        }

        void Register() override
        {
            AfterCast += SpellCastFn(spell_page4_warrior_spartan_cry::HandleAfterCast);
        }
    };

    // 83325 - 决斗旌旗
    class spell_page4_warrior_gladiator_banner : public SpellScript
    {
        PrepareSpellScript(spell_page4_warrior_gladiator_banner);

        void HandleAfterCast()
        {
            if (Player* warrior = GetCaster() ? GetCaster()->ToPlayer() : nullptr)
                warrior->ModifyPower(POWER_RAGE, WarriorGladiator::BANNER_INITIAL_RAGE_INTERNAL);
        }

        void Register() override
        {
            AfterCast += SpellCastFn(spell_page4_warrior_gladiator_banner::HandleAfterCast);
        }
    };

    // =========================================================================
    // Batch-2 SpellScripts & AuraScripts: 2. Paladin · Inquisition
    // =========================================================================

    // 83421 - 圣光裁决箭
    class spell_page4_paladin_verdict_bolt : public SpellScript
    {
        PrepareSpellScript(spell_page4_paladin_verdict_bolt);

        void HandleOnHit()
        {
            Player* paladin = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetHitUnit();
            uint8 r201 = 0;
            if (!target || !Page4EffectStateMgr::CheckEffectGuard(paladin, CLASS_PALADIN, 201, r201))
                return;

            double const sp = GetPaladinEffectiveHolySpellPower(paladin);
            SetHitDamage(GetHitDamage() + static_cast<int32>(std::lround(sp * PaladinInquisition::VERDICT_BOLT_SP_COEFF)));

            // Apply up to 3 stacks of 83425 Holy Brand
            if (Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::PALADIN_HOLY_BRAND))
                paladin->CastSpell(target, Page4SpellIds::PALADIN_HOLY_BRAND, CastSpellExtraArgs(TRIGGERED_FULL_MASK));

            // Node 202: Radiant Bowstring Mana refund
            uint8 r202 = 0;
            if (Page4EffectStateMgr::CheckEffectGuard(paladin, CLASS_PALADIN, 202, r202))
            {
                paladin->ModifyPower(POWER_MANA, static_cast<int32>(std::lround(
                    paladin->GetMaxPower(POWER_MANA) * LookupByRank(PaladinInquisition::BOWSTRING_MANA_REFUND_PCT, r202))));
            }

            // Node 203: Prismatic Shard refraction
            uint8 r203 = 0;
            if (Page4EffectStateMgr::CheckEffectGuard(paladin, CLASS_PALADIN, 203, r203)
                && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::PALADIN_PRISMATIC_SHARD)
                && roll_chance_f(35.0f))
            {
                int32 const shardDmg = static_cast<int32>(std::lround(
                    GetHitDamage() * LookupByRank(PaladinInquisition::PRISMATIC_SHARD_RATIO, r203) * 0.5));
                if (shardDmg > 0)
                {
                    CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                    args.AddSpellBP0(shardDmg);
                    paladin->CastSpell(target, Page4SpellIds::PALADIN_PRISMATIC_SHARD, args);
                }
            }
        }

        void Register() override
        {
            OnHit += SpellHitFn(spell_page4_paladin_verdict_bolt::HandleOnHit);
        }
    };

    // 83422 - 破晓圣枪
    class spell_page4_paladin_dawnbreaker_lance : public SpellScript
    {
        PrepareSpellScript(spell_page4_paladin_dawnbreaker_lance);

        SpellModifier* _glyph85013CritMod = nullptr;

        void ClearGlyph85013CritMod()
        {
            if (!_glyph85013CritMod)
                return;
            SpellModifier* mod = _glyph85013CritMod;
            _glyph85013CritMod = nullptr;
            if (Player* paladin = GetCaster() ? GetCaster()->ToPlayer() : nullptr)
                paladin->AddSpellMod(mod, false); // deletes mod when ownerAura == nullptr
            else
                delete mod;
        }

        void HandleBeforeCast()
        {
            Player* paladin = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetExplTargetUnit();
            // Glyph 85013 (贯日圣枪雕文): TRUE guaranteed critical strike vs targets < 35% HP (zero double-crit!)
            if (paladin && target && target->GetHealthPct() < 35.0f && Page4Glyphs::IsGlyphActive(paladin, 85013u))
            {
                ClearGlyph85013CritMod();
                _glyph85013CritMod = new SpellModifier(nullptr);
                _glyph85013CritMod->op = SPELLMOD_CRITICAL_CHANCE;
                _glyph85013CritMod->type = SPELLMOD_FLAT;
                _glyph85013CritMod->value = 100;
                _glyph85013CritMod->spellId = Page4SpellIds::PALADIN_DAWNBREAKER_LANCE; // fam=10
                _glyph85013CritMod->mask = flag96(0, 0, 0x40000000u); // matched ONLY for 83422 in OnIsAffectedBySpellModCheck
                paladin->AddSpellMod(_glyph85013CritMod, true);
            }
        }

        void HandleAfterCast()
        {
            ClearGlyph85013CritMod();
        }

        void Unload() override
        {
            ClearGlyph85013CritMod();
        }

        void HandleOnHit()
        {
            Player* paladin = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetHitUnit();
            uint8 r201 = 0;
            if (!target || !Page4EffectStateMgr::CheckEffectGuard(paladin, CLASS_PALADIN, 201, r201))
                return;

            uint8 r206 = 0;
            bool const has206 = Page4EffectStateMgr::CheckEffectGuard(paladin, CLASS_PALADIN, 206, r206);
            double const sp = GetPaladinEffectiveHolySpellPower(paladin);
            double const coeff = has206
                ? LookupByRank(PaladinInquisition::DAWNBREAKER_SP_COEFF, r206)
                : PaladinInquisition::DAWNBREAKER_BASE_SP_COEFF;
            int32 dmg = GetHitDamage() + static_cast<int32>(std::lround(sp * coeff));

            if (Aura* brand = target->GetAura(Page4SpellIds::PALADIN_HOLY_BRAND, paladin->GetGUID()))
            {
                if (brand->GetStackAmount() >= 3)
                {
                    dmg = static_cast<int32>(std::lround(static_cast<double>(dmg) * (1.0 + PaladinInquisition::DAWNBREAKER_3STACK_DETONATE_MULT)));
                    target->RemoveAura(brand);
                }
            }
            SetHitDamage(dmg);

            double const manaPct = has206 ? LookupByRank(PaladinInquisition::DAWNBREAKER_MANA_RESTORE_PCT, r206) : 0.0;
            if (manaPct > 0.0)
                paladin->ModifyPower(POWER_MANA, static_cast<int32>(std::lround(paladin->GetMaxPower(POWER_MANA) * manaPct)));

            // Node 208: Aegis of Conviction shield
            uint8 r208 = 0;
            if (Page4EffectStateMgr::CheckEffectGuard(paladin, CLASS_PALADIN, 208, r208)
                && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::PALADIN_AEGIS_OF_LIGHT))
            {
                uint32 const nowMs = getMSTime();
                Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(paladin->GetGUID().GetCounter());
                if (getMSTimeDiff(st.paladinAegisLastMs, nowMs) >= PaladinInquisition::AEGIS_ICD_MS)
                {
                    st.paladinAegisLastMs = nowMs;
                    int32 const absorb = static_cast<int32>(std::lround(std::min(
                        sp * LookupByRank(PaladinInquisition::AEGIS_SHIELD_SP_COEFF, r208),
                        static_cast<double>(paladin->GetMaxHealth()) * PaladinInquisition::AEGIS_SHIELD_MAX_HP_CAP)));
                    if (absorb > 0)
                    {
                        CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                        args.AddSpellBP0(absorb);
                        paladin->CastSpell(paladin, Page4SpellIds::PALADIN_AEGIS_OF_LIGHT, args);
                    }
                }
            }
        }

        void Register() override
        {
            BeforeCast += SpellCastFn(spell_page4_paladin_dawnbreaker_lance::HandleBeforeCast);
            AfterCast += SpellCastFn(spell_page4_paladin_dawnbreaker_lance::HandleAfterCast);
            OnHit += SpellHitFn(spell_page4_paladin_dawnbreaker_lance::HandleOnHit);
        }
    };

    // 83423 - 天罚光炮
    class spell_page4_paladin_heavens_bombardment : public SpellScript
    {
        PrepareSpellScript(spell_page4_paladin_heavens_bombardment);

        void FilterTargets(std::list<WorldObject*>& targets)
        {
            if (targets.size() > 5)
                targets.resize(5);
        }

        void HandleOnHit()
        {
            Player* paladin = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            if (!paladin)
                return;
            double const sp = GetPaladinEffectiveHolySpellPower(paladin);
            SetHitDamage(GetHitDamage() + static_cast<int32>(std::lround(sp * PaladinInquisition::BOMBARDMENT_SP_COEFF)));
        }

        void Register() override
        {
            OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(spell_page4_paladin_heavens_bombardment::FilterTargets, EFFECT_0, TARGET_UNIT_DEST_AREA_ENEMY);
            OnHit += SpellHitFn(spell_page4_paladin_heavens_bombardment::HandleOnHit);
        }
    };

    // 83424 - 大审判官形态 (SpellScript + AuraScript pair)
    class spell_page4_paladin_inquisitor_ascendance : public SpellScript
    {
        PrepareSpellScript(spell_page4_paladin_inquisitor_ascendance);

        void HandleAfterCast()
        {
            Player* paladin = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            if (!paladin)
                return;
            paladin->GetSpellHistory()->ResetCooldown(Page4SpellIds::PALADIN_DAWNBREAKER_LANCE, true);
            for (uint32 exoId : PALADIN_EXORCISM_SPELL_IDS)
                paladin->GetSpellHistory()->ResetCooldown(exoId, true);
        }

        void Register() override
        {
            AfterCast += SpellCastFn(spell_page4_paladin_inquisitor_ascendance::HandleAfterCast);
        }
    };

    class spell_page4_paladin_inquisitor_ascendance_aura : public AuraScript
    {
        PrepareAuraScript(spell_page4_paladin_inquisitor_ascendance_aura);

        void HandleRemove(AuraEffect const* /*aurEff*/, AuraEffectHandleModes /*mode*/)
        {
            if (GetTargetApplication()->GetRemoveMode() == AURA_REMOVE_BY_EXPIRE)
            {
                if (Unit* owner = GetTarget())
                {
                    if (owner->IsAlive() && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::PALADIN_RADIANT_OVERLOAD))
                        owner->CastSpell(owner, Page4SpellIds::PALADIN_RADIANT_OVERLOAD, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                }
            }
        }

        void Register() override
        {
            AfterEffectRemove += AuraEffectRemoveFn(spell_page4_paladin_inquisitor_ascendance_aura::HandleRemove, EFFECT_1, SPELL_AURA_DUMMY, AURA_EFFECT_HANDLE_REAL);
        }
    };

    // =========================================================================
    // Batch-2 SpellScripts & AuraScripts: 3. Hunter · Beastmaster Ranger
    // =========================================================================

    // 83522 - 侧翼打击
    class spell_page4_hunter_flanking_strike : public SpellScript
    {
        PrepareSpellScript(spell_page4_hunter_flanking_strike);

        void HandleOnHit()
        {
            Player* hunter = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetHitUnit();
            if (!hunter || !target)
                return;

            double const ap = std::max(0.0f, hunter->GetTotalAttackPowerValue(BASE_ATTACK));
            SetHitDamage(GetHitDamage() + static_cast<int32>(std::lround(ap * HunterBeastmaster::FLANKING_AP_COEFF)));

            if (Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::HUNTER_BEAST_SYNERGY))
            {
                hunter->CastSpell(hunter, Page4SpellIds::HUNTER_BEAST_SYNERGY, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                if (Pet* pet = hunter->GetPet())
                {
                    if (pet->IsAlive())
                    {
                        hunter->CastSpell(pet, Page4SpellIds::HUNTER_BEAST_SYNERGY, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                        if (pet->GetAI() && pet->IsValidAttackTarget(target))
                            pet->GetAI()->AttackStart(target);
                    }
                }
            }

            uint8 r302 = 0;
            if (Page4EffectStateMgr::CheckEffectGuard(hunter, CLASS_HUNTER, 302, r302)
                && r302 <= HunterBeastmaster::FERAL_SYNERGY_HEAL_PCT.size())
            {
                double const pct = HunterBeastmaster::FERAL_SYNERGY_HEAL_PCT[r302 - 1];
                hunter->ModifyHealth(static_cast<int32>(std::lround(hunter->GetMaxHealth() * pct)));
                if (Pet* pet = hunter->GetPet())
                    if (pet->IsAlive())
                        pet->ModifyHealth(static_cast<int32>(std::lround(pet->GetMaxHealth() * pct)));
            }
        }

        void Register() override
        {
            OnHit += SpellHitFn(spell_page4_hunter_flanking_strike::HandleOnHit);
        }
    };

    // 83523 - 荒野旋斩
    class spell_page4_hunter_wild_cleave : public SpellScript
    {
        PrepareSpellScript(spell_page4_hunter_wild_cleave);

        void FilterTargets(std::list<WorldObject*>& targets)
        {
            if (targets.size() > 4)
                targets.resize(4);
        }

        void HandleOnHit()
        {
            Player* hunter = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 r301 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(hunter, CLASS_HUNTER, 301, r301))
                return;

            uint8 r306 = 0;
            bool const has306 = Page4EffectStateMgr::CheckEffectGuard(hunter, CLASS_HUNTER, 306, r306);
            double const coeff = has306
                ? LookupByRank(HunterBeastmaster::WILD_CLEAVE_AP_COEFF, r306)
                : HunterBeastmaster::WILD_CLEAVE_BASE_AP_COEFF;
            SetHitDamage(GetHitDamage() + static_cast<int32>(std::lround(
                std::max(0.0f, hunter->GetTotalAttackPowerValue(BASE_ATTACK)) * coeff)));
        }

        void HandleAfterCast()
        {
            Player* hunter = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 r301 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(hunter, CLASS_HUNTER, 301, r301))
                return;

            if (Pet* pet = hunter->GetPet())
            {
                if (pet->IsAlive())
                {
                    uint8 r306 = 0;
                    bool const has306 = Page4EffectStateMgr::CheckEffectGuard(hunter, CLASS_HUNTER, 306, r306);
                    double const healPct = has306
                        ? LookupByRank(HunterBeastmaster::WILD_CLEAVE_PET_HEAL_PCT, r306)
                        : HunterBeastmaster::WILD_CLEAVE_BASE_PET_HEAL_PCT;
                    pet->ModifyHealth(static_cast<int32>(std::lround(pet->GetMaxHealth() * healPct)));
                }
            }
        }

        void Register() override
        {
            OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(spell_page4_hunter_wild_cleave::FilterTargets, EFFECT_0, TARGET_UNIT_SRC_AREA_ENEMY);
            OnHit += SpellHitFn(spell_page4_hunter_wild_cleave::HandleOnHit);
            AfterCast += SpellCastFn(spell_page4_hunter_wild_cleave::HandleAfterCast);
        }
    };

    // 83524 - 雷克萨战嚎
    class spell_page4_hunter_moknathal_roar : public SpellScript
    {
        PrepareSpellScript(spell_page4_hunter_moknathal_roar);

        void HandleAfterCast()
        {
            Player* hunter = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            if (!hunter)
                return;

            hunter->GetSpellHistory()->ResetCooldown(Page4SpellIds::HUNTER_FLANKING_STRIKE, true);
            hunter->GetSpellHistory()->ResetCooldown(HUNTER_KILL_COMMAND_SPELL_ID, true);
            if (Pet* pet = hunter->GetPet())
            {
                if (pet->IsAlive() && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::HUNTER_BEAST_SYNERGY))
                    hunter->CastSpell(pet, Page4SpellIds::HUNTER_BEAST_SYNERGY, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
            }
        }

        void Register() override
        {
            AfterCast += SpellCastFn(spell_page4_hunter_moknathal_roar::HandleAfterCast);
        }
    };

    // 83525 - 荒野奔袭
    class spell_page4_hunter_wild_stampede : public SpellScript
    {
        PrepareSpellScript(spell_page4_hunter_wild_stampede);

        void HandleBeforeCast()
        {
            Player* hunter = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetExplTargetUnit();
            if (!hunter || !target || hunter == target)
                return;

            if (hunter->GetDistance(target) >= 6.0f)
            {
                float x = 0.0f, y = 0.0f, z = 0.0f;
                target->GetContactPoint(hunter, x, y, z);
                hunter->GetMotionMaster()->MoveCharge(x, y, z, SPEED_CHARGE, EVENT_CHARGE, nullptr, true);
            }
        }

        void HandleOnHit()
        {
            Player* hunter = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            if (!hunter)
                return;

            SetHitDamage(GetHitDamage() + static_cast<int32>(std::lround(
                std::max(0.0f, hunter->GetTotalAttackPowerValue(BASE_ATTACK)) * HunterBeastmaster::STAMPEDE_AP_COEFF)));

            if (Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::HUNTER_BEAST_SYNERGY))
                hunter->CastSpell(hunter, Page4SpellIds::HUNTER_BEAST_SYNERGY, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
        }

        void Register() override
        {
            BeforeCast += SpellCastFn(spell_page4_hunter_wild_stampede::HandleBeforeCast);
            OnHit += SpellHitFn(spell_page4_hunter_wild_stampede::HandleOnHit);
        }
    };

    // =========================================================================
    // Batch-2 SpellScripts & AuraScripts: 4. Rogue · Blade-Dancer Tank
    // =========================================================================

    // 83623 - 剑幕护盾 (AuraScript calculates dynamic AP absorb capped at 22%/12% MaxHP)
    class spell_page4_rogue_blade_ward : public AuraScript
    {
        PrepareAuraScript(spell_page4_rogue_blade_ward);

        void CalculateAmount(AuraEffect const* /*aurEff*/, int32& amount, bool& /*canBeRecalculated*/)
        {
            Player* rogue = GetUnitOwner() ? GetUnitOwner()->ToPlayer() : nullptr;
            uint8 r401 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(rogue, CLASS_ROGUE, 401, r401))
            {
                amount = 0;
                return;
            }

            uint8 r405 = 0;
            bool const has405 = Page4EffectStateMgr::CheckEffectGuard(rogue, CLASS_ROGUE, 405, r405);
            double const coeff = has405
                ? LookupByRank(RogueBladeDancer::BLADE_WARD_AP_COEFF, r405)
                : RogueBladeDancer::BLADE_WARD_BASE_AP_COEFF;
            double const raw = 380.0 + std::max(0.0f, rogue->GetTotalAttackPowerValue(BASE_ATTACK)) * coeff;
            bool const isPvp = (rogue->FindMap() && rogue->FindMap()->IsBattlegroundOrArena()) || rogue->IsPvP();
            double const cap = static_cast<double>(rogue->GetMaxHealth())
                * (isPvp ? RogueBladeDancer::BLADE_WARD_MAX_HP_CAP_PVP : RogueBladeDancer::BLADE_WARD_MAX_HP_CAP_PVE);
            double finalAmt = std::min(raw, cap);
            // Glyph 85031 (还击剑罡雕文): initial Blade Curtain Ward absorb reduced by 25%
            if (Page4Glyphs::IsGlyphActive(rogue, 85031u))
                finalAmt *= 0.75;
            amount = static_cast<int32>(std::lround(finalAmt));
        }

        bool CheckProc(ProcEventInfo& eventInfo)
        {
            Player* rogue = GetUnitOwner() ? GetUnitOwner()->ToPlayer() : nullptr;
            if (!rogue || !rogue->IsAlive() || !Page4Glyphs::IsGlyphActive(rogue, 85031u))
                return false;
            Unit* attacker = eventInfo.GetActor();
            if (!attacker || attacker == rogue || !attacker->IsAlive())
                return false;
            return (eventInfo.GetHitMask() & (PROC_HIT_DODGE | PROC_HIT_PARRY)) != 0;
        }

        void HandleProc(ProcEventInfo& eventInfo)
        {
            PreventDefaultAction();
            Player* rogue = GetUnitOwner() ? GetUnitOwner()->ToPlayer() : nullptr;
            Unit* attacker = eventInfo.GetActor();
            if (!rogue || !attacker || !attacker->IsAlive())
                return;
            // Glyph 85031 (还击剑罡雕文): on Dodge/Parry during Blade Curtain Ward -> riposte + refund 5 Energy (1s ICD, no-proc)
            if (!Page4Glyphs::ConsumePlayerGlyphIcd(rogue, 85031u, 1000u))
                return;
            rogue->ModifyPower(POWER_ENERGY, 5);
            double const ap = std::max(0.0f, rogue->GetTotalAttackPowerValue(BASE_ATTACK));
            // Raw pre-cap riposte damage; OnDamage applies Rogue 0.55 tank cap exactly once!
            uint32 const riposteDmg = static_cast<uint32>(std::lround(180.0 + ap * 0.22));
            Page4Glyphs::DealCappedReflectSubDamage(rogue, attacker, 85361u, riposteDmg);
        }

        void Register() override
        {
            DoEffectCalcAmount += AuraEffectCalcAmountFn(spell_page4_rogue_blade_ward::CalculateAmount, EFFECT_0, SPELL_AURA_SCHOOL_ABSORB);
            DoCheckProc += AuraCheckProcFn(spell_page4_rogue_blade_ward::CheckProc);
            OnProc += AuraProcFn(spell_page4_rogue_blade_ward::HandleProc);
        }
    };

    // 83625 - 赤红剑域
    class spell_page4_rogue_crimson_domain : public SpellScript
    {
        PrepareSpellScript(spell_page4_rogue_crimson_domain);

        void HandleAfterCast()
        {
            Player* rogue = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 r410 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(rogue, CLASS_ROGUE, 410, r410))
                return;

            bool const isPvp = (rogue->FindMap() && rogue->FindMap()->IsBattlegroundOrArena()) || rogue->IsPvP();
            double const pct = isPvp ? RogueBladeDancer::CRIMSON_DOMAIN_INSTANT_HEAL_PVP : RogueBladeDancer::CRIMSON_DOMAIN_INSTANT_HEAL_PVE;
            rogue->ModifyHealth(static_cast<int32>(std::lround(rogue->GetMaxHealth() * pct)));

            if (Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::ROGUE_RAZOR_TEMPEST))
                rogue->CastSpell(rogue, Page4SpellIds::ROGUE_RAZOR_TEMPEST, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
        }

        void Register() override
        {
            AfterCast += SpellCastFn(spell_page4_rogue_crimson_domain::HandleAfterCast);
        }
    };

    // 83626 - 影刃风暴 (AoE threat + -10% melee haste slow exclusive with Thunder Clap)
    class spell_page4_rogue_razor_tempest : public SpellScript
    {
        PrepareSpellScript(spell_page4_rogue_razor_tempest);

        void FilterTargets(std::list<WorldObject*>& targets)
        {
            if (targets.size() > 6)
                targets.resize(6);
        }

        void HandleOnHit()
        {
            Player* rogue = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            if (!rogue)
                return;
            double const ap = std::max(0.0f, rogue->GetTotalAttackPowerValue(BASE_ATTACK));
            // Raw pre-cap damage; OnDamage applies Rogue 0.55 tank cap exactly once (prevents 0.55*0.55=0.3025x bug!)
            SetHitDamage(static_cast<int32>(std::lround(200.0 + ap * 0.28)));
        }

        void HandleAfterHit()
        {
            Player* rogue = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetHitUnit();
            uint8 r404 = 0;
            if (!target || target->IsPlayer() || !Page4EffectStateMgr::CheckEffectGuard(rogue, CLASS_ROGUE, 404, r404))
                return;

            int32 const dealt = std::max(1, GetHitDamage());
            double const extraThreat = ComputeEarthShatterExtraThreat(
                static_cast<double>(dealt) * 2.5, r404, RogueBladeDancer::THREAT_MULT_BASE, RogueBladeDancer::THREAT_MULT_CAP);
            target->AddThreat(rogue, static_cast<float>(std::max(450.0, extraThreat)), SPELL_SCHOOL_MASK_NORMAL, GetSpellInfo());
        }

        void Register() override
        {
            OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(spell_page4_rogue_razor_tempest::FilterTargets, EFFECT_0, TARGET_UNIT_SRC_AREA_ENEMY);
            OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(spell_page4_rogue_razor_tempest::FilterTargets, EFFECT_1, TARGET_UNIT_SRC_AREA_ENEMY);
            OnHit += SpellHitFn(spell_page4_rogue_razor_tempest::HandleOnHit);
            AfterHit += SpellHitFn(spell_page4_rogue_razor_tempest::HandleAfterHit);
        }
    };

    // =========================================================================
    // Batch-2 SpellScripts & AuraScripts: 5. Priest · Seraphim
    // =========================================================================

    // 83722 - 炽天圣枪
    class spell_page4_priest_seraphic_spear : public SpellScript
    {
        PrepareSpellScript(spell_page4_priest_seraphic_spear);

        void HandleOnHit()
        {
            Player* priest = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetHitUnit();
            uint8 r501 = 0;
            if (!target || !Page4EffectStateMgr::CheckEffectGuard(priest, CLASS_PRIEST, 501, r501))
                return;

            double const sp = GetPriestEffectiveHolySpellPower(priest);
            int32 dmg = GetHitDamage() + static_cast<int32>(std::lround(sp * PriestSeraphim::SERAPHIC_SPEAR_SP_COEFF));

            bool hasHolyFire = false;
            for (uint32 hfId : PRIEST_HOLY_FIRE_SPELL_IDS)
            {
                if (target->HasAura(hfId, priest->GetGUID()))
                {
                    hasHolyFire = true;
                    break;
                }
            }
            if (hasHolyFire)
                dmg = static_cast<int32>(std::lround(static_cast<double>(dmg) * (1.0 + PriestSeraphim::SERAPHIC_SPEAR_HF_BURST_MULT)));

            // Node 508: Mark of Sanctity execute below 35% HP
            uint8 r508 = 0;
            if (target->GetHealthPct() <= 35.0f
                && Page4EffectStateMgr::CheckEffectGuard(priest, CLASS_PRIEST, 508, r508))
            {
                dmg = static_cast<int32>(std::lround(static_cast<double>(dmg) * (1.0 + LookupByRank(PriestSeraphim::SANCTITY_EXECUTE_BONUS, r508))));
            }

            SetHitDamage(dmg);

            // Node 507: Surge of Radiance proc
            uint8 r507 = 0;
            if (Page4EffectStateMgr::CheckEffectGuard(priest, CLASS_PRIEST, 507, r507)
                && roll_chance_f(static_cast<float>(LookupByRank(PriestSeraphim::SURGE_PROC_CHANCE, r507) * 100.0)))
            {
                sPage4EffectState->GetOrCreateState(priest->GetGUID().GetCounter()).priestSurgeReady = true;
            }
        }

        void Register() override
        {
            OnHit += SpellHitFn(spell_page4_priest_seraphic_spear::HandleOnHit);
        }
    };

    // 83723 - 圣罚新星
    class spell_page4_priest_chastise_nova : public SpellScript
    {
        PrepareSpellScript(spell_page4_priest_chastise_nova);

        void FilterTargets(std::list<WorldObject*>& targets)
        {
            if (targets.size() > 5)
                targets.resize(5);
        }

        void HandleOnHit()
        {
            Player* priest = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 r506 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(priest, CLASS_PRIEST, 506, r506))
                return;

            double const coeff = LookupByRank(PriestSeraphim::CHASTISE_NOVA_SP_COEFF, r506);
            SetHitDamage(GetHitDamage() + static_cast<int32>(std::lround(GetPriestEffectiveHolySpellPower(priest) * coeff)));
        }

        void Register() override
        {
            OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(spell_page4_priest_chastise_nova::FilterTargets, EFFECT_0, TARGET_UNIT_DEST_AREA_ENEMY);
            OnHit += SpellHitFn(spell_page4_priest_chastise_nova::HandleOnHit);
        }
    };

    // 83724 - 六翼炽天使
    class spell_page4_priest_six_winged_seraphim : public SpellScript
    {
        PrepareSpellScript(spell_page4_priest_six_winged_seraphim);

        void HandleAfterCast()
        {
            if (Player* priest = GetCaster() ? GetCaster()->ToPlayer() : nullptr)
                priest->GetSpellHistory()->ResetCooldown(Page4SpellIds::PRIEST_SERAPHIC_SPEAR, true);
        }

        void Register() override
        {
            AfterCast += SpellCastFn(spell_page4_priest_six_winged_seraphim::HandleAfterCast);
        }
    };

    // 83725 - 圣焰天降
    class spell_page4_priest_pillar_of_flame : public SpellScript
    {
        PrepareSpellScript(spell_page4_priest_pillar_of_flame);

        void HandleOnHit()
        {
            Player* priest = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetHitUnit();
            uint8 r510 = 0;
            if (!target || !Page4EffectStateMgr::CheckEffectGuard(priest, CLASS_PRIEST, 510, r510))
                return;

            SetHitDamage(GetHitDamage() + static_cast<int32>(std::lround(
                GetPriestEffectiveHolySpellPower(priest) * PriestSeraphim::PILLAR_SP_COEFF)));

            priest->ModifyPower(POWER_MANA, static_cast<int32>(std::lround(
                priest->GetMaxPower(POWER_MANA) * PriestSeraphim::PILLAR_MANA_RESTORE_PCT)));

            if (Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::PRIEST_SACRED_FLAME_SEAR))
                priest->CastSpell(target, Page4SpellIds::PRIEST_SACRED_FLAME_SEAR, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
        }

        void Register() override
        {
            OnHit += SpellHitFn(spell_page4_priest_pillar_of_flame::HandleOnHit);
        }
    };

    // =========================================================================
    // Batch-2 SpellScripts & AuraScripts: 9. Warlock · Dark Apotheosis
    // =========================================================================

    // 83823 - 魔爪顺劈 (Shadow cleave + high threat + -10% slow exclusive with Thunder Clap)
    class spell_page4_warlock_demonic_slash : public SpellScript
    {
        PrepareSpellScript(spell_page4_warlock_demonic_slash);

        void FilterTargets(std::list<WorldObject*>& targets)
        {
            if (targets.size() > 5)
                targets.resize(5);
        }

        void HandleOnHit()
        {
            Player* warlock = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            if (!warlock)
                return;
            double const sp = std::max(0, warlock->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_SHADOW));
            SetHitDamage(static_cast<int32>(std::lround(260.0 + sp * WarlockApotheosis::DEMONIC_SLASH_SP_COEFF)));
        }

        void HandleAfterHit()
        {
            Player* warlock = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetHitUnit();
            if (!warlock || !target || target->IsPlayer())
                return;

            uint8 const r904 = sPage4TalentLedger->GetActiveNodeRank(warlock, 904);
            double extraMult = 1.0;
            if (r904 > 0)
                extraMult += LookupByRank(WarlockApotheosis::NETHERFIRE_EXTRA_THREAT, r904);
            target->AddThreat(warlock, static_cast<float>(std::max(1, GetHitDamage()) * 1.8 * extraMult), SPELL_SCHOOL_MASK_SHADOW, GetSpellInfo());
        }

        void HandleAfterCast()
        {
            Player* warlock = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            if (!warlock)
                return;

            uint32 const guidLow = warlock->GetGUID().GetCounter();
            Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(guidLow);

            // Node 904 Wave-2 Rework: Demonic Slash opens a 4s empower window for next Shadowflame (+50/75/100% + non-boss AoE taunt)
            uint8 r904 = 0;
            if (Page4EffectStateMgr::CheckEffectGuard(warlock, CLASS_WARLOCK, 904, r904))
                st.warlockNetherfireEmpowerStartMs = getMSTime();

            // Node 908: Every 3rd Demonic Slash grants Demonscale Barrier absorb micro-ward
            uint8 r908 = 0;
            if (Page4EffectStateMgr::CheckEffectGuard(warlock, CLASS_WARLOCK, 908, r908)
                && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::WARLOCK_DEMONSCALE_BARRIER))
            {
                ++st.warlockSlashCastCount;
                if (st.warlockSlashCastCount >= 3)
                {
                    st.warlockSlashCastCount = 0;
                    double const sp = std::max(0, warlock->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_SHADOW));
                    int32 const absorb = static_cast<int32>(std::lround(sp * LookupByRank(WarlockApotheosis::DEMONSCALE_BARRIER_SP_COEFF, r908)));
                    if (absorb > 0)
                    {
                        CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                        args.AddSpellBP0(absorb);
                        warlock->CastSpell(warlock, Page4SpellIds::WARLOCK_DEMONSCALE_BARRIER, args);
                    }
                }
            }
        }

        void Register() override
        {
            OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(spell_page4_warlock_demonic_slash::FilterTargets, EFFECT_0, TARGET_UNIT_SRC_AREA_ENEMY);
            OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(spell_page4_warlock_demonic_slash::FilterTargets, EFFECT_1, TARGET_UNIT_SRC_AREA_ENEMY);
            OnHit += SpellHitFn(spell_page4_warlock_demonic_slash::HandleOnHit);
            AfterHit += SpellHitFn(spell_page4_warlock_demonic_slash::HandleAfterHit);
            AfterCast += SpellCastFn(spell_page4_warlock_demonic_slash::HandleAfterCast);
        }
    };

    // 83824 - 邪能魂盾
    class spell_page4_warlock_fel_soul_ward : public AuraScript
    {
        PrepareAuraScript(spell_page4_warlock_fel_soul_ward);

        void CalculateAmount(AuraEffect const* /*aurEff*/, int32& amount, bool& /*canBeRecalculated*/)
        {
            Player* warlock = GetUnitOwner() ? GetUnitOwner()->ToPlayer() : nullptr;
            uint8 r906 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(warlock, CLASS_WARLOCK, 906, r906))
            {
                amount = 0;
                return;
            }

            double const coeff = LookupByRank(WarlockApotheosis::FEL_WARD_SP_COEFF, r906);
            double raw = 450.0 + std::max(0, warlock->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_SHADOW)) * coeff;
            // Glyph 85083 (邪火荆棘雕文): initial shield value reduced by 20%
            if (Page4Glyphs::IsGlyphActive(warlock, 85083u))
                raw *= 0.80;
            bool const isPvp = (warlock->FindMap() && warlock->FindMap()->IsBattlegroundOrArena()) || warlock->IsPvP();
            double const cap = static_cast<double>(warlock->GetMaxHealth())
                * (isPvp ? WarlockApotheosis::FEL_WARD_MAX_HP_CAP_PVP : WarlockApotheosis::FEL_WARD_MAX_HP_CAP_PVE);
            amount = static_cast<int32>(std::lround(std::min(raw, cap)));
        }

        void Register() override
        {
            DoEffectCalcAmount += AuraEffectCalcAmountFn(spell_page4_warlock_fel_soul_ward::CalculateAmount, EFFECT_0, SPELL_AURA_SCHOOL_ABSORB);
        }
    };

    // 83826 - 虚空领主盟约
    class spell_page4_warlock_voidlord_pact : public SpellScript
    {
        PrepareSpellScript(spell_page4_warlock_voidlord_pact);

        void HandleAfterCast()
        {
            Player* warlock = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 r910 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(warlock, CLASS_WARLOCK, 910, r910))
                return;

            bool const isPvp = (warlock->FindMap() && warlock->FindMap()->IsBattlegroundOrArena()) || warlock->IsPvP();
            double const pct = isPvp ? WarlockApotheosis::VOIDLORD_INSTANT_HEAL_PVP : WarlockApotheosis::VOIDLORD_INSTANT_HEAL_PVE;
            warlock->ModifyHealth(static_cast<int32>(std::lround(warlock->GetMaxHealth() * pct)));
        }

        void Register() override
        {
            AfterCast += SpellCastFn(spell_page4_warlock_voidlord_pact::HandleAfterCast);
        }
    };

    // =========================================================================
    // Batch-2 SpellScripts & AuraScripts: 11. Druid · Grovekeeper
    // =========================================================================

    // 84121 - 呼唤远古树卫
    class spell_page4_druid_call_ancient_grove : public SpellScript
    {
        PrepareSpellScript(spell_page4_druid_call_ancient_grove);

        void HandleBeforeCast()
        {
            Player* druid = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 r1101 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(druid, CLASS_DRUID, 1101, r1101))
                return;

            // Normally allow 1 active Ancient Treant (trim to 0 before spawning 1);
            // during Avatar of Nordrassil (84123) allow up to 2 active Ancient Treants (trim to 1 before spawning 1).
            std::size_t const keepBeforeSpawn = druid->HasAura(Page4SpellIds::DRUID_AVATAR_NORDRASSIL) ? 1 : 0;
            sPage4EffectState->TrimAncientTreantsToCap(druid, keepBeforeSpawn);
        }

        void HandleAfterCast()
        {
            Player* druid = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 r1101 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(druid, CLASS_DRUID, 1101, r1101))
                return;
            // Glyph 85091 (双生树灵雕文): +25% mana cost (validated in OnSpellCheckCast) and spawn 2nd fragile Thorn Sapling (40% dmg, capped at 2 total)
            if (Page4Glyphs::IsGlyphActive(druid, 85091u))
            {
                if (Spell const* sp = GetSpell())
                {
                    int32 const extraMana = sp->GetPowerCost() / 4;
                    if (extraMana > 0)
                        druid->ModifyPower(POWER_MANA, -std::min<int32>(extraMana, static_cast<int32>(druid->GetPower(POWER_MANA))));
                }
                if (sPage4EffectState->CountLiveAncientTreants(druid) < DruidGrovekeeper::ANCIENT_TREANT_MAX_ACTIVE)
                {
                    if (Creature* sapling = druid->SummonCreature(
                        PAGE4_CREATURE_ANCIENT_GROVE_TREANT,
                        druid->GetPositionX() + 2.0f, druid->GetPositionY() + 2.0f, druid->GetPositionZ(),
                        druid->GetOrientation(), TEMPSUMMON_TIMED_DESPAWN, 18000u))
                    {
                        sPage4EffectState->MarkDruidSaplingSummon(druid, sapling->GetGUID());
                    }
                }
            }
        }

        void Register() override
        {
            BeforeCast += SpellCastFn(spell_page4_druid_call_ancient_grove::HandleBeforeCast);
            AfterCast += SpellCastFn(spell_page4_druid_call_ancient_grove::HandleAfterCast);
        }
    };

    // 84122 - 爆裂荆棘
    class spell_page4_druid_explosive_brambles : public SpellScript
    {
        PrepareSpellScript(spell_page4_druid_explosive_brambles);

        void FilterTargets(std::list<WorldObject*>& targets)
        {
            // Glyph 85093 (缠根荆棘雕文): tighten radius to 6 yd around target destination
            if (Player* druid = GetCaster() ? GetCaster()->ToPlayer() : nullptr)
            {
                if (Page4Glyphs::IsGlyphActive(druid, 85093u))
                {
                    if (WorldLocation const* dest = GetExplTargetDest())
                    {
                        targets.remove_if([dest](WorldObject* obj) {
                            return !obj || obj->GetExactDist2d(dest->GetPositionX(), dest->GetPositionY()) > 6.0f;
                        });
                    }
                }
            }
            if (targets.size() > 5)
                targets.resize(5);
        }

        void HandleOnHit()
        {
            Player* druid = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            Unit* target = GetHitUnit();
            uint8 r1106 = 0;
            if (!target || !Page4EffectStateMgr::CheckEffectGuard(druid, CLASS_DRUID, 1106, r1106))
                return;

            // Glyph 85093 (缠根荆棘雕文): root non-boss hit targets (2.0s PvE / 1.5s PvP, pure single-target root 23694)
            if (Page4Glyphs::IsGlyphActive(druid, 85093u) && !IsBossCreatureUnit(target))
            {
                druid->CastSpell(target, 23694u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                if (Aura* root = target->GetAura(23694u, druid->GetGUID()))
                    root->SetDuration(IsPvpCombatContext(druid, target) ? 1500 : 2000);
            }

            double const sp = std::max(0, druid->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_NATURE));
            double const coeff = LookupByRank(DruidGrovekeeper::EXPLOSIVE_BRAMBLES_SP_COEFF, r1106);
            int32 dmg = GetHitDamage() + static_cast<int32>(std::lround(sp * coeff));

            double const insectBonus = LookupByRank(DruidGrovekeeper::EXPLOSIVE_BRAMBLES_INSECT_BONUS, r1106);
            if (insectBonus > 0.0)
            {
                for (uint32 isId : DRUID_INSECT_SWARM_SPELL_IDS)
                {
                    if (target->HasAura(isId, druid->GetGUID()))
                    {
                        dmg = static_cast<int32>(std::lround(static_cast<double>(dmg) * (1.0 + insectBonus)));
                        break;
                    }
                }
            }
            SetHitDamage(dmg);
        }

        void HandleAfterCast()
        {
            Player* druid = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 r1108 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(druid, CLASS_DRUID, 1108, r1108))
                return;

            uint32 const nowMs = getMSTime();
            Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(druid->GetGUID().GetCounter());

            // Node 1108 Wave-2 Rework (P2-5 fix): consume native -100% SPELLMOD_COST after cast succeeds
            sPage4EffectState->SetDruidFreeBramblesCostMod(druid, false);

            if (!Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::DRUID_VERDANT_SAP))
                return;
            if (getMSTimeDiff(st.druidVerdantSapLastMs, nowMs) < DruidGrovekeeper::VERDANT_SAP_ICD_MS)
                return;
            st.druidVerdantSapLastMs = nowMs;

            double const sp = std::max(0, druid->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_NATURE));
            int32 const sapHeal = static_cast<int32>(std::lround(sp * LookupByRank(DruidGrovekeeper::VERDANT_SAP_HEAL_SP_COEFF, r1108)));
            if (sapHeal > 0)
            {
                CastSpellExtraArgs hArgs(TRIGGERED_FULL_MASK);
                hArgs.AddSpellBP0(sapHeal);
                druid->CastSpell(druid, Page4SpellIds::DRUID_VERDANT_SAP, hArgs);
            }
        }

        void Register() override
        {
            OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(spell_page4_druid_explosive_brambles::FilterTargets, EFFECT_0, TARGET_UNIT_DEST_AREA_ENEMY);
            OnHit += SpellHitFn(spell_page4_druid_explosive_brambles::HandleOnHit);
            AfterCast += SpellCastFn(spell_page4_druid_explosive_brambles::HandleAfterCast);
        }
    };

    // 84123 - 世界树化身
    class spell_page4_druid_avatar_nordrassil : public SpellScript
    {
        PrepareSpellScript(spell_page4_druid_avatar_nordrassil);

        void HandleAfterCast()
        {
            Player* druid = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 r1109 = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(druid, CLASS_DRUID, 1109, r1109))
                return;

            druid->GetSpellHistory()->ResetCooldown(Page4SpellIds::DRUID_CALL_ANCIENT_GROVE, true);
            if (Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::DRUID_CALL_ANCIENT_GROVE))
            {
                sPage4EffectState->TrimAncientTreantsToCap(druid, 1);
                druid->CastSpell(druid, Page4SpellIds::DRUID_CALL_ANCIENT_GROVE, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
            }
        }

        void Register() override
        {
            AfterCast += SpellCastFn(spell_page4_druid_avatar_nordrassil::HandleAfterCast);
        }
    };

    // C1/C2 — Post-cooldown / post-CheckCast Mage Timeweaver spell hook (Spell.cpp:4296, AFTER SendSpellCooldown at :4149)
    class Page4TalentSpellScript : public AllSpellScript
    {
    public:
        Page4TalentSpellScript()
            : AllSpellScript("Page4TalentSpellScript", {
                ALLSPELLHOOK_ON_SPELL_CHECK_CAST,
                ALLSPELLHOOK_ON_CAST
            })
        {
        }

        void OnSpellCheckCast(Spell* spell, bool /*strict*/, SpellCastResult& res) override
        {
            if (!spell || !spell->GetSpellInfo() || res != SPELL_CAST_OK)
                return;
            uint32 const sid = spell->GetSpellInfo()->Id;
            // Node 810 (永恒时空锚点 83128): cannot apply to target with 83129 Temporal Exhaustion
            if (sid == Page4SpellIds::MAGE_ETERNAL_ANCHOR)
            {
                Unit* target = spell->m_targets.GetUnitTarget();
                if (target && target->HasAura(Page4SpellIds::MAGE_TEMPORAL_EXHAUSTION))
                    res = SPELL_FAILED_TARGET_AURASTATE;
            }
            // Glyph 85091 (双生树灵雕文): enforce full +25% mana availability before casting 84121
            else if (sid == Page4SpellIds::DRUID_CALL_ANCIENT_GROVE)
            {
                if (Player* druid = spell->GetCaster() ? spell->GetCaster()->ToPlayer() : nullptr)
                {
                    if (Page4Glyphs::IsGlyphActive(druid, 85091u))
                    {
                        int32 const totalNeeded = spell->GetPowerCost() + (spell->GetPowerCost() / 4);
                        if (totalNeeded > 0 && static_cast<int32>(druid->GetPower(POWER_MANA)) < totalNeeded)
                            res = SPELL_FAILED_NO_POWER;
                    }
                }
            }
        }

        void OnSpellCast(Spell* spell, Unit* caster, SpellInfo const* spellInfo, bool /*skipCheck*/) override
        {
            if (!spell || !caster || !spellInfo || spell->IsTriggered())
                return;

            Player* player = caster->ToPlayer();
            if (!player)
                return;

            uint32 const spellId = spellInfo->Id;

            // Node 602 / 603 (Post-TakePower / Post-CheckCast)
            if (player->getClass() == CLASS_DEATH_KNIGHT)
            {
                // Node 602 (魂力转注): consume one-shot native SPELLMOD_COST discount after Death Coil TakePower
                if (ContainsSpellIdBinary(DK_DEATH_COIL_SPELL_IDS, spellId))
                {
                    sPage4EffectState->SetDkSoulInfusionCostMod(player, 0, false);
                    return;
                }

                if (ContainsSpellIdBinary(DK_ICY_TOUCH_SPELL_IDS, spellId)
                    || ContainsSpellIdBinary(DK_CHAINS_OF_ICE_SPELL_IDS, spellId))
                {
                    uint8 r603 = 0;
                    if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_DEATH_KNIGHT, 603, r603)
                        && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::DK_BRITTLE_BONE))
                    {
                        if (Unit* target = spell->m_targets.GetUnitTarget())
                        {
                            if (target->IsAlive() && !player->IsFriendlyTo(target))
                                player->CastSpell(target, Page4SpellIds::DK_BRITTLE_BONE, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                        }
                    }
                }
                return;
            }

            // Node 707 / 708 (Post-TakePower / Post-SendSpellCooldown)
            if (player->getClass() == CLASS_SHAMAN)
            {
                if (ContainsSpellIdBinary(SHAMAN_HEALING_WAVE_SPELL_IDS, spellId))
                {
                    uint8 r707 = 0;
                    uint32 const guidLow = player->GetGUID().GetCounter();
                    if (sPage4EffectState->IsShamanStanceActive(guidLow)
                        && Page4EffectStateMgr::CheckEffectGuard(player, CLASS_SHAMAN, 707, r707)
                        && sPage4EffectState->ConsumeShamanMaelstromWavePending(guidLow, spell))
                    {
                        int32 const manaCost = spell->GetPowerCost();
                        if (manaCost > 0)
                            player->ModifyPower(POWER_MANA, manaCost);
                        sPage4EffectState->SyncShamanMaelstromArmor(player, true, r707);
                    }
                    return;
                }
                if (ContainsSpellIdBinary(SHAMAN_WIND_SHEAR_SPELL_IDS, spellId))
                {
                    uint8 r708 = 0;
                    uint32 const guidLow = player->GetGUID().GetCounter();
                    if (sPage4EffectState->IsShamanStanceActive(guidLow)
                        && Page4EffectStateMgr::CheckEffectGuard(player, CLASS_SHAMAN, 708, r708))
                    {
                        constexpr std::array<int32, 5> WIND_SHEAR_CD_REDUCE_MS = { 300, 600, 900, 1200, 1500 };
                        constexpr std::array<float, 5> WIND_SHEAR_EXTRA_THREAT = { 300.0f, 600.0f, 900.0f, 1200.0f, 1500.0f };
                        player->GetSpellHistory()->ModifyCooldown(spellId, -LookupByRank(WIND_SHEAR_CD_REDUCE_MS, r708));
                        if (Unit* target = spell->m_targets.GetUnitTarget())
                        {
                            if (target->IsAlive() && !target->IsPlayer() && !player->IsFriendlyTo(target))
                                target->AddThreat(player, LookupByRank(WIND_SHEAR_EXTRA_THREAT, r708), SPELL_SCHOOL_MASK_NATURE, spellInfo);

                            // Wave-2 Node 708 Rework: 3-target AoE interrupt + 2s silence on up to 2 extra non-bosses in 8 yd (8s ICD)!
                            uint32 const nowMs = getMSTime();
                            Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(guidLow);
                            if (getMSTimeDiff(st.shamanTremorSilenceLastMs, nowMs) >= ShamanEarthwarden::TREMOR_PULL_TARGET_ICD_SEC * IN_MILLISECONDS)
                            {
                                st.shamanTremorSilenceLastMs = nowMs;
                                std::list<Unit*> nearby;
                                Acore::AnyUnfriendlyUnitInObjectRangeCheck check(target, player, 8.0f);
                                Acore::UnitListSearcher<Acore::AnyUnfriendlyUnitInObjectRangeCheck> searcher(target, nearby, check);
                                Cell::VisitObjects(target, searcher, 8.0f);
                                uint8 silenced = 0;
                                for (Unit* e : nearby)
                                {
                                    if (!e || e == target || !e->IsAlive() || e->IsControlledByPlayer() || IsBossCreatureUnit(e))
                                        continue;
                                    // P2-4 fix: respect spell interruptibility flags before interrupting non-boss NPC casters!
                                    Spell const* curSpell = e->GetCurrentSpell(CURRENT_GENERIC_SPELL);
                                    if (!curSpell)
                                        curSpell = e->GetCurrentSpell(CURRENT_CHANNELED_SPELL);
                                    if (curSpell && curSpell->GetSpellInfo()
                                        && (curSpell->GetSpellInfo()->InterruptFlags & SPELL_INTERRUPT_FLAG_INTERRUPT) != 0)
                                    {
                                        e->InterruptNonMeleeSpells(false);
                                    }
                                    player->CastSpell(e, 15487u /* Silence */, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                                    if (Aura* sil = e->GetAura(15487u, player->GetGUID()))
                                        sil->SetDuration(static_cast<int32>(ShamanEarthwarden::TREMOR_PULL_SILENCE_SEC * IN_MILLISECONDS));
                                    e->AddThreat(player, LookupByRank(WIND_SHEAR_EXTRA_THREAT, r708), SPELL_SCHOOL_MASK_NATURE, spellInfo);
                                    if (++silenced >= ShamanEarthwarden::TREMOR_PULL_EXTRA_TARGETS)
                                        break;
                                }
                            }
                        }
                    }
                }
                return;
            }

            if (player->getClass() != CLASS_MAGE)
                return;

            // C2 — Node 801/802 (Wave-2 Unbind baseline -10% + 802 refund) / Node 803 (凝滞微盾) / Node 805 (伤口倒带) / Node 807 (Wave-2 echo bounce)
            if (spellId == Page4SpellIds::MAGE_TIME_STITCH)
            {
                uint8 r801 = 0;
                if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_MAGE, 801, r801))
                {
                    uint8 r802 = 0;
                    bool const has802 = Page4EffectStateMgr::CheckEffectGuard(player, CLASS_MAGE, 802, r802);
                    double const cutRatio = MageTimeweaver::TIME_STITCH_BASE_MANA_CUT
                        + (has802 ? LookupByRank(MageTimeweaver::FLOW_RHYTHM_MANA_COST_REDUCTION, r802) : 0.0);
                    int32 const manaCost = spell->GetPowerCost();
                    if (manaCost > 0 && cutRatio > 0.0)
                    {
                        int32 const refund = static_cast<int32>(std::lround(static_cast<double>(manaCost) * cutRatio));
                        if (refund > 0)
                            player->ModifyPower(POWER_MANA, refund);
                    }
                }

                Unit* healTarget = spell->m_targets.GetUnitTarget();
                bool const validFriendly = healTarget && healTarget->IsAlive() && player->IsFriendlyTo(healTarget);

                // Node 807 Wave-2 Rework (加速沙漏): Time Stitch bounces extra echo heal (25..65%) to lowest-HP nearby ally within 15 yd!
                uint8 r807 = 0;
                if (validFriendly
                    && Page4EffectStateMgr::CheckEffectGuard(player, CLASS_MAGE, 807, r807)
                    && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::MAGE_CONV_HEAL_TRIGGER))
                {
                    std::vector<Player*> nearbyAllies = CollectGroupAlliesInRange(player, healTarget, 15.0f, 3u);
                    Player* echoTarget = nullptr;
                    for (Player* ally : nearbyAllies)
                    {
                        if (ally && ally != healTarget)
                        {
                            echoTarget = ally;
                            break;
                        }
                    }
                    if (echoTarget)
                    {
                        double const sp = static_cast<double>(std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_ARCANE)));
                        double const stitchEst = MageTimeweaver::TIME_STITCH_BASE_HEAL + sp * MageTimeweaver::TIME_STITCH_SP_COEFF;
                        int32 echoAmt = static_cast<int32>(std::lround(
                            stitchEst * LookupByRank(MageTimeweaver::HASTE_HOURGLASS_ECHO_RATIO, r807)));
                        if (echoAmt > 0)
                            player->CastCustomSpell(echoTarget, Page4SpellIds::MAGE_CONV_HEAL_TRIGGER, &echoAmt, nullptr, nullptr, true);
                    }
                }

                uint8 r803 = 0;
                if (validFriendly
                    && Page4EffectStateMgr::CheckEffectGuard(player, CLASS_MAGE, 803, r803)
                    && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::MAGE_STASIS_SHIELD))
                {
                    std::size_t const idx = std::min<std::size_t>(r803, MageTimeweaver::STASIS_SHIELD_SP_COEFF.size()) - 1;
                    double const sp = static_cast<double>(std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_ARCANE)));
                    bool const isPvp = (player->GetMap() && player->GetMap()->IsBattlegroundOrArena())
                        || (healTarget->IsPlayer() && healTarget->IsPvP());
                    double const capPct = isPvp ? MageTimeweaver::STASIS_SHIELD_MAX_HP_PCT_PVP
                                                : MageTimeweaver::STASIS_SHIELD_MAX_HP_PCT_PVE;
                    int32 const absorb = static_cast<int32>(std::lround(std::min(
                        sp * MageTimeweaver::STASIS_SHIELD_SP_COEFF[idx],
                        static_cast<double>(healTarget->GetMaxHealth()) * capPct)));
                    if (absorb > 0)
                    {
                        CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                        args.AddSpellBP0(absorb);
                        player->CastSpell(healTarget, Page4SpellIds::MAGE_STASIS_SHIELD, args);
                    }
                }

                // Node 805 (伤口倒带, 1..3): rewind 20/35/50% of damage taken in last 3s (cap 25% PvE / 12.5% PvP MaxHP, 8s ICD or 16s if exhausted)
                uint8 r805 = 0;
                if (validFriendly && healTarget->IsPlayer()
                    && Page4EffectStateMgr::CheckEffectGuard(player, CLASS_MAGE, 805, r805)
                    && Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::MAGE_CONV_HEAL_TRIGGER))
                {
                    uint32 const nowMs = getMSTime();
                    uint32 const targetGuidLow = healTarget->GetGUID().GetCounter();
                    uint64 const targetRaw = healTarget->GetGUID().GetRawValue();
                    uint32 const icdMs = healTarget->HasAura(Page4SpellIds::MAGE_TEMPORAL_EXHAUSTION)
                        ? (MageTimeweaver::WOUND_REWIND_EXHAUSTED_ICD_SEC * IN_MILLISECONDS)
                        : (MageTimeweaver::WOUND_REWIND_ICD_SEC * IN_MILLISECONDS);

                    Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(player->GetGUID().GetCounter());
                    auto icdIt = st.mageWoundRewindTargetIcdMs.find(targetRaw);
                    if (icdIt == st.mageWoundRewindTargetIcdMs.end() || getMSTimeDiff(icdIt->second, nowMs) >= icdMs)
                    {
                        uint32 const recentDmg = sPage4EffectState->GetPlayerRecentIncomingDamage(
                            targetGuidLow, MageTimeweaver::WOUND_REWIND_WINDOW_SEC * IN_MILLISECONDS, nowMs);
                        if (recentDmg > 0)
                        {
                            bool const isPvp = (player->GetMap() && player->GetMap()->IsBattlegroundOrArena())
                                || healTarget->IsPvP();
                            double const capPct = isPvp ? MageTimeweaver::WOUND_REWIND_CAP_MAX_HP_PCT_PVP
                                                        : MageTimeweaver::WOUND_REWIND_CAP_MAX_HP_PCT_PVE;
                            double const rewindVal = std::min(
                                static_cast<double>(recentDmg) * LookupByRank(MageTimeweaver::WOUND_REWIND_RATIO, r805),
                                static_cast<double>(healTarget->GetMaxHealth()) * capPct);
                            int32 healAmt = static_cast<int32>(std::lround(rewindVal));
                            if (healAmt > 0)
                            {
                                st.mageWoundRewindTargetIcdMs[targetRaw] = nowMs;
                                player->CastCustomSpell(healTarget, Page4SpellIds::MAGE_CONV_HEAL_TRIGGER, &healAmt, nullptr, nullptr, true);
                            }
                        }
                    }
                }
                return;
            }

            // C1 — Node 806 (秘法共鸣, 1..3): fires AFTER SendSpellCooldown (Spell.cpp:4149)
            if (IsMageEvocationSpell(spellId))
            {
                uint8 r806 = 0;
                if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_MAGE, 806, r806))
                {
                    std::size_t const idx = std::min<std::size_t>(r806, MageTimeweaver::EVOCATION_CD_REDUCTION_SEC.size()) - 1;
                    uint32 const cdRedSec = MageTimeweaver::EVOCATION_CD_REDUCTION_SEC[idx];
                    if (cdRedSec > 0)
                        player->GetSpellHistory()->ModifyCooldown(spellId, -static_cast<int32>(cdRedSec * 1000u));
                    sPage4EffectState->RegisterMageEvocationChannel(player);
                }
                return;
            }

            // C1 — Node 808 Wave-2 Rework (P1-1 fix): OnPlayerSpellCast (:4030) snapshotted preCurseCount BEFORE
            // Spell::handle_immediate() (:4243) ran native 1-Curse EffectDispel; here in OnSpellCast (:4296) we compare
            // postCurseCount to know exact native removals, enforce total <= 3, and grant +10% haste on any real dispel!
            if (spellId == Page4SpellIds::MAGE_CHRONO_PURIFY)
            {
                uint8 r808 = 0;
                if (Page4EffectStateMgr::CheckEffectGuard(player, CLASS_MAGE, 808, r808))
                {
                    std::size_t const idx = std::min<std::size_t>(r808, MageTimeweaver::CHRONO_DISPEL_CD_REDUCTION_MS.size()) - 1;
                    uint32 const cdRedMs = MageTimeweaver::CHRONO_DISPEL_CD_REDUCTION_MS[idx];
                    if (cdRedMs > 0)
                        player->GetSpellHistory()->ModifyCooldown(Page4SpellIds::MAGE_CHRONO_PURIFY, -static_cast<int32>(cdRedMs));

                    uint32 preCurseCount = 0;
                    {
                        Page4PlayerRuntimeState& st = sPage4EffectState->GetOrCreateState(player->GetGUID().GetCounter());
                        if (st.mageChronoPurifySpell == spell)
                        {
                            preCurseCount = st.mageChronoPurifyPreCurseCount;
                            st.mageChronoPurifySpell = nullptr;
                            st.mageChronoPurifyPreCurseCount = 0;
                        }
                    }

                    if (Unit* dispelTarget = spell->m_targets.GetUnitTarget())
                    {
                        if (dispelTarget->IsAlive() && player->IsFriendlyTo(dispelTarget))
                        {
                            DispelChargesList postCurses;
                            dispelTarget->GetDispellableAuraList(
                                player, SpellInfo::GetDispelMask(DISPEL_CURSE), postCurses, spellInfo);
                            uint32 postCurseCount = 0;
                            for (auto const& entry : postCurses)
                                postCurseCount += entry.second;
                            bool const nativeRemoved = (preCurseCount > postCurseCount);
                            std::size_t const maxExtra = MageTimeweaver::CHRONO_DISPEL_MAX_REMOVALS - (nativeRemoved ? 1u : 0u);

                            // If native tried a Curse and resisted (pre > 0 && !nativeRemoved), don't re-roll Curse; only try Magic/Poison!
                            uint32 extraMask = SpellInfo::GetDispelMask(DISPEL_MAGIC) | SpellInfo::GetDispelMask(DISPEL_POISON);
                            if (nativeRemoved && postCurseCount > 0)
                                extraMask |= SpellInfo::GetDispelMask(DISPEL_CURSE);

                            struct DispelSnap
                            {
                                uint32 auraSpellId;
                                ObjectGuid casterGuid;
                                uint8 charges;
                                bool isDebuff;
                            };
                            std::vector<DispelSnap> snaps;
                            if (maxExtra > 0)
                            {
                                DispelChargesList dispelList;
                                dispelTarget->GetDispellableAuraList(player, extraMask, dispelList, spellInfo);
                                snaps.reserve(maxExtra);
                                for (auto const& item : dispelList)
                                {
                                    if (snaps.size() >= maxExtra)
                                        break;
                                    Aura* a = item.first;
                                    if (!a || !a->GetSpellInfo())
                                        continue;
                                    int32 const chance = a->CalcDispelChance(dispelTarget, false);
                                    if (chance <= 0 || !roll_chance_i(chance))
                                        continue;
                                    AuraApplication const* app = a->GetApplicationOfTarget(dispelTarget->GetGUID());
                                    snaps.push_back(DispelSnap{
                                        a->GetId(),
                                        a->GetCasterGUID(),
                                        1u,
                                        app && !app->IsPositive()
                                    });
                                }
                            }

                            if (!snaps.empty())
                            {
                                WorldPacket dataSuccess(SMSG_SPELLDISPELLOG, 8 + 8 + 4 + 1 + 4 + snaps.size() * 5);
                                dataSuccess << dispelTarget->GetPackGUID();
                                dataSuccess << player->GetPackGUID();
                                dataSuccess << uint32(spellInfo->Id);
                                dataSuccess << uint8(0);
                                dataSuccess << uint32(snaps.size());
                                for (DispelSnap const& s : snaps)
                                {
                                    dataSuccess << uint32(s.auraSpellId);
                                    dataSuccess << uint8(s.isDebuff ? 1 : 0);
                                    dispelTarget->RemoveAurasDueToSpellByDispel(
                                        s.auraSpellId, spellInfo->Id, s.casterGuid, player, s.charges);
                                }
                                player->SendMessageToSet(&dataSuccess, true);
                            }

                            if (nativeRemoved || !snaps.empty())
                                sPage4EffectState->SyncMageDispelHaste(player, true);
                        }
                    }
                }
            }
        }
    };

    // GlobalScript for targeted SpellModifier matching (returning false => IS affected):
    // All custom SpellModifiers below use bit 30 of SpellFamilyFlags[2] (0x40000000u), which is verified 0
    // across ALL Paladin (fam=10) & DK (fam=15) spells in Spell.dbc, so IsAffected() returns false by default
    // and ONLY these exact target spell IDs can EVER match:
    //   - DK 83025 (Lich Form)         -> 83021 (Necrotic Bone Bolt instant cast)
    //   - Paladin 83421 (Glyph 85014)  -> 83421 (Holy Verdict Bolt mobile cast)
    //   - Paladin 83422 (Glyph 85013)  -> 83422 (Dawnbreaker Lance <35% HP guaranteed crit)
    // (Note: Warlock 85090 uses spellId=6353 + 6353's SpellFamilyFlags, and DK 602 uses spellId=47541 +
    //  47541's SpellFamilyFlags — both match ONLY their exact vanilla spell family natively!)
    class Page4TalentGlobalScript : public GlobalScript
    {
    public:
        Page4TalentGlobalScript()
            : GlobalScript("Page4TalentGlobalScript", { GLOBALHOOK_ON_IS_AFFECTED_BY_SPELL_MOD_CHECK })
        {
        }

        bool OnIsAffectedBySpellModCheck(SpellInfo const* affectSpell, SpellInfo const* checkSpell, SpellModifier const* mod) override
        {
            if (!affectSpell || !checkSpell || !mod)
                return true;

            if (mod->mask[2] != 0x40000000u)
                return true;

            if (affectSpell->Id == Page4SpellIds::DK_LICH_FORM)
            {
                if (mod->op == SPELLMOD_CASTING_TIME && checkSpell->Id == Page4SpellIds::DK_BONE_BOLT)
                    return false;
                if (mod->op == SPELLMOD_COST
                    && (ContainsSpellIdBinary(DK_DEATH_COIL_SPELL_IDS, checkSpell->Id)
                        || checkSpell->Id == Page4SpellIds::DK_LICH_BONE_SHIELD))
                    return false;
            }

            if (affectSpell->Id == Page4SpellIds::PALADIN_HOLY_VERDICT_BOLT
                && checkSpell->Id == Page4SpellIds::PALADIN_HOLY_VERDICT_BOLT)
                return false;

            if (affectSpell->Id == Page4SpellIds::PALADIN_DAWNBREAKER_LANCE
                && checkSpell->Id == Page4SpellIds::PALADIN_DAWNBREAKER_LANCE)
                return false;

            if (affectSpell->Id == Page4SpellIds::DRUID_EXPLOSIVE_BRAMBLES
                && checkSpell->Id == Page4SpellIds::DRUID_EXPLOSIVE_BRAMBLES)
                return false;

            return true;
        }
    };
}

void AddSC_mod_page4_talent_effects()
{
    using namespace Page4Talents;

    new Page4TalentUnitScript();
    new Page4TalentSpellScript();
    new Page4TalentGlobalScript();

    // Batch 1 (Mage / DK / Shaman)
    RegisterSpellScript(spell_page4_mage_timeweaver_proc);
    RegisterSpellScript(spell_page4_mage_time_beacon);
    RegisterSpellScript(spell_page4_mage_rewind_field);

    RegisterSpellScript(spell_page4_dk_bone_bolt);
    RegisterSpellScript(spell_page4_dk_plague_detonate);
    RegisterSpellScript(spell_page4_dk_lich_bone_shield);
    RegisterSpellScript(spell_page4_dk_lich_form);
    RegisterSpellScript(spell_page4_dk_frostbone_lord);

    RegisterSpellScript(spell_page4_shaman_shield_pulse_proc);
    RegisterSpellScript(spell_page4_shaman_shield_pulse);
    RegisterSpellScript(spell_page4_shaman_earth_shatter_proc);
    RegisterSpellAndAuraScriptPair(
        spell_page4_shaman_earth_shatter,
        spell_page4_shaman_earth_shatter_aura);
    RegisterSpellScript(spell_page4_shaman_spirit_earth_elem);

    // Batch 2 (Warrior / Paladin / Hunter / Rogue / Priest / Warlock / Druid)
    RegisterSpellScript(spell_page4_warrior_shield_charge);
    RegisterSpellScript(spell_page4_warrior_shieldbreaker_slam);
    RegisterSpellScript(spell_page4_warrior_spartan_cry);
    RegisterSpellScript(spell_page4_warrior_gladiator_banner);

    RegisterSpellScript(spell_page4_paladin_verdict_bolt);
    RegisterSpellScript(spell_page4_paladin_dawnbreaker_lance);
    RegisterSpellScript(spell_page4_paladin_heavens_bombardment);
    RegisterSpellAndAuraScriptPair(
        spell_page4_paladin_inquisitor_ascendance,
        spell_page4_paladin_inquisitor_ascendance_aura);

    RegisterSpellScript(spell_page4_hunter_flanking_strike);
    RegisterSpellScript(spell_page4_hunter_wild_cleave);
    RegisterSpellScript(spell_page4_hunter_moknathal_roar);
    RegisterSpellScript(spell_page4_hunter_wild_stampede);

    RegisterSpellScript(spell_page4_rogue_blade_ward);
    RegisterSpellScript(spell_page4_rogue_crimson_domain);
    RegisterSpellAndAuraScriptPair(
        spell_page4_rogue_razor_tempest,
        spell_page4_shaman_earth_shatter_aura);

    RegisterSpellScript(spell_page4_priest_seraphic_spear);
    RegisterSpellScript(spell_page4_priest_chastise_nova);
    RegisterSpellScript(spell_page4_priest_six_winged_seraphim);
    RegisterSpellScript(spell_page4_priest_pillar_of_flame);

    RegisterSpellAndAuraScriptPair(
        spell_page4_warlock_demonic_slash,
        spell_page4_shaman_earth_shatter_aura);
    RegisterSpellScript(spell_page4_warlock_fel_soul_ward);
    RegisterSpellScript(spell_page4_warlock_voidlord_pact);

    RegisterSpellScript(spell_page4_druid_call_ancient_grove);
    RegisterSpellScript(spell_page4_druid_explosive_brambles);
    RegisterSpellScript(spell_page4_druid_avatar_nordrassil);
}
