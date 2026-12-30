/*
 * Soulcore 100 Dual-Edged Major Glyphs — Hardened 100/100 Runtime Effect Engine
 *
 * Strictly enforces ALL approved rulings, Council guardrails & Codex adversarial findings:
 *   1. Zero-DB combat path: O(1) array lookups & thread-safe mutex-protected state containers.
 *   2. Activation gate: IsGlyphActive requires BOTH socketed glyph aura AND required
 *      Page 4 / Spec Style passive aura (real human / alt-bot eligible per ShouldApplyEffects).
 *   3. Rank-complete matching: GetBaseSpellId() resolves GetFirstRankSpell()->Id for all
 *      vanilla multi-rank spells so Lv80 max-rank spells always trigger reliably.
 *   4. Post-CheckCast / Post-TakePower / Post-SendSpellCooldown execution via ALLSPELLHOOK_ON_CAST
 *      (eliminates failed-cast exploits, shard duplication, and overwritten cooldown adjustments).
 *   5. Double-lock anti-proc-loop: ignores spellIds 85301..85500 AND unified thread_local derived-effect
 *      guard across ALL UnitScript hooks; casts all derived effects with TRIGGERED_FULL_MASK.
 *   6. Unabsorbable self-HP cost helper (floor = 1 HP) & rolling 1000ms total reflect cap <= 3% MaxHP/s
 *      shared across ALL targets per player.
 *   7. Boss immunity, PvP scaling (strictly isolated from PvE friendly heals), DynObjAura ASSERT safety,
 *      same-map ObjectAccessor::GetPlayer lookups, and wraparound-safe timers.
 */

#include "Page4GlyphEffects.h"
#include "Page4GlyphDefs.h"
#include "Page4TalentEffects.h"
#include "Page4TalentLedger.h"

#include "Cell.h"
#include "CellImpl.h"
#include "Creature.h"
#include "GridNotifiers.h"
#include "GridNotifiersImpl.h"
#include "Log.h"
#include "Map.h"
#include "ObjectAccessor.h"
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
#include "Timer.h"
#include "Unit.h"
#include "UnitAI.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <list>
#include <map>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace Page4Glyphs
{
    namespace
    {
        // Unified derived-effect reentrancy/isolation guard across ALL UnitScript hooks
        thread_local bool sInGlyphDerivedEffect = false;
        thread_local bool sInGlyphProportionalSubSpell = false;
        thread_local ObjectGuid sGlyphProportionalPrimaryGuid;

        struct ScopedDerivedEffectGuard
        {
            bool prev;
            ScopedDerivedEffectGuard() : prev(sInGlyphDerivedEffect) { sInGlyphDerivedEffect = true; }
            ~ScopedDerivedEffectGuard() { sInGlyphDerivedEffect = prev; }
        };

        struct ScopedProportionalSubSpellGuard
        {
            bool prevFlag;
            ObjectGuid prevGuid;
            explicit ScopedProportionalSubSpellGuard(ObjectGuid primaryGuid)
                : prevFlag(sInGlyphProportionalSubSpell), prevGuid(sGlyphProportionalPrimaryGuid)
            {
                sInGlyphProportionalSubSpell = true;
                sGlyphProportionalPrimaryGuid = primaryGuid;
            }
            ~ScopedProportionalSubSpellGuard()
            {
                sInGlyphProportionalSubSpell = prevFlag;
                sGlyphProportionalPrimaryGuid = prevGuid;
            }
        };

        struct TimedWindow
        {
            uint32 startMs = 0;
            uint32 durationMs = 0;

            void Set(uint32 nowMs, uint32 durMs)
            {
                startMs = nowMs;
                durationMs = durMs;
            }

            void Clear()
            {
                startMs = 0;
                durationMs = 0;
            }

            bool IsActive(uint32 nowMs) const
            {
                return durationMs > 0 && getMSTimeDiff(startMs, nowMs) < durationMs;
            }
        };

        struct GlyphGroundZone
        {
            uint32 casterGuidLow = 0;
            uint32 mapId = 0;
            uint32 glyphAuraId = 0;
            uint32 subSpellId = 0;
            float x = 0.0f;
            float y = 0.0f;
            float z = 0.0f;
            float radius = 8.0f;
            uint32 maxTargets = 5u;
            uint32 ticksRemaining = 0u;
            uint32 lastTickMs = 0u;
            uint32 tickDamage = 0u;
            bool followCaster = false;
            bool addHighThreat = false;
            bool applySlow = false;
        };

        struct GlyphPlayerState
        {
            float appliedArmorPenaltyFlat = 0.0f;  // 85004 (-35% base gear armor) / 85014 (-20% base gear armor)
            TimedWindow hunter85022AoeVuln;        // 85022 (+15% AoE dmg taken for 4s)
            TimedWindow priest85049HealCut;        // 85049 (-20% healing received for 4s after Shadow Martyr Mind Blast)
            TimedWindow shaman85067FireNova;       // 85067 (+55% / +44% PvP Fire Nova window)
            TimedWindow warlock85085HealCut;       // 85085 (-45% external healing received for 5s)
            TimedWindow warrior85001ArmorRend;     // 85001 (10s +8% physical damage window after Shield Charge)
            ObjectGuid warlock85088PetGuid;        // 85088 bound pet GUID (prevents pet-swap exploit)
            uint32 warlock85088TicksLeft = 0u;     // 85088 remaining 1s ticks (15 ticks)
            uint32 warlock85088LastTickMs = 0u;
            uint32 warlock85083LastTickMs = 0u;    // 85083 1s Fel Soul Ward burn
            Spell const* warlock85090Spell = nullptr; // 85090 Soul Fire pre-TakeReagents snapshot
            uint32 warlock85090PreShards = 0u;
            uint8 druid85098PreComboPts = 0u;      // 85098 Ferocious Bite pre-cast combo snapshot
            uint32 druid85098PreEnergy = 0u;       // 85098 Ferocious Bite pre-cast energy snapshot
            uint32 druid85098SnapMs = 0u;
        };

        std::mutex sGlyphMutex;
        std::unordered_map<uint64, uint32> sGlyphIcdMs;
        std::unordered_map<uint64, SpellModifier*> sGlyphSpellMods;
        std::unordered_map<uint32, std::deque<std::pair<uint32, uint32>>> sReflectWindow; // rolling 1000ms (ts, dmg)
        std::unordered_map<uint32, std::pair<uint32, uint32>> sShadowstepKills;           // guid -> (windowStartMs, count)
        std::map<uint32, GlyphPlayerState> sGlyphStates;
        std::unordered_set<uint32> sActiveWarlock85083Guids;
        std::unordered_set<uint32> sActiveWarlock85088Guids;
        std::vector<GlyphGroundZone> sGroundZones;
        uint32 sZoneTickAccumMs = 0;

        uint64 MakeIcdKey(uint32 guidLow, uint32 glyphId)
        {
            return (uint64(guidLow) << 32) | uint64(glyphId);
        }

        uint32 GetBaseSpellId(SpellInfo const* info)
        {
            if (!info)
                return 0u;
            if (SpellInfo const* first = info->GetFirstRankSpell())
                return first->Id;
            return info->Id;
        }

        // Hostile PvP combat check (attacks/debuffs against players or in BG/Arena)
        bool IsPvpTarget(Unit const* a, Unit const* b)
        {
            if (a && a->FindMap() && a->FindMap()->IsBattlegroundOrArena())
                return true;
            if (b && b->FindMap() && b->FindMap()->IsBattlegroundOrArena())
                return true;
            return a && b && a->IsControlledByPlayer() && b->IsControlledByPlayer() && !a->IsFriendlyTo(b);
        }

        // Friendly heal PvP check: ONLY true inside Battlegrounds/Arenas (never penalizes PvE dungeon/raid teammates!)
        bool IsPvpHealContext(Unit const* a, Unit const* b)
        {
            if (a && a->FindMap() && a->FindMap()->IsBattlegroundOrArena())
                return true;
            if (b && b->FindMap() && b->FindMap()->IsBattlegroundOrArena())
                return true;
            return false;
        }

        bool IsBossUnit(Unit const* u)
        {
            if (!u)
                return true;
            if (Creature const* c = u->ToCreature())
                return c->isWorldBoss() || c->IsDungeonBoss();
            return false;
        }

        // AzerothCore Unit::HealBySpell (Unit.cpp:8275) passes (healer, target), whereas
        // AuraEffect::HandlePeriodicHealAurasTick (SpellAuraEffects.cpp:6696) passes (target, caster).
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

        GlyphPlayerState CopyGlyphState(uint32 guidLow)
        {
            std::lock_guard<std::mutex> lock(sGlyphMutex);
            auto it = sGlyphStates.find(guidLow);
            return it != sGlyphStates.end() ? it->second : GlyphPlayerState{};
        }

        // Unabsorbable direct HP drain with 1-HP safety floor (never defeated by shields/heals)
        void ApplyUnabsorbableHpCost(Unit* unit, uint32 amount)
        {
            if (!unit || !unit->IsAlive() || amount == 0)
                return;
            uint32 const curHp = unit->GetHealth();
            if (curHp <= 1)
                return;
            uint32 const actual = std::min(amount, curHp - 1);
            ScopedDerivedEffectGuard guard;
            unit->ModifyHealth(-static_cast<int32>(actual));
        }

        // Rolling 1000ms total reflect cap <= 3% max HP per second per player across ALL targets
        uint32 CapReflectDamage(Player* player, uint32 rawDmg)
        {
            if (!player || rawDmg == 0)
                return 0;
            std::lock_guard<std::mutex> lock(sGlyphMutex);
            uint32 const guid = player->GetGUID().GetCounter();
            uint32 const now = getMSTime();
            uint32 const cap = std::max(1u, player->GetMaxHealth() * 3u / 100u);
            auto& q = sReflectWindow[guid];
            while (!q.empty() && getMSTimeDiff(q.front().first, now) >= 1000u)
                q.pop_front();
            uint64 used = 0;
            for (auto const& e : q)
                used += e.second;
            if (used >= cap)
                return 0;
            uint32 const allow = static_cast<uint32>(std::min<uint64>(rawDmg, cap - used));
            if (allow > 0)
                q.emplace_back(now, allow);
            return allow;
        }

        void DealGlyphSubDamage(Player* caster, Unit* victim, uint32 subSpellId, uint32 damage)
        {
            if (!caster || !victim || !victim->IsAlive() || damage == 0 || !IsGlyphSubSpell(subSpellId))
                return;
            if (SpellInfo const* sinfo = sSpellMgr->GetSpellInfo(subSpellId))
            {
                ScopedDerivedEffectGuard guard;
                CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                args.AddSpellBP0(static_cast<int32>(damage));
                caster->CastSpell(victim, sinfo->Id, args);
            }
        }

        // Used strictly by proportional-to-parent-damage glyph procs (derived from post-cap parent damage
        // in ModifySpellDamageTaken) so Page4TalentUnitScript never double-applies Tank 0.55/0.52 cap
        // or double-applies target DR on the same primary target!
        void DealGlyphProportionalSubDamage(Player* caster, Unit* victim, ObjectGuid primaryTargetGuid, uint32 subSpellId, uint32 damage)
        {
            if (!caster || !victim || !victim->IsAlive() || damage == 0 || !IsGlyphSubSpell(subSpellId))
                return;
            ScopedProportionalSubSpellGuard propGuard(primaryTargetGuid);
            DealGlyphSubDamage(caster, victim, subSpellId, damage);
        }

        void DealGlyphSubHeal(Player* caster, Unit* target, uint32 heal)
        {
            if (!caster || !target || !target->IsAlive() || heal == 0)
                return;
            ScopedDerivedEffectGuard guard;
            target->ModifyHealth(static_cast<int32>(heal));
        }

        void FindNearbyEnemies(Player* caster, Unit* center, float radius, uint32 maxTargets, Unit* exclude, std::list<Unit*>& out)
        {
            if (!caster || !center || radius <= 0.0f || maxTargets == 0)
                return;
            std::list<Unit*> candidates;
            Acore::AnyUnfriendlyUnitInObjectRangeCheck check(center, caster, radius);
            Acore::UnitListSearcher<Acore::AnyUnfriendlyUnitInObjectRangeCheck> searcher(center, candidates, check);
            Cell::VisitObjects(center, searcher, radius);
            for (Unit* u : candidates)
            {
                if (!u || !u->IsAlive() || u == exclude || u == caster)
                    continue;
                out.push_back(u);
                if (out.size() >= maxTargets)
                    break;
            }
        }

        void FindNearbyEnemiesAtPos(Player* caster, float x, float y, float z, float radius, uint32 maxTargets, std::list<Unit*>& out)
        {
            if (!caster || radius <= 0.0f || maxTargets == 0)
                return;
            std::list<Unit*> candidates;
            Acore::AnyUnfriendlyUnitInObjectRangeCheck check(caster, caster, radius + 30.0f);
            Acore::UnitListSearcher<Acore::AnyUnfriendlyUnitInObjectRangeCheck> searcher(caster, candidates, check);
            Cell::VisitObjects(caster, searcher, radius + 30.0f);
            for (Unit* u : candidates)
            {
                if (!u || !u->IsAlive() || u == caster)
                    continue;
                if (u->GetDistance2d(x, y) > radius || std::fabs(u->GetPositionZ() - z) > 12.0f)
                    continue;
                out.push_back(u);
                if (out.size() >= maxTargets)
                    break;
            }
        }

        void FindNearbyAllies(Player* caster, Unit* center, float radius, uint32 maxTargets, Unit* exclude, std::list<Unit*>& out)
        {
            if (!caster || !center || radius <= 0.0f || maxTargets == 0)
                return;
            std::list<Unit*> candidates;
            Acore::AnyFriendlyUnitInObjectRangeCheck check(center, caster, radius);
            Acore::UnitListSearcher<Acore::AnyFriendlyUnitInObjectRangeCheck> searcher(center, candidates, check);
            Cell::VisitObjects(center, searcher, radius);
            candidates.sort([](Unit const* a, Unit const* b) {
                return a->GetHealthPct() < b->GetHealthPct();
            });
            for (Unit* u : candidates)
            {
                if (!u || !u->IsAlive() || u == exclude || !u->IsPlayer())
                    continue;
                bool const sameGroup = (u == caster) || (caster->GetGroup() && u->ToPlayer()->IsInRaidWith(caster));
                if (!sameGroup)
                    continue;
                out.push_back(u);
                if (out.size() >= maxTargets)
                    break;
            }
        }

        void SyncGlyphSpellMod(Player* player, uint32 glyphId, uint32 modSpellId, SpellModOp op, SpellModType type, int32 value, flag96 const& explicitMask, bool apply)
        {
            if (!player)
                return;
            uint64 const key = MakeIcdKey(player->GetGUID().GetCounter(), glyphId);
            if (!apply)
            {
                SpellModifier* mod = nullptr;
                {
                    std::lock_guard<std::mutex> lock(sGlyphMutex);
                    auto it = sGlyphSpellMods.find(key);
                    if (it != sGlyphSpellMods.end())
                    {
                        mod = it->second;
                        sGlyphSpellMods.erase(it);
                    }
                }
                if (mod)
                    player->AddSpellMod(mod, false); // core deletes mod when ownerAura == nullptr
                return;
            }
            SpellModifier* newMod = nullptr;
            {
                std::lock_guard<std::mutex> lock(sGlyphMutex);
                if (sGlyphSpellMods.find(key) != sGlyphSpellMods.end())
                    return;
                newMod = new SpellModifier(nullptr);
                newMod->op = op;
                newMod->type = type;
                newMod->value = value;
                newMod->spellId = modSpellId;
                newMod->mask = explicitMask;
                sGlyphSpellMods[key] = newMod;
            }
            player->AddSpellMod(newMod, true);
        }

        void SyncPlayerGlyphPassiveMods(Player* player)
        {
            if (!player || !player->IsInWorld())
                return;

            // 85014 (圣翼游射雕文): Paladin mobile Verdict Bolt (-100% cast time) & -20% base gear armor penalty.
            // Uses modSpellId=83421 (fam=10) + verified-unused bit 0x40000000 in [2], matched ONLY for 83421 in GlobalScript!
            bool const has85014 = IsGlyphActive(player, 85014u);
            SyncGlyphSpellMod(player, 85014u, Page4Talents::Page4SpellIds::PALADIN_HOLY_VERDICT_BOLT,
                SPELLMOD_CASTING_TIME, SPELLMOD_PCT, -100, flag96(0, 0, 0x40000000u), has85014);

            // 85090 (瞬燃魂火雕文): Warlock Soul Fire -1000ms cast time.
            // Uses modSpellId=6353 (SPELLFAMILY_WARLOCK=5) + 6353's exact SpellFamilyFlags -> matches ONLY Soul Fire ranks natively!
            bool const has85090 = IsGlyphActive(player, 85090u);
            flag96 sfMask;
            if (SpellInfo const* sfInfo = sSpellMgr->GetSpellInfo(6353u))
                sfMask = sfInfo->SpellFamilyFlags;
            SyncGlyphSpellMod(player, 85090u, 6353u, SPELLMOD_CASTING_TIME, SPELLMOD_FLAT, -1000, sfMask, has85090 && bool(sfMask));

            // 85054 (白骨护甲雕文): DK Necromancer stance permanent -8% movement speed via hidden undispellable aura 47526
            bool const want85054Slow = (player->getClass() == CLASS_DEATH_KNIGHT
                && player->HasAura(Page4Talents::Page4SpellIds::DK_PASSIVE_AURA_IDS[0])
                && IsGlyphActive(player, 85054u));
            if (want85054Slow)
            {
                if (!player->HasAura(47526u, player->GetGUID()))
                {
                    ScopedDerivedEffectGuard guard;
                    CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                    args.AddSpellBP0(-8);
                    player->CastSpell(player, 47526u, args);
                }
            }
            else if (player->HasAura(47526u, player->GetGUID()))
            {
                player->RemoveAurasDueToSpell(47526u, player->GetGUID());
            }

            // Drift-free armor trade-off computed strictly from equipped base item armor (UNIT_MOD_ARMOR BASE_VALUE)
            uint32 const guidLow = player->GetGUID().GetCounter();
            float penaltyRatio = 0.0f;
            if (player->getClass() == CLASS_WARRIOR
                && sPage4EffectState->IsWarriorStanceActive(guidLow)
                && IsGlyphActive(player, 85004u))
            {
                // Wave-2 fake dual-edge fix: 85004 armor penalty raised -18% -> -35%!
                penaltyRatio = 0.35f;
            }
            else if (has85014)
            {
                penaltyRatio = 0.20f;
            }

            float const itemBaseArmor = std::max(0.0f, player->GetFlatModifierValue(UNIT_MOD_ARMOR, BASE_VALUE));
            float const desiredPenalty = penaltyRatio > 0.0f ? (itemBaseArmor * penaltyRatio) : 0.0f;
            float oldPenalty = 0.0f;
            bool needUpdate = false;
            {
                std::lock_guard<std::mutex> lock(sGlyphMutex);
                auto& st = sGlyphStates[guidLow];
                oldPenalty = st.appliedArmorPenaltyFlat;
                if (std::fabs(desiredPenalty - oldPenalty) > 0.5f)
                {
                    st.appliedArmorPenaltyFlat = desiredPenalty;
                    needUpdate = true;
                }
            }
            if (needUpdate)
            {
                if (oldPenalty > 0.0f)
                    player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, -oldPenalty, false);
                if (desiredPenalty > 0.0f)
                    player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, -desiredPenalty, true);
            }
        }

        void ClearAllPlayerGlyphMods(Player* player)
        {
            if (!player)
                return;
            uint32 const guidLow = player->GetGUID().GetCounter();
            SyncGlyphSpellMod(player, 85014u, Page4Talents::Page4SpellIds::PALADIN_HOLY_VERDICT_BOLT,
                SPELLMOD_CASTING_TIME, SPELLMOD_PCT, -100, flag96(0, 0, 0x40000000u), false);
            SyncGlyphSpellMod(player, 85090u, 6353u, SPELLMOD_CASTING_TIME, SPELLMOD_FLAT, -1000, flag96(), false);
            if (player->HasAura(47526u, player->GetGUID()))
                player->RemoveAurasDueToSpell(47526u, player->GetGUID());
            if (player->HasAura(70385u, player->GetGUID()))
                player->RemoveAurasDueToSpell(70385u, player->GetGUID());

            float oldPenalty = 0.0f;
            {
                std::lock_guard<std::mutex> lock(sGlyphMutex);
                auto it = sGlyphStates.find(guidLow);
                if (it != sGlyphStates.end() && it->second.appliedArmorPenaltyFlat > 0.0f)
                {
                    oldPenalty = it->second.appliedArmorPenaltyFlat;
                    it->second.appliedArmorPenaltyFlat = 0.0f;
                }
            }
            if (oldPenalty > 0.0f)
                player->HandleStatFlatModifier(UNIT_MOD_ARMOR, TOTAL_VALUE, -oldPenalty, false);
        }

        // Compute extra power required by a glyph so OnSpellCheckCast blocks insufficient-power casts
        // and OnSpellCast deducts the exact same amount post-TakePower.
        void ComputeGlyphExtraCost(Player* player, Spell* spell, SpellInfo const* info, Powers& outPower, int32& outExtra)
        {
            outPower = POWER_MANA;
            outExtra = 0;
            if (!player || !spell || !info)
                return;

            uint32 const sid = info->Id;
            uint32 const baseSid = GetBaseSpellId(info);
            int32 const baseCost = spell->GetPowerCost();

            // 85003 Warrior Spartan Battle Cry +20% rage cost on all other rage spells
            if (player->getClass() == CLASS_WARRIOR && info->PowerType == POWER_RAGE && baseCost > 0
                && sid != 83324u && player->HasAura(83324u) && IsGlyphActive(player, 85003u))
            {
                outPower = POWER_RAGE;
                outExtra += baseCost / 5;
            }

            // Wave-2: 85001 extra rage removed; 85011 +15% mana; 85017/85066 +10% mana; 85032 +20 energy; 85060 +5 RP
            if (sid == 83423u && IsGlyphActive(player, 85011u))              { outPower = POWER_MANA; outExtra += (baseCost * 15) / 100; }
            else if (baseSid == 12294u && IsGlyphActive(player, 85005u))     { outPower = POWER_RAGE; outExtra += 80; }
            else if (baseSid == 845u && IsGlyphActive(player, 85006u))       { outPower = POWER_RAGE; outExtra += 50; }
            else if (baseSid == 6343u && IsGlyphActive(player, 85009u))      { outPower = POWER_RAGE; outExtra += 50; }
            else if (baseSid == 26573u && IsGlyphActive(player, 85017u))     { outPower = POWER_MANA; outExtra += baseCost / 10; }
            else if (sid == 83525u && IsGlyphActive(player, 85023u))         { outPower = POWER_MANA; outExtra += baseCost / 4; }
            else if (baseSid == 34026u && IsGlyphActive(player, 85026u))     { outPower = POWER_MANA; outExtra += baseCost; }
            else if (baseSid == 53301u && IsGlyphActive(player, 85030u) && player->HasAura(56453u /* Lock and Load */))
            {
                // 85030: Lock and Load Explosive Shot still costs 50% of base mana (gated in OnSpellCheckCast!)
                int32 const halfBaseMana = static_cast<int32>(player->GetCreateMana() * info->ManaCostPercentage / 200u);
                if (halfBaseMana > 0)
                {
                    outPower = POWER_MANA;
                    outExtra += halfBaseMana;
                }
            }
            else if (sid == 83625u && IsGlyphActive(player, 85032u))         { outPower = POWER_ENERGY; outExtra += 20; }
            else if (baseSid == 36554u && IsGlyphActive(player, 85040u))     { outPower = POWER_ENERGY; outExtra += 15; }
            else if (baseSid == 14914u && IsGlyphActive(player, 85042u))     { outPower = POWER_MANA; outExtra += baseCost / 4; }
            else if (baseSid == 47540u && IsGlyphActive(player, 85045u))     { outPower = POWER_MANA; outExtra += baseCost / 4; }
            else if (baseSid == 2944u && IsGlyphActive(player, 85050u))      { outPower = POWER_MANA; outExtra += baseCost / 4; }
            else if (baseSid == 45524u && IsGlyphActive(player, 85057u))     { outPower = POWER_RUNIC_POWER; outExtra += 100; }
            else if (baseSid == 47541u && IsGlyphActive(player, 85060u))     { outPower = POWER_RUNIC_POWER; outExtra += 50; }
            else if (baseSid == 421u && IsGlyphActive(player, 85066u))       { outPower = POWER_MANA; outExtra += baseCost / 10; }
            else if (baseSid == 27243u && IsGlyphActive(player, 85086u))     { outPower = POWER_MANA; outExtra += baseCost / 5; }
            else if (sid == 84122u && IsGlyphActive(player, 85093u))         { outPower = POWER_MANA; outExtra += baseCost / 5; }
            else if (baseSid == 48438u && IsGlyphActive(player, 85100u))     { outPower = POWER_MANA; outExtra += baseCost / 5; }
        }
    }

    bool IsInGlyphProportionalSubSpell(ObjectGuid victimGuid, bool& outSkipTargetMitigation)
    {
        if (!sInGlyphProportionalSubSpell)
        {
            outSkipTargetMitigation = false;
            return false;
        }
        outSkipTargetMitigation = (!sGlyphProportionalPrimaryGuid.IsEmpty() && victimGuid == sGlyphProportionalPrimaryGuid);
        return true;
    }

    bool IsGlyphActive(Player* player, uint32 glyphAuraId)
    {
        if (!player || !Page4Talents::Page4TalentLedgerMgr::ShouldApplyEffects(player))
            return false;
        GlyphDef const* def = FindGlyphByAura(glyphAuraId);
        if (!def)
            return false;
        if (player->getClass() != def->classId)
            return false;
        return player->HasAura(def->auraSpellId) && player->HasAura(def->requiredAuraId);
    }

    bool ConsumePlayerGlyphIcd(Player* player, uint32 glyphAuraId, uint32 icdMs)
    {
        if (!player)
            return false;
        if (icdMs == 0)
            return true;
        std::lock_guard<std::mutex> lock(sGlyphMutex);
        uint32 const now = getMSTime();
        uint64 const key = MakeIcdKey(player->GetGUID().GetCounter(), glyphAuraId);
        auto it = sGlyphIcdMs.find(key);
        if (it != sGlyphIcdMs.end() && getMSTimeDiff(it->second, now) < icdMs)
            return false;
        sGlyphIcdMs[key] = now;
        return true;
    }

    void DealCappedReflectSubDamage(Player* victim, Unit* attacker, uint32 subSpellId, uint32 rawDmg)
    {
        if (sInGlyphDerivedEffect || !victim || !attacker || rawDmg == 0)
            return;
        uint32 const capped = CapReflectDamage(victim, rawDmg);
        if (capped > 0)
            DealGlyphSubDamage(victim, attacker, subSpellId, capped);
    }

    void SpawnGlyphGroundZone(Player* caster, uint32 glyphAuraId, uint32 subSpellId,
        float x, float y, float z, float radius, uint32 maxTargets,
        uint32 totalTicks, uint32 tickDamage, bool addHighThreat, bool applySlow)
    {
        if (!caster || totalTicks == 0 || tickDamage == 0 || !IsGlyphSubSpell(subSpellId))
            return;
        std::lock_guard<std::mutex> lock(sGlyphMutex);
        uint32 const guidLow = caster->GetGUID().GetCounter();
        sGroundZones.erase(std::remove_if(sGroundZones.begin(), sGroundZones.end(),
            [guidLow, glyphAuraId](GlyphGroundZone const& z0) {
                return z0.casterGuidLow == guidLow && z0.glyphAuraId == glyphAuraId;
            }), sGroundZones.end());

        GlyphGroundZone zone;
        zone.casterGuidLow = guidLow;
        zone.mapId = caster->GetMapId();
        zone.glyphAuraId = glyphAuraId;
        zone.subSpellId = subSpellId;
        zone.x = x;
        zone.y = y;
        zone.z = z;
        zone.radius = radius;
        zone.maxTargets = maxTargets;
        zone.ticksRemaining = totalTicks;
        zone.lastTickMs = getMSTime();
        zone.tickDamage = tickDamage;
        zone.followCaster = (glyphAuraId == 85017u);
        zone.addHighThreat = addHighThreat;
        zone.applySlow = applySlow;
        sGroundZones.push_back(zone);
    }

    // Runs on World thread after MapMgr::Update join barrier.
    // Snapshots due tasks & updates container bookkeeping INSIDE lock, then executes ALL CastSpell / HP drains OUTSIDE lock.
    void OnGlyphWorldUpdate(uint32 diff)
    {
        sZoneTickAccumMs += diff;
        if (sZoneTickAccumMs < 250u)
            return;
        sZoneTickAccumMs = 0;

        uint32 const now = getMSTime();
        std::vector<GlyphGroundZone> dueZones;
        std::vector<uint32> dueWarlock85083;
        std::vector<std::pair<uint32, ObjectGuid>> dueWarlock85088;

        {
            std::lock_guard<std::mutex> lock(sGlyphMutex);

            for (auto it = sGroundZones.begin(); it != sGroundZones.end(); )
            {
                if (it->ticksRemaining == 0)
                {
                    it = sGroundZones.erase(it);
                    continue;
                }
                if (getMSTimeDiff(it->lastTickMs, now) < 1000u)
                {
                    ++it;
                    continue;
                }
                it->lastTickMs = now;
                --it->ticksRemaining;
                dueZones.push_back(*it);
                if (it->ticksRemaining == 0)
                    it = sGroundZones.erase(it);
                else
                    ++it;
            }

            for (auto it = sActiveWarlock85083Guids.begin(); it != sActiveWarlock85083Guids.end(); )
            {
                uint32 const guidLow = *it;
                auto stIt = sGlyphStates.find(guidLow);
                if (stIt == sGlyphStates.end())
                {
                    it = sActiveWarlock85083Guids.erase(it);
                    continue;
                }
                if (getMSTimeDiff(stIt->second.warlock85083LastTickMs, now) >= 1000u)
                {
                    stIt->second.warlock85083LastTickMs = now;
                    dueWarlock85083.push_back(guidLow);
                }
                ++it;
            }

            for (auto it = sActiveWarlock85088Guids.begin(); it != sActiveWarlock85088Guids.end(); )
            {
                uint32 const guidLow = *it;
                auto stIt = sGlyphStates.find(guidLow);
                if (stIt == sGlyphStates.end() || stIt->second.warlock85088TicksLeft == 0 || stIt->second.warlock85088PetGuid.IsEmpty())
                {
                    if (stIt != sGlyphStates.end())
                    {
                        stIt->second.warlock85088TicksLeft = 0;
                        stIt->second.warlock85088PetGuid.Clear();
                    }
                    it = sActiveWarlock85088Guids.erase(it);
                    continue;
                }
                if (getMSTimeDiff(stIt->second.warlock85088LastTickMs, now) >= 1000u)
                {
                    stIt->second.warlock85088LastTickMs = now;
                    --stIt->second.warlock85088TicksLeft;
                    dueWarlock85088.emplace_back(guidLow, stIt->second.warlock85088PetGuid);
                    if (stIt->second.warlock85088TicksLeft == 0)
                    {
                        stIt->second.warlock85088PetGuid.Clear();
                        it = sActiveWarlock85088Guids.erase(it);
                        continue;
                    }
                }
                ++it;
            }
        }

        // Execute 1) Ground Zones outside lock
        for (GlyphGroundZone& zone : dueZones)
        {
            Player* caster = ObjectAccessor::FindPlayerByLowGUID(zone.casterGuidLow);
            if (!caster || !caster->IsInWorld() || !caster->IsAlive() || caster->GetMapId() != zone.mapId
                || !IsGlyphActive(caster, zone.glyphAuraId))
            {
                std::lock_guard<std::mutex> lock(sGlyphMutex);
                sGroundZones.erase(std::remove_if(sGroundZones.begin(), sGroundZones.end(),
                    [&zone](GlyphGroundZone const& z0) {
                        return z0.casterGuidLow == zone.casterGuidLow && z0.glyphAuraId == zone.glyphAuraId;
                    }), sGroundZones.end());
                continue;
            }

            float cx = zone.x, cy = zone.y, cz = zone.z;
            if (zone.followCaster)
            {
                cx = caster->GetPositionX();
                cy = caster->GetPositionY();
                cz = caster->GetPositionZ();
            }

            std::list<Unit*> enemies;
            FindNearbyEnemiesAtPos(caster, cx, cy, cz, zone.radius, zone.maxTargets, enemies);
            for (Unit* e : enemies)
            {
                uint32 const dmg = IsPvpTarget(caster, e) ? (zone.tickDamage * 70u / 100u) : zone.tickDamage;
                DealGlyphSubDamage(caster, e, zone.subSpellId, dmg);
                if (zone.addHighThreat && !e->IsPlayer())
                    e->AddThreat(caster, static_cast<float>(dmg) * 2.2f, SPELL_SCHOOL_MASK_NATURE, nullptr);
                if (zone.applySlow && !IsBossUnit(e))
                {
                    ScopedDerivedEffectGuard guard;
                    caster->CastSpell(e, 50435u /* pure 0-dmg single-target -30% slow */, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                    if (Aura* sl = e->GetAura(50435u, caster->GetGUID()))
                        sl->SetDuration(2000);
                }
            }
        }

        // Execute 2) 85083 Warlock Fel Soul Ward burn outside lock (total reflect budget <= 3% MaxHP/s split across all targets!)
        for (uint32 guidLow : dueWarlock85083)
        {
            Player* wl = ObjectAccessor::FindPlayerByLowGUID(guidLow);
            if (!wl || !wl->IsInWorld() || !wl->IsAlive()
                || !wl->HasAura(Page4Talents::Page4SpellIds::WARLOCK_FEL_SOUL_WARD)
                || !IsGlyphActive(wl, 85083u))
            {
                std::lock_guard<std::mutex> lock(sGlyphMutex);
                sActiveWarlock85083Guids.erase(guidLow);
                continue;
            }
            std::list<Unit*> enemies;
            FindNearbyEnemies(wl, wl, 8.0f, 5u, nullptr, enemies);
            if (!enemies.empty())
            {
                uint32 const rawTotal = static_cast<uint32>(std::lround(
                    (120.0 + std::max(0, wl->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_SHADOW)) * 0.14)
                    * static_cast<double>(enemies.size())));
                uint32 const totalCapped = CapReflectDamage(wl, rawTotal);
                uint32 const perTarget = totalCapped / static_cast<uint32>(enemies.size());
                if (perTarget > 0)
                {
                    for (Unit* e : enemies)
                    {
                        DealGlyphSubDamage(wl, e, 85463u, perTarget);
                        if (!e->IsPlayer())
                            e->AddThreat(wl, static_cast<float>(perTarget) * 2.5f, SPELL_SCHOOL_MASK_FIRE, nullptr);
                    }
                }
            }
        }

        // Execute 3) 85088 Warlock bound pet 3%/s unabsorbable HP drain outside lock
        for (auto const& [guidLow, petGuid] : dueWarlock85088)
        {
            Player* wl = ObjectAccessor::FindPlayerByLowGUID(guidLow);
            Pet* pet = (wl && wl->IsInWorld() && wl->IsAlive()) ? wl->GetPet() : nullptr;
            if (!wl || !pet || !pet->IsAlive() || pet->GetGUID() != petGuid || !IsGlyphActive(wl, 85088u))
            {
                std::lock_guard<std::mutex> lock(sGlyphMutex);
                sActiveWarlock85088Guids.erase(guidLow);
                auto stIt = sGlyphStates.find(guidLow);
                if (stIt != sGlyphStates.end())
                {
                    stIt->second.warlock85088TicksLeft = 0;
                    stIt->second.warlock85088PetGuid.Clear();
                }
                // Clear stale pet proc aura if present
                if (pet)
                    pet->RemoveAurasDueToSpell(85088u);
                continue;
            }
            // Wave-2 no-feel 3x scale: 85088 pet HP drain 3%/s -> 5%/s!
            ApplyUnabsorbableHpCost(pet, std::max<uint32>(1u, pet->GetMaxHealth() * 5u / 100u));
        }
    }

    void ClearPlayerGlyphState(uint32 guidLow)
    {
        if (Player* p = ObjectAccessor::FindPlayerByLowGUID(guidLow))
            ClearAllPlayerGlyphMods(p);

        std::lock_guard<std::mutex> lock(sGlyphMutex);
        uint64 const prefix = uint64(guidLow) << 32;
        for (auto it = sGlyphIcdMs.begin(); it != sGlyphIcdMs.end();)
        {
            if ((it->first & 0xFFFFFFFF00000000ULL) == prefix)
                it = sGlyphIcdMs.erase(it);
            else
                ++it;
        }
        for (auto it = sGlyphSpellMods.begin(); it != sGlyphSpellMods.end();)
        {
            if ((it->first & 0xFFFFFFFF00000000ULL) == prefix)
                it = sGlyphSpellMods.erase(it);
            else
                ++it;
        }
        sGroundZones.erase(std::remove_if(sGroundZones.begin(), sGroundZones.end(),
            [guidLow](GlyphGroundZone const& z) { return z.casterGuidLow == guidLow; }), sGroundZones.end());
        sReflectWindow.erase(guidLow);
        sShadowstepKills.erase(guidLow);
        sActiveWarlock85083Guids.erase(guidLow);
        sActiveWarlock85088Guids.erase(guidLow);
        sGlyphStates.erase(guidLow);
    }

    class Page4GlyphPlayerScript : public PlayerScript
    {
    public:
        Page4GlyphPlayerScript() : PlayerScript("Page4GlyphPlayerScript", {
            PLAYERHOOK_ON_LOGIN,
            PLAYERHOOK_ON_LOGOUT,
            PLAYERHOOK_ON_EQUIP,
            PLAYERHOOK_ON_UNEQUIP_ITEM,
            PLAYERHOOK_ON_CREATURE_KILL,
            PLAYERHOOK_ON_SPELL_CAST
        }) { }

        void OnPlayerLogin(Player* player) override
        {
            SyncPlayerGlyphPassiveMods(player);
        }

        void OnPlayerLogout(Player* player) override
        {
            if (player)
            {
                ClearAllPlayerGlyphMods(player);
                ClearPlayerGlyphState(player->GetGUID().GetCounter());
            }
        }

        void OnPlayerEquip(Player* player, Item* /*item*/, uint8 /*bag*/, uint8 /*slot*/, bool /*update*/) override
        {
            SyncPlayerGlyphPassiveMods(player);
        }

        void OnPlayerUnequip(Player* player, Item* /*item*/) override
        {
            SyncPlayerGlyphPassiveMods(player);
        }

        void OnPlayerCreatureKill(Player* killer, Creature* /*killed*/) override
        {
            // 85040 连环影步雕文: kill resets Shadowstep (max 2 per 60s)
            if (!killer || !IsGlyphActive(killer, 85040u))
                return;
            bool shouldReset = false;
            {
                std::lock_guard<std::mutex> lock(sGlyphMutex);
                uint32 const guid = killer->GetGUID().GetCounter();
                uint32 const now = getMSTime();
                auto& st = sShadowstepKills[guid];
                if (st.first == 0 || getMSTimeDiff(st.first, now) >= 60000u)
                {
                    st.first = now;
                    st.second = 0;
                }
                if (st.second < 2u)
                {
                    st.second++;
                    shouldReset = true;
                }
            }
            if (shouldReset)
                killer->GetSpellHistory()->ResetCooldown(36554u, true);
        }

        void OnPlayerSpellCast(Player* player, Spell* spell, bool /*skipCheck*/) override
        {
            // READ-ONLY pre-TakePower / pre-TakeReagents snapshots ONLY:
            //   - 85098 Ferocious Bite: combo points & pre-cast energy before core consumes them
            //   - 85090 Soul Fire: pre-TakeReagents Soul Shard count (prevents shard duping on free-reagent casts!)
            if (!player || !spell || !spell->GetSpellInfo() || spell->IsTriggered())
                return;
            uint32 const baseSid = GetBaseSpellId(spell->GetSpellInfo());
            if (baseSid == 22568u && IsGlyphActive(player, 85098u))
            {
                std::lock_guard<std::mutex> lock(sGlyphMutex);
                auto& st = sGlyphStates[player->GetGUID().GetCounter()];
                st.druid85098PreComboPts = player->GetComboPoints();
                st.druid85098PreEnergy = player->GetPower(POWER_ENERGY);
                st.druid85098SnapMs = getMSTime();
            }
            else if (baseSid == 6353u && IsGlyphActive(player, 85090u))
            {
                std::lock_guard<std::mutex> lock(sGlyphMutex);
                auto& st = sGlyphStates[player->GetGUID().GetCounter()];
                st.warlock85090Spell = spell;
                st.warlock85090PreShards = player->GetItemCount(6265u);
            }
        }
    };

    class Page4GlyphUnitScript : public UnitScript
    {
    public:
        Page4GlyphUnitScript() : UnitScript("Page4GlyphUnitScript", true, {
            UNITHOOK_ON_DAMAGE,
            UNITHOOK_MODIFY_SPELL_DAMAGE_TAKEN,
            UNITHOOK_MODIFY_MELEE_DAMAGE,
            UNITHOOK_MODIFY_PERIODIC_DAMAGE_AURAS_TICK,
            UNITHOOK_MODIFY_HEAL_RECEIVED,
            UNITHOOK_ON_AURA_APPLY,
            UNITHOOK_ON_AURA_REMOVE
        }) { }

        void OnAuraApply(Unit* unit, Aura* aura) override
        {
            if (!unit || !aura || !unit->FindMap())
                return;
            SpellInfo const* sinfo = aura->GetSpellInfo();
            if (!sinfo)
                return;
            uint32 const sid = sinfo->Id;
            uint32 const baseSid = GetBaseSpellId(sinfo);

            // Sync passive glyph SpellMods, armor penalties & 85054 stance speed penalty when glyph/stance auras mount
            if (Player* p = unit->ToPlayer())
            {
                if (sid == 85004u || sid == 85014u || sid == 85054u || sid == 85090u
                    || sid == Page4Talents::Page4SpellIds::WARRIOR_GLADIATOR_STANCE
                    || sid == Page4Talents::Page4SpellIds::PALADIN_PASSIVE_AURA_IDS[0]
                    || sid == Page4Talents::Page4SpellIds::DK_PASSIVE_AURA_IDS[0]
                    || sid == 82001u)
                {
                    SyncPlayerGlyphPassiveMods(p);
                }

                // 85056 碎盾反震雕文: cap Blood Shield (82324 / 82322) duration to 5s
                if ((sid == 82324u || sid == 82322u) && IsGlyphActive(p, 85056u))
                {
                    if (aura->GetDuration() > 5000)
                        aura->SetDuration(5000);
                }
            }

            if (sInGlyphDerivedEffect)
                return;

            // 85008 狂风突进雕文: Intercept stun (20253) replaced on application by 1.5s pure single-target root (23694)
            if (sid == 20253u && !IsBossUnit(unit))
            {
                if (Player* warrior = ObjectAccessor::GetPlayer(*unit, aura->GetCasterGUID()))
                {
                    if (IsGlyphActive(warrior, 85008u))
                    {
                        aura->SetDuration(1);
                        ScopedDerivedEffectGuard guard;
                        warrior->CastSpell(unit, 23694u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                        if (Aura* root = unit->GetAura(23694u, warrior->GetGUID()))
                            root->SetDuration(1500);
                    }
                }
            }
            // 85030 集束爆射雕文: Explosive Shot (53301 base) immediately settles 85% (70% PvP) total burst via 85347
            // and suppresses all subsequent 53352 periodic ticks!
            else if (baseSid == 53301u && unit->IsAlive())
            {
                if (Player* hunter = ObjectAccessor::GetPlayer(*unit, aura->GetCasterGUID()))
                {
                    if (IsGlyphActive(hunter, 85030u) && !hunter->IsFriendlyTo(unit))
                    {
                        uint32 totalBase = 0;
                        if (AuraEffect* dotEff = aura->GetEffect(EFFECT_0))
                        {
                            int32 const perTick = std::max(0, dotEff->GetAmount());
                            int32 const totalTicks = std::max(1, dotEff->GetTotalTicks());
                            totalBase = static_cast<uint32>(perTick * totalTicks);
                            dotEff->SetPeriodicTimer(999999);
                        }
                        aura->SetDuration(1);
                        if (totalBase > 0)
                        {
                            uint32 const burst = IsPvpTarget(hunter, unit) ? (totalBase * 70u / 100u) : (totalBase * 85u / 100u);
                            DealGlyphSubDamage(hunter, unit, 85347u, burst);
                        }
                    }
                }
            }
            // 85046 爆盾救赎雕文: PW:Shield (17 base) -20% absorb & Weakened Soul (6788) +2s
            else if (baseSid == 17u)
            {
                if (Player* priest = ObjectAccessor::GetPlayer(*unit, aura->GetCasterGUID()))
                {
                    if (IsGlyphActive(priest, 85046u))
                    {
                        if (AuraEffect* absEff = aura->GetEffect(EFFECT_0))
                        {
                            int32 const cur = absEff->GetAmount();
                            if (cur > 0)
                                absEff->ChangeAmount(cur * 80 / 100);
                        }
                    }
                }
            }
            else if (sid == 6788u) // Weakened Soul
            {
                if (Player* priest = ObjectAccessor::GetPlayer(*unit, aura->GetCasterGUID()))
                {
                    if (IsGlyphActive(priest, 85046u))
                        aura->SetDuration(aura->GetDuration() + 2000);
                }
            }
            // 85070 急救激流雕文: Riptide HoT (61295 base) landing on ally <40% HP immediately settles full HoT & removes HoT
            else if (baseSid == 61295u && unit->IsAlive() && unit->GetHealthPct() < 40.0f)
            {
                if (Player* shaman = ObjectAccessor::GetPlayer(*unit, aura->GetCasterGUID()))
                {
                    if (shaman->IsFriendlyTo(unit) && IsGlyphActive(shaman, 85070u)
                        && ConsumePlayerGlyphIcd(shaman, 85070u, 1000u))
                    {
                        uint32 settleHeal = 0;
                        if (AuraEffect const* hotEff = aura->GetEffect(EFFECT_1))
                        {
                            int32 const perTick = std::max(0, hotEff->GetAmount());
                            int32 const totalTicks = std::max(1, hotEff->GetTotalTicks());
                            settleHeal = static_cast<uint32>(perTick * totalTicks);
                        }
                        if (settleHeal == 0)
                            settleHeal = uint32(std::max(0, shaman->SpellBaseHealingBonusDone(SPELL_SCHOOL_MASK_NATURE)) * 0.85f + 1600u);
                        aura->SetDuration(1);
                        DealGlyphSubHeal(shaman, unit, settleHeal);
                    }
                }
            }
            // 85077 焦土龙息雕文: strip Dragon's Breath (31661 base) disorient on hit
            else if (baseSid == 31661u)
            {
                if (Player* mage = ObjectAccessor::GetPlayer(*unit, aura->GetCasterGUID()))
                {
                    if (IsGlyphActive(mage, 85077u))
                        aura->SetDuration(1);
                }
            }
        }

        void OnAuraRemove(Unit* unit, AuraApplication* aurApp, AuraRemoveMode mode) override
        {
            if (sInGlyphDerivedEffect || !unit || !aurApp || !unit->FindMap())
                return;
            Aura* aura = aurApp->GetBase();
            if (!aura)
                return;
            SpellInfo const* sinfo = aura->GetSpellInfo();
            if (!sinfo)
                return;
            uint32 const sid = sinfo->Id;
            uint32 const baseSid = GetBaseSpellId(sinfo);

            if (Player* p = unit->ToPlayer())
            {
                if (sid == 85004u || sid == 85014u || sid == 85054u || sid == 85090u
                    || sid == Page4Talents::Page4SpellIds::WARRIOR_GLADIATOR_STANCE
                    || sid == Page4Talents::Page4SpellIds::PALADIN_PASSIVE_AURA_IDS[0]
                    || sid == Page4Talents::Page4SpellIds::DK_PASSIVE_AURA_IDS[0]
                    || sid == 82001u)
                {
                    SyncPlayerGlyphPassiveMods(p);
                }

                // 85038 狂刃杀戮雕文: Killing Spree (51690) ends -> exact native -25% energy regen for 4s
                // via SPELL_AURA_MOD_POWER_REGEN_PERCENT (70385, misc=POWER_ENERGY, undispellable, DO_NOT_LOG)
                if (sid == 51690u && p->IsAlive() && IsGlyphActive(p, 85038u))
                {
                    ScopedDerivedEffectGuard guard;
                    CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                    args.AddSpellBP0(-25);
                    p->CastSpell(p, 70385u, args);
                    if (Aura* regenCut = p->GetAura(70385u, p->GetGUID()))
                    {
                        regenCut->SetMaxDuration(4000);
                        regenCut->SetDuration(4000);
                    }
                }
            }

            AuraEffect const* eff0 = aura->GetEffect(EFFECT_0);
            bool const brokeByDamage = (mode == AURA_REMOVE_BY_ENEMY_SPELL)
                || (mode == AURA_REMOVE_BY_DEFAULT && eff0 && eff0->GetAmount() <= 0);

            // 85046 爆盾救赎雕文: PW:Shield (17 base) break -> heal 3 allies in 8 yd (25% hop decay, 1.5s ICD, no-proc)
            if (baseSid == 17u && brokeByDamage)
            {
                if (Player* priest = ObjectAccessor::GetPlayer(*unit, aura->GetCasterGUID()))
                {
                    if (IsGlyphActive(priest, 85046u) && ConsumePlayerGlyphIcd(priest, 85046u, 1500u))
                    {
                        std::list<Unit*> allies;
                        FindNearbyAllies(priest, unit, 8.0f, 3u, nullptr, allies);
                        uint32 const baseHeal = uint32(std::max(0, priest->SpellBaseHealingBonusDone(SPELL_SCHOOL_MASK_HOLY)) * 0.45f + 450u);
                        uint32 hop = 0;
                        for (Unit* ally : allies)
                        {
                            uint32 const mult = (hop == 0) ? 100u : (hop == 1 ? 75u : 56u);
                            DealGlyphSubHeal(priest, ally, baseHeal * mult / 100u);
                            ++hop;
                        }
                    }
                }
            }

            // 85056 碎盾反震雕文: Blood Shield (82324) break -> 8yd high-threat blood wave (TOTAL <=3% MaxHP/s split across targets, 1.5s ICD)
            if (sid == 82324u && brokeByDamage)
            {
                if (Player* dk = unit->ToPlayer())
                {
                    if (dk->IsInWorld() && dk->IsAlive() && IsGlyphActive(dk, 85056u) && ConsumePlayerGlyphIcd(dk, 85056u, 1500u))
                    {
                        std::list<Unit*> enemies;
                        FindNearbyEnemies(dk, dk, 8.0f, 6u, nullptr, enemies);
                        if (!enemies.empty())
                        {
                            uint32 const rawTotal = uint32((std::max(0.0f, dk->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.35f + 350.0f)
                                * static_cast<float>(enemies.size()));
                            uint32 const totalCapped = CapReflectDamage(dk, rawTotal);
                            uint32 const perTarget = totalCapped / static_cast<uint32>(enemies.size());
                            if (perTarget > 0)
                            {
                                for (Unit* e : enemies)
                                {
                                    DealGlyphSubDamage(dk, e, 85406u, perTarget);
                                    if (!e->IsPlayer())
                                        e->AddThreat(dk, static_cast<float>(perTarget) * 2.5f, SPELL_SCHOOL_MASK_SHADOW, nullptr);
                                }
                            }
                        }
                    }
                }
            }
        }

        void OnDamage(Unit* attacker, Unit* victim, uint32& damage) override
        {
            if (sInGlyphDerivedEffect || !victim || damage == 0)
                return;

            // 85034 替身残影雕文 (Rogue Phantom Mirage 83624): mitigate 50% (35% PvP) of a >25% MaxHP hit, then consume 83624
            if (Player* vicPlayer = victim->ToPlayer())
            {
                if (vicPlayer->getClass() == CLASS_ROGUE
                    && vicPlayer->HasAura(Page4Talents::Page4SpellIds::ROGUE_PHANTOM_MIRAGE)
                    && IsGlyphActive(vicPlayer, 85034u))
                {
                    uint32 const heavyThresh = vicPlayer->GetMaxHealth() / 4u;
                    if (heavyThresh > 0 && damage >= heavyThresh)
                    {
                        bool const pvp = IsPvpTarget(attacker, vicPlayer);
                        damage = pvp ? (damage * 65u / 100u) : (damage * 50u / 100u);
                        vicPlayer->RemoveAurasDueToSpell(Page4Talents::Page4SpellIds::ROGUE_PHANTOM_MIRAGE);
                    }
                }
            }

            // 85086 敏锐魔种雕文 (Warlock Seed of Corruption 27243 base): early detonation at 60% threshold into tight 8 yd AoE (no-proc)
            if (attacker && attacker->IsPlayer() && victim->IsAlive())
            {
                Player* wl = attacker->ToPlayer();
                if (wl->getClass() == CLASS_WARLOCK && IsGlyphActive(wl, 85086u))
                {
                    Aura* seedToDetonate = nullptr;
                    for (auto const& pair : victim->GetAppliedAuras())
                    {
                        Aura* a = pair.second ? pair.second->GetBase() : nullptr;
                        if (a && a->GetCasterGUID() == wl->GetGUID() && GetBaseSpellId(a->GetSpellInfo()) == 27243u)
                        {
                            if (AuraEffect* seedEff = a->GetEffect(EFFECT_1))
                            {
                                int32 const origThresh = seedEff->GetAmount();
                                if (origThresh > 0 && static_cast<int32>(damage) >= (origThresh * 60 / 100))
                                    seedToDetonate = a;
                            }
                            break;
                        }
                    }
                    if (seedToDetonate)
                    {
                        // Remove with CANCEL so vanilla detonation doesn't double-fire; deal glyph 8yd AoE after exiting loop
                        victim->RemoveAura(seedToDetonate, AURA_REMOVE_BY_CANCEL);
                        uint32 const boom = uint32(std::max(0, wl->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_SHADOW)) * 0.50f + 900u);
                        std::list<Unit*> enemies;
                        FindNearbyEnemies(wl, victim, 8.0f, 6u, nullptr, enemies);
                        for (Unit* e : enemies)
                            DealGlyphSubDamage(wl, e, 85464u, IsPvpTarget(wl, e) ? (boom * 75u / 100u) : boom);
                    }
                }
            }
        }

        void ModifyPeriodicDamageAurasTick(Unit* target, Unit* attacker, uint32& damage, SpellInfo const* spellInfo) override
        {
            if (sInGlyphDerivedEffect || !target || !attacker || damage == 0 || !spellInfo)
                return;
            if (IsGlyphSubSpell(spellInfo->Id))
                return;
            Player* caster = attacker->ToPlayer();
            if (!caster)
                return;
            uint32 const baseSid = GetBaseSpellId(spellInfo);

            // 85036 催命割裂雕文 (Rupture 1943 base): +30% tick damage + 35% chance to refund 5 energy
            if (baseSid == 1943u && IsGlyphActive(caster, 85036u))
            {
                damage = damage * 130u / 100u;
                if (roll_chance_f(35.0f))
                    caster->ModifyPower(POWER_ENERGY, 5);
            }
            // 85042 焚罪火海雕文 (Holy Fire 14914 base): tick damage doubled (duration halved in OnCalcMaxDuration)
            else if (baseSid == 14914u && IsGlyphActive(caster, 85042u))
            {
                damage = damage * 2u;
            }
            // 85078 瞬燃炸弹雕文 (Living Bomb 44457 base): periodic DoT ticks reduced by 40%
            else if (baseSid == 44457u && IsGlyphActive(caster, 85078u))
            {
                damage = damage * 60u / 100u;
            }
        }

        void ModifySpellDamageTaken(Unit* target, Unit* attacker, int32& damage, SpellInfo const* spellInfo) override
        {
            if (sInGlyphDerivedEffect || !target || !attacker || damage <= 0 || !spellInfo)
                return;
            if (IsGlyphSubSpell(spellInfo->Id))
                return;

            uint32 const now = getMSTime();

            // Victim-side AoE vulnerability penalties (85022 Hunter +15% AoE, 85038 Rogue +20% AoE during Killing Spree)
            if (Player* vicPlayer = target->ToPlayer())
            {
                if (spellInfo->IsAffectingArea())
                {
                    GlyphPlayerState const snap = CopyGlyphState(vicPlayer->GetGUID().GetCounter());
                    if (snap.hunter85022AoeVuln.IsActive(now) && IsGlyphActive(vicPlayer, 85022u))
                        damage = damage * 115 / 100;
                    if (vicPlayer->HasAura(51690u) && IsGlyphActive(vicPlayer, 85038u))
                        damage = damage * 120 / 100;
                }
            }

            Player* caster = attacker->ToPlayer();
            if (!caster)
                return;

            uint32 const sid = spellInfo->Id;
            uint32 const baseSid = GetBaseSpellId(spellInfo);
            uint32 const guidLow = caster->GetGUID().GetCounter();

            // 85028 孤狼狩猎雕文: +15% no pet (7.5% PvP) / -18% with pet
            if (IsGlyphActive(caster, 85028u))
            {
                if (!caster->GetPet())
                    damage = IsPvpTarget(caster, target) ? (damage * 1075 / 1000) : (damage * 115 / 100);
                else
                    damage = damage * 82 / 100;
            }

            // 85087 恶魔合体雕文: +12% without pet (6% PvP)
            if (IsGlyphActive(caster, 85087u) && !caster->GetPet())
                damage = IsPvpTarget(caster, target) ? (damage * 106 / 100) : (damage * 112 / 100);

            // 85089 极限红温雕文: +15% spell dmg at 4~5 Overheat stacks (82002)
            if (caster->getClass() == CLASS_WARLOCK && IsGlyphActive(caster, 85089u))
            {
                if (Aura const* oh = caster->GetAura(82002u))
                    if (oh->GetStackAmount() >= 4)
                        damage = damage * 115 / 100;
            }

            // 85001 重盾破城雕文 (Wave-2 Rework): Shield Charge +25% direct dmg + 10s +8% physical dmg window (Boss-usable!)
            if (caster->getClass() == CLASS_WARRIOR && IsGlyphActive(caster, 85001u))
            {
                if (sid == 83322u)
                    damage = damage * 125 / 100;
                else if ((spellInfo->GetSchoolMask() & SPELL_SCHOOL_MASK_NORMAL) != 0)
                {
                    GlyphPlayerState const snap = CopyGlyphState(guidLow);
                    if (snap.warrior85001ArmorRend.IsActive(now))
                        damage = damage * 108 / 100;
                }
            }

            // 85064 岩灵合璧雕文 (Wave-2 3x scale): -20% Shaman spell dmg while Spirit Earth Elem active (for 35% redirect + +40% elem HP!)
            if (caster->getClass() == CLASS_SHAMAN && IsGlyphActive(caster, 85064u)
                && sPage4EffectState->FindActiveSpiritEarthElem(caster))
            {
                damage = damage * 80 / 100;
            }

            // 85002 裂甲碎盾雕文: Shieldbreaker Slam -20% direct hit
            if (sid == 83323u && IsGlyphActive(caster, 85002u))
                damage = damage * 80 / 100;

            // 85006 横扫旋刃雕文: Cleave main target -25%
            if (baseSid == 845u && IsGlyphActive(caster, 85006u))
                damage = damage * 75 / 100;

            // 85012 折射裁决雕文 (Wave-2 fake dual-edge fix): main hit -28% (was -18%), refract 55% (40% PvP)
            if (sid == 83421u && IsGlyphActive(caster, 85012u))
            {
                uint32 const base = static_cast<uint32>(damage);
                damage = damage * 72 / 100;
                std::list<Unit*> enemies;
                FindNearbyEnemies(caster, target, 10.0f, 1u, target, enemies);
                if (!enemies.empty())
                {
                    Unit* sub = enemies.front();
                    DealGlyphProportionalSubDamage(caster, sub, target->GetGUID(), 85322u, IsPvpTarget(caster, sub) ? (base * 40u / 100u) : (base * 55u / 100u));
                }
            }

            // 85013 贯日圣枪雕文: Dawnbreaker Lance >=35% HP -20% (<35% HP TRUE guaranteed crit handled in spell_page4_paladin_dawnbreaker_lance)
            if (sid == 83422u && IsGlyphActive(caster, 85013u))
            {
                if (target->GetHealthPct() >= 35.0f)
                    damage = damage * 80 / 100;
            }

            // 85018 回旋飞盾雕文: Avenger's Shield -18% single target, strip silence/daze, bounce to 2 extra enemies via 85326
            if (baseSid == 31935u && IsGlyphActive(caster, 85018u))
            {
                uint32 const base = static_cast<uint32>(damage);
                damage = damage * 82 / 100;
                target->RemoveAurasDueToSpell(sid, caster->GetGUID());
                std::list<Unit*> enemies;
                FindNearbyEnemies(caster, target, 10.0f, 2u, target, enemies);
                for (Unit* e : enemies)
                    DealGlyphProportionalSubDamage(caster, e, target->GetGUID(), 85326u, base * 75u / 100u);
            }

            // 85019 狂热灌豆雕文 (Wave-2 pure-trap fix): Judgement direct damage cut halved (-35% -> -15%)
            if ((sid == 20271u || sid == 53407u || sid == 53408u || sid == 54158u || sid == 31804u || sid == 53733u)
                && IsGlyphActive(caster, 85019u))
            {
                damage = damage * 85 / 100;
            }

            // 85027 分叉齐射雕文: Steady/Arcane Shot -35% main + 40% twin (no Lone Wolf on sub)
            if ((baseSid == 56641u || baseSid == 3044u) && IsGlyphActive(caster, 85027u) && ConsumePlayerGlyphIcd(caster, 85027u, 1000u))
            {
                uint32 const base = static_cast<uint32>(damage);
                damage = damage * 65 / 100;
                std::list<Unit*> enemies;
                FindNearbyEnemies(caster, target, 10.0f, 1u, target, enemies);
                Unit* subTarget = enemies.empty() ? target : enemies.front();
                DealGlyphProportionalSubDamage(caster, subTarget, target->GetGUID(), 85345u, base * 40u / 100u);
            }

            // Note: 85030 (集束爆射雕文) settles Explosive Shot (53301) on OnAuraApply and suppresses 53352 ticks.

            // 85041 贯体圣枪雕文 (Wave-2 fake dual-edge fix): main hit -26% (was -15%) + 60% (40% PvP) refract
            if (sid == 83722u && IsGlyphActive(caster, 85041u))
            {
                uint32 const base = static_cast<uint32>(damage);
                damage = damage * 74 / 100;
                std::list<Unit*> enemies;
                FindNearbyEnemies(caster, target, 10.0f, 1u, target, enemies);
                if (!enemies.empty())
                {
                    Unit* sub = enemies.front();
                    DealGlyphProportionalSubDamage(caster, sub, target->GetGUID(), 85381u, IsPvpTarget(caster, sub) ? (base * 40u / 100u) : (base * 60u / 100u));
                }
            }

            // 85043 耀斑圣罚雕文 (Wave-2 pure-trap fix): Chastise Nova penalty cut (-20% -> -10%)
            if (sid == 83723u && IsGlyphActive(caster, 85043u))
                damage = damage * 90 / 100;

            // 85051 排射骨矛雕文 (Wave-2 pure-trap fix): -18% main + 55% cleave (30% ST / 40% PvP), zero RP penalty!
            if (sid == 83021u && IsGlyphActive(caster, 85051u) && ConsumePlayerGlyphIcd(caster, 85051u, 1000u))
            {
                uint32 const base = static_cast<uint32>(damage);
                damage = damage * 82 / 100;
                std::list<Unit*> enemies;
                FindNearbyEnemies(caster, target, 10.0f, 1u, target, enemies);
                bool const hasAdd = !enemies.empty();
                Unit* subTarget = hasAdd ? enemies.front() : target;
                uint32 const subPct = IsPvpTarget(caster, subTarget) ? 35u : (hasAdd ? 55u : 30u);
                DealGlyphProportionalSubDamage(caster, subTarget, target->GetGUID(), 85401u, base * subPct / 100u);
            }

            // 85055 血沸虹吸雕文 (Wave-2 no-feel 3x scale): Blood Boil -35% direct dmg; diseased heals 7% (3.5% PvP) + 6% Blood Shield!
            if (baseSid == 48721u && IsGlyphActive(caster, 85055u))
            {
                damage = damage * 65 / 100;
                bool const diseased = target->HasAura(55095u, caster->GetGUID()) || target->HasAura(55078u, caster->GetGUID());
                if (diseased)
                {
                    if (ConsumePlayerGlyphIcd(caster, 85055u, 1000u))
                    {
                        uint32 const pct = IsPvpTarget(caster, target) ? 35u : 70u;
                        DealGlyphSubHeal(caster, caster, caster->GetMaxHealth() * pct / 1000u);
                        if (Aura* bs = caster->GetAura(82324u))
                        {
                            if (AuraEffect* absEff = bs->GetEffect(EFFECT_0))
                                absEff->ChangeAmount(absEff->GetAmount() + static_cast<int32>(caster->GetMaxHealth() * 6u / 100u));
                        }
                    }
                }
                else if (!target->IsPlayer())
                {
                    target->AddThreat(caster, -static_cast<float>(damage) * 0.50f, spellInfo->GetSchoolMask(), spellInfo);
                }
            }

            // 85058 碎冰湮没雕文: Obliterate guaranteed crit-equivalent bonus (+40% PvE / +25% PvP 0.85) inside Winter window (82342)
            if (baseSid == 49020u && IsGlyphActive(caster, 85058u) && caster->HasAura(82342u))
                damage = IsPvpTarget(caster, target) ? (damage * 125 / 100) : (damage * 140 / 100);

            // 85065 游走雷霆雕文: Lightning Bolt -12%
            if (baseSid == 403u && IsGlyphActive(caster, 85065u))
                damage = damage * 88 / 100;

            // 85066 连环过载雕文 (Wave-2 pure-trap fix): Chain Lightning guaranteed 65% (45% PvP) overload arc (1.5s ICD; no double tank-cap/DR!)
            if (baseSid == 421u && IsGlyphActive(caster, 85066u) && ConsumePlayerGlyphIcd(caster, 85066u, 1500u))
            {
                uint32 const arc = IsPvpTarget(caster, target)
                    ? (static_cast<uint32>(damage) * 45u / 100u)
                    : (static_cast<uint32>(damage) * 65u / 100u);
                DealGlyphProportionalSubDamage(caster, target, target->GetGUID(), 85423u, arc);
            }

            // 85067 图腾聚爆雕文: Fire Nova +55% (+44% PvP 0.8 coeff) on BOTH 1535 base and 8349 triggered damage!
            if ((baseSid == 1535u || baseSid == 8349u) && IsGlyphActive(caster, 85067u))
            {
                bool const hasLiveFireTotem = !caster->m_SummonSlot[SUMMON_SLOT_TOTEM_FIRE].IsEmpty();
                GlyphPlayerState const snap = CopyGlyphState(guidLow);
                if (hasLiveFireTotem || snap.shaman85067FireNova.IsActive(now))
                    damage = IsPvpTarget(caster, target) ? (damage * 144 / 100) : (damage * 155 / 100);
            }

            // 85068 三层急漩雕文 (Wave-2 pure-trap fix): 3~4 stack Maelstrom Lightning Bolt penalty halved (-28% -> -12%, -18% PvP)
            if (baseSid == 403u && IsGlyphActive(caster, 85068u))
            {
                if (Aura const* mw = caster->GetAura(53817u))
                {
                    if (mw->GetStackAmount() >= 3 && mw->GetStackAmount() < 5)
                        damage = IsPvpTarget(caster, target) ? (damage * 82 / 100) : (damage * 88 / 100);
                }
            }

            // 85077 焦土龙息雕文: Dragon's Breath +45% damage
            if (baseSid == 31661u && IsGlyphActive(caster, 85077u))
                damage = damage * 145 / 100;

            // 85079 重型冰矛雕文: Ice Lance <5 Icicles -30% dmg; at 5 Icicles cleave 1 nearby enemy via 85446 (per-sub-target PvP cap, 1s ICD)
            if (baseSid == 30455u && IsGlyphActive(caster, 85079u))
            {
                Aura const* ic = caster->GetAura(82482u);
                uint8 const stacks = ic ? ic->GetStackAmount() : 0u;
                if (stacks < 5u)
                {
                    damage = damage * 70 / 100;
                }
                else if (ConsumePlayerGlyphIcd(caster, 85079u, 1000u))
                {
                    std::list<Unit*> enemies;
                    FindNearbyEnemies(caster, target, 8.0f, 1u, target, enemies);
                    if (!enemies.empty())
                    {
                        Unit* sub = enemies.front();
                        uint32 const cleave = IsPvpTarget(caster, sub)
                            ? std::min<uint32>(static_cast<uint32>(damage) * 60u / 100u, 3500u)
                            : (static_cast<uint32>(damage) * 80u / 100u);
                        DealGlyphProportionalSubDamage(caster, sub, target->GetGUID(), 85446u, cleave);
                    }
                }
            }

            // 85080 双弹霜火雕文: Frostfire Bolt 40% split bolt
            if (baseSid == 44614u && IsGlyphActive(caster, 85080u) && ConsumePlayerGlyphIcd(caster, 85080u, 1000u))
            {
                uint32 const subDmg = static_cast<uint32>(damage) * 40u / 100u;
                std::list<Unit*> enemies;
                FindNearbyEnemies(caster, target, 10.0f, 1u, target, enemies);
                if (!enemies.empty())
                    DealGlyphProportionalSubDamage(caster, enemies.front(), target->GetGUID(), 85447u, subDmg);
            }

            // 85082 嗜血魔爪雕文: Demonic Slash -22% dmg, heals 1.5% HP
            if (sid == 83823u && IsGlyphActive(caster, 85082u) && ConsumePlayerGlyphIcd(caster, 85082u, 1000u))
            {
                damage = damage * 78 / 100;
                DealGlyphSubHeal(caster, caster, caster->GetMaxHealth() * 15u / 1000u);
            }

            // 85090 瞬燃魂火雕文: Soul Fire -25% damage
            if (baseSid == 6353u && IsGlyphActive(caster, 85090u))
                damage = damage * 75 / 100;

            // 85096 极速蚀变雕文: accelerated Eclipse (Starfire 2912 / Wrath 5176) +8% burst while Eclipse active (duration -4s in OnCalcMaxDuration)
            if ((baseSid == 2912u || baseSid == 5176u) && IsGlyphActive(caster, 85096u)
                && (caster->HasAura(82542u) || caster->HasAura(82544u)))
            {
                damage = damage * 108 / 100;
            }

            // 85098 控能撕咬雕文: Ferocious Bite -15% base, extra -15% if target lacks caster's Rip (1079 base)
            if (baseSid == 22568u && IsGlyphActive(caster, 85098u))
            {
                bool hasRip = false;
                for (auto const& pair : target->GetAppliedAuras())
                {
                    Aura* a = pair.second ? pair.second->GetBase() : nullptr;
                    if (a && a->GetCasterGUID() == caster->GetGUID() && GetBaseSpellId(a->GetSpellInfo()) == 1079u)
                    {
                        hasRip = true;
                        break;
                    }
                }
                damage = hasRip ? (damage * 85 / 100) : (damage * 70 / 100);
            }
        }

        // Runs strictly AFTER hit/miss/dodge/parry confirmation inside Unit::DealDamage (Unit.cpp:1052)!
        // Note: Victim melee hit procs (85004/85010/85054/85062) and attacker melee auto-attack procs
        //       (85024/85088) run strictly via engine spell_proc AuraScripts (immune to split-damage transfers!).
        uint32 DealDamage(Unit* attacker, Unit* target, uint32 damage, DamageEffectType damagetype) override
        {
            if (sInGlyphDerivedEffect || !target || !attacker || damage == 0)
                return damage;

            // 85064 岩灵合璧雕文 (Wave-2 3x scale): redirect 35% (18% PvP) of confirmed direct hits to LIVE Spirit Earth Elemental
            if (Player* victim = target->ToPlayer())
            {
                if ((damagetype == DIRECT_DAMAGE || damagetype == SPELL_DIRECT_DAMAGE) && IsGlyphActive(victim, 85064u))
                {
                    if (Creature* elem = sPage4EffectState->FindActiveSpiritEarthElem(victim))
                    {
                        uint32 const redirect = IsPvpTarget(victim, attacker) ? (damage * 18u / 100u) : (damage * 35u / 100u);
                        uint32 const actual = std::min(redirect, elem->GetHealth() > 1 ? (elem->GetHealth() - 1) : 0u);
                        if (actual > 0)
                        {
                            damage -= actual;
                            ScopedDerivedEffectGuard guard;
                            elem->ModifyHealth(-static_cast<int32>(actual));
                        }
                    }
                }
            }

            return damage;
        }

        // Pure pre-roll melee damage multipliers ONLY (zero resource/proc/reflect side effects before hit confirmation!)
        void ModifyMeleeDamage(Unit* target, Unit* attacker, uint32& damage) override
        {
            if (sInGlyphDerivedEffect || !target || !attacker || damage == 0)
                return;

            // 85088 暴走魔仆雕文 (Wave-2 3x scale): bound pet melee damage +45% (was +20%)
            if (attacker->IsPet())
            {
                if (Player* owner = attacker->GetOwner() ? attacker->GetOwner()->ToPlayer() : nullptr)
                {
                    if (owner->IsInWorld() && owner->FindMap() == attacker->FindMap())
                    {
                        GlyphPlayerState const snap = CopyGlyphState(owner->GetGUID().GetCounter());
                        if (snap.warlock85088TicksLeft > 0
                            && snap.warlock85088PetGuid == attacker->GetGUID()
                            && IsGlyphActive(owner, 85088u))
                        {
                            damage = damage * 145u / 100u;
                        }
                    }
                }
                return;
            }

            if (Player* plr = attacker->ToPlayer())
            {
                // 85001 重盾破城雕文 (Wave-2): +8% physical melee dmg during 10s armor-rend window
                if (plr->getClass() == CLASS_WARRIOR && IsGlyphActive(plr, 85001u))
                {
                    GlyphPlayerState const snap = CopyGlyphState(plr->GetGUID().GetCounter());
                    if (snap.warrior85001ArmorRend.IsActive(getMSTime()))
                        damage = damage * 108u / 100u;
                }
                // 85064 岩灵合璧雕文 (Wave-2 3x scale): -20% melee dmg while Spirit Earth Elem is live
                if (plr->getClass() == CLASS_SHAMAN && IsGlyphActive(plr, 85064u)
                    && sPage4EffectState->FindActiveSpiritEarthElem(plr))
                {
                    damage = damage * 80u / 100u;
                }
                // 85028 孤狼狩猎雕文
                if (IsGlyphActive(plr, 85028u))
                {
                    if (!plr->GetPet())
                        damage = IsPvpTarget(plr, target) ? (damage * 1075u / 1000u) : (damage * 115u / 100u);
                    else
                        damage = damage * 82u / 100u;
                }
                // 85037 暗影飞镖雕文 (Wave-2 fake dual-edge fix): close melee penalty raised -18% -> -30%!
                if (IsGlyphActive(plr, 85037u) && plr->IsWithinDist(target, 5.0f))
                    damage = damage * 70u / 100u;
            }
        }

        void ModifyHealReceived(Unit* arg1, Unit* arg2, uint32& heal, SpellInfo const* spellInfo) override
        {
            if (sInGlyphDerivedEffect || !arg1 || !arg2 || heal == 0)
                return;
            if (spellInfo && IsGlyphSubSpell(spellInfo->Id))
                return;

            Unit* target = nullptr;
            Unit* healer = nullptr;
            ResolveHealHookParticipants(arg1, arg2, spellInfo, target, healer);
            if (!target || !healer)
                return;

            uint32 const baseSid = GetBaseSpellId(spellInfo);
            uint32 const now = getMSTime();

            if (Player* tp = target->ToPlayer())
            {
                // 85007 燃血鲁莽雕文: -15% healing received, BUT Bloodthirst self-heal (23880) doubled while Enraged
                if (IsGlyphActive(tp, 85007u))
                {
                    if (healer == target && baseSid == 23880u
                        && (tp->HasAura(12880u) || tp->HasAura(14201u) || tp->HasAura(14202u)
                            || tp->HasAura(14203u) || tp->HasAura(14204u) || tp->HasAura(18499u)))
                    {
                        heal = heal * 2u;
                    }
                    else
                    {
                        heal = heal * 85u / 100u;
                    }
                }
                // 85024 共生兽血雕文 (Wave-2 3x scale): -18% healing received (was -10%)
                if (IsGlyphActive(tp, 85024u))
                    heal = heal * 82u / 100u;
                // 85049 暗影殉道雕文 (Wave-2 fake dual-edge fix): 4s -20% healing received after Shadow Martyr Mind Blast
                {
                    GlyphPlayerState const snap = CopyGlyphState(tp->GetGUID().GetCounter());
                    if (snap.priest85049HealCut.IsActive(now) && IsGlyphActive(tp, 85049u))
                        heal = heal * 80u / 100u;
                    // 85085 透支分流雕文 (Wave-2 3x scale): 5s -45% external healing received after Life Tap (was -30%)
                    if (healer != target && snap.warlock85085HealCut.IsActive(now) && IsGlyphActive(tp, 85085u))
                        heal = heal * 55u / 100u;
                }
            }

            if (Player* hp = healer->ToPlayer())
            {
                // 85015 棱镜闪现雕文: Flash of Light -25% direct heal, refract 35% to nearby injured ally (1s ICD)
                if (baseSid == 19750u && IsGlyphActive(hp, 85015u))
                {
                    uint32 const base = heal;
                    heal = heal * 75u / 100u;
                    if (ConsumePlayerGlyphIcd(hp, 85015u, 1000u))
                    {
                        std::list<Unit*> allies;
                        FindNearbyAllies(hp, target, 12.0f, 1u, target, allies);
                        if (!allies.empty())
                            DealGlyphSubHeal(hp, allies.front(), base * 35u / 100u);
                    }
                }
                // 85048 祈祷圣幕雕文: Prayer of Healing -22% direct heal
                if (baseSid == 596u && IsGlyphActive(hp, 85048u))
                    heal = heal * 78u / 100u;
                // 85050 噬魂瘟疫雕文: cancel Devouring Plague self-heal
                if (healer == target && baseSid == 2944u && IsGlyphActive(hp, 85050u))
                    heal = 0;
                // 85060 狂尸暗爪雕文: block Death Coil self-heal (47633) on Lichborne DK
                if (healer == target && (baseSid == 47633u || baseSid == 47541u) && IsGlyphActive(hp, 85060u))
                    heal = 0;
                // 85068 三层急漩雕文 (Wave-2 pure-trap fix): 3~4 stack Maelstrom Healing Wave penalty halved (-28% -> -12%, -18% PvP)
                if (baseSid == 331u && IsGlyphActive(hp, 85068u))
                {
                    if (Aura const* mw = hp->GetAura(53817u))
                    {
                        if (mw->GetStackAmount() >= 3 && mw->GetStackAmount() < 5)
                            heal = IsPvpHealContext(hp, target) ? (heal * 82u / 100u) : (heal * 88u / 100u);
                    }
                }
                // 85069 奔涌潮汐雕文: Chain Heal primary target -25%, bounce to 2 extra injured allies at 75%/56%
                if (baseSid == 1064u && IsGlyphActive(hp, 85069u))
                {
                    uint32 const base = heal;
                    heal = heal * 75u / 100u;
                    if (ConsumePlayerGlyphIcd(hp, 85069u, 500u))
                    {
                        std::list<Unit*> allies;
                        FindNearbyAllies(hp, target, 12.0f, 2u, target, allies);
                        uint32 hop = 0;
                        for (Unit* ally : allies)
                        {
                            DealGlyphSubHeal(hp, ally, base * (hop == 0 ? 75u : 56u) / 100u);
                            ++hop;
                        }
                    }
                }
                // 85072 广域涟漪雕文: Time Stitch -22% main heal
                if (spellInfo && spellInfo->Id == 83122u && IsGlyphActive(hp, 85072u))
                    heal = heal * 78u / 100u;
                // 85099 蓄势绽放雕文: Lifebloom periodic HoT -30%, final 3-stack bloom (33778) +60% (+45% in BG/Arena ONLY)
                if (baseSid == 33763u && IsGlyphActive(hp, 85099u))
                {
                    heal = heal * 70u / 100u;
                }
                else if (spellInfo && spellInfo->Id == 33778u && IsGlyphActive(hp, 85099u))
                {
                    heal = IsPvpHealContext(hp, target) ? (heal * 145u / 100u) : (heal * 160u / 100u);
                }
            }
        }
    };

    class Page4GlyphAllSpellScript : public AllSpellScript
    {
    public:
        Page4GlyphAllSpellScript() : AllSpellScript("Page4GlyphAllSpellScript", {
            ALLSPELLHOOK_ON_SPELL_CHECK_CAST,
            ALLSPELLHOOK_ON_CALC_MAX_DURATION,
            ALLSPELLHOOK_ON_CAST
        }) { }

        void OnSpellCheckCast(Spell* spell, bool /*strict*/, SpellCastResult& res) override
        {
            if (!spell || !spell->GetSpellInfo() || res != SPELL_CAST_OK || spell->IsTriggered())
                return;
            Player* caster = spell->GetCaster() ? spell->GetCaster()->ToPlayer() : nullptr;
            if (!caster)
                return;

            SpellInfo const* info = spell->GetSpellInfo();
            uint32 const sid = info->Id;
            uint32 const baseSid = GetBaseSpellId(info);

            // Range trade-offs (85008 Intercept >= 10 yd, 85014 Verdict Bolt <= 20 yd, 85023 Wild Stampede <= 18 yd)
            if (Unit* target = spell->m_targets.GetUnitTarget())
            {
                if (baseSid == 20252u && IsGlyphActive(caster, 85008u) && caster->GetDistance(target) < 10.0f)
                {
                    res = SPELL_FAILED_TOO_CLOSE;
                    return;
                }
                if (sid == 83421u && IsGlyphActive(caster, 85014u) && caster->GetDistance(target) > 20.0f)
                {
                    res = SPELL_FAILED_OUT_OF_RANGE;
                    return;
                }
                if (sid == 83525u && IsGlyphActive(caster, 85023u) && caster->GetDistance(target) > 18.0f)
                {
                    res = SPELL_FAILED_OUT_OF_RANGE;
                    return;
                }
            }

            // Enforce extra power costs BEFORE core executes cast so low-resource players cannot bypass glyph trade-offs
            Powers extraPower = POWER_MANA;
            int32 extraAmt = 0;
            ComputeGlyphExtraCost(caster, spell, info, extraPower, extraAmt);
            if (extraAmt > 0)
            {
                int32 const baseNeed = (info->PowerType == extraPower) ? spell->GetPowerCost() : 0;
                if (static_cast<int32>(caster->GetPower(extraPower)) < baseNeed + extraAmt)
                    res = SPELL_FAILED_NO_POWER;
            }
        }

        // Fires strictly AFTER final CheckCast, TakePower, TakeReagents, and SendSpellCooldown (Spell.cpp:4296)!
        void OnSpellCast(Spell* spell, Unit* casterUnit, SpellInfo const* info, bool /*skipCheck*/) override
        {
            if (!spell || !casterUnit || !info || spell->IsTriggered() || IsGlyphSubSpell(info->Id))
                return;
            Player* player = casterUnit->ToPlayer();
            if (!player || !Page4Talents::Page4TalentLedgerMgr::ShouldApplyEffects(player))
                return;

            uint32 const sid = info->Id;
            uint32 const baseSid = GetBaseSpellId(info);
            uint32 const guidLow = player->GetGUID().GetCounter();
            uint32 const now = getMSTime();
            Unit* target = spell->m_targets.GetUnitTarget();

            // Deduct validated extra glyph power costs post-TakePower (covers 85030 Lock-and-Load half mana too!)
            {
                Powers extraPower = POWER_MANA;
                int32 extraAmt = 0;
                ComputeGlyphExtraCost(player, spell, info, extraPower, extraAmt);
                if (extraAmt > 0)
                    player->ModifyPower(extraPower, -std::min<int32>(extraAmt, static_cast<int32>(player->GetPower(extraPower))));
            }

            // ---- 1. Warrior (85001..85010) ----
            if (sid == 83322u && IsGlyphActive(player, 85001u))
            {
                // 85001 重盾破城雕文 (Wave-2 pure-trap fix): +2s CD (was +6s + 10 rage), non-boss 1.5s knockdown + 10s +8% armor-piercing physical window (works on Boss!)
                player->GetSpellHistory()->ModifyCooldown(sid, 2000);
                {
                    std::lock_guard<std::mutex> lock(sGlyphMutex);
                    sGlyphStates[guidLow].warrior85001ArmorRend.Set(now, 10000u);
                }
                if (target && !IsBossUnit(target))
                {
                    ScopedDerivedEffectGuard guard;
                    target->CastSpell(target, 20253u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                    if (Aura* kd = target->GetAura(20253u))
                        kd->SetDuration(1500);
                }
            }
            else if (sid == 83324u && IsGlyphActive(player, 85003u))
            {
                // 85003 浴血方阵雕文 (Spartan Battle Cry): +15s CD, party +10% melee haste (10s duration)
                player->GetSpellHistory()->ModifyCooldown(sid, 15000);
                std::list<Unit*> allies;
                FindNearbyAllies(player, player, 30.0f, 4u, player, allies);
                ScopedDerivedEffectGuard guard;
                for (Unit* ally : allies)
                {
                    if (Aura* h = player->AddAura(53648u, ally))
                    {
                        if (AuraEffect* eff = h->GetEffect(EFFECT_0))
                            eff->ChangeAmount(10);
                        h->SetDuration(10000);
                    }
                }
            }
            else if (baseSid == 12294u && IsGlyphActive(player, 85005u))
            {
                // 85005 断筋重锋雕文 (Mortal Strike): +1s CD, snapshot remaining Rend ticks (<=2), trim/remove Rend FIRST, then deal burst 85304
                player->GetSpellHistory()->ModifyCooldown(sid, 1000);
                if (target && target->IsAlive() && ConsumePlayerGlyphIcd(player, 85005u, 1500u))
                {
                    uint32 burst = 0;
                    Aura* rendToModify = nullptr;
                    int32 newDur = 0;
                    for (auto const& pair : target->GetAppliedAuras())
                    {
                        Aura* a = pair.second ? pair.second->GetBase() : nullptr;
                        if (!a || a->GetCasterGUID() != player->GetGUID())
                            continue;
                        if (GetBaseSpellId(a->GetSpellInfo()) == 772u)
                        {
                            if (AuraEffect const* dotEff = a->GetEffect(EFFECT_0))
                            {
                                int32 const rem = std::max(0, a->GetDuration());
                                int32 const amp = std::max(1000, dotEff->GetAmplitude());
                                uint32 const remTicks = static_cast<uint32>((rem + amp - 1) / amp);
                                uint32 const detonateTicks = std::min<uint32>(2u, remTicks);
                                uint32 const tickAmt = static_cast<uint32>(std::max(0, dotEff->GetAmount()));
                                burst = tickAmt * detonateTicks;
                                newDur = rem - static_cast<int32>(detonateTicks) * amp;
                                rendToModify = a;
                            }
                            break;
                        }
                    }
                    if (rendToModify)
                    {
                        if (newDur <= 0)
                            target->RemoveAura(rendToModify, AURA_REMOVE_BY_CANCEL);
                        else
                            rendToModify->SetDuration(newDur);
                        if (burst > 0)
                            DealGlyphSubDamage(player, target, 85304u, IsPvpTarget(player, target) ? (burst * 70u / 100u) : burst);
                    }
                }
            }
            else if (baseSid == 845u && IsGlyphActive(player, 85006u))
            {
                // 85006 横扫旋刃雕文 (Cleave): hit 2 extra enemies within 6 yd (main hit -25% in ModifySpellDamageTaken)
                if (target)
                {
                    std::list<Unit*> enemies;
                    FindNearbyEnemies(player, player, 6.0f, 2u, target, enemies);
                    uint32 const cleaveDmg = static_cast<uint32>(std::lround(
                        220.0 + std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.25));
                    for (Unit* e : enemies)
                        DealGlyphSubDamage(player, e, 85305u, IsPvpTarget(player, e) ? (cleaveDmg * 75u / 100u) : cleaveDmg);
                }
            }
            else if (baseSid == 1680u && IsGlyphActive(player, 85007u))
            {
                // 85007 燃血鲁莽雕文 (Whirlwind): -1.5s CD, unabsorbable 4% current HP cost
                player->GetSpellHistory()->ModifyCooldown(sid, -1500);
                ApplyUnabsorbableHpCost(player, player->GetHealth() * 4u / 100u);
            }
            else if (baseSid == 20252u && IsGlyphActive(player, 85008u))
            {
                // 85008 狂风突进雕文 (Intercept): -8s CD, refund 10 rage (stun -> 1.5s root handled on 20253 apply in OnAuraApply)
                player->GetSpellHistory()->ModifyCooldown(sid, -8000);
                player->ModifyPower(POWER_RAGE, 100);
            }
            else if (baseSid == 6343u && IsGlyphActive(player, 85009u))
            {
                // 85009 震荡雷鸣雕文 (Thunder Clap): +4s CD, root non-bosses within 12 yd for 1.5s (pure single-target root 23694)
                player->GetSpellHistory()->ModifyCooldown(sid, 4000);
                std::list<Unit*> enemies;
                FindNearbyEnemies(player, player, 12.0f, 8u, nullptr, enemies);
                ScopedDerivedEffectGuard guard;
                for (Unit* e : enemies)
                {
                    if (!IsBossUnit(e))
                    {
                        player->CastSpell(e, 23694u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                        if (Aura* root = e->GetAura(23694u, player->GetGUID()))
                            root->SetDuration(1500);
                    }
                }
            }
            else if (baseSid == 2565u && IsGlyphActive(player, 85010u))
            {
                // 85010 反伤铁壁雕文 (Shield Block): +12s CD
                player->GetSpellHistory()->ModifyCooldown(sid, 12000);
            }

            // ---- 2. Paladin (85011..85020) ----
            else if (sid == 83423u && IsGlyphActive(player, 85011u))
            {
                // 85011 重炮天罚雕文 (Wave-2 fake dual-edge fix): +12s CD (+15% mana in ComputeGlyphExtraCost), extra holy shockwave via 85321
                player->GetSpellHistory()->ModifyCooldown(sid, 12000);
                if (target)
                {
                    uint32 const wave = static_cast<uint32>(std::lround(
                        300.0 + std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_HOLY)) * 0.30));
                    std::list<Unit*> enemies;
                    FindNearbyEnemies(player, target, 8.0f, 4u, nullptr, enemies);
                    for (Unit* e : enemies)
                        DealGlyphSubDamage(player, e, 85321u, IsPvpTarget(player, e) ? (wave * 75u / 100u) : wave);
                }
            }
            else if (sid == 83422u && IsGlyphActive(player, 85013u))
            {
                // 85013 贯日圣枪雕文 (Dawnbreaker Lance): +3s CD
                player->GetSpellHistory()->ModifyCooldown(sid, 3000);
            }
            else if (baseSid == 20473u && IsGlyphActive(player, 85016u) && target && target->IsFriendlyTo(player))
            {
                // 85016 震击涌流雕文 (Holy Shock): -1.5s CD, refract to extra injured ally
                player->GetSpellHistory()->ModifyCooldown(sid, -1500);
                if (ConsumePlayerGlyphIcd(player, 85016u, 1000u))
                {
                    std::list<Unit*> allies;
                    FindNearbyAllies(player, target, 12.0f, 1u, target, allies);
                    if (!allies.empty())
                        DealGlyphSubHeal(player, allies.front(), uint32(std::max(0, player->SpellBaseHealingBonusDone(SPELL_SCHOOL_MASK_HOLY)) * 0.75f + 600u));
                }
            }
            else if (baseSid == 26573u && IsGlyphActive(player, 85017u))
            {
                // 85017 巡礼火环雕文 (Wave-2 pure-trap fix): full 10s mobile ring, +30% tick damage, only +10% mana!
                player->RemoveDynObject(sid);
                uint32 const tickDmg = static_cast<uint32>(std::lround(
                    (145.0 + std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_HOLY)) * 0.13
                    + std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.08)));
                SpawnGlyphGroundZone(player, 85017u, 85325u,
                    player->GetPositionX(), player->GetPositionY(), player->GetPositionZ(),
                    8.0f, 6u, 10u, tickDmg, true, false);
            }
            else if ((sid == 20271u || sid == 53407u || sid == 53408u) && IsGlyphActive(player, 85019u))
            {
                // 85019 狂热灌豆雕文 (Wave-2 pure-trap fix): +1s CD (was +3s)
                player->GetSpellHistory()->ModifyCooldown(sid, 1000);
            }
            else if (baseSid == 53385u && IsGlyphActive(player, 85020u) && ConsumePlayerGlyphIcd(player, 85020u, 1000u))
            {
                // 85020 剑气风暴雕文 (Divine Storm): +2s CD, 15yd holy wave
                player->GetSpellHistory()->ModifyCooldown(sid, 2000);
                std::list<Unit*> enemies;
                FindNearbyEnemies(player, player, 15.0f, 4u, nullptr, enemies);
                uint32 const dmg = uint32(std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.45f + 250u);
                for (Unit* e : enemies)
                    DealGlyphSubDamage(player, e, 85327u, IsPvpTarget(player, e) ? (dmg * 70u / 100u) : dmg);
            }

            // ---- 3. Hunter (85021..85030) ----
            else if (sid == 83522u && IsGlyphActive(player, 85021u))
            {
                // 85021 血牙连携雕文 (Flanking Strike): +2s CD, pet blood-fang follow-up via 85341
                player->GetSpellHistory()->ModifyCooldown(sid, 2000);
                if (target && player->GetPet() && player->GetPet()->IsAlive() && ConsumePlayerGlyphIcd(player, 85021u, 1000u))
                {
                    uint32 const fang = uint32(std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.25f + 180u);
                    DealGlyphSubDamage(player, target, 85341u, IsPvpTarget(player, target) ? (fang * 75u / 100u) : fang);
                }
            }
            else if (sid == 83523u && IsGlyphActive(player, 85022u))
            {
                // 85022 狂风双斧雕文 (Wild Axes Cleave): +4s CD, true outer ring (7.5..11 yd) filtered BEFORE 2-target cap, +15% AoE dmg taken for 4s
                player->GetSpellHistory()->ModifyCooldown(sid, 4000);
                {
                    std::lock_guard<std::mutex> lock(sGlyphMutex);
                    sGlyphStates[guidLow].hunter85022AoeVuln.Set(now, 4000u);
                }
                std::list<Unit*> rawNearby;
                Acore::AnyUnfriendlyUnitInObjectRangeCheck check(player, player, 11.0f);
                Acore::UnitListSearcher<Acore::AnyUnfriendlyUnitInObjectRangeCheck> searcher(player, rawNearby, check);
                Cell::VisitObjects(player, searcher, 11.0f);
                uint32 const outerDmg = uint32(std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.30f + 220u);
                uint32 outerHits = 0;
                for (Unit* e : rawNearby)
                {
                    if (!e || !e->IsAlive() || e == player || e == target || player->GetDistance(e) <= 7.5f)
                        continue;
                    DealGlyphSubDamage(player, e, 85341u, IsPvpTarget(player, e) ? (outerDmg * 75u / 100u) : outerDmg);
                    if (++outerHits >= 2u)
                        break;
                }
            }
            else if (sid == 83525u && IsGlyphActive(player, 85023u))
            {
                // 85023 荒野扑杀雕文 (Wild Stampede): requires ALIVE pet for leap, root (2s PvE / 1.5s PvP), and pounce burst
                Pet* pet = player->GetPet();
                if (pet && pet->IsAlive() && target && target->IsAlive())
                {
                    pet->NearTeleportTo(target->GetPositionX(), target->GetPositionY(), target->GetPositionZ(), pet->GetOrientation());
                    if (!IsBossUnit(target))
                    {
                        ScopedDerivedEffectGuard guard;
                        player->CastSpell(target, 23694u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                        if (Aura* root = target->GetAura(23694u, player->GetGUID()))
                            root->SetDuration(IsPvpTarget(player, target) ? 1500 : 2000);
                    }
                    uint32 const pounce = uint32(std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.30f + 200u);
                    DealGlyphSubDamage(player, target, 85342u, IsPvpTarget(player, target) ? (pounce * 75u / 100u) : pounce);
                }
            }
            else if (baseSid == 19574u && IsGlyphActive(player, 85025u))
            {
                // 85025 巨兽狂怒雕文 (Bestial Wrath): -25s CD
                player->GetSpellHistory()->ModifyCooldown(sid, -25000);
            }
            else if (baseSid == 34026u && IsGlyphActive(player, 85026u))
            {
                // 85026 双宠幻影雕文 (Kill Command): +10s CD, phantom wolf bite strictly capped <= 40% AP (no taunt/proc)
                player->GetSpellHistory()->ModifyCooldown(sid, 10000);
                Unit* biteTarget = target ? target : player->GetVictim();
                if (biteTarget && biteTarget->IsAlive() && ConsumePlayerGlyphIcd(player, 85026u, 1500u))
                {
                    uint32 const apCap = uint32(std::max(0.0f, player->GetTotalAttackPowerValue(RANGED_ATTACK)) * 0.40f);
                    uint32 const rawBite = uint32(std::max(0.0f, player->GetTotalAttackPowerValue(RANGED_ATTACK)) * 0.24f + 240.0f);
                    uint32 const biteDmg = std::min(apCap, rawBite);
                    if (biteDmg > 0)
                        DealGlyphSubDamage(player, biteTarget, 85344u, IsPvpTarget(player, biteTarget) ? (biteDmg * 75u / 100u) : biteDmg);
                }
            }
            else if (baseSid == 13813u && IsGlyphActive(player, 85029u) && target && player->IsWithinDist(target, 22.0f))
            {
                // 85029 远程掷雷雕文 (Explosive Trap): +8s CD, instant grenade within 22 yd
                player->GetSpellHistory()->ModifyCooldown(sid, 8000);
                uint32 const dmg = uint32(std::max(0.0f, player->GetTotalAttackPowerValue(RANGED_ATTACK)) * 0.50f + 400u);
                DealGlyphSubDamage(player, target, 85346u, IsPvpTarget(player, target) ? (dmg * 75u / 100u) : dmg);
            }
            else if (baseSid == 53301u && IsGlyphActive(player, 85030u))
            {
                // 85030 集束爆射雕文 (Explosive Shot): +3s CD (Lock-and-Load half-mana already gated & deducted via ComputeGlyphExtraCost!)
                player->GetSpellHistory()->ModifyCooldown(sid, 3000);
            }

            // ---- 4. Rogue (85031..85040) ----
            else if (sid == 83625u && IsGlyphActive(player, 85032u))
            {
                // 85032 八方旋刃雕文 (Wave-2 3x scale): +4s CD + 20 energy; 12 yd 6-target AoE shadow-blade wave + massive threat (Boss-usable!) + non-boss taunt
                player->GetSpellHistory()->ModifyCooldown(sid, 4000);
                std::list<Unit*> enemies;
                FindNearbyEnemies(player, player, 12.0f, 6u, nullptr, enemies);
                uint32 const waveDmg = uint32(std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.35f + 300u);
                ScopedDerivedEffectGuard guard;
                for (Unit* e : enemies)
                {
                    DealGlyphSubDamage(player, e, 85361u, IsPvpTarget(player, e) ? (waveDmg * 70u / 100u) : waveDmg);
                    if (!e->IsControlledByPlayer())
                    {
                        if (!IsBossUnit(e))
                            player->CastSpell(e, 355u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                        e->AddThreat(player, 2800.0f, SPELL_SCHOOL_MASK_NORMAL, info);
                    }
                }
            }
            else if (sid == 83622u && IsGlyphActive(player, 85033u))
            {
                // 85033 影缚挑衅雕文 (Shadowstep Provoke): +4s CD, 20 yd teleport (PvP teleport only), 3s -20% self slow
                player->GetSpellHistory()->ModifyCooldown(sid, 4000);
                if (target && target->IsAlive() && player->IsWithinDist(target, 20.0f))
                {
                    float x = 0.0f, y = 0.0f, z = 0.0f;
                    target->GetContactPoint(player, x, y, z);
                    player->NearTeleportTo(x, y, z, player->GetAngle(target));
                    if (target->IsControlledByPlayer())
                        target->RemoveAurasDueToSpell(83622u, player->GetGUID());
                }
                if (Aura* slow = player->AddAura(50434u /* pure single-target slow */, player))
                {
                    if (AuraEffect* eff = slow->GetEffect(EFFECT_0))
                        eff->ChangeAmount(-20);
                    slow->SetDuration(3000);
                }
            }
            else if (sid == 83624u && IsGlyphActive(player, 85034u))
            {
                // 85034 替身残影雕文 (Phantom Mirage): +30s CD
                player->GetSpellHistory()->ModifyCooldown(sid, 30000);
            }
            else if (baseSid == 32645u && IsGlyphActive(player, 85035u))
            {
                // 85035 蚀骨急毒雕文 (Envenom): 6-stack early trigger burst via 85362 (1s ICD)
                if (target && target->IsAlive() && ConsumePlayerGlyphIcd(player, 85035u, 1000u))
                {
                    uint32 const venom = uint32((std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.25f + 220u) * 0.65f);
                    DealGlyphSubDamage(player, target, 85362u, venom);
                }
            }
            else if (baseSid == 26679u && IsGlyphActive(player, 85037u) && target && !player->IsWithinDist(target, 5.0f))
            {
                // 85037 暗影飞镖雕文 (Deadly Throw): ranged shuriken burst via 85363
                uint32 const shuriken = uint32(std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.35f + 220u);
                DealGlyphSubDamage(player, target, 85363u, IsPvpTarget(player, target) ? (shuriken * 75u / 100u) : shuriken);
            }
            else if (baseSid == 51690u && IsGlyphActive(player, 85038u))
            {
                // 85038 狂刃杀戮雕文 (Killing Spree): 2 extra strikes (post-spree 4s -25% energy regen starts on 51690 OnAuraRemove!)
                Unit* strikeTarget = target ? target : player->GetVictim();
                if (strikeTarget && strikeTarget->IsAlive())
                {
                    uint32 const extra = uint32(std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.45f + 260u);
                    uint32 const finalExtra = IsPvpTarget(player, strikeTarget) ? (extra * 75u / 100u) : extra;
                    DealGlyphSubDamage(player, strikeTarget, 85363u, finalExtra);
                    DealGlyphSubDamage(player, strikeTarget, 85363u, finalExtra);
                }
            }
            else if (baseSid == 1856u && IsGlyphActive(player, 85039u))
            {
                // 85039 强袭诡影雕文 (Vanish): -60s CD
                player->GetSpellHistory()->ModifyCooldown(sid, -60000);
            }
            else if (baseSid == 36554u && IsGlyphActive(player, 85040u))
            {
                // 85040 连环影步雕文 (Shadowstep): -8s CD
                player->GetSpellHistory()->ModifyCooldown(sid, -8000);
            }

            // ---- 5. Priest (85041..85050) ----
            else if (sid == 83723u && IsGlyphActive(player, 85043u))
            {
                // 85043 耀斑圣罚雕文 (Wave-2 pure-trap fix): +2s CD (was +4s), +4% mana (or +8% vs Boss!), disorient non-bosses 1.5s/1.0s
                player->GetSpellHistory()->ModifyCooldown(sid, 2000);
                Unit* center = target ? target : player;
                bool const bossTarget = target && IsBossUnit(target);
                player->ModifyPower(POWER_MANA, static_cast<int32>(player->GetMaxPower(POWER_MANA) * (bossTarget ? 8u : 4u) / 100u));
                std::list<Unit*> enemies;
                FindNearbyEnemies(player, center, 10.0f, 5u, nullptr, enemies);
                ScopedDerivedEffectGuard guard;
                for (Unit* e : enemies)
                {
                    if (!IsBossUnit(e))
                    {
                        player->CastSpell(e, 2094u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                        if (Aura* dis = e->GetAura(2094u, player->GetGUID()))
                            dis->SetDuration(IsPvpTarget(player, e) ? 1000 : 1500);
                    }
                }
            }
            else if (sid == 83725u && IsGlyphActive(player, 85044u))
            {
                // 85044 坠日天降雕文 (Pillar of Flame): +20s CD, unabsorbable 10% current HP cost, +30% AoE burst via 85383
                player->GetSpellHistory()->ModifyCooldown(sid, 20000);
                ApplyUnabsorbableHpCost(player, player->GetHealth() * 10u / 100u);
                if (target && ConsumePlayerGlyphIcd(player, 85044u, 1000u))
                {
                    uint32 const blast = uint32(std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_HOLY)) * 0.35f + 350u);
                    std::list<Unit*> enemies;
                    FindNearbyEnemies(player, target, 8.0f, 4u, nullptr, enemies);
                    for (Unit* e : enemies)
                        DealGlyphSubDamage(player, e, 85383u, IsPvpTarget(player, e) ? (blast * 75u / 100u) : blast);
                }
            }
            else if (baseSid == 47540u && IsGlyphActive(player, 85045u))
            {
                // 85045 四连苦修雕文 (Penance): +3s CD, fire 4th bolt via 85384 + Atonement heal (PvP x0.7)
                player->GetSpellHistory()->ModifyCooldown(sid, 3000);
                if (target && target->IsAlive())
                {
                    uint32 const sp = static_cast<uint32>(std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_HOLY)));
                    if (player->IsFriendlyTo(target))
                    {
                        DealGlyphSubHeal(player, target, uint32(sp * 0.55f + 700u));
                    }
                    else
                    {
                        uint32 const bolt = uint32(sp * 0.45f + 450u);
                        DealGlyphSubDamage(player, target, 85384u, bolt);
                        std::list<Unit*> allies;
                        FindNearbyAllies(player, player, 25.0f, 1u, nullptr, allies);
                        if (!allies.empty())
                            DealGlyphSubHeal(player, allies.front(), IsPvpTarget(player, target) ? (bolt * 70u / 100u) : bolt);
                    }
                }
            }
            else if (baseSid == 34861u && IsGlyphActive(player, 85047u))
            {
                // 85047 回响引爆雕文 (Circle of Healing): +3s CD, clear Holy Echo aura 82284 on healed allies
                player->GetSpellHistory()->ModifyCooldown(sid, 3000);
                if (target)
                {
                    target->RemoveAurasDueToSpell(82284u, player->GetGUID());
                    std::list<Unit*> allies;
                    FindNearbyAllies(player, target, 15.0f, 5u, nullptr, allies);
                    for (Unit* ally : allies)
                        ally->RemoveAurasDueToSpell(82284u, player->GetGUID());
                }
            }
            else if (baseSid == 8092u && IsGlyphActive(player, 85049u) && player->GetHealthPct() >= 20.0f)
            {
                // 85049 暗影殉道雕文 (Wave-2 fake dual-edge fix): 10% MaxHP cost (was 6%) + 4s -20% healing received + shadow burst (4s ICD)
                ApplyUnabsorbableHpCost(player, player->GetMaxHealth() * 10u / 100u);
                {
                    std::lock_guard<std::mutex> lock(sGlyphMutex);
                    sGlyphStates[guidLow].priest85049HealCut.Set(now, 4000u);
                }
                if (target && target->IsAlive() && ConsumePlayerGlyphIcd(player, 85049u, 4000u))
                {
                    uint32 const burst = uint32(std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_SHADOW)) * 0.42f + 420u);
                    DealGlyphSubDamage(player, target, 85387u, IsPvpTarget(player, target) ? (burst * 75u / 100u) : burst);
                }
            }
            else if (baseSid == 2944u && IsGlyphActive(player, 85050u))
            {
                // 85050 噬魂瘟疫雕文 (Devouring Plague): splash 50% secondary shadow burst to 1 nearby enemy (1s ICD)
                if (target && target->IsAlive() && ConsumePlayerGlyphIcd(player, 85050u, 1000u))
                {
                    std::list<Unit*> enemies;
                    FindNearbyEnemies(player, target, 10.0f, 1u, target, enemies);
                    if (!enemies.empty())
                    {
                        uint32 const splash = uint32((std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_SHADOW)) * 0.60f + 500u) * 0.50f);
                        DealGlyphSubDamage(player, enemies.front(), 85388u, splash);
                    }
                }
            }

            // ---- 6. Death Knight (85051..85060) ----
            // Note: 85052 (尸毒连锁雕文) is canonically wired in spell_page4_dk_plague_detonate::HandleProc (Node 604 疫病远爆)
            //       sharing the 2s ICD key 85052u with 85059 (噬病天灾雕文) below.
            else if (baseSid == 45524u && IsGlyphActive(player, 85057u) && target)
            {
                // 85057 极寒冰链雕文 (Chains of Ice): +6s CD, freeze up to 3 non-bosses (pure single-target root 23694)
                player->GetSpellHistory()->ModifyCooldown(sid, 6000);
                std::list<Unit*> enemies;
                FindNearbyEnemies(player, target, 6.0f, 3u, nullptr, enemies);
                ScopedDerivedEffectGuard guard;
                for (Unit* e : enemies)
                {
                    if (!IsBossUnit(e))
                    {
                        player->CastSpell(e, 23694u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                        if (Aura* root = e->GetAura(23694u, player->GetGUID()))
                            root->SetDuration(IsPvpTarget(player, e) ? 1500 : 2500);
                    }
                }
            }
            else if (baseSid == 55090u && IsGlyphActive(player, 85059u) && target && ConsumePlayerGlyphIcd(player, 85052u, 2000u))
            {
                // 85059 噬病天灾雕文 (Scourge Strike): consume both diseases for burst (shared 2s ICD with 85052)
                bool const hasFF = target->HasAura(55095u, player->GetGUID());
                bool const hasBP = target->HasAura(55078u, player->GetGUID());
                if (hasFF && hasBP)
                {
                    target->RemoveAurasDueToSpell(55095u, player->GetGUID());
                    target->RemoveAurasDueToSpell(55078u, player->GetGUID());
                    uint32 const burst = uint32(std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.85f + 600u);
                    DealGlyphSubDamage(player, target, 85408u, IsPvpTarget(player, target) ? (burst * 70u / 100u) : burst);
                }
            }
            else if (baseSid == 47541u && IsGlyphActive(player, 85060u))
            {
                // 85060 狂尸暗爪雕文 (Wave-2 pure-trap fix): only +5 RP, stronger Ghoul cleave (0.50 AP + 380) & Boss-usable single-target bite!
                if (Pet* ghoul = player->GetPet())
                {
                    if (ghoul->IsAlive() && ConsumePlayerGlyphIcd(player, 85060u, 1500u))
                    {
                        std::list<Unit*> enemies;
                        FindNearbyEnemies(player, ghoul, 6.0f, 3u, nullptr, enemies);
                        uint32 const claw = uint32(std::max(0.0f, player->GetTotalAttackPowerValue(BASE_ATTACK)) * 0.50f + 380u);
                        if (enemies.empty() && target && target->IsAlive() && !player->IsFriendlyTo(target))
                            DealGlyphSubDamage(player, target, 85409u, IsPvpTarget(player, target) ? (claw * 70u / 100u) : claw);
                        else
                            for (Unit* e : enemies)
                                DealGlyphSubDamage(player, e, 85409u, IsPvpTarget(player, e) ? (claw * 70u / 100u) : claw);
                    }
                }
            }

            // ---- 7. Shaman (85061..85070) ----
            else if (sid == 83222u && IsGlyphActive(player, 85063u))
            {
                // 85063 山崩怒吼雕文 (Earth Howl): +6s CD, 8yd 3-target non-boss PvE AoE taunt
                player->GetSpellHistory()->ModifyCooldown(sid, 6000);
                std::list<Unit*> enemies;
                FindNearbyEnemies(player, player, 8.0f, 3u, nullptr, enemies);
                ScopedDerivedEffectGuard guard;
                for (Unit* e : enemies)
                {
                    if (!e->IsControlledByPlayer() && !IsBossUnit(e))
                        player->CastSpell(e, 355u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                }
            }
            else if (baseSid == 421u && IsGlyphActive(player, 85066u))
            {
                // 85066 连环过载雕文 (Wave-2 pure-trap fix): +1.5s CD (was +3.5s)
                player->GetSpellHistory()->ModifyCooldown(sid, 1500);
            }
            else if (baseSid == 1535u && IsGlyphActive(player, 85067u))
            {
                // 85067 图腾聚爆雕文 (Fire Nova): +4s CD, post-cast destroy live Fire Totem -> +55%/+44% dmg window & +1 Maelstrom
                player->GetSpellHistory()->ModifyCooldown(sid, 4000);
                ObjectGuid const& fireTotemGuid = player->m_SummonSlot[SUMMON_SLOT_TOTEM_FIRE];
                if (!fireTotemGuid.IsEmpty())
                {
                    if (Creature* totem = ObjectAccessor::GetCreature(*player, fireTotemGuid))
                    {
                        if (totem->IsInWorld() && totem->IsAlive())
                        {
                            {
                                std::lock_guard<std::mutex> lock(sGlyphMutex);
                                sGlyphStates[guidLow].shaman85067FireNova.Set(now, 2000u);
                            }
                            totem->DespawnOrUnsummon();
                            if (Aura* mw = player->GetAura(53817u))
                            {
                                if (mw->GetStackAmount() < 5)
                                    mw->ModStackAmount(1);
                                else
                                    mw->RefreshDuration();
                            }
                            else
                            {
                                player->AddAura(53817u, player);
                            }
                        }
                    }
                }
            }
            else if (baseSid == 61295u && IsGlyphActive(player, 85070u))
            {
                // 85070 急救激流雕文 (Riptide): +2s CD (instant HoT settle executes on HoT apply in OnAuraApply!)
                player->GetSpellHistory()->ModifyCooldown(sid, 2000);
            }

            // ---- 8. Mage (85071..85080) ----
            else if (sid == 83122u && (IsGlyphActive(player, 85072u) || IsGlyphActive(player, 85073u)))
            {
                // 85072 广域涟漪雕文 (Time Stitch): ripple 35% to 2 nearby allies (1s ICD)
                if (IsGlyphActive(player, 85072u) && target && target->IsFriendlyTo(player) && ConsumePlayerGlyphIcd(player, 85072u, 1000u))
                {
                    std::list<Unit*> allies;
                    FindNearbyAllies(player, target, 12.0f, 2u, target, allies);
                    uint32 const ripple = uint32((1400.0 + std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_ARCANE)) * 0.55) * 0.35);
                    for (Unit* ally : allies)
                        DealGlyphSubHeal(player, ally, ripple);
                }
                // 85073 逆时微盾雕文 (Wave-2 pure-trap fix): +1s CD (was +3s), stronger 6s temporal micro-shield (0.75 SP, cap 14% MaxHP)
                if (IsGlyphActive(player, 85073u))
                {
                    player->GetSpellHistory()->ModifyCooldown(sid, 1000);
                    if (target && target->IsAlive() && target->IsFriendlyTo(player) && ConsumePlayerGlyphIcd(player, 85073u, 1000u))
                    {
                        bool hasIceBarrier = false;
                        for (auto const& pair : target->GetAppliedAuras())
                        {
                            Aura* a = pair.second ? pair.second->GetBase() : nullptr;
                            if (a && GetBaseSpellId(a->GetSpellInfo()) == 11426u)
                            {
                                hasIceBarrier = true;
                                break;
                            }
                        }
                        if (!hasIceBarrier && Page4Talents::Page4EffectStateMgr::IsRegisteredSpell(Page4Talents::Page4SpellIds::MAGE_STASIS_SHIELD))
                        {
                            int32 const absorb = static_cast<int32>(std::lround(std::min(
                                std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_ARCANE)) * 0.75,
                                static_cast<double>(target->GetMaxHealth()) * 0.14)));
                            if (absorb > 0)
                            {
                                ScopedDerivedEffectGuard guard;
                                CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                                args.AddSpellBP0(absorb);
                                player->CastSpell(target, Page4Talents::Page4SpellIds::MAGE_STASIS_SHIELD, args);
                                if (Aura* sh = target->GetAura(Page4Talents::Page4SpellIds::MAGE_STASIS_SHIELD, player->GetGUID()))
                                    sh->SetDuration(6000);
                            }
                        }
                    }
                }
            }
            else if (sid == 83127u && IsGlyphActive(player, 85074u))
            {
                // 85074 凝时琥珀雕文 (Rewind Field): reset Time Stitch & restore 12% base mana
                player->GetSpellHistory()->ResetCooldown(83122u, true);
                player->ModifyPower(POWER_MANA, static_cast<int32>(player->GetCreateMana() * 12u / 100u));
            }
            else if (baseSid == 30451u && IsGlyphActive(player, 85075u))
            {
                // 85075 六阶奥冲雕文 (Arcane Blast): unabsorbable 3% max HP burn at >=4 stacks + arcane surge 85443
                if (Aura const* ab = player->GetAura(36032u))
                {
                    if (ab->GetStackAmount() >= 4)
                    {
                        ApplyUnabsorbableHpCost(player, player->GetMaxHealth() * 3u / 100u);
                        if (target && target->IsAlive())
                        {
                            uint32 const surge = uint32(std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_ARCANE)) * 0.25f + 220u);
                            DealGlyphSubDamage(player, target, 85443u, IsPvpTarget(player, target) ? (surge * 75u / 100u) : surge);
                        }
                    }
                }
            }
            else if (baseSid == 1953u && IsGlyphActive(player, 85076u))
            {
                // 85076 短距滑步雕文 (Blink): reduce CD to 8s
                player->GetSpellHistory()->ModifyCooldown(sid, -7000);
            }
            else if (baseSid == 31661u && IsGlyphActive(player, 85077u))
            {
                // 85077 焦土龙息雕文 (Dragon's Breath): +4s CD, guaranteed contagion splash via 85444 (1.5s ICD; PvP 1 target 40%)
                player->GetSpellHistory()->ModifyCooldown(sid, 4000);
                if (ConsumePlayerGlyphIcd(player, 85077u, 1500u))
                {
                    std::list<Unit*> enemies;
                    FindNearbyEnemies(player, player, 10.0f, 3u, nullptr, enemies);
                    uint32 const splash = uint32(std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_FIRE)) * 0.40f + 350u);
                    uint32 pvpHits = 0;
                    for (Unit* e : enemies)
                    {
                        bool const pvp = IsPvpTarget(player, e);
                        if (pvp && pvpHits >= 1u)
                            continue;
                        DealGlyphSubDamage(player, e, 85444u, pvp ? (splash * 40u / 100u) : splash);
                        if (pvp)
                            ++pvpHits;
                    }
                }
            }
            else if (baseSid == 2136u && IsGlyphActive(player, 85078u))
            {
                // 85078 瞬燃炸弹雕文 (Fire Blast): +2s CD; strip Living Bomb with CANCEL (no vanilla double-explode!) and fire glyph burst 85445
                player->GetSpellHistory()->ModifyCooldown(sid, 2000);
                if (target && target->IsAlive() && ConsumePlayerGlyphIcd(player, 85078u, 1000u))
                {
                    Aura* lbToStrip = nullptr;
                    for (auto const& pair : target->GetAppliedAuras())
                    {
                        Aura* a = pair.second ? pair.second->GetBase() : nullptr;
                        if (a && a->GetCasterGUID() == player->GetGUID() && GetBaseSpellId(a->GetSpellInfo()) == 44457u)
                        {
                            lbToStrip = a;
                            break;
                        }
                    }
                    if (lbToStrip)
                    {
                        target->RemoveAura(lbToStrip, AURA_REMOVE_BY_CANCEL);
                        uint32 const boom = uint32(std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_FIRE)) * 0.65f + 650u);
                        DealGlyphSubDamage(player, target, 85445u, IsPvpTarget(player, target) ? (boom * 75u / 100u) : boom);
                        std::list<Unit*> enemies;
                        FindNearbyEnemies(player, target, 8.0f, 3u, target, enemies);
                        for (Unit* e : enemies)
                            DealGlyphSubDamage(player, e, 85445u, IsPvpTarget(player, e) ? (boom * 75u / 100u) : boom);
                    }
                }
            }

            // ---- 9. Warlock (85081..85090) ----
            else if (sid == 83822u && IsGlyphActive(player, 85081u) && target)
            {
                // 85081 深渊锁链雕文 (Demonic Provoke): +6s CD, pull non-boss NPC to caster
                player->GetSpellHistory()->ModifyCooldown(sid, 6000);
                if (!target->IsControlledByPlayer() && !IsBossUnit(target))
                    target->NearTeleportTo(player->GetPositionX(), player->GetPositionY(), player->GetPositionZ(), target->GetOrientation());
            }
            else if (sid == 83824u && IsGlyphActive(player, 85083u))
            {
                // 85083 邪火荆棘雕文 (Fel Soul Ward): +3s CD, enable 1s 8yd fel-fire AoE pulse
                player->GetSpellHistory()->ModifyCooldown(sid, 3000);
                std::lock_guard<std::mutex> lock(sGlyphMutex);
                sGlyphStates[guidLow].warlock85083LastTickMs = now;
                sActiveWarlock85083Guids.insert(guidLow);
            }
            else if (sid == 83825u && IsGlyphActive(player, 85084u))
            {
                // 85084 不灭魔躯雕文 (Abyssal Bulwark): -30s CD
                player->GetSpellHistory()->ModifyCooldown(sid, -30000);
            }
            else if (baseSid == 1454u && IsGlyphActive(player, 85085u))
            {
                // 85085 透支分流雕文 (Wave-2 3x scale): +100% bonus mana (was +40%) + 5s -45% external healing received (was -30%)
                int32 const bonusMana = static_cast<int32>(std::lround(
                    600.0 + std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_SHADOW)) * 0.50));
                if (bonusMana > 0)
                    player->ModifyPower(POWER_MANA, bonusMana);
                std::lock_guard<std::mutex> lock(sGlyphMutex);
                sGlyphStates[guidLow].warlock85085HealCut.Set(now, 5000u);
            }
            else if (baseSid == 47193u && IsGlyphActive(player, 85088u))
            {
                // 85088 暴走魔仆雕文 (Demonic Empowerment): +10s CD, bind current alive pet GUID for 15 ticks of 3%/s drain + cleave
                player->GetSpellHistory()->ModifyCooldown(sid, 10000);
                if (Pet* pet = player->GetPet())
                {
                    if (pet->IsAlive())
                    {
                        {
                            std::lock_guard<std::mutex> lock(sGlyphMutex);
                            auto& st = sGlyphStates[guidLow];
                            st.warlock85088PetGuid = pet->GetGUID();
                            st.warlock85088TicksLeft = 15u;
                            st.warlock85088LastTickMs = now;
                            sActiveWarlock85088Guids.insert(guidLow);
                        }
                        // Mount 15s hidden 85088 proc aura on bound pet so cleave fires strictly via engine DONE_MELEE_AUTO_ATTACK proc!
                        ScopedDerivedEffectGuard guard;
                        if (Aura* petProc = pet->AddAura(85088u, pet))
                        {
                            petProc->SetMaxDuration(15000);
                            petProc->SetDuration(15000);
                        }
                    }
                }
            }
            else if (baseSid == 17962u && IsGlyphActive(player, 85089u))
            {
                // 85089 极限红温雕文 (Conflagrate): +2s CD
                player->GetSpellHistory()->ModifyCooldown(sid, 2000);
            }
            else if (baseSid == 29722u && IsGlyphActive(player, 85089u))
            {
                // 85089 极限红温雕文 (Incinerate): +50% unabsorbable overheat self-burn at 4~5 stacks (82002)
                if (Aura const* oh = player->GetAura(82002u))
                    if (oh->GetStackAmount() >= 4)
                        ApplyUnabsorbableHpCost(player, std::max<uint32>(1u, player->GetMaxHealth() * 225u / 10000u));
            }
            else if (baseSid == 6353u && IsGlyphActive(player, 85090u))
            {
                // 85090 瞬燃魂火雕文 (Soul Fire): +12s CD, refund 1 Soul Shard ONLY if TakeReagents genuinely consumed one!
                player->GetSpellHistory()->ModifyCooldown(sid, 12000);
                bool consumedShard = false;
                {
                    std::lock_guard<std::mutex> lock(sGlyphMutex);
                    auto it = sGlyphStates.find(guidLow);
                    if (it != sGlyphStates.end() && it->second.warlock85090Spell == spell)
                    {
                        uint32 const afterShards = player->GetItemCount(6265u);
                        consumedShard = (it->second.warlock85090PreShards > afterShards);
                        it->second.warlock85090Spell = nullptr;
                        it->second.warlock85090PreShards = 0;
                    }
                }
                if (consumedShard)
                    player->AddItem(6265u, 1u);
            }

            // ---- 10. Druid (85091..85100) ----
            else if (sid == 84124u && IsGlyphActive(player, 85094u))
            {
                // 85094 枯木逢春雕文 (Wave-2 3x scale): heal live Treants to 100% HP, double volley speed & +30% dmg for 15s (was 8s)
                sPage4EffectState->TriggerDruidTreantFrenzy(player, 15000u);
            }
            else if (baseSid == 48505u && IsGlyphActive(player, 85095u))
            {
                // 85095 聚焦星落雕文 (Starfall): +15s CD, focused star burst on main target via 85484
                player->GetSpellHistory()->ModifyCooldown(sid, 15000);
                Unit* starTarget = target ? target : player->GetVictim();
                if (starTarget && starTarget->IsAlive())
                {
                    uint32 const burst = uint32(std::max(0, player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_ARCANE)) * 0.45f + 420u);
                    DealGlyphSubDamage(player, starTarget, 85484u, IsPvpTarget(player, starTarget) ? (burst * 70u / 100u) : burst);
                }
            }
            else if ((baseSid == 16979u || baseSid == 49376u) && IsGlyphActive(player, 85097u))
            {
                // 85097 野性连扑雕文 (Feral Charge): -6s CD
                player->GetSpellHistory()->ModifyCooldown(sid, -6000);
            }
            else if (baseSid == 22568u && IsGlyphActive(player, 85098u))
            {
                // 85098 控能撕咬雕文 (Ferocious Bite): post-TakePower refund of ONLY extra energy spent above base 35 at 5 CP!
                uint8 preCp = 0;
                uint32 preEnergy = 0;
                bool validSnap = false;
                {
                    std::lock_guard<std::mutex> lock(sGlyphMutex);
                    auto it = sGlyphStates.find(guidLow);
                    if (it != sGlyphStates.end() && it->second.druid85098SnapMs != 0
                        && getMSTimeDiff(it->second.druid85098SnapMs, now) <= 2000u)
                    {
                        preCp = it->second.druid85098PreComboPts;
                        preEnergy = it->second.druid85098PreEnergy;
                        it->second.druid85098SnapMs = 0;
                        validSnap = true;
                    }
                }
                if (validSnap && preCp >= 5u)
                {
                    uint32 const postEnergy = player->GetPower(POWER_ENERGY);
                    uint32 const totalSpent = (preEnergy > postEnergy) ? (preEnergy - postEnergy) : 0u;
                    uint32 const baseCost = static_cast<uint32>(std::max(0, spell->GetPowerCost()));
                    if (totalSpent > baseCost)
                    {
                        uint32 const extraSpent = std::min<uint32>(30u, totalSpent - baseCost);
                        if (extraSpent > 0)
                            player->ModifyPower(POWER_ENERGY, static_cast<int32>(extraSpent));
                    }
                }
            }
            else if (baseSid == 48438u && IsGlyphActive(player, 85100u))
            {
                // 85100 急生野性雕文 (Wild Growth): heal 2 extra allies at 75%/56% decay (5s duration in OnCalcMaxDuration)
                Unit* center = target ? target : player;
                std::list<Unit*> allies;
                FindNearbyAllies(player, center, 15.0f, 2u, target, allies);
                uint32 const baseHeal = uint32(std::max(0, player->SpellBaseHealingBonusDone(SPELL_SCHOOL_MASK_NATURE)) * 0.45f + 650u);
                uint32 hop = 0;
                for (Unit* ally : allies)
                {
                    uint32 const scaled = (hop == 0) ? (baseHeal * 75u / 100u) : (baseHeal * 56u / 100u);
                    DealGlyphSubHeal(player, ally, scaled);
                    ++hop;
                }
            }
        }

        void OnCalcMaxDuration(Aura const* aura, int32& maxDuration) override
        {
            // P0 Guard: strictly reject non-UNIT auras (DynObjAura triggers ASSERT in GetUnitOwner!)
            if (!aura || maxDuration <= 0 || aura->GetType() != UNIT_AURA_TYPE)
                return;
            SpellInfo const* info = aura->GetSpellInfo();
            if (!info)
                return;

            uint32 const sid = info->Id;
            uint32 const baseSid = GetBaseSpellId(info);
            // Fast-path filter before any ObjectAccessor lookup: only touch the 7 modified duration aura families
            bool const relevant = (baseSid == 2565u || baseSid == 19574u || baseSid == 1943u
                || baseSid == 14914u || baseSid == 48438u
                || sid == 82324u || sid == 82322u || sid == 82542u || sid == 82544u);
            if (!relevant)
                return;

            WorldObject const* owner = aura->GetOwner();
            if (!owner || !owner->FindMap())
                return;
            Player* caster = ObjectAccessor::GetPlayer(*owner, aura->GetCasterGUID());
            if (!caster || !caster->IsInWorld())
                return;

            // 85010 反伤铁壁雕文: Shield Block +2s duration
            if (baseSid == 2565u && IsGlyphActive(caster, 85010u))
                maxDuration += 2000;
            // 85025 巨兽狂怒雕文: Bestial Wrath -3s duration
            else if (baseSid == 19574u && IsGlyphActive(caster, 85025u))
                maxDuration = std::max<int32>(3000, maxDuration - 3000);
            // 85036 催命割裂雕文: Rupture -4s duration
            else if (baseSid == 1943u && IsGlyphActive(caster, 85036u))
                maxDuration = std::max<int32>(2000, maxDuration - 4000);
            // 85042 焚罪火海雕文: Holy Fire duration halved
            else if (baseSid == 14914u && IsGlyphActive(caster, 85042u))
                maxDuration = std::max<int32>(2000, maxDuration / 2);
            // 85056 碎盾反震雕文: Blood Shield capped to 5s
            else if ((sid == 82324u || sid == 82322u) && IsGlyphActive(caster, 85056u))
                maxDuration = std::min<int32>(maxDuration, 5000);
            // 85096 极速蚀变雕文: Eclipse (82542/82544) -4s duration
            else if ((sid == 82542u || sid == 82544u) && IsGlyphActive(caster, 85096u))
                maxDuration = std::max<int32>(4000, maxDuration - 4000);
            // 85100 急生野性雕文: Wild Growth duration shortened to 5s
            else if (baseSid == 48438u && IsGlyphActive(caster, 85100u))
                maxDuration = std::min<int32>(maxDuration, 5000);
        }
    };

    // Shared engine-level spell_proc AuraScript for confirmed melee-hit victim glyphs (85004/85010/85054/85062).
    // Bound via spell_proc (ProcFlags = 40 [taken melee auto/ability], HitMask = 3 [Normal|Crit]) so:
    //   - NEVER fires on Miss, Dodge, Parry, Evade, or Immune;
    //   - NEVER fires on periodic / magic / ranged split-damage transfers (checks attacker melee range & DmgClass!).
    class spell_page4_glyph_melee_hit_proc : public AuraScript
    {
        PrepareAuraScript(spell_page4_glyph_melee_hit_proc);

        bool CheckProc(ProcEventInfo& eventInfo)
        {
            if (sInGlyphDerivedEffect)
                return false;
            Player* victim = GetUnitOwner() ? GetUnitOwner()->ToPlayer() : nullptr;
            Unit* attacker = eventInfo.GetActor();
            DamageInfo* dInfo = eventInfo.GetDamageInfo();
            if (!victim || !victim->IsAlive() || !attacker || attacker == victim
                || !attacker->IsAlive() || victim->IsFriendlyTo(attacker) || !dInfo || dInfo->GetDamage() == 0)
                return false;
            // Reject split-damage / non-melee spell transfers (e.g. Soul Link / Blessing of Sacrifice / DoT splits)
            if (SpellInfo const* atkSpell = dInfo->GetSpellInfo())
            {
                if (atkSpell->DmgClass != SPELL_DAMAGE_CLASS_MELEE)
                    return false;
            }
            if (dInfo->GetDamageType() != DIRECT_DAMAGE && dInfo->GetDamageType() != SPELL_DIRECT_DAMAGE)
                return false;
            if (!attacker->IsWithinMeleeRange(victim))
                return false;
            return IsGlyphActive(victim, GetId());
        }

        void HandleProc(ProcEventInfo& eventInfo)
        {
            PreventDefaultAction();
            Player* victim = GetUnitOwner() ? GetUnitOwner()->ToPlayer() : nullptr;
            Unit* attacker = eventInfo.GetActor();
            DamageInfo* dInfo = eventInfo.GetDamageInfo();
            if (!victim || !attacker || !dInfo || dInfo->GetDamage() == 0)
                return;

            uint32 const glyphId = GetId();
            uint32 const damage = dInfo->GetDamage();

            if (glyphId == 85004u && ConsumePlayerGlyphIcd(victim, 85004u, 1500u))
            {
                std::list<Unit*> enemies;
                FindNearbyEnemies(victim, victim, 6.0f, 3u, nullptr, enemies);
                if (enemies.empty())
                {
                    uint32 const ref = CapReflectDamage(victim, damage * 25u / 100u);
                    DealGlyphSubDamage(victim, attacker, 85303u, ref);
                }
                else
                {
                    uint32 const totalCapped = CapReflectDamage(victim, (damage * 25u / 100u) * static_cast<uint32>(enemies.size()));
                    uint32 const perTarget = totalCapped / static_cast<uint32>(enemies.size());
                    if (perTarget > 0)
                        for (Unit* e : enemies)
                            DealGlyphSubDamage(victim, e, 85303u, perTarget);
                }
            }
            else if (glyphId == 85010u && victim->HasAura(2565u) && ConsumePlayerGlyphIcd(victim, 85010u, 1000u))
            {
                uint32 const ref = CapReflectDamage(victim, victim->GetShieldBlockValue() * 35u / 100u);
                DealGlyphSubDamage(victim, attacker, 85308u, ref);
            }
            else if (glyphId == 85054u
                && victim->getClass() == CLASS_DEATH_KNIGHT
                && victim->HasAura(Page4Talents::Page4SpellIds::DK_PASSIVE_AURA_IDS[0])
                && victim->GetPower(POWER_RUNIC_POWER) >= 150
                && ConsumePlayerGlyphIcd(victim, 85054u, 6000u))
            {
                // 85054 白骨护甲雕文: confirmed melee hit in Necro stance -> spend 15 RP, knockback non-boss + micro bone shield
                victim->ModifyPower(POWER_RUNIC_POWER, -150);
                if (!IsBossUnit(attacker) && attacker->IsAlive() && attacker->IsWithinDistInMap(victim, 8.0f))
                    attacker->KnockbackFrom(victim->GetPositionX(), victim->GetPositionY(), 8.0f, 4.0f);
                ScopedDerivedEffectGuard guard;
                sPage4EffectState->ApplyDk85054MicroShield(victim);
            }
            else if (glyphId == 85062u
                && victim->HasAura(Page4Talents::Page4SpellIds::SHAMAN_SELF_EARTH_SHIELD)
                && ConsumePlayerGlyphIcd(victim, 85062u, 1500u))
            {
                // 85062 大地反刺雕文 (Wave-2 3x scale): 45% reflect (under 3% MaxHP/s cap) + 5% base mana (was 20% + 2%)
                uint32 const ref = CapReflectDamage(victim, damage * 45u / 100u);
                DealGlyphSubDamage(victim, attacker, 85422u, ref);
                victim->ModifyPower(POWER_MANA, static_cast<int32>(victim->GetCreateMana() * 5u / 100u));
            }
        }

        void Register() override
        {
            DoCheckProc += AuraCheckProcFn(spell_page4_glyph_melee_hit_proc::CheckProc);
            OnProc += AuraProcFn(spell_page4_glyph_melee_hit_proc::HandleProc);
        }
    };

    // Shared engine-level spell_proc AuraScript for confirmed attacker melee auto-attack hits (85024 Hunter, 85088 Warlock bound pet).
    // Bound via spell_proc (ProcFlags = 4 [PROC_FLAG_DONE_MELEE_AUTO_ATTACK], HitMask = 3 [Normal|Crit]) so:
    //   - NEVER fires on Miss, Dodge, Parry, or split-damage transfers!
    class spell_page4_glyph_melee_done_proc : public AuraScript
    {
        PrepareAuraScript(spell_page4_glyph_melee_done_proc);

        bool CheckProc(ProcEventInfo& eventInfo)
        {
            if (sInGlyphDerivedEffect)
                return false;
            Unit* ownerUnit = GetUnitOwner();
            Unit* target = eventInfo.GetActionTarget();
            DamageInfo* dInfo = eventInfo.GetDamageInfo();
            if (!ownerUnit || !ownerUnit->IsAlive() || !target || target == ownerUnit
                || ownerUnit->IsFriendlyTo(target) || !dInfo || dInfo->GetDamage() == 0)
                return false;
            if (dInfo->GetDamageType() != DIRECT_DAMAGE || dInfo->GetSpellInfo() != nullptr)
                return false;

            uint32 const glyphId = GetId();
            if (glyphId == 85024u)
            {
                Player* plr = ownerUnit->ToPlayer();
                return plr && IsGlyphActive(plr, 85024u);
            }
            if (glyphId == 85088u)
            {
                if (!ownerUnit->IsPet())
                    return false;
                Player* wl = ownerUnit->GetOwner() ? ownerUnit->GetOwner()->ToPlayer() : nullptr;
                if (!wl || !wl->IsInWorld() || wl->FindMap() != ownerUnit->FindMap())
                    return false;
                GlyphPlayerState const snap = CopyGlyphState(wl->GetGUID().GetCounter());
                return snap.warlock85088TicksLeft > 0
                    && snap.warlock85088PetGuid == ownerUnit->GetGUID()
                    && IsGlyphActive(wl, 85088u);
            }
            return false;
        }

        void HandleProc(ProcEventInfo& eventInfo)
        {
            PreventDefaultAction();
            Unit* ownerUnit = GetUnitOwner();
            Unit* target = eventInfo.GetActionTarget();
            DamageInfo* dInfo = eventInfo.GetDamageInfo();
            if (!ownerUnit || !target || !dInfo || dInfo->GetDamage() == 0)
                return;

            uint32 const glyphId = GetId();
            if (glyphId == 85024u)
            {
                if (Player* plr = ownerUnit->ToPlayer())
                {
                    // 85024 共生兽血雕文 (Wave-2 3x scale): 6% Pet MaxHP heal (was 2%) on 1.5s ICD
                    if (ConsumePlayerGlyphIcd(plr, 85024u, 1500u))
                    {
                        if (Pet* pet = plr->GetPet())
                            if (pet->IsAlive())
                                DealGlyphSubHeal(plr, pet, pet->GetMaxHealth() * 6u / 100u);
                    }
                }
            }
            else if (glyphId == 85088u && ownerUnit->IsPet())
            {
                if (Player* wl = ownerUnit->GetOwner() ? ownerUnit->GetOwner()->ToPlayer() : nullptr)
                {
                    // 85088 暴走魔仆雕文 (Wave-2 3x scale): 90% cleave on up to 3 enemies (was 60% on 2)
                    if (ConsumePlayerGlyphIcd(wl, 85088u, 1000u))
                    {
                        std::list<Unit*> enemies;
                        FindNearbyEnemies(wl, target, 6.0f, 3u, target, enemies);
                        for (Unit* e : enemies)
                            DealGlyphSubDamage(wl, e, 85466u, dInfo->GetDamage() * 90u / 100u);
                    }
                }
            }
        }

        void Register() override
        {
            DoCheckProc += AuraCheckProcFn(spell_page4_glyph_melee_done_proc::CheckProc);
            OnProc += AuraProcFn(spell_page4_glyph_melee_done_proc::HandleProc);
        }
    };
}

void AddSC_mod_page4_glyph_effects()
{
    using namespace Page4Glyphs;
    new Page4GlyphPlayerScript();
    new Page4GlyphUnitScript();
    new Page4GlyphAllSpellScript();
    RegisterSpellScript(spell_page4_glyph_melee_hit_proc);
    RegisterSpellScript(spell_page4_glyph_melee_done_proc);
}
