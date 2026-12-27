-- ============================================================================
-- Soulcore Page 4 Talents — World DB Wiring SQL (All 10 Classes)
--   1) spell_script_names (35 bindings matching RegisterSpellScript / Pair)
--   2) spell_proc         (4 passive proc overrides for Batch-1 DBC ProcFlags=0)
--   3) spell_group        (1059: Attack Speed Debuffs Thunder Clap exclusion for 83224, 83626, 83823)
-- ============================================================================

-- 1. spell_script_names (35 bindings)
DELETE FROM `spell_script_names`
WHERE `spell_id` IN (
    83004, 83021, 83024,
    83101, 83121,
    83203, 83204, 83223, 83224, 83228,
    83322, 83323, 83324, 83325,
    83421, 83422, 83423, 83424,
    83522, 83523, 83524, 83525,
    83623, 83625, 83626,
    83722, 83723, 83724, 83725,
    83823, 83824, 83826,
    84121, 84122, 84123
);

INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
-- Mage / DK / Shaman (10)
(83101, 'spell_page4_mage_timeweaver_proc'),
(83121, 'spell_page4_mage_time_beacon'),
(83021, 'spell_page4_dk_bone_bolt'),
(83004, 'spell_page4_dk_plague_detonate'),
(83024, 'spell_page4_dk_frostbone_lord'),
(83203, 'spell_page4_shaman_shield_pulse_proc'),
(83223, 'spell_page4_shaman_shield_pulse'),
(83204, 'spell_page4_shaman_earth_shatter_proc'),
(83224, 'spell_page4_shaman_earth_shatter'),
(83228, 'spell_page4_shaman_spirit_earth_elem'),
-- Warrior (4)
(83322, 'spell_page4_warrior_shield_charge'),
(83323, 'spell_page4_warrior_shieldbreaker_slam'),
(83324, 'spell_page4_warrior_spartan_cry'),
(83325, 'spell_page4_warrior_gladiator_banner'),
-- Paladin (4)
(83421, 'spell_page4_paladin_verdict_bolt'),
(83422, 'spell_page4_paladin_dawnbreaker_lance'),
(83423, 'spell_page4_paladin_heavens_bombardment'),
(83424, 'spell_page4_paladin_inquisitor_ascendance'),
-- Hunter (4)
(83522, 'spell_page4_hunter_flanking_strike'),
(83523, 'spell_page4_hunter_wild_cleave'),
(83524, 'spell_page4_hunter_moknathal_roar'),
(83525, 'spell_page4_hunter_wild_stampede'),
-- Rogue (3)
(83623, 'spell_page4_rogue_blade_ward'),
(83625, 'spell_page4_rogue_crimson_domain'),
(83626, 'spell_page4_rogue_razor_tempest'),
-- Priest (4)
(83722, 'spell_page4_priest_seraphic_spear'),
(83723, 'spell_page4_priest_chastise_nova'),
(83724, 'spell_page4_priest_six_winged_seraphim'),
(83725, 'spell_page4_priest_pillar_of_flame'),
-- Warlock (3)
(83823, 'spell_page4_warlock_demonic_slash'),
(83824, 'spell_page4_warlock_fel_soul_ward'),
(83826, 'spell_page4_warlock_voidlord_pact'),
-- Druid (3)
(84121, 'spell_page4_druid_call_ancient_grove'),
(84122, 'spell_page4_druid_explosive_brambles'),
(84123, 'spell_page4_druid_avatar_nordrassil');

-- 2. spell_proc (4 passive proc auras)
DELETE FROM `spell_proc`
WHERE `SpellId` IN (83004, 83101, 83203, 83204);

INSERT INTO `spell_proc` (
    `SpellId`, `SchoolMask`, `SpellFamilyName`,
    `SpellFamilyMask0`, `SpellFamilyMask1`, `SpellFamilyMask2`,
    `ProcFlags`, `SpellTypeMask`, `SpellPhaseMask`, `HitMask`,
    `AttributesMask`, `DisableEffectsMask`, `ProcsPerMinute`, `Chance`, `Cooldown`, `Charges`
) VALUES
(83101, 0, 0, 0, 0, 0, 65536, 1, 2, 0,  2, 0, 0, 100,    0, 0),
(83004, 0, 0, 0, 0, 0, 81920, 5, 2, 0,  0, 0, 0, 100,    0, 0),
(83203, 0, 0, 0, 0, 0,    40, 0, 0, 64, 0, 0, 0, 100, 1500, 0),
(83204, 0, 0, 0, 0, 0, 81920, 5, 1, 0,  0, 0, 0, 100,    0, 0);

-- 3. spell_group (1059 = Attack Speed Debuffs, exclusive with Warrior Thunder Clap)
DELETE FROM `spell_group` WHERE `id` = 1059 AND `spell_id` IN (83224, 83626, 83823);
INSERT INTO `spell_group` (`id`, `spell_id`) VALUES
(1059, 83224),
(1059, 83626),
(1059, 83823);
