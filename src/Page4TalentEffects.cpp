/*
 * Soulcore Page 4 Talents — Three-Template Effect Mounting Skeleton (Step 2b-2)
 *
 * Pattern references (read-only verified in soulcore-full):
 *   - modules/mod-guild-levels/src/guild_levels_scripts.cpp:19,648-649 (RegisterSpellScript)
 *   - modules/mod-legacy/src/LegacyPerks.cpp:73,1805-1870               (SpellScript style)
 *   - modules/mod-warband-camp/src/GOMoveScripts.cpp:664                (RegisterSpellScript)
 *   - core/src/server/scripts/Spells/spell_priest.cpp:1016-1052         (Vampiric Embrace AuraScript proc)
 *
 * IMPORTANT:
 *   - 83xxx spells are NOT yet in Spell.dbc (step2b-3). Every aura/spell mount and
 *     triggered cast checks IsRegisteredSpell() and safely no-ops when missing.
 *   - All 19 tunable coefficients come exclusively from GetRuntimeCoefficients()
 *     (no duplicated local baseline constants in this file).
 *   - Do NOT invent undocumented values, creature entries, or missing core hooks;
 *     all gaps are annotated 待确认 and listed in STEP1-README.md §10.
 */

#include "Page4TalentEffects.h"

#include "Creature.h"
#include "DBCStores.h"
#include "Item.h"
#include "ItemTemplate.h"
#include "Log.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Page4TalentLedger.h"
#include "Page4TalentWhitelists.h"
#include "Player.h"
#include "Random.h"
#include "ScriptMgr.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SpellScript.h"
#include "SpellScriptLoader.h"
#include "TemporarySummon.h"
#include "Timer.h"
#include "Unit.h"

#include <algorithm>
#include <cmath>
#include <list>

namespace Page4Talents
{
    Page4EffectStateMgr* Page4EffectStateMgr::instance()
    {
        static Page4EffectStateMgr instance;
        return &instance;
    }

    bool Page4EffectStateMgr::IsRegisteredSpell(uint32 spellId)
    {
        // SpellMgr::GetSpellInfo (core/src/server/game/Spells/SpellMgr.h:744)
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
        // Single source of truth: PAGE4_NODES::effectSpellId is backfilled 1:1 with the
        // passive tracking aura ID and compile-time verified against Page4SpellIds::*_PASSIVE_AURA_IDS.
        return node.effectSpellId;
    }

    bool Page4EffectStateMgr::HasValidShamanTankWeapons(Player const* player)
    {
        if (!player || player->getClass() != CLASS_SHAMAN)
            return false;

        // Player.h:666-667,1262,1389
        Item* mainHand = player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND);
        Item* offHand  = player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_OFFHAND);
        if (!mainHand || !offHand)
            return false;

        // ItemTemplate.h:295,396
        ItemTemplate const* offProto = offHand->GetTemplate();
        if (!offProto || offProto->Class != ITEM_CLASS_ARMOR || offProto->SubClass != ITEM_SUBCLASS_ARMOR_SHIELD)
            return false;

        // Exact Rockbiter EnchantID match on main-hand temp enchant slot (step2b-3):
        //   Item::GetEnchantmentId / TEMP_ENCHANTMENT_SLOT : core/src/server/game/Entities/Item/Item.h:170,304
        //   Sub-spell mapping (36744..36760 -> 8 EnchantIDs): core/src/server/game/Spells/SpellEffects.cpp:3140-3177,3250-3257
        uint32 const tempEnchantId = mainHand->GetEnchantmentId(TEMP_ENCHANTMENT_SLOT);
        return IsShamanRockbiterEnchantId(tempEnchantId);
    }

    Page4PlayerRuntimeState& Page4EffectStateMgr::GetOrCreateState(uint32 guidLow)
    {
        return _states[guidLow];
    }

    Page4PlayerRuntimeState const* Page4EffectStateMgr::FindState(uint32 guidLow) const
    {
        auto it = _states.find(guidLow);
        return it != _states.end() ? &it->second : nullptr;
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

        if (player->getClass() == CLASS_SHAMAN)
            RefreshShamanEarthwardenStance(player);
    }

    namespace
    {
        // Player-castable active spells granted as PLAYERSPELL_TEMPORARY (never pollutes character_spell;
        // character_page4_talent remains single source of truth; removed cleanly on spec change / reset).
        constexpr std::array<uint32, 13> ALL_PAGE4_ACTIVE_SPELL_IDS = {
            Page4SpellIds::DK_BONE_BOLT,              // 601 -> 83021
            Page4SpellIds::DK_LICH_BONE_SHIELD,       // 606 -> 83023
            Page4SpellIds::DK_FROSTBONE_LORD,         // 609 -> 83024
            Page4SpellIds::DK_LICH_FORM,              // 610 -> 83025
            Page4SpellIds::MAGE_TIME_BEACON,          // 801 -> 83121
            Page4SpellIds::MAGE_TIME_STITCH,          // 801 -> 83122
            Page4SpellIds::MAGE_CHRONO_PURIFY,        // 808 -> 83126
            Page4SpellIds::MAGE_REWIND_FIELD,         // 809 -> 83127
            Page4SpellIds::MAGE_ETERNAL_ANCHOR,       // 810 -> 83128
            Page4SpellIds::SHAMAN_EARTH_HOWL_TAUNT,   // 701 -> 83222
            Page4SpellIds::SHAMAN_SELF_EARTH_SHIELD,  // 705 -> 83225
            Page4SpellIds::SHAMAN_TITAN_ROCK,         // 709 -> 83227
            Page4SpellIds::SHAMAN_SPIRIT_EARTH_ELEM   // 710 -> 83228
        };

        constexpr std::array<uint32, 2> ActiveSpellIdsForNode(uint16 nodeId)
        {
            switch (nodeId)
            {
                case 601: return { Page4SpellIds::DK_BONE_BOLT,             0 };
                case 606: return { Page4SpellIds::DK_LICH_BONE_SHIELD,      0 };
                case 609: return { Page4SpellIds::DK_FROSTBONE_LORD,        0 };
                case 610: return { Page4SpellIds::DK_LICH_FORM,             0 };
                case 801: return { Page4SpellIds::MAGE_TIME_BEACON,         Page4SpellIds::MAGE_TIME_STITCH };
                case 808: return { Page4SpellIds::MAGE_CHRONO_PURIFY,       0 };
                case 809: return { Page4SpellIds::MAGE_REWIND_FIELD,        0 };
                case 810: return { Page4SpellIds::MAGE_ETERNAL_ANCHOR,      0 };
                case 701: return { Page4SpellIds::SHAMAN_EARTH_HOWL_TAUNT,  0 };
                case 705: return { Page4SpellIds::SHAMAN_SELF_EARTH_SHIELD, 0 };
                case 709: return { Page4SpellIds::SHAMAN_TITAN_ROCK,        0 };
                case 710: return { Page4SpellIds::SHAMAN_SPIRIT_EARTH_ELEM, 0 };
                default:  return { 0, 0 };
            }
        }

        // All 10 classes' native 4th-spec Spellbook SkillLine IDs (SkillLine.dbc 901..910, category 7)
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

    void Page4EffectStateMgr::RemoveSpecEffects(Player* player, uint8 /*spec*/)
    {
        if (!player)
            return;

        CleanupPlayerRuntimeState(player, Page4CleanupReason::SPEC_CHANGE);

        for (uint32 auraId : Page4SpellIds::DK_PASSIVE_AURA_IDS)
            player->RemoveAurasDueToSpell(auraId);
        for (uint32 auraId : Page4SpellIds::MAGE_PASSIVE_AURA_IDS)
            player->RemoveAurasDueToSpell(auraId);
        for (uint32 auraId : Page4SpellIds::SHAMAN_PASSIVE_AURA_IDS)
            player->RemoveAurasDueToSpell(auraId);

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
        // Safe no-op until step2b-3 loads 83xxx into Spell.dbc.
        if (IsRegisteredSpell(passiveAuraId) && !player->HasAura(passiveAuraId))
            player->AddAura(passiveAuraId, player);

        EnsurePage4ClassSkillLine(player);

        for (uint32 activeSpellId : ActiveSpellIdsForNode(node.nodeId))
        {
            // IMPORTANT: Use addSpell(..., temporary=true) instead of learnSpell(..., true),
            // because Player::_addSpell already sends SMSG_LEARNED_SPELL once for temporary
            // non-passive spells (Player.cpp:3300), whereas learnSpell sends a 2nd duplicate packet!
            if (activeSpellId != 0 && IsRegisteredSpell(activeSpellId) && !player->HasActiveSpell(activeSpellId))
                player->addSpell(activeSpellId, SPEC_MASK_ALL, true, true, false);
        }

        if (node.classId == CLASS_SHAMAN && node.nodeId == 701)
            RefreshShamanEarthwardenStance(player);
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

            // ObjectAccessor.h:70, Unit.h:737, TemporarySummon.h:57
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
        auto it = _states.find(guidLow);

        // Always strip active stance aura if registered, even when state entry is absent.
        if (reason == Page4CleanupReason::UNEQUIP)
        {
            ClearShamanEarthwardenStance(player);
            return;
        }

        ClearShamanEarthwardenStance(player);
        ClearMageBeacons(player);

        if (it != _states.end())
        {
            DespawnTrackedSummons(player, it->second.dkFrostboneSummons);
            DespawnTrackedSummons(player, it->second.shamanEarthElemSummons);
            it->second.dkPlagueTargetIcdMs.clear();
            it->second.dkBoneBoltCastCount = 0;

            if (reason == Page4CleanupReason::LOGOUT
                || reason == Page4CleanupReason::SPEC_CHANGE
                || reason == Page4CleanupReason::TALENT_RESET)
            {
                it->second.dkRpCapTracker.Reset();
                it->second.shamanManaCapTracker.Reset();
                it->second.shamanSelfHealCapTracker.Reset();
            }
        }

        // Remove temporary active forms / self-shield buffs when registered
        player->RemoveAurasDueToSpell(Page4SpellIds::DK_LICH_FORM);
        player->RemoveAurasDueToSpell(Page4SpellIds::SHAMAN_TITAN_ROCK);
        player->RemoveAurasDueToSpell(Page4SpellIds::SHAMAN_SELF_EARTH_SHIELD);

        if (reason == Page4CleanupReason::LOGOUT)
        {
            _pendingRockbiterRecheckGuids.erase(guidLow);
            _activeShamanStanceGuids.erase(guidLow);
            _states.erase(guidLow);
        }
    }

    void Page4EffectStateMgr::OnPlayerEquip(Player* player, Item* /*item*/)
    {
        if (!player || player->getClass() != CLASS_SHAMAN)
            return;

        RefreshShamanEarthwardenStance(player);
    }

    void Page4EffectStateMgr::OnPlayerUnequip(Player* player, Item* /*item*/)
    {
        if (!player || player->getClass() != CLASS_SHAMAN)
            return;

        // Re-evaluate immediately; clears stance if main-hand, shield, or Rockbiter is missing.
        RefreshShamanEarthwardenStance(player);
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
        Page4PlayerRuntimeState& state = GetOrCreateState(guidLow);
        state.shamanStanceActive = true;
        _activeShamanStanceGuids.insert(guidLow);

        if (IsRegisteredSpell(Page4SpellIds::SHAMAN_EARTHWARDEN_STANCE)
            && !player->HasAura(Page4SpellIds::SHAMAN_EARTHWARDEN_STANCE))
        {
            player->AddAura(Page4SpellIds::SHAMAN_EARTHWARDEN_STANCE, player);
        }
    }

    void Page4EffectStateMgr::ClearShamanEarthwardenStance(Player* player)
    {
        if (!player)
            return;

        uint32 const guidLow = player->GetGUID().GetCounter();
        _activeShamanStanceGuids.erase(guidLow);
        auto it = _states.find(guidLow);
        if (it != _states.end())
            it->second.shamanStanceActive = false;

        player->RemoveAurasDueToSpell(Page4SpellIds::SHAMAN_EARTHWARDEN_STANCE);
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
        // Driven by WorldScript::OnUpdate (WorldScript.h:35,69; World.cpp:1358).
        // Looks up ONLY tracked stance-active Shaman GUIDs via ObjectAccessor::FindPlayerByLowGUID
        // (ObjectAccessor.h:79); never scans the whole server and never registers PLAYERHOOK_ON_UPDATE.
        if (!sPage4TalentLedger->IsEnabled())
        {
            _stancePollAccumMs = 0;
            _stancePollCursorGuid = 0;
            _pendingRockbiterRecheckGuids.clear();
            return;
        }

        // Drain one-shot rechecks queued by in-place Rockbiter casts (OnPlayerSpellCast at Spell.cpp:4030
        // fires before SpellEffects.cpp:3140 applies the temporary weapon enchantment).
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

        // Zero-overhead fast path when no Shaman has Earthwarden Stance active.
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

        // Cap per-tick scans to maxPerTick and rotate via GUID cursor so excess active
        // Shamans carry over to subsequent ticks with zero drops and zero tail starvation.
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

            // Reuses HasValidShamanTankWeapons -> IsShamanRockbiterEnchantId (exact 8 EnchantIDs);
            // expired temp enchant or weapon/shield change immediately clears the stance.
            RefreshShamanEarthwardenStance(player);
        }

        if (_activeShamanStanceGuids.empty())
            _stancePollCursorGuid = 0;
    }

    bool Page4EffectStateMgr::IsShamanStanceActive(uint32 guidLow) const
    {
        if (Page4PlayerRuntimeState const* state = FindState(guidLow))
            return state->shamanStanceActive;
        return false;
    }

    void Page4EffectStateMgr::RegisterMageBeacon(Player* mage, ObjectGuid targetGuid)
    {
        if (!mage || targetGuid.IsEmpty())
            return;

        Page4PlayerRuntimeState& state = GetOrCreateState(mage->GetGUID().GetCounter());
        auto& beacons = state.mageBeacons;
        if (std::find(beacons.begin(), beacons.end(), targetGuid) != beacons.end())
            return;

        // Enforce max 2 active beacons (MageTimeweaver::BEACON_MAX_TARGETS).
        while (beacons.size() >= MageTimeweaver::BEACON_MAX_TARGETS)
            beacons.erase(beacons.begin());

        beacons.push_back(targetGuid);
    }

    void Page4EffectStateMgr::UnregisterMageBeacon(uint32 mageGuidLow, ObjectGuid targetGuid)
    {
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

        auto it = _states.find(mage->GetGUID().GetCounter());
        if (it == _states.end())
            return live;

        auto& beacons = it->second.mageBeacons;
        for (auto guidIt = beacons.begin(); guidIt != beacons.end(); )
        {
            Player* target = ObjectAccessor::FindPlayer(*guidIt); // ObjectAccessor.h:78
            bool const valid = target && target->IsInWorld() && target->IsAlive()
                && target->FindMap() == mage->FindMap();
            if (!valid)
            {
                guidIt = beacons.erase(guidIt);
                continue;
            }

            // When 83121 is registered in DBC, require the beacon aura to still be present.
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

        auto it = _states.find(mage->GetGUID().GetCounter());
        if (it == _states.end())
            return;

        for (ObjectGuid const& targetGuid : it->second.mageBeacons)
        {
            if (Player* target = ObjectAccessor::FindPlayer(targetGuid))
                target->RemoveAurasDueToSpell(Page4SpellIds::MAGE_TIME_BEACON, mage->GetGUID());
        }
        it->second.mageBeacons.clear();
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

    Creature* Page4EffectStateMgr::FindActiveSpiritEarthElem(Player* shaman)
    {
        if (!shaman || !shaman->IsInWorld())
            return nullptr;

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

    void Page4EffectStateMgr::OnPlayerSpellCast(Player* player, Spell* spell)
    {
        if (!player || !spell || !spell->GetSpellInfo())
            return;

        if (player->getClass() != CLASS_SHAMAN)
            return;

        uint32 const spellId = spell->GetSpellInfo()->Id;

        // In-place Rockbiter Weapon cast: OnPlayerSpellCast (Spell.cpp:4030) runs BEFORE
        // EffectEnchantItemTmp (SpellEffects.cpp:3140) applies TEMP_ENCHANTMENT_SLOT, so queue
        // a one-shot recheck drained on the next WorldScript::OnUpdate tick.
        if (ContainsSpellIdBinary(SHAMAN_ROCKBITER_WEAPON_SPELL_IDS, spellId))
        {
            uint8 rank = 0;
            if (CheckEffectGuard(player, CLASS_SHAMAN, 701, rank))
                _pendingRockbiterRecheckGuids.insert(player->GetGUID().GetCounter());
            return;
        }

        // Exact-ID Shaman linkages ONLY (step2/03-shaman-whitelist-expanded.md).
        // 38115 (Stoneskin misc) and 55277 (Stoneclaw misc) are permanently excluded (已排除定版 #956).
        if (ContainsSpellIdBinary(SHAMAN_STONECLAW_TOTEM_SPELL_IDS, spellId))
        {
            uint8 rank = 0;
            if (!CheckEffectGuard(player, CLASS_SHAMAN, 706, rank))
                return;
            if (IsRegisteredSpell(Page4SpellIds::SHAMAN_STONECLAW_BULWARK))
                player->CastSpell(player, Page4SpellIds::SHAMAN_STONECLAW_BULWARK, true);
            return;
        }

        if (ContainsSpellIdBinary(SHAMAN_STONESKIN_TOTEM_SPELL_IDS, spellId))
        {
            uint8 rank = 0;
            if (!CheckEffectGuard(player, CLASS_SHAMAN, 702, rank))
                return;
            // 待确认: 大地系图腾在场检测与物理减伤叠加 (并入 GetRuntimeCoefficients().shamanNonArmorDrCap)
            // 须在 step2b-3 DBC 入库与 Aura/图腾事件定版后实装。
            return;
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
        in.attackerIsPlayerControlled = attacker->IsControlledByPlayer(); // Unit.h:1328
        in.attackerEffectiveLevel = attacker->getLevelForTarget(victim);  // Unit.h:1118, Creature.cpp:3120-3131

        if (Creature const* creature = attacker->ToCreature())
            in.attackerIsCreatureBoss = creature->isWorldBoss() || creature->IsDungeonBoss(); // Creature.h:123,131

        if (Map const* map = victim->FindMap()) // Object.h:638 (no ASSERT)
        {
            in.victimInInstance = map->IsDungeon() || map->IsRaid(); // Map.h:300,302
            in.isPvpContext = map->IsBattlegroundOrArena();          // Map.h:308
        }

        // Unit::IsPvP (Unit.h:1058): player-vs-player duel/flag context is strictly isolated.
        if (attacker->IsPlayer() || (attacker->IsPvP() && victim->IsPvP()))
            in.isPvpContext = true;

        return in;
    }

    // =========================================================================
    // UnitScript: Damage cut (Mage), Melee white penalty (DK), Tank self-heal
    // scaling (Shaman). Aura 187 (-6) isolation is now handled directly in
    // core patch Unit.cpp (step2b-4), replacing the retired skeleton undo.
    // =========================================================================
    class Page4TalentUnitScript : public UnitScript
    {
    public:
        Page4TalentUnitScript()
            : UnitScript("Page4TalentUnitScript", true, {
                UNITHOOK_ON_DAMAGE,
                UNITHOOK_MODIFY_SPELL_DAMAGE_TAKEN,
                UNITHOOK_MODIFY_MELEE_DAMAGE,
                UNITHOOK_MODIFY_HEAL_RECEIVED
            })
        {
        }

        void OnDamage(Unit* attacker, Unit* victim, uint32& damage) override
        {
            // Re-entrancy guard: redirecting 83902 split damage calls Unit::DealDamage,
            // which invokes OnDamage again on the elemental.
            thread_local bool s_inSpiritEarthElemSplit = false;
            if (s_inSpiritEarthElemSplit || damage == 0 || !victim)
                return;

            Player* shaman = victim->ToPlayer();
            if (!shaman)
                return;

            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(shaman, CLASS_SHAMAN, 710, rank))
                return;

            Creature* elem = sPage4EffectState->FindActiveSpiritEarthElem(shaman);
            if (!elem || !elem->IsAlive() || elem == victim)
                return;

            bool const isPvp = (shaman->FindMap() && shaman->FindMap()->IsBattlegroundOrArena())
                || shaman->IsPvP()
                || (attacker && attacker->IsControlledByPlayer());
            uint32 const split = ComputeSpiritEarthElemSplitDamage(damage, isPvp, elem->GetHealth());
            if (split == 0)
                return;

            // NOTE: UnitScript::OnDamage (Unit.cpp:1067) does not pass SpellSchoolMask/SpellInfo;
            // alternative is native Aura 81 SPELL_AURA_SPLIT_DAMAGE_PCT (Unit.cpp:2670) once a
            // dedicated sub-spell ID is allocated in Spell.dbc.
            damage -= split;

            struct ReentrancyReset
            {
                bool& flag;
                ~ReentrancyReset() { flag = false; }
            };
            s_inSpiritEarthElemSplit = true;
            ReentrancyReset reset{ s_inSpiritEarthElemSplit };
            Unit::DealDamage(attacker, elem, split, nullptr, DIRECT_DAMAGE, SPELL_SCHOOL_MASK_NORMAL, nullptr, false);
        }

        void ModifySpellDamageTaken(Unit* /*target*/, Unit* attacker, int32& damage, SpellInfo const* spellInfo) override
        {
            if (damage <= 0 || !attacker || !spellInfo)
                return;

            Player* mage = attacker->ToPlayer();
            if (!mage)
                return;

            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(mage, CLASS_MAGE, 801, rank))
                return;

            // Exact 36-ID Mage whitelist ONLY (parent channeling 5143..42846 & NPC 31751/32224 excluded).
            if (!IsMageHealConvSpell(spellInfo->Id))
                return;

            Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
            double const keepMult = std::clamp(1.0 - coeffs.mageDmgCut, 0.0, 1.0);
            damage = static_cast<int32>(std::lround(static_cast<double>(damage) * keepMult));
        }

        void ModifyMeleeDamage(Unit* /*target*/, Unit* attacker, uint32& damage) override
        {
            if (damage == 0 || !attacker)
                return;

            Player* dk = attacker->ToPlayer();
            if (!dk)
                return;

            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 601, rank))
                return;

            // Node 601 white melee penalty (-55% baseline from Coefficients.h; NOT duplicated here).
            double const keepMult = std::clamp(1.0 - DkNecromancer::MELEE_WHITE_DMG_PENALTY, 0.0, 1.0);
            damage = static_cast<uint32>(std::lround(static_cast<double>(damage) * keepMult));
        }

        void ModifyHealReceived(Unit* target, Unit* healer, uint32& heal, SpellInfo const* spellInfo) override
        {
            if (heal == 0 || !target || !healer || !spellInfo)
                return;

            // Node 707 self-heal business rule (target == healer).
            // Core Unit.cpp:8275 swapped (healer, target) arg order is fixed in page4-core.patch (step2b-4).
            if (target != healer)
                return;

            Player* shaman = target->ToPlayer();
            if (!shaman)
                return;

            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(shaman, CLASS_SHAMAN, 707, rank))
                return;

            if (!sPage4EffectState->IsShamanStanceActive(shaman->GetGUID().GetCounter()))
                return;

            // Exact 14-ID Healing Wave whitelist ONLY.
            if (!ContainsSpellIdBinary(SHAMAN_HEALING_WAVE_SPELL_IDS, spellInfo->Id))
                return;

            Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
            bool const isPvp = (shaman->FindMap() && shaman->FindMap()->IsBattlegroundOrArena()) || shaman->IsPvP();
            double const healMult = ComputeShamanTankHealMultiplier(isPvp, coeffs);
            double const scaled = static_cast<double>(heal) * healMult;

            uint32 const maxHp = shaman->GetMaxHealth();
            if (maxHp == 0)
            {
                heal = 0;
                return;
            }

            double const cap60s = static_cast<double>(maxHp) * coeffs.shamanSelfHealCap60sPct;
            Page4PlayerRuntimeState& state = sPage4EffectState->GetOrCreateState(shaman->GetGUID().GetCounter());
            double const allowed = state.shamanSelfHealCapTracker.TryConsume(getMSTime(), scaled, cap60s);
            heal = static_cast<uint32>(std::lround(allowed));
        }

        // Retired in step2b-4: skeleton OnBeforeRollMeleeOutcomeAgainst unconditional undo
        // (formerly +600) has been removed because core/page4-core.patch now isolates spell 83221's
        // Aura 187 directly inside Unit::GetUnitCriticalChance and Unit::SpellTakenCritChance
        // before clamping to 0. Retaining the skeleton undo would double-compensate.
    };

    // =========================================================================
    // Mage · Timeweaver SpellScripts / AuraScripts (skeleton)
    // =========================================================================

    // 83101 - 青铜沙漏 (passive proc aura; mirrors Vampiric Embrace spell_priest.cpp:1016-1052)
    class spell_page4_mage_timeweaver_proc : public AuraScript
    {
        PrepareAuraScript(spell_page4_mage_timeweaver_proc);

        bool CheckProc(ProcEventInfo& eventInfo)
        {
            SpellInfo const* procSpell = eventInfo.GetSpellInfo();
            if (!procSpell)
                return false;

            // Strict 36-ID exact whitelist; parent channeling 5143..42846 & NPC 31751/32224 excluded.
            if (!IsMageHealConvSpell(procSpell->Id))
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

            // Safe no-op until 83123 is registered in Spell.dbc (step2b-3).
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

            // Verified Evocation (12051) channel check (step2b-3):
            //   Unit::GetCurrentSpell / CURRENT_CHANNELED_SPELL     : core/src/server/game/Entities/Unit/Unit.h:564,1592
            //   Spell::getState / SPELL_STATE_FINISHED / GetSpellInfo: core/src/server/game/Spells/Spell.h:240,497,609
            //   Core precedent                                      : core/src/server/game/Entities/Unit/Unit.cpp:1016-1017,4112-4113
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

            double const actualDmg = static_cast<double>(damageInfo->GetDamage());
            double const rawHeal = ComputeMageRawConvHeal(actualDmg, kConv, fEvo, coeffs.mageDmgCut);
            double const spellPower = static_cast<double>(std::max(0, mage->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_ARCANE)));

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

            // 83123 MUST enforce BonusMultiplier=0 & CanCrit=false in step2b-3 DBC.
            for (Player* beaconTarget : beacons)
                mage->CastCustomSpell(beaconTarget, Page4SpellIds::MAGE_CONV_HEAL_TRIGGER, &perBeaconHeal, nullptr, nullptr, true, nullptr, aurEff);
        }

        void Register() override
        {
            DoCheckProc += AuraCheckProcFn(spell_page4_mage_timeweaver_proc::CheckProc);
            OnEffectProc += AuraEffectProcFn(spell_page4_mage_timeweaver_proc::HandleProc, EFFECT_0, SPELL_AURA_DUMMY);
        }
    };

    // 83121 - 时光道标 (tracks up to 2 beacon targets)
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

    // =========================================================================
    // Death Knight · Necromancer SpellScripts / AuraScripts (skeleton)
    // =========================================================================

    // 83021 - 死灵骨箭
    class spell_page4_dk_bone_bolt : public SpellScript
    {
        PrepareSpellScript(spell_page4_dk_bone_bolt);

        void HandleAfterCast()
        {
            Player* dk = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 601, rank))
                return;

            Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
            // 待确认: 83021 显式 spell_bonus_data 与 EffectBonusMultiplier (coeffs.dkBoneBoltSpCoeff)
            //         在 step2b-3 DBC 配置，防止与脚本加成重复计算。
            (void)coeffs.dkBoneBoltSpCoeff;

            Page4PlayerRuntimeState& state = sPage4EffectState->GetOrCreateState(dk->GetGUID().GetCounter());
            double const allowedRp = state.dkRpCapTracker.TryConsume(
                getMSTime(), DkNecromancer::BONE_BOLT_RP_GAIN, coeffs.dkRpCap60s);
            if (allowedRp > 0.0)
            {
                // Runic Power internal unit is 10x (Unit.cpp:6967,12280).
                int32 const rpInternal = static_cast<int32>(std::lround(allowedRp * 10.0));
                dk->ModifyPower(POWER_RUNIC_POWER, rpInternal);
            }

            // Node 605: Shatter Volley every Nth Bone Bolt (safe no-op if 83022 unregistered).
            uint8 volleyRank = 0;
            if (Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 605, volleyRank))
            {
                ++state.dkBoneBoltCastCount;
                if (state.dkBoneBoltCastCount >= DkNecromancer::SHATTER_VOLLEY_EVERY_N)
                {
                    state.dkBoneBoltCastCount = 0;
                    if (Page4EffectStateMgr::IsRegisteredSpell(Page4SpellIds::DK_SHATTER_SPLINTER))
                    {
                        if (Unit* target = GetExplTargetUnit())
                            dk->CastSpell(target, Page4SpellIds::DK_SHATTER_SPLINTER, true);
                    }
                }
            }
        }

        void Register() override
        {
            AfterCast += SpellCastFn(spell_page4_dk_bone_bolt::HandleAfterCast);
        }
    };

    // 83004 - 疫病远爆 (passive proc aura triggered by Death Coil)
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
            uint32 const icdMs = static_cast<uint32>(std::lround(std::max(0.0, coeffs.dkPlagueTargetIcdSec) * 1000.0));

            Page4PlayerRuntimeState& state = sPage4EffectState->GetOrCreateState(dk->GetGUID().GetCounter());
            uint64 const key = target->GetGUID().GetRawValue();
            auto icdIt = state.dkPlagueTargetIcdMs.find(key);
            if (icdIt != state.dkPlagueTargetIcdMs.end() && getMSTimeDiff(icdIt->second, nowMs) < icdMs)
                return;

            Aura* bloodPlague = target->GetAura(Page4SpellIds::DK_BLOOD_PLAGUE, dk->GetGUID());
            Aura* frostFever = target->GetAura(Page4SpellIds::DK_FROST_FEVER, dk->GetGUID());
            if (!bloodPlague || !frostFever)
                return;

            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 604, rank))
                return;
            if (rank > DkNecromancer::PLAGUE_DETONATE_TICK_MULT.size())
                return;

            int32 const consumeMs = static_cast<int32>(std::lround(std::max(0.0, coeffs.dkPlagueConsumeSec) * 1000.0));
            if (consumeMs <= 0 || bloodPlague->GetDuration() <= 0 || frostFever->GetDuration() <= 0)
                return;

            double const rankTickMult = DkNecromancer::PLAGUE_DETONATE_TICK_MULT[rank - 1];

            // Follows vanilla DK disease snapshot & crit calculation (SpellAuraEffects.cpp:6370-6465):
            //   - <= 3.0s (remainingMs <= consumeMs): exhaust remaining duration and scale burst proportionally;
            //   - >  3.0s (remainingMs >  consumeMs): preserve original SetDuration(remainingMs - consumeMs) path.
            auto detonateDisease = [&](Aura* diseaseAura) -> bool
            {
                if (!diseaseAura)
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
                if (diseaseSpell && burstDmg > 0 && target->IsAlive() && !target->IsImmunedToDamage(dk, diseaseSpell))
                {
                    burstDmg = target->SpellDamageBonusTaken(dk, diseaseSpell, burstDmg, DOT, diseaseAura->GetStackAmount());
                    bool const crit = roll_chance_f(dotEff->GetCritChance()); // SpellAuraEffects.h:109
                    if (crit)
                        burstDmg = Unit::SpellCriticalDamageBonus(dk, diseaseSpell, burstDmg, target); // Unit.h:1289

                    DamageInfo dmgInfo(dk, target, burstDmg, diseaseSpell, diseaseSpell->GetSchoolMask(), DOT);
                    Unit::CalcAbsorbResist(dmgInfo, false, dotEff->GetCasterLevel()); // SpellAuraEffects.h:111
                    uint32 absorb = dmgInfo.GetAbsorb();
                    uint32 resist = dmgInfo.GetResist();
                    uint32 finalDmg = dmgInfo.GetDamage();
                    Unit::DealDamageMods(target, finalDmg, &absorb);
                    dk->SendSpellNonMeleeDamageLog(target, diseaseSpell, finalDmg, diseaseSpell->GetSchoolMask(), absorb, resist, false, 0, crit);
                    Unit::DealDamage(dk, target, finalDmg, nullptr, DOT, diseaseSpell->GetSchoolMask(), diseaseSpell, true);
                }

                // Mutate aura duration strictly after reading snapshot & caster level from dotEff.
                if (calc.exhaustDisease)
                    target->RemoveAura(diseaseAura, AURA_REMOVE_BY_EXPIRE);
                else
                    diseaseAura->SetDuration(calc.newDurationMs);
                return true;
            };

            bool const bloodOk = detonateDisease(bloodPlague);
            bool const frostOk = detonateDisease(frostFever);
            if (bloodOk || frostOk)
                state.dkPlagueTargetIcdMs[key] = nowMs;
        }

        void Register() override
        {
            DoCheckProc += AuraCheckProcFn(spell_page4_dk_plague_detonate::CheckProc);
            OnEffectProc += AuraEffectProcFn(spell_page4_dk_plague_detonate::HandleProc, EFFECT_0, SPELL_AURA_DUMMY);
        }
    };

    // 83024 - 霜骸领主 (despawn old tracked summons BEFORE handle_immediate spawns the new ones)
    class spell_page4_dk_frostbone_lord : public SpellScript
    {
        PrepareSpellScript(spell_page4_dk_frostbone_lord);

        void HandleBeforeCast()
        {
            Player* dk = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(dk, CLASS_DEATH_KNIGHT, 609, rank))
                return;

            // Spell.cpp:4051 (BeforeCast) runs BEFORE 4243 (handle_immediate -> EffectSummonType -> IsSummonedBy).
            // Despawning here cleans only previous instances and never kills the newly summoned creatures.
            Page4PlayerRuntimeState& state = sPage4EffectState->GetOrCreateState(dk->GetGUID().GetCounter());
            sPage4EffectState->DespawnTrackedSummons(dk, state.dkFrostboneSummons);
        }

        void Register() override
        {
            BeforeCast += SpellCastFn(spell_page4_dk_frostbone_lord::HandleBeforeCast);
        }
    };

    // =========================================================================
    // Shaman · Earthwarden SpellScripts
    // =========================================================================

    // 83203 - 盾脉雷震（被动光环：格挡触发 83223，规则见 spell_proc 83203: ProcFlags=40, HitMask=64, Cooldown=1500ms）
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

            shaman->CastSpell(shaman, Page4SpellIds::SHAMAN_SHIELD_PULSE, true);
        }

        void Register() override
        {
            DoCheckProc += AuraCheckProcFn(spell_page4_shaman_shield_pulse_proc::CheckProc);
            OnEffectProc += AuraEffectProcFn(spell_page4_shaman_shield_pulse_proc::HandleProc, EFFECT_0, SPELL_AURA_DUMMY);
        }
    };

    // 83204 - 地裂震荡（被动光环：火新星/闪电链施放触发 83224，规则见 spell_proc 83204: ProcFlags=81920, SpellPhaseMask=1 CAST）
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

            shaman->CastSpell(shaman, Page4SpellIds::SHAMAN_EARTH_SHATTER, true);
        }

        void Register() override
        {
            DoCheckProc += AuraCheckProcFn(spell_page4_shaman_earth_shatter_proc::CheckProc);
            OnEffectProc += AuraEffectProcFn(spell_page4_shaman_earth_shatter_proc::HandleProc, EFFECT_0, SPELL_AURA_DUMMY);
        }
    };

    // 83223 - 盾脉雷震 (block mana return capped by Cap_mana_60s_pct)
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
            if (maxMana == 0 || rank > ShamanEarthwarden::SHIELD_PULSE_MANA_PCT.size())
                return;

            Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
            double const requested = static_cast<double>(maxMana) * ShamanEarthwarden::SHIELD_PULSE_MANA_PCT[rank - 1];
            double const cap60s = static_cast<double>(maxMana) * coeffs.shamanManaCap60sPct;

            Page4PlayerRuntimeState& state = sPage4EffectState->GetOrCreateState(shaman->GetGUID().GetCounter());
            double const allowed = state.shamanManaCapTracker.TryConsume(getMSTime(), requested, cap60s);
            if (allowed > 0.0)
                shaman->ModifyPower(POWER_MANA, static_cast<int32>(std::lround(allowed)));
        }

        void Register() override
        {
            AfterCast += SpellCastFn(spell_page4_shaman_shield_pulse::HandleAfterCast);
        }
    };

    // 83224 - 地裂震荡 (220-260 + 35% AP, AOE cap N_aoe_cap, AddThreat capped at M_threat_cap=2.60,
    //                    -10% attack-speed slow mutually exclusive with Warrior Thunder Clap / spell_group 1059)
    class spell_page4_shaman_earth_shatter : public SpellScript
    {
        PrepareSpellScript(spell_page4_shaman_earth_shatter);

        void FilterTargets(std::list<WorldObject*>& targets)
        {
            Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
            uint32 const aoeCap = coeffs.shamanAoeTargetCap;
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
            double const ap = static_cast<double>(std::max(0.0f, shaman->GetTotalAttackPowerValue(BASE_ATTACK))); // Unit.h:1224
            // 校准口径：单一可调常量 EARTH_SHATTER_DMG_TUNE_SCALE（默认 1.0），
            // 木桩红线：坦克总 DPS <= 同装等输出萨 60%（TANK_DPS_RATIO_CAP），木桩实测后置。
            double const dmg = ComputeEarthShatterDamage(baseRoll, ap, ShamanEarthwarden::EARTH_SHATTER_DMG_TUNE_SCALE);
            SetHitDamage(static_cast<int32>(std::lround(dmg))); // SpellScript.h:443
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

            int32 const dealtDmg = GetHitDamage();
            if (dealtDmg <= 0)
                return;

            Page4RuntimeCoefficients const& coeffs = GetRuntimeCoefficients();
            // Defs node 704 maxRank=3 -> rank 1/2/3 maps to +20%/35%/50% extra threat, capped at M_threat_cap=2.60.
            double const extraThreat = ComputeEarthShatterExtraThreat(
                static_cast<double>(dealtDmg),
                rank,
                ShamanEarthwarden::THREAT_MULT_BASE,
                coeffs.shamanThreatMultCap);
            if (extraThreat > 0.0)
                target->AddThreat(shaman, static_cast<float>(extraThreat), SPELL_SCHOOL_MASK_NATURE, GetSpellInfo()); // Unit.cpp:11369
        }

        void Register() override
        {
            OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(spell_page4_shaman_earth_shatter::FilterTargets, EFFECT_0, TARGET_UNIT_SRC_AREA_ENEMY);
            OnObjectAreaTargetSelect += SpellObjectAreaTargetSelectFn(spell_page4_shaman_earth_shatter::FilterTargets, EFFECT_1, TARGET_UNIT_SRC_AREA_ENEMY);
            OnHit += SpellHitFn(spell_page4_shaman_earth_shatter::HandleOnHit);
            AfterHit += SpellHitFn(spell_page4_shaman_earth_shatter::HandleAfterHit);
        }
    };

    // 83224 - 地裂震荡光环 (-10% 攻速减益，与战士雷霆一击 spell_group 1059 互斥取高不叠加)
    // Provenance:
    //   - Thunder Clap ranks (6343/8198/8204/8205/11580/11581/25264/47501/47502): spell_ranks.sql:490,706-708,1168-1169,1835,2600-2601
    //   - spell_group.sql:394-406 (group 1059 incl. 6343 Thunder Clap & 55095 Frost Fever)
    //   - spell_group_stack_rules.sql:69 (1059, 3 = SPELL_GROUP_STACK_RULE_EXCLUSIVE_SAME_EFFECT)
    //   - SpellMgr::AddSameEffectStackRuleSpellGroups (SpellMgr.cpp:777-819; Unit.cpp:6121,6149)
    //   - DB 部署建议同步执行: INSERT INTO spell_group (id, spell_id) VALUES (1059, 83224);
    class spell_page4_shaman_earth_shatter_aura : public AuraScript
    {
        PrepareAuraScript(spell_page4_shaman_earth_shatter_aura);

        void CalculateSlowAmount(AuraEffect const* aurEff, int32& amount, bool& /*canBeRecalculated*/)
        {
            Unit* target = GetUnitOwner();
            if (!target)
                return;

            int32 strongestExisting = 0;
            Unit::AuraEffectList const& hasteAuras = target->GetAuraEffectsByType(SPELL_AURA_MOD_MELEE_HASTE);
            for (AuraEffect const* other : hasteAuras)
            {
                if (!other || other == aurEff || other->GetId() == Page4SpellIds::SHAMAN_EARTH_SHATTER)
                    continue;
                int32 const otherAmt = other->GetAmount();
                if (otherAmt < strongestExisting)
                    strongestExisting = otherAmt;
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

    // 83228 - 灵界精锐土元守护 (despawn old tracked summon BEFORE handle_immediate spawns the new one)
    class spell_page4_shaman_spirit_earth_elem : public SpellScript
    {
        PrepareSpellScript(spell_page4_shaman_spirit_earth_elem);

        void HandleBeforeCast()
        {
            Player* shaman = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
            uint8 rank = 0;
            if (!Page4EffectStateMgr::CheckEffectGuard(shaman, CLASS_SHAMAN, 710, rank))
                return;

            // Spell.cpp:4051 (BeforeCast) runs BEFORE 4243 (handle_immediate -> EffectSummonType -> IsSummonedBy).
            // Despawning here cleans only previous instances and never kills the newly summoned elemental.
            Page4PlayerRuntimeState& state = sPage4EffectState->GetOrCreateState(shaman->GetGUID().GetCounter());
            sPage4EffectState->DespawnTrackedSummons(shaman, state.shamanEarthElemSummons);
        }

        void Register() override
        {
            BeforeCast += SpellCastFn(spell_page4_shaman_spirit_earth_elem::HandleBeforeCast);
        }
    };
}

void AddSC_mod_page4_talent_effects()
{
    using namespace Page4Talents;

    new Page4TalentUnitScript();

    RegisterSpellScript(spell_page4_mage_timeweaver_proc);
    RegisterSpellScript(spell_page4_mage_time_beacon);

    RegisterSpellScript(spell_page4_dk_bone_bolt);
    RegisterSpellScript(spell_page4_dk_plague_detonate);
    RegisterSpellScript(spell_page4_dk_frostbone_lord);

    RegisterSpellScript(spell_page4_shaman_shield_pulse_proc);
    RegisterSpellScript(spell_page4_shaman_shield_pulse);
    RegisterSpellScript(spell_page4_shaman_earth_shatter_proc);
    RegisterSpellAndAuraScriptPair(
        spell_page4_shaman_earth_shatter,
        spell_page4_shaman_earth_shatter_aura);
    RegisterSpellScript(spell_page4_shaman_spirit_earth_elem);
}
