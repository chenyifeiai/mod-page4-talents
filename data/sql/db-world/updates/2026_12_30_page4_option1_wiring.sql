-- ============================================================================
-- Soulcore Page 4 Talents — Option 1 Full Runtime Wiring SQL (2026-12-30)
-- 1) Binds newly implemented Batch-1 AuraScripts cleanly & idempotently:
--      83025 (巫妖形态)     -> spell_page4_dk_lich_form
--      83127 (时光回溯领域) -> spell_page4_mage_rewind_field
--    (Note: 83028 死灵狂热 already uses native SPELL_AURA_MOD_MELEE_HASTE [138] in acore_world.spell_dbc!)
-- 2) Binds engine-level spell_proc + AuraScripts for confirmed melee outcomes:
--      83623 (剑幕护盾)                  -> Dodge/Parry proc for Glyph 85031 (还击剑罡)
--      85004 / 85010 / 85054 / 85062    -> spell_page4_glyph_melee_hit_proc (Taken Melee Normal/Crit)
--      85024 / 85088                    -> spell_page4_glyph_melee_done_proc (Done Melee Auto Normal/Crit)
-- 3) Adds missing spell_bonus_data rows for 83122 (时间缝合) & 82143 (胁迫·初式)
--    (Note: 83423/83723/83523/83823/84122/83224 already scale natively inside
--     their C++ SpellScript::HandleOnHit and MUST NOT receive duplicate rows here.)
-- ============================================================================

DELETE FROM `spell_script_names`
WHERE (`spell_id` = 83025 AND `ScriptName` = 'spell_page4_dk_lich_form')
   OR (`spell_id` = 83028 AND `ScriptName` = 'spell_page4_dk_necro_frenzy')
   OR (`spell_id` = 83127 AND `ScriptName` = 'spell_page4_mage_rewind_field')
   OR (`spell_id` IN (85004, 85010, 85054, 85062) AND `ScriptName` = 'spell_page4_glyph_melee_hit_proc')
   OR (`spell_id` IN (85024, 85088) AND `ScriptName` = 'spell_page4_glyph_melee_done_proc');

INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
(83025, 'spell_page4_dk_lich_form'),
(83127, 'spell_page4_mage_rewind_field'),
(85004, 'spell_page4_glyph_melee_hit_proc'),
(85010, 'spell_page4_glyph_melee_hit_proc'),
(85054, 'spell_page4_glyph_melee_hit_proc'),
(85062, 'spell_page4_glyph_melee_hit_proc'),
(85024, 'spell_page4_glyph_melee_done_proc'),
(85088, 'spell_page4_glyph_melee_done_proc');

-- 83623 (剑幕护盾): Melee Auto/Ability Taken Dodge (0x10) or Parry (0x20) -> ProcFlags=40, HitMask=48
-- 85004/85010/85054/85062: Melee Auto/Ability Taken Normal (0x01) or Crit (0x02) -> ProcFlags=40, HitMask=3
-- 85024/85088: Melee Auto-Attack Done Normal (0x01) or Crit (0x02) -> ProcFlags=4, HitMask=3
DELETE FROM `spell_proc` WHERE `SpellId` IN (83623, 85004, 85010, 85054, 85062, 85024, 85088);
INSERT INTO `spell_proc`
(`SpellId`, `SchoolMask`, `SpellFamilyName`, `SpellFamilyMask0`, `SpellFamilyMask1`, `SpellFamilyMask2`,
 `ProcFlags`, `SpellTypeMask`, `SpellPhaseMask`, `HitMask`, `AttributesMask`, `DisableEffectsMask`,
 `ProcsPerMinute`, `Chance`, `Cooldown`, `Charges`)
VALUES
(83623, 0, 0, 0, 0, 0, 40, 0, 0, 48, 0, 0, 0, 100, 0, 0),
(85004, 0, 0, 0, 0, 0, 40, 0, 0, 3,  0, 0, 0, 100, 0, 0),
(85010, 0, 0, 0, 0, 0, 40, 0, 0, 3,  0, 0, 0, 100, 0, 0),
(85054, 0, 0, 0, 0, 0, 40, 0, 0, 3,  0, 0, 0, 100, 0, 0),
(85062, 0, 0, 0, 0, 0, 40, 0, 0, 3,  0, 0, 0, 100, 0, 0),
(85024, 0, 0, 0, 0, 0, 4,  0, 0, 3,  0, 0, 0, 100, 0, 0),
(85088, 0, 0, 0, 0, 0, 4,  0, 0, 3,  0, 0, 0, 100, 0, 0);

-- spell_bonus_data: 83122 Time Stitch (+0.55 SP direct heal), 82143 Intimidation Starter (+0.15 AP)
DELETE FROM `spell_bonus_data` WHERE `entry` IN (83122, 82143);
INSERT INTO `spell_bonus_data` (`entry`, `direct_bonus`, `dot_bonus`, `ap_bonus`, `ap_dot_bonus`, `comments`) VALUES
(83122, 0.55, 0, 0, 0, 'Soulcore Page4 Mage - Time Stitch (时间缝合)'),
(82143, 0, 0, 0.15, 0, 'Soulcore SpecStyle Hunter - Intimidation Starter (胁迫·初式)');
