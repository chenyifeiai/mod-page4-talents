-- Soulcore Page 4 Talents — Uninstall Rollback for World DB Wiring SQL
DELETE FROM `spell_script_names`
WHERE `spell_id` IN (83004, 83021, 83024, 83101, 83121, 83203, 83204, 83223, 83224, 83228);

DELETE FROM `spell_proc`
WHERE `SpellId` IN (83004, 83101, 83203, 83204);

DELETE FROM `spell_group` WHERE `id` = 1059 AND `spell_id` = 83224;
