-- Soulcore Page 4 Talents — Uninstall Rollback for World DB Wiring SQL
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

DELETE FROM `spell_proc`
WHERE `SpellId` IN (83004, 83101, 83203, 83204);

DELETE FROM `spell_group` WHERE `id` = 1059 AND `spell_id` IN (83224, 83626, 83823);
