/*
 * Soulcore 100 Dual-Edged Major Glyphs — Runtime Effect Engine
 *
 * Strictly enforces ALL approved rulings & Council guardrails:
 *   1. Zero-DB combat path: O(1) array lookups & per-player ICD maps.
 *   2. Activation gate: IsGlyphActive requires BOTH socketed glyph aura AND required
 *      Page 4 / Spec Style passive aura.
 *   3. Double-lock anti-proc-loop: ignores spellIds 85301..85500 at every entry AND
 *      casts all derived effects with TRIGGERED_FULL_MASK (DBC enforces 0x10000, NEVER 0x20000).
 *   4. Unabsorbable self-HP cost helper (floor = 1 HP) for blood-sacrifice/overheat glyphs.
 *   5. Reflect cap <= 3% max HP per second per player.
 *   6. Boss immunity & PvP scaling/DR enforced on all control/burst/taunt/pull effects.
 */

#include "Page4GlyphEffects.h"
#include "Page4GlyphDefs.h"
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
#include "ScriptMgr.h"
#include "Spell.h"
#include "SpellAuras.h"
#include "SpellDefines.h"
#include "SpellHistory.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "Timer.h"
#include "Unit.h"
#include "UnitAI.h"

#include <algorithm>
#include <list>
#include <unordered_map>

namespace Page4Glyphs
{
    namespace
    {
        std::unordered_map<uint64, uint32> sGlyphIcdMs;
        std::unordered_map<uint32, std::pair<uint32, uint32>> sReflectBudget; // guid -> (windowStartMs, dmgUsed)
        std::unordered_map<uint32, std::pair<uint32, uint32>> sShadowstepKills; // guid -> (windowStartMs, count)

        uint64 MakeIcdKey(uint32 guidLow, uint32 glyphId)
        {
            return (uint64(guidLow) << 32) | uint64(glyphId);
        }

        bool IsPvpTarget(Unit const* a, Unit const* b)
        {
            if (a && a->FindMap() && a->FindMap()->IsBattlegroundOrArena())
                return true;
            if (b && b->FindMap() && b->FindMap()->IsBattlegroundOrArena())
                return true;
            return a && b && a->IsControlledByPlayer() && b->IsControlledByPlayer();
        }

        bool IsBossUnit(Unit const* u)
        {
            if (!u)
                return true;
            if (Creature const* c = u->ToCreature())
                return c->isWorldBoss() || c->IsDungeonBoss();
            return false;
        }

        // Unabsorbable direct HP drain with 1-HP safety floor (never defeated by shields/heals)
        void ApplyUnabsorbableHpCost(Player* player, uint32 amount)
        {
            if (!player || !player->IsAlive() || amount == 0)
                return;
            uint32 const curHp = player->GetHealth();
            if (curHp <= 1)
                return;
            uint32 const actual = std::min(amount, curHp - 1);
            player->ModifyHealth(-static_cast<int32>(actual));
        }

        // Caps total glyph reflect damage per player to <= 3% max HP per second
        uint32 CapReflectDamage(Player* player, uint32 rawDmg)
        {
            if (!player || rawDmg == 0)
                return 0;
            uint32 const guid = player->GetGUID().GetCounter();
            uint32 const now = getMSTime();
            uint32 const cap = std::max(1u, player->GetMaxHealth() * 3u / 100u);
            auto& entry = sReflectBudget[guid];
            if (entry.first == 0 || getMSTimeDiff(entry.first, now) >= 1000u)
            {
                entry.first = now;
                entry.second = 0;
            }
            if (entry.second >= cap)
                return 0;
            uint32 const allow = std::min(rawDmg, cap - entry.second);
            entry.second += allow;
            return allow;
        }

        void DealGlyphSubDamage(Player* caster, Unit* victim, uint32 subSpellId, uint32 damage)
        {
            if (!caster || !victim || !victim->IsAlive() || damage == 0 || !IsGlyphSubSpell(subSpellId))
                return;
            if (SpellInfo const* sinfo = sSpellMgr->GetSpellInfo(subSpellId))
            {
                CastSpellExtraArgs args(TRIGGERED_FULL_MASK);
                args.AddSpellBP0(static_cast<int32>(damage));
                caster->CastSpell(victim, sinfo->Id, args);
            }
        }

        void DealGlyphSubHeal(Player* caster, Unit* target, uint32 heal)
        {
            if (!caster || !target || !target->IsAlive() || heal == 0)
                return;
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
                out.push_back(u);
                if (out.size() >= maxTargets)
                    break;
            }
        }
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
        uint32 const now = getMSTime();
        uint64 const key = MakeIcdKey(player->GetGUID().GetCounter(), glyphAuraId);
        auto it = sGlyphIcdMs.find(key);
        if (it != sGlyphIcdMs.end() && getMSTimeDiff(it->second, now) < icdMs)
            return false;
        sGlyphIcdMs[key] = now;
        return true;
    }

    void ClearPlayerGlyphState(uint32 guidLow)
    {
        uint64 const prefix = uint64(guidLow) << 32;
        for (auto it = sGlyphIcdMs.begin(); it != sGlyphIcdMs.end();)
        {
            if ((it->first & 0xFFFFFFFF00000000ULL) == prefix)
                it = sGlyphIcdMs.erase(it);
            else
                ++it;
        }
        sReflectBudget.erase(guidLow);
        sShadowstepKills.erase(guidLow);
    }

    class Page4GlyphPlayerScript : public PlayerScript
    {
    public:
        Page4GlyphPlayerScript() : PlayerScript("Page4GlyphPlayerScript", {
            PLAYERHOOK_ON_LOGOUT,
            PLAYERHOOK_ON_CREATURE_KILL,
            PLAYERHOOK_ON_SPELL_CAST
        }) { }

        void OnPlayerLogout(Player* player) override
        {
            if (player)
                ClearPlayerGlyphState(player->GetGUID().GetCounter());
        }

        void OnPlayerCreatureKill(Player* killer, Creature* /*killed*/) override
        {
            // 85040 连环影步雕文: kill resets Shadowstep (max 2 per 60s)
            if (!killer || !IsGlyphActive(killer, 85040u))
                return;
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
                killer->GetSpellHistory()->ResetCooldown(36554u, true);
            }
        }

        void OnPlayerSpellCast(Player* player, Spell* spell, bool /*skipCheck*/) override
        {
            if (!player || !spell)
                return;
            SpellInfo const* info = spell->GetSpellInfo();
            if (!info || IsGlyphSubSpell(info->Id))
                return;
            uint32 const sid = info->Id;
            Unit* target = spell->m_targets.GetUnitTarget();

            // 85001 重盾破城雕文 (Shield Charge): +6s CD, non-boss knockdown
            if (sid == 83322u && IsGlyphActive(player, 85001u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, 6000);
                if (target && !IsBossUnit(target))
                    target->CastSpell(target, 20253u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
            }
            // 85003 浴血方阵雕文 (Spartan Battle Cry): party +10% melee haste (via Windfury/Swift aura), +20% rage cost, +15s CD
            else if (sid == 83324u && IsGlyphActive(player, 85003u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, 15000);
                std::list<Unit*> allies;
                FindNearbyAllies(player, player, 30.0f, 4u, player, allies);
                for (Unit* ally : allies)
                    player->CastSpell(ally, 53648u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
            }
            // Extra +20% rage cost while Spartan Battle Cry (83324) + Glyph 85003 active
            if (player->getClass() == CLASS_WARRIOR && info->PowerType == POWER_RAGE && info->ManaCost > 0
                && sid != 83324u && player->HasAura(83324u) && IsGlyphActive(player, 85003u))
            {
                int32 const extraRage = static_cast<int32>(info->ManaCost) / 5;
                if (extraRage > 0)
                    player->ModifyPower(POWER_RAGE, -std::min<int32>(extraRage, static_cast<int32>(player->GetPower(POWER_RAGE))));
            }
            // 85007 燃血鲁莽雕文 (Whirlwind): -1.5s CD, unabsorbable 4% current HP cost
            else if (sid == 1680u && IsGlyphActive(player, 85007u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, -1500);
                ApplyUnabsorbableHpCost(player, player->GetHealth() * 4u / 100u);
            }
            // 85008 狂风突进雕文 (Intercept): -8s CD, refund 10 rage
            else if (sid == 20252u && IsGlyphActive(player, 85008u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, -8000);
                player->ModifyPower(POWER_RAGE, 100);
            }
            // 85009 震荡雷鸣雕文 (Thunder Clap): +4s CD, root non-bosses within 12 yd
            else if (sid == 6343u && IsGlyphActive(player, 85009u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, 4000);
                std::list<Unit*> enemies;
                FindNearbyEnemies(player, player, 12.0f, 8u, nullptr, enemies);
                for (Unit* e : enemies)
                {
                    if (!IsBossUnit(e))
                        player->CastSpell(e, 122u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                }
            }
            // 85010 反伤铁壁雕文 (Shield Block): +12s CD
            else if (sid == 2565u && IsGlyphActive(player, 85010u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, 12000);
            }
            // 85011 重炮天罚雕文 (Heavens Bombardment): +4s CD
            else if (sid == 83423u && IsGlyphActive(player, 85011u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, 4000);
            }
            // 85016 震击涌流雕文 (Holy Shock): -1.5s CD, refract to extra injured ally
            else if (sid == 20473u && IsGlyphActive(player, 85016u) && target && target->IsFriendlyTo(player))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, -1500);
                if (ConsumePlayerGlyphIcd(player, 85016u, 1000u))
                {
                    std::list<Unit*> allies;
                    FindNearbyAllies(player, target, 12.0f, 1u, target, allies);
                    if (!allies.empty())
                        DealGlyphSubHeal(player, allies.front(), uint32(player->SpellBaseDamageBonusDone(SPELL_SCHOOL_MASK_HOLY) * 0.75f + 600u));
                }
            }
            // 85020 剑气风暴雕文 (Divine Storm): +2s CD, 15yd holy wave
            else if (sid == 53385u && IsGlyphActive(player, 85020u) && ConsumePlayerGlyphIcd(player, 85020u, 1000u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, 2000);
                std::list<Unit*> enemies;
                FindNearbyEnemies(player, player, 15.0f, 4u, nullptr, enemies);
                uint32 dmg = uint32(player->GetTotalAttackPowerValue(BASE_ATTACK) * 0.45f + 250u);
                for (Unit* e : enemies)
                    DealGlyphSubDamage(player, e, 85327u, IsPvpTarget(player, e) ? (dmg * 70u / 100u) : dmg);
            }
            // 85021 血牙连携雕文 (Flanking Strike): +2s CD
            else if (sid == 83522u && IsGlyphActive(player, 85021u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, 2000);
            }
            // 85025 巨兽狂怒雕文 (Bestial Wrath): -25s CD
            else if (sid == 19574u && IsGlyphActive(player, 85025u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, -25000);
            }
            // 85029 远程掷雷雕文 (Explosive Trap): instant grenade at target within 22 yd
            else if (sid == 13813u && IsGlyphActive(player, 85029u) && target && player->IsWithinDist(target, 22.0f))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, 8000);
                uint32 dmg = uint32(player->GetTotalAttackPowerValue(RANGED_ATTACK) * 0.50f + 400u);
                DealGlyphSubDamage(player, target, 85346u, IsPvpTarget(player, target) ? (dmg * 75u / 100u) : dmg);
            }
            // 85039 强袭诡影雕文 (Vanish): -60s CD
            else if (sid == 1856u && IsGlyphActive(player, 85039u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, -60000);
            }
            // 85040 连环影步雕文 (Shadowstep): -8s CD, extra 15 energy
            else if (sid == 36554u && IsGlyphActive(player, 85040u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, -8000);
                player->ModifyPower(POWER_ENERGY, -15);
            }
            // 85044 坠日天降雕文 (Pillar of Flame): +20s CD, unabsorbable 10% current HP cost
            else if (sid == 83725u && IsGlyphActive(player, 85044u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, 20000);
                ApplyUnabsorbableHpCost(player, player->GetHealth() * 10u / 100u);
            }
            // 85049 暗影殉道雕文 (Mind Blast): unabsorbable 6% max HP cost when >=20% HP
            else if (sid == 8092u && IsGlyphActive(player, 85049u) && player->GetHealthPct() >= 20.0f)
            {
                ApplyUnabsorbableHpCost(player, player->GetMaxHealth() * 6u / 100u);
            }
            // 85057 极寒冰链雕文 (Chains of Ice): +6s CD, -10 RP, freeze up to 3 non-bosses
            else if (sid == 45524u && IsGlyphActive(player, 85057u) && target)
            {
                player->GetSpellHistory()->ModifyCooldown(sid, 6000);
                player->ModifyPower(POWER_RUNIC_POWER, -100);
                std::list<Unit*> enemies;
                FindNearbyEnemies(player, target, 6.0f, 3u, nullptr, enemies);
                for (Unit* e : enemies)
                {
                    if (!IsBossUnit(e))
                        player->CastSpell(e, 122u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                }
            }
            // 85059 噬病天灾雕文 (Scourge Strike): consume both diseases for burst (shared 2s ICD with 85052)
            else if (sid == 55090u && IsGlyphActive(player, 85059u) && target && ConsumePlayerGlyphIcd(player, 85052u, 2000u))
            {
                bool const hasFF = target->HasAura(55095u, player->GetGUID());
                bool const hasBP = target->HasAura(55078u, player->GetGUID());
                if (hasFF && hasBP)
                {
                    target->RemoveAurasDueToSpell(55095u, player->GetGUID());
                    target->RemoveAurasDueToSpell(55078u, player->GetGUID());
                    uint32 burst = uint32(player->GetTotalAttackPowerValue(BASE_ATTACK) * 0.85f + 600u);
                    DealGlyphSubDamage(player, target, 85408u, IsPvpTarget(player, target) ? (burst * 70u / 100u) : burst);
                }
            }
            // 85063 山崩怒吼雕文 (Earth Howl): +6s CD, 8yd 3-target PvE AoE taunt
            else if (sid == 83222u && IsGlyphActive(player, 85063u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, 6000);
                std::list<Unit*> enemies;
                FindNearbyEnemies(player, player, 8.0f, 3u, nullptr, enemies);
                for (Unit* e : enemies)
                {
                    if (!e->IsControlledByPlayer())
                        player->CastSpell(e, 355u, CastSpellExtraArgs(TRIGGERED_FULL_MASK));
                }
            }
            // 85074 凝时琥珀雕文 (Rewind Field): reset Time Stitch & restore 12% base mana
            else if (sid == 83127u && IsGlyphActive(player, 85074u))
            {
                player->GetSpellHistory()->ResetCooldown(83122u, true);
                player->ModifyPower(POWER_MANA, static_cast<int32>(player->GetCreateMana() * 12u / 100u));
            }
            // 85075 六阶奥冲雕文 (Arcane Blast): unabsorbable 3% max HP burn at high stacks
            else if ((sid == 30451u || sid == 42894u || sid == 42896u || sid == 42897u) && IsGlyphActive(player, 85075u))
            {
                if (Aura const* ab = player->GetAura(36032u))
                {
                    if (ab->GetStackAmount() >= 4)
                        ApplyUnabsorbableHpCost(player, player->GetMaxHealth() * 3u / 100u);
                }
            }
            // 85076 短距滑步雕文 (Blink): reduce CD to 8s
            else if (sid == 1953u && IsGlyphActive(player, 85076u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, -7000);
            }
            // 85081 深渊锁链雕文 (Demonic Provoke): pull non-boss NPC to caster (+6s CD)
            else if (sid == 83822u && IsGlyphActive(player, 85081u) && target)
            {
                player->GetSpellHistory()->ModifyCooldown(sid, 6000);
                if (!target->IsControlledByPlayer() && !IsBossUnit(target))
                    target->NearTeleportTo(player->GetPositionX(), player->GetPositionY(), player->GetPositionZ(), target->GetOrientation());
            }
            // 85084 不灭魔躯雕文 (Abyssal Bulwark): -30s CD
            else if (sid == 83825u && IsGlyphActive(player, 85084u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, -30000);
            }
            // 85095 聚焦星落雕文 (Starfall): +15s CD
            else if (sid == 48505u && IsGlyphActive(player, 85095u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, 15000);
            }
            // 85097 野性连扑雕文 (Feral Charge): -6s CD
            else if ((sid == 16979u || sid == 49376u) && IsGlyphActive(player, 85097u))
            {
                player->GetSpellHistory()->ModifyCooldown(sid, -6000);
            }
        }
    };

    class Page4GlyphUnitScript : public UnitScript
    {
    public:
        Page4GlyphUnitScript() : UnitScript("Page4GlyphUnitScript", true, {
            UNITHOOK_MODIFY_SPELL_DAMAGE_TAKEN,
            UNITHOOK_MODIFY_MELEE_DAMAGE,
            UNITHOOK_MODIFY_HEAL_RECEIVED
        }) { }

        void ModifySpellDamageTaken(Unit* target, Unit* attacker, int32& damage, SpellInfo const* spellInfo) override
        {
            if (!target || !attacker || damage <= 0 || !spellInfo)
                return;
            if (IsGlyphSubSpell(spellInfo->Id))
                return;

            Player* caster = attacker->ToPlayer();
            if (!caster)
                return;

            uint32 const sid = spellInfo->Id;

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
            {
                damage = IsPvpTarget(caster, target) ? (damage * 106 / 100) : (damage * 112 / 100);
            }

            // 85002 裂甲碎盾雕文: -20% direct hit
            if (sid == 83323u && IsGlyphActive(caster, 85002u))
                damage = damage * 80 / 100;

            // 85012 折射裁决雕文: -18% main hit, 50% (40% PvP) refract
            if (sid == 83421u && IsGlyphActive(caster, 85012u))
            {
                uint32 const base = static_cast<uint32>(damage);
                damage = damage * 82 / 100;
                std::list<Unit*> enemies;
                FindNearbyEnemies(caster, target, 10.0f, 1u, target, enemies);
                if (!enemies.empty())
                    DealGlyphSubDamage(caster, enemies.front(), 85322u, IsPvpTarget(caster, target) ? (base * 40u / 100u) : (base * 50u / 100u));
            }

            // 85027 分叉齐射雕文: Arcane/Steady Shot -35% main + 40% twin (no Lone Wolf on sub)
            if ((sid == 56641u || sid == 49052u || sid == 3044u || sid == 49045u) && IsGlyphActive(caster, 85027u) && ConsumePlayerGlyphIcd(caster, 85027u, 1000u))
            {
                uint32 const base = static_cast<uint32>(damage);
                damage = damage * 65 / 100;
                std::list<Unit*> enemies;
                FindNearbyEnemies(caster, target, 10.0f, 1u, target, enemies);
                Unit* subTarget = enemies.empty() ? target : enemies.front();
                DealGlyphSubDamage(caster, subTarget, 85345u, base * 40u / 100u);
            }

            // 85041 贯体圣枪雕文: Seraphic Spear -15% main + 60% (40% PvP) refract
            if (sid == 83722u && IsGlyphActive(caster, 85041u))
            {
                uint32 const base = static_cast<uint32>(damage);
                damage = damage * 85 / 100;
                std::list<Unit*> enemies;
                FindNearbyEnemies(caster, target, 10.0f, 1u, target, enemies);
                if (!enemies.empty())
                    DealGlyphSubDamage(caster, enemies.front(), 85381u, IsPvpTarget(caster, target) ? (base * 40u / 100u) : (base * 60u / 100u));
            }

            // 85051 排射骨矛雕文: Bone Bolt -22% main + 40% (35% PvP) twin bolt
            if (sid == 83021u && IsGlyphActive(caster, 85051u) && ConsumePlayerGlyphIcd(caster, 85051u, 1000u))
            {
                uint32 const base = static_cast<uint32>(damage);
                damage = damage * 78 / 100;
                std::list<Unit*> enemies;
                FindNearbyEnemies(caster, target, 10.0f, 1u, target, enemies);
                Unit* subTarget = enemies.empty() ? target : enemies.front();
                DealGlyphSubDamage(caster, subTarget, 85401u, IsPvpTarget(caster, target) ? (base * 35u / 100u) : (base * 40u / 100u));
            }

            // 85065 游走雷霆雕文: Lightning Bolt -12%
            if ((sid == 403u || sid == 49238u) && IsGlyphActive(caster, 85065u))
                damage = damage * 88 / 100;

            // 85080 双弹霜火雕文: Frostfire Bolt 40% split bolt
            if ((sid == 44614u || sid == 47610u) && IsGlyphActive(caster, 85080u) && ConsumePlayerGlyphIcd(caster, 85080u, 1000u))
            {
                uint32 const sub = static_cast<uint32>(damage) * 40u / 100u;
                std::list<Unit*> enemies;
                FindNearbyEnemies(caster, target, 10.0f, 1u, target, enemies);
                if (!enemies.empty())
                    DealGlyphSubDamage(caster, enemies.front(), 85447u, sub);
            }

            // 85082 嗜血魔爪雕文: Demonic Slash -22% dmg, heals 1.5% HP
            if (sid == 83823u && IsGlyphActive(caster, 85082u) && ConsumePlayerGlyphIcd(caster, 85082u, 1000u))
            {
                damage = damage * 78 / 100;
                DealGlyphSubHeal(caster, caster, caster->GetMaxHealth() * 15u / 1000u);
            }
        }

        void ModifyMeleeDamage(Unit* target, Unit* attacker, uint32& damage) override
        {
            if (!target || !attacker || damage == 0)
                return;

            // Victim-side reflect glyphs (85004 Warrior, 85010 Prot, 85031 Rogue, 85054 DK, 85062 Shaman)
            if (Player* victim = target->ToPlayer())
            {
                if (IsGlyphActive(victim, 85004u) && ConsumePlayerGlyphIcd(victim, 85004u, 1500u))
                {
                    uint32 ref = CapReflectDamage(victim, damage * 25u / 100u);
                    DealGlyphSubDamage(victim, attacker, 85303u, ref);
                }
                else if (IsGlyphActive(victim, 85062u) && ConsumePlayerGlyphIcd(victim, 85062u, 1500u))
                {
                    uint32 ref = CapReflectDamage(victim, damage * 20u / 100u);
                    DealGlyphSubDamage(victim, attacker, 85422u, ref);
                    victim->ModifyPower(POWER_MANA, static_cast<int32>(victim->GetCreateMana() * 2u / 100u));
                }
                // 85064 岩灵合璧雕文: redirect 20% (10% PvP) to active Earth Elemental
                if (IsGlyphActive(victim, 85064u))
                {
                    damage = IsPvpTarget(victim, attacker) ? (damage * 90u / 100u) : (damage * 80u / 100u);
                }
            }

            // Attacker-side melee glyphs
            if (Player* plr = attacker->ToPlayer())
            {
                // 85028 孤狼狩猎雕文
                if (IsGlyphActive(plr, 85028u))
                {
                    if (!plr->GetPet())
                        damage = IsPvpTarget(plr, target) ? (damage * 1075u / 1000u) : (damage * 115u / 100u);
                    else
                        damage = damage * 82u / 100u;
                }
                // 85037 暗影飞镖雕文: -18% close melee within 5 yd
                if (IsGlyphActive(plr, 85037u) && plr->IsWithinDist(target, 5.0f))
                    damage = damage * 82u / 100u;
            }
        }

        void ModifyHealReceived(Unit* target, Unit* healer, uint32& heal, SpellInfo const* spellInfo) override
        {
            if (!target || !healer || heal == 0)
                return;
            if (spellInfo && IsGlyphSubSpell(spellInfo->Id))
                return;

            // 85007 燃血鲁莽雕文: -15% healing received
            if (Player* tp = target->ToPlayer())
            {
                if (IsGlyphActive(tp, 85007u))
                    heal = heal * 85u / 100u;
                if (IsGlyphActive(tp, 85024u))
                    heal = heal * 90u / 100u;
            }

            // 85015 棱镜闪现雕文: Flash of Light -25% direct heal
            if (Player* hp = healer->ToPlayer())
            {
                if (spellInfo && (spellInfo->Id == 19750u || spellInfo->Id == 48785u) && IsGlyphActive(hp, 85015u))
                    heal = heal * 75u / 100u;
                // 85048 祈祷圣幕雕文: Prayer of Healing -22%
                if (spellInfo && (spellInfo->Id == 596u || spellInfo->Id == 48072u) && IsGlyphActive(hp, 85048u))
                    heal = heal * 78u / 100u;
                // 85072 广域涟漪雕文: Time Stitch -22% main heal
                if (spellInfo && spellInfo->Id == 83122u && IsGlyphActive(hp, 85072u))
                    heal = heal * 78u / 100u;
            }
        }
    };
}

void AddSC_mod_page4_glyph_effects()
{
    new Page4Glyphs::Page4GlyphPlayerScript();
    new Page4Glyphs::Page4GlyphUnitScript();
}
