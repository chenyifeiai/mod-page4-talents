-- Soulcore Page 4 Talents — Uninstall Rollback for Summon Creatures (83901 / 83902 / 83903)
DELETE FROM `creature_template_spell` WHERE `CreatureID` IN (83901, 83902, 83903);
DELETE FROM `creature_template_model` WHERE `CreatureID` IN (83901, 83902, 83903);
DELETE FROM `creature_template_locale` WHERE `entry` IN (83901, 83902, 83903);
DELETE FROM `creature_template` WHERE `entry` IN (83901, 83902, 83903);
