-- ============================================================================
-- Soulcore Page 4 Talents — World DB Wiring SQL (Wave 1: DK / Mage / Shaman)
--   1) spell_script_names (10 scripts, unprefixed names matching RegisterSpellScript)
--   2) spell_proc         (4 passive proc overrides for DBC ProcFlags=0 per G20)
--   3) spell_group        (1059, 83224: Attack Speed Debuffs Thunder Clap exclusion)
--
-- Provenance verified against azerothcore-wotlk@844bbdacdee8:
--   - SpellMgr.h:113,116,130,133,238,240,247,248,260,275
--   - SpellMgr.cpp:2102 (Cooldown = Milliseconds), 2118-2180 (validation), 2261
--   - Live Spell.dbc (49,971 baseline):
--       * Mage whitelist (30451/7268/44425/116...): DmgClass=1 (MAGIC), Effect=2 (SCHOOL_DAMAGE);
--         AM projectiles (7268..42845) are triggered -> PROC_ATTR_TRIGGERED_CAN_PROC (2)
--       * DK Death Coil (47541..49895): DmgClass=1 (MAGIC), Effect=3 (DUMMY) ->
--         ProcFlags=0x14000 (81920), SpellTypeMask=5 (DAMAGE|NO_DMG_HEAL), SpellPhaseMask=2 (HIT)
--       * Shaman 83203->83223 (G20 #1081/#1086, 05-spell-registry.md:91):
--         ProcFlags=40 (0x28 TAKEN_MELEE_AUTO|TAKEN_SPELL_MELEE), HitMask=64 (PROC_HIT_BLOCK), Cooldown=1500ms
--       * Shaman 83204->83224 (05-spell-registry.md:92, Page4TalentWhitelists.h:286):
--         Fire Nova (1535..61657, DmgClass=1, Effect=3 DUMMY) & Chain Lightning (421..49271, DmgClass=1, Effect=2 DMG) ->
--         ProcFlags=0x14000 (81920), SpellTypeMask=5, SpellPhaseMask=1 (CAST, 1x per cast)
-- ============================================================================

-- 1. spell_script_names (10 bindings)
DELETE FROM `spell_script_names`
WHERE `spell_id` IN (83004, 83021, 83024, 83101, 83121, 83203, 83204, 83223, 83224, 83228);

INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
(83101, 'spell_page4_mage_timeweaver_proc'),
(83121, 'spell_page4_mage_time_beacon'),
(83021, 'spell_page4_dk_bone_bolt'),
(83004, 'spell_page4_dk_plague_detonate'),
(83024, 'spell_page4_dk_frostbone_lord'),
(83203, 'spell_page4_shaman_shield_pulse_proc'),
(83223, 'spell_page4_shaman_shield_pulse'),
(83204, 'spell_page4_shaman_earth_shatter_proc'),
(83224, 'spell_page4_shaman_earth_shatter'),
(83228, 'spell_page4_shaman_spirit_earth_elem');

-- 2. spell_proc (4 passive proc auras; overrides DBC ProcFlags=0 without rebuilding Spell.dbc)
DELETE FROM `spell_proc`
WHERE `SpellId` IN (83004, 83101, 83203, 83204);

INSERT INTO `spell_proc` (
    `SpellId`, `SchoolMask`, `SpellFamilyName`,
    `SpellFamilyMask0`, `SpellFamilyMask1`, `SpellFamilyMask2`,
    `ProcFlags`, `SpellTypeMask`, `SpellPhaseMask`, `HitMask`,
    `AttributesMask`, `DisableEffectsMask`, `ProcsPerMinute`, `Chance`, `Cooldown`, `Charges`
) VALUES
-- 83101 Mage Timeweaver: DONE_SPELL_MAGIC_DMG_CLASS_NEG(65536), DAMAGE(1), HIT(2), TRIGGERED_CAN_PROC(2), 100%
(83101, 0, 0, 0, 0, 0, 65536, 1, 2, 0,  2, 0, 0, 100,    0, 0),
-- 83004 DK Plague Detonate: DONE_SPELL_MAGIC_POS|NEG(81920), DAMAGE|NO_DMG_HEAL(5), HIT(2), 100% (6s target ICD in C++)
(83004, 0, 0, 0, 0, 0, 81920, 5, 2, 0,  0, 0, 0, 100,    0, 0),
-- 83203 Shaman Shield Pulse proc: G20 ProcFlags=40, HitMask=64 (BLOCK), Cooldown=1500ms, 100%
(83203, 0, 0, 0, 0, 0,    40, 0, 0, 64, 0, 0, 0, 100, 1500, 0),
-- 83204 Shaman Earth Shatter proc: DONE_SPELL_MAGIC_POS|NEG(81920), DAMAGE|NO_DMG_HEAL(5), CAST(1), 100%
(83204, 0, 0, 0, 0, 0, 81920, 5, 1, 0,  0, 0, 0, 100,    0, 0);

-- 3. spell_group (1059 = Attack Speed Debuffs, exclusive with Warrior Thunder Clap)
DELETE FROM `spell_group` WHERE `id` = 1059 AND `spell_id` = 83224;
INSERT INTO `spell_group` (`id`, `spell_id`) VALUES (1059, 83224);
