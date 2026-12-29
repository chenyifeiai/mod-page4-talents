-- Bind 83023 (巫妖骸骨护盾) to spell_page4_dk_lich_bone_shield (idempotent, preserves other scripts)
DELETE FROM `spell_script_names`
WHERE `spell_id` = 83023 AND `ScriptName` = 'spell_page4_dk_lich_bone_shield';

INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
(83023, 'spell_page4_dk_lich_bone_shield');
