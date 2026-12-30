/*
 * Soulcore Page 4 Talents — Exclusive Summon Creature Scripts (83901 / 83902)
 *
 * Verified core pattern references (read-only against soulcore-full/core):
 *   - core/src/server/scripts/Pet/pet_dk.cpp:72,573                  (ScriptedAI / RegisterCreatureAI)
 *   - core/src/server/scripts/Pet/pet_shaman.cpp:45,148              (ScriptedAI / RegisterCreatureAI)
 *   - core/src/server/game/Spells/SpellDefines.h:156,216             (TRIGGERED_DISALLOW_PROC_EVENTS)
 *   - core/src/server/game/Grids/Notifiers/GridNotifiers.h:998-1008  (AnyFriendlyUnitInObjectRangeCheck)
 *
 * RED LINES & FAIL-CLOSED POLICY:
 *   - 83901: strictly NO taunt, NO trinket/affix procs (TRIGGERED_DISALLOW_PROC_EVENTS).
 *            2.0s Shadow Bolt volley (sub-spell 83911, allocated per #1158); single tunable
 *            scale constant DkNecromancer::FROSTBONE_LORD_VOLLEY_DMG_SCALE (1.0) overrides
 *            DBC placeholder base damage via AddSpellBP0 (dummy calibration deferred:
 *            1-min dummy share <= 7%, 5s burst <= +10%).
 *            Runtime still fails closed via IsRegisteredSpell() if Spell.dbc lacks 83911.
 *   - 83902: strictly NO taunt (original 15352 group taunt completely stripped; ZERO
 *            reference to forbidden spell in executable code).
 *            Every 3s grants up to 5 group/raid allies within 15 yd a 6% MaxHP earth micro-shield
 *            (sub-spell 83912, allocated per #1158; CastCustomSpell overrides DBC 0 with 6% MaxHP).
 *            25% damage split (PVP 12.5%) is wired in Page4TalentEffects.cpp UnitScript::OnDamage.
 *            Runtime still fails closed via IsRegisteredSpell() if Spell.dbc lacks 83912.
 */

#include "Page4TalentSummons.h"

#include "Cell.h"
#include "CellImpl.h"
#include "CreatureScript.h"
#include "GridNotifiers.h"
#include "GridNotifiersImpl.h"
#include "ObjectAccessor.h"
#include "Page4GlyphEffects.h"
#include "Page4TalentCoefficients.h"
#include "Page4TalentEffects.h"
#include "Player.h"
#include "ScriptedCreature.h"
#include "SpellDefines.h"
#include "SpellMgr.h"

#include <algorithm>
#include <cmath>
#include <list>
#include <vector>

static_assert(Page4Talents::PAGE4_SUMMON_83901_SHADOW_BOLT_SPELL_ID == Page4Talents::Page4SpellIds::DK_SUMMON_83901_SHADOW_BOLT,
    "83911 parity between Page4TalentSummons.h and Page4TalentEffects.h");
static_assert(Page4Talents::PAGE4_SUMMON_83902_MICRO_SHIELD_SPELL_ID == Page4Talents::Page4SpellIds::SHAMAN_SUMMON_83902_MICRO_SHIELD,
    "83912 parity between Page4TalentSummons.h and Page4TalentEffects.h");
static_assert(Page4Talents::PAGE4_SUMMON_83903_BRAMBLE_THORN_SPELL_ID == Page4Talents::Page4SpellIds::DRUID_SUMMON_83903_BRAMBLE_THORN,
    "83913 parity between Page4TalentSummons.h and Page4TalentEffects.h");

namespace
{
    enum Page4SummonEvents
    {
        EVENT_SHADOW_BOLT_VOLLEY   = 1,
        EVENT_EARTH_MICRO_SHIELD   = 2,
        EVENT_BRAMBLE_THORN_VOLLEY = 3
    };
}

// ============================================================================
// 83901 — 精锐骸骨法师 (83024 霜骸领主召唤 x2，驻场 18s，2.0s 齐射暗影箭)
// ============================================================================
struct npc_page4_dk_elite_skeletal_mage : public ScriptedAI
{
    static_assert(!Page4Talents::DkNecromancer::FROSTBONE_LORD_ALLOW_TAUNT,
        "83901 Elite Skeletal Mage MUST NOT taunt");
    static_assert(!Page4Talents::DkNecromancer::FROSTBONE_LORD_ALLOW_PROCS,
        "83901 Elite Skeletal Mage MUST NOT trigger trinket/affix procs");

    explicit npc_page4_dk_elite_skeletal_mage(Creature* creature) : ScriptedAI(creature) { }

    void IsSummonedBy(WorldObject* summoner) override
    {
        me->SetReactState(REACT_PASSIVE);
        _events.Reset();
        _events.ScheduleEvent(
            EVENT_SHADOW_BOLT_VOLLEY,
            Milliseconds(Page4Talents::DkNecromancer::FROSTBONE_LORD_VOLLEY_INTERVAL_MS));

        if (Player* dk = summoner ? summoner->ToPlayer() : nullptr)
        {
            if (dk->HasAura(85053u))
            {
                uint32 const scaledHp = std::max<uint32>(1u, static_cast<uint32>(me->GetMaxHealth() * 65u / 100u));
                me->SetMaxHealth(scaledHp);
                me->SetHealth(scaledHp);
            }
            sPage4EffectState->RegisterFrostboneSummon(dk, me->GetGUID());
        }
    }

    void SelectOwnerTarget()
    {
        Unit* owner = me->GetOwner();
        if (!owner || !owner->IsPlayer())
            return;

        Unit* current = me->GetVictim();
        if (current && current->IsAlive() && me->IsValidAttackTarget(current))
            return;

        Player* dk = owner->ToPlayer();
        Unit* preferred = dk->GetVictim();
        if (!preferred || !me->IsValidAttackTarget(preferred))
            preferred = dk->GetSelectedUnit();

        if (preferred && preferred->IsAlive() && me->IsValidAttackTarget(preferred))
            ScriptedAI::AttackStartCaster(preferred, 30.0f);
    }

    void UpdateAI(uint32 diff) override
    {
        if (!me->IsAlive())
            return;

        SelectOwnerTarget();
        _events.Update(diff);

        while (uint32 const eventId = _events.ExecuteEvent())
        {
            if (eventId != EVENT_SHADOW_BOLT_VOLLEY)
                continue;

            Unit* victim = me->GetVictim();
            if (victim && victim->IsAlive() && me->IsValidAttackTarget(victim))
            {
                // #1158 已分配零 proc 暗影箭齐射子法术 83911；若暂存 DBC 未构建加载仍 fail-closed 空转。
                // 伤害覆盖关系：DBC 槽 0 占位值（49895 模板 442+1=443）在此读取后乘以单一可调常量
                // FROSTBONE_LORD_VOLLEY_DMG_SCALE（默认 1.0），经 AddSpellBP0 (SPELLVALUE_BASE_POINT0,
                // Spell.cpp:8976) 覆写生效；木桩验收线为 1 分钟总伤占比 <= 7%、并入 5s 爆发 <= +10%。
                uint32 const shadowBoltSpellId = Page4Talents::PAGE4_SUMMON_83901_SHADOW_BOLT_SPELL_ID;
                if (Page4Talents::Page4EffectStateMgr::IsRegisteredSpell(shadowBoltSpellId))
                {
                    if (SpellInfo const* spellInfo = sSpellMgr->GetSpellInfo(shadowBoltSpellId))
                    {
                        CastSpellExtraArgs args(TRIGGERED_DISALLOW_PROC_EVENTS);
                        int32 const baseDmg = spellInfo->Effects[EFFECT_0].CalcValue(me);
                        double ownerSpBonus = 0.0;
                        if (Player* dk = me->GetOwner() ? me->GetOwner()->ToPlayer() : nullptr)
                        {
                            Page4Talents::Page4RuntimeCoefficients const& coeffs = Page4Talents::GetRuntimeCoefficients();
                            double const effSp = static_cast<double>(std::max(0, dk->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_SHADOW)))
                                + std::max(0.0f, dk->GetStat(STAT_STRENGTH)) * coeffs.dkStrToSpRatio;
                            ownerSpBonus = effSp * 0.12;
                        }
                        int32 const scaledDmg = static_cast<int32>(std::lround(
                            (static_cast<double>(baseDmg) + ownerSpBonus) * Page4Talents::DkNecromancer::FROSTBONE_LORD_VOLLEY_DMG_SCALE));
                        if (scaledDmg > 0)
                            args.AddSpellBP0(scaledDmg);
                        me->CastSpell(victim, shadowBoltSpellId, args);
                    }
                }
            }

            _events.ScheduleEvent(
                EVENT_SHADOW_BOLT_VOLLEY,
                Milliseconds(Page4Talents::DkNecromancer::FROSTBONE_LORD_VOLLEY_INTERVAL_MS));
        }
    }

private:
    EventMap _events;
};

// ============================================================================
// 83902 — 灵界精锐土元 (83228 灵界精锐土元守护召唤 x1，驻场 15s，强制禁嘲讽)
// ============================================================================
struct npc_page4_shaman_spirit_earth_elem : public ScriptedAI
{
    static_assert(!Page4Talents::ShamanEarthwarden::SPIRIT_EARTH_ELEM_ALLOW_TAUNT,
        "83902 Spirit Elite Earth Elemental MUST NOT taunt");

    explicit npc_page4_shaman_spirit_earth_elem(Creature* creature) : ScriptedAI(creature) { }

    void IsSummonedBy(WorldObject* summoner) override
    {
        _events.Reset();
        _events.ScheduleEvent(
            EVENT_EARTH_MICRO_SHIELD,
            Milliseconds(Page4Talents::ShamanEarthwarden::SPIRIT_EARTH_ELEM_SHIELD_INTERVAL_MS));

        if (Player* shaman = summoner ? summoner->ToPlayer() : nullptr)
        {
            // Wave-2 3x scale: Glyph 85064 (岩灵合璧雕文) boosts Spirit Earth Elemental MaxHP by +40%
            if (Page4Glyphs::IsGlyphActive(shaman, 85064u))
            {
                uint32 const boostedHp = std::max<uint32>(1u, static_cast<uint32>(me->GetMaxHealth() * 140u / 100u));
                me->SetMaxHealth(boostedHp);
                me->SetHealth(boostedHp);
            }
            sPage4EffectState->RegisterEarthElemSummon(shaman, me->GetGUID());
            if (Unit* target = shaman->GetSelectedUnit())
            {
                if (me->IsValidAttackTarget(target))
                    AttackStart(target);
            }
        }
    }

    void PulseEarthMicroShield()
    {
        Unit* ownerUnit = me->GetOwner();
        Player* owner = ownerUnit ? ownerUnit->ToPlayer() : nullptr;
        if (!owner || !owner->IsInWorld())
            return;

        float const radius = static_cast<float>(
            Page4Talents::ShamanEarthwarden::SPIRIT_EARTH_ELEM_SHIELD_RADIUS_YARDS);
        std::size_t const maxTargets =
            Page4Talents::ShamanEarthwarden::SPIRIT_EARTH_ELEM_SHIELD_MAX_TARGETS;

        std::list<Unit*> candidates;
        Acore::AnyFriendlyUnitInObjectRangeCheck check(me, me, radius, true);
        Acore::UnitListSearcher<Acore::AnyFriendlyUnitInObjectRangeCheck> searcher(me, candidates, check);
        Cell::VisitObjects(me, searcher, radius);

        std::vector<Player*> eligible;
        eligible.reserve(candidates.size());
        for (Unit* unit : candidates)
        {
            Player* ally = unit ? unit->ToPlayer() : nullptr;
            if (!ally || !ally->IsAlive())
                continue;

            bool const isPartyOrSelf = (ally == owner)
                || (owner->GetGroup() && ally->IsInRaidWith(owner));
            if (isPartyOrSelf)
                eligible.push_back(ally);
        }

        if (eligible.empty())
            return;

        // Deterministic sort: lowest health percentage first, then GUID ascending.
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

        // #1158 已分配 SPELL_AURA_SCHOOL_ABSORB 微盾子法术 83912；若暂存 DBC 未构建加载仍 fail-closed 空转。
        // 吸收量覆盖关系：DBC 槽 0 BasePoints=0/DieSides=0，此处按目标 MaxHP * 6% 计算 shieldAmount
        // 并经 CastCustomSpell (SPELLVALUE_BASE_POINT0, Unit.cpp:1492-1501 -> Spell.cpp:8976) 完全覆写。
        uint32 const microShieldSpellId = Page4Talents::PAGE4_SUMMON_83902_MICRO_SHIELD_SPELL_ID;
        if (!Page4Talents::Page4EffectStateMgr::IsRegisteredSpell(microShieldSpellId))
            return;

        for (Player* ally : eligible)
        {
            int32 shieldAmount = static_cast<int32>(
                Page4Talents::ComputeSpiritEarthElemMicroShieldAmount(ally->GetMaxHealth()));
            if (shieldAmount <= 0)
                continue;
            me->CastCustomSpell(ally, microShieldSpellId, &shieldAmount, nullptr, nullptr, true);
        }
    }

    void UpdateAI(uint32 diff) override
    {
        if (!me->IsAlive())
            return;

        _events.Update(diff);
        while (uint32 const eventId = _events.ExecuteEvent())
        {
            if (eventId == EVENT_EARTH_MICRO_SHIELD)
            {
                PulseEarthMicroShield();
                _events.ScheduleEvent(
                    EVENT_EARTH_MICRO_SHIELD,
                    Milliseconds(Page4Talents::ShamanEarthwarden::SPIRIT_EARTH_ELEM_SHIELD_INTERVAL_MS));
            }
        }

        if (!UpdateVictim())
            return;

        DoMeleeAttackIfReady();
    }

private:
    EventMap _events;
};

// ============================================================================
// 83903 — 远古树卫 (84121 呼唤远古树卫 / 84123 世界树化身召唤，驻场 18s，强制禁嘲讽+禁二次 proc)
// ============================================================================
struct npc_page4_druid_ancient_treant : public ScriptedAI
{
    static_assert(!Page4Talents::DruidGrovekeeper::ANCIENT_TREANT_ALLOW_TAUNT,
        "83903 Ancient Grove Guardian MUST NOT taunt");
    static_assert(!Page4Talents::DruidGrovekeeper::ANCIENT_TREANT_ALLOW_PROCS,
        "83903 Ancient Grove Guardian MUST NOT trigger trinket/affix procs");

    explicit npc_page4_druid_ancient_treant(Creature* creature) : ScriptedAI(creature) { }

    void IsSummonedBy(WorldObject* summoner) override
    {
        me->SetReactState(REACT_PASSIVE);
        _events.Reset();
        _events.ScheduleEvent(
            EVENT_BRAMBLE_THORN_VOLLEY,
            Milliseconds(Page4Talents::DruidGrovekeeper::ANCIENT_TREANT_VOLLEY_INTERVAL_MS));

        if (Player* druid = summoner ? summoner->ToPlayer() : nullptr)
        {
            // Glyph 85091 (双生树灵雕文): Ancient Treant max health reduced by 35%
            if (Page4Glyphs::IsGlyphActive(druid, 85091u))
            {
                uint32 const scaledHp = std::max<uint32>(1u, static_cast<uint32>(me->GetMaxHealth() * 65u / 100u));
                me->SetMaxHealth(scaledHp);
                me->SetHealth(scaledHp);
            }
            sPage4EffectState->RegisterAncientTreantSummon(druid, me->GetGUID());
        }
    }

    void SelectOwnerTarget()
    {
        Unit* owner = me->GetOwner();
        if (!owner || !owner->IsPlayer())
            return;

        Unit* current = me->GetVictim();
        if (current && current->IsAlive() && me->IsValidAttackTarget(current))
            return;

        Player* druid = owner->ToPlayer();
        Unit* preferred = druid->GetVictim();
        if (!preferred || !me->IsValidAttackTarget(preferred))
            preferred = druid->GetSelectedUnit();

        if (preferred && preferred->IsAlive() && me->IsValidAttackTarget(preferred))
            ScriptedAI::AttackStartCaster(preferred, 30.0f);
    }

    void UpdateAI(uint32 diff) override
    {
        if (!me->IsAlive())
            return;

        SelectOwnerTarget();
        _events.Update(diff);

        while (uint32 const eventId = _events.ExecuteEvent())
        {
            if (eventId != EVENT_BRAMBLE_THORN_VOLLEY)
                continue;

            Unit* victim = me->GetVictim();
            if (victim && victim->IsAlive() && me->IsValidAttackTarget(victim))
            {
                uint32 const thornSpellId = Page4Talents::PAGE4_SUMMON_83903_BRAMBLE_THORN_SPELL_ID;
                if (Page4Talents::Page4EffectStateMgr::IsRegisteredSpell(thornSpellId))
                {
                    if (SpellInfo const* spellInfo = sSpellMgr->GetSpellInfo(thornSpellId))
                    {
                        double mult = Page4Talents::DruidGrovekeeper::TREANT_THORN_DMG_SCALE;
                        double ownerSpBonus = 0.0;
                        if (Player* druid = me->GetOwner() ? me->GetOwner()->ToPlayer() : nullptr)
                        {
                            ownerSpBonus = static_cast<double>(std::max(0, druid->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_NATURE)))
                                * Page4Talents::DruidGrovekeeper::TREANT_OWNER_SP_COEFF;
                            uint8 phalanxRank = 0;
                            if (Page4Talents::Page4EffectStateMgr::CheckEffectGuard(druid, CLASS_DRUID, 1107, phalanxRank)
                                && phalanxRank <= Page4Talents::DruidGrovekeeper::GROVE_PHALANX_TREANT_BONUS.size())
                            {
                                mult *= (1.0 + Page4Talents::DruidGrovekeeper::GROVE_PHALANX_TREANT_BONUS[phalanxRank - 1]);
                            }
                            if (druid->HasAura(Page4Talents::Page4SpellIds::DRUID_AVATAR_NORDRASSIL))
                                mult *= (1.0 + Page4Talents::DruidGrovekeeper::AVATAR_NATURE_DMG_BONUS);
                            // Wave-2 3x scale: Glyph 85094 (枯木逢春雕文) frenzy grants +30% thorn damage in addition to 2x volley speed!
                            if (sPage4EffectState->IsDruidTreantFrenzyActive(druid->GetGUID().GetCounter()))
                                mult *= 1.30;
                            // Glyph 85091 (双生树灵雕文): primary Treant keeps 100%, companion sapling strictly capped at 40%
                            if (sPage4EffectState->IsDruidSaplingSummon(druid->GetGUID().GetCounter(), me->GetGUID()))
                                mult *= 0.40;
                        }

                        CastSpellExtraArgs args(TRIGGERED_DISALLOW_PROC_EVENTS);
                        int32 const baseDmg = spellInfo->Effects[EFFECT_0].CalcValue(me);
                        int32 const scaledDmg = static_cast<int32>(std::lround(
                            (static_cast<double>(baseDmg) + ownerSpBonus) * mult));
                        if (scaledDmg > 0)
                            args.AddSpellBP0(scaledDmg);
                        me->CastSpell(victim, thornSpellId, args);
                        if (Player* druid = me->GetOwner() ? me->GetOwner()->ToPlayer() : nullptr)
                            sPage4EffectState->OnDruidTreantThornHit(druid, victim);
                    }
                }
            }

            // Glyph 85094 (枯木逢春雕文): double volley speed (1000ms vs 2000ms) during 15s Ironbark frenzy
            uint32 nextIntervalMs = Page4Talents::DruidGrovekeeper::ANCIENT_TREANT_VOLLEY_INTERVAL_MS;
            if (Player* druid = me->GetOwner() ? me->GetOwner()->ToPlayer() : nullptr)
            {
                if (sPage4EffectState->IsDruidTreantFrenzyActive(druid->GetGUID().GetCounter()))
                    nextIntervalMs = std::max<uint32>(500u, nextIntervalMs / 2u);
            }
            _events.ScheduleEvent(EVENT_BRAMBLE_THORN_VOLLEY, Milliseconds(nextIntervalMs));
        }
    }

private:
    EventMap _events;
};

void AddSC_mod_page4_talent_summons()
{
    RegisterCreatureAI(npc_page4_dk_elite_skeletal_mage);
    RegisterCreatureAI(npc_page4_shaman_spirit_earth_elem);
    RegisterCreatureAI(npc_page4_druid_ancient_treant);
}
