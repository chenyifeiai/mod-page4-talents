-- ============================================================================
-- Soulcore Fusion 2.0 — One-Time Idempotent Page 4 Migration SQL (All 10 Classes)
-- Target DB : acore_characters
-- Scope     : All 10 playable classes (28-choose-20 layout rollout):
--             Warrior (101..110), Paladin (201..210), Hunter (301..310),
--             Rogue (401..410), Priest (501..510), Death Knight (601..610),
--             Shaman (701..710), Mage (801..810), Warlock (901..910),
--             Druid (1101..1110).
-- Runbook Order (Maintenance Window — NEVER run while old & new cores overlap):
--   1. Save online characters and STOP old worldserver
--   2. Backup acore_characters DB and related scripts
--   3. Deploy new CI worldserver binary + synced Lua configs
--   4. Execute this one-time migration SQL
--   5. Verify backup count, pending_reset count, and schema_migrations marker
--   6. Start new worldserver and verify login / talent recovery
-- Safety    : Explicit TRANSACTION + ROLLBACK/RESIGNAL + migration marker table
--             (NEVER double-refunds; if Hunter+Mage pilot migration
--              '2026_12_29_fusion2_hunter_mage_28c20' already ran, only the
--              remaining 8 classes are migrated without resetting Hunter/Mage again).
-- ============================================================================

CREATE TABLE IF NOT EXISTS `soulcore_page4_schema_migrations` (
    `migration_id` VARCHAR(64) NOT NULL,
    `applied_at`   DATETIME    NOT NULL DEFAULT CURRENT_TIMESTAMP,
    `notes`        VARCHAR(255) NOT NULL DEFAULT '',
    PRIMARY KEY (`migration_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `character_page4_talent_backup_20261229` (
    `guid`         INT UNSIGNED      NOT NULL,
    `spec_group`   TINYINT UNSIGNED  NOT NULL,
    `node_id`      SMALLINT UNSIGNED NOT NULL,
    `talent_rank`  TINYINT UNSIGNED  NOT NULL,
    `updated_at`   INT UNSIGNED      NOT NULL,
    `backed_up_at` DATETIME          NOT NULL DEFAULT CURRENT_TIMESTAMP,
    PRIMARY KEY (`guid`, `spec_group`, `node_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

DROP PROCEDURE IF EXISTS `sp_soulcore_fusion2_page4_migrate_20261229`;
DELIMITER $$
CREATE PROCEDURE `sp_soulcore_fusion2_page4_migrate_20261229`()
BEGIN
    DECLARE v_pilot_applied TINYINT UNSIGNED DEFAULT 0;

    DECLARE EXIT HANDLER FOR SQLEXCEPTION
    BEGIN
        ROLLBACK;
        RESIGNAL;
    END;

    START TRANSACTION;

    IF NOT EXISTS (
        SELECT 1 FROM `soulcore_page4_schema_migrations`
        WHERE `migration_id` = '2026_12_29_fusion2_all10_28c20'
        FOR UPDATE
    ) THEN
        -- Detect if the earlier Hunter+Mage pilot migration already ran
        SELECT COUNT(*) INTO v_pilot_applied
        FROM `soulcore_page4_schema_migrations`
        WHERE `migration_id` = '2026_12_29_fusion2_hunter_mage_28c20'
        FOR UPDATE;

        IF v_pilot_applied > 0 THEN
            -- Pilot already migrated Hunter (301..310) & Mage (801..810):
            -- Only backup and queue reset for the remaining 8 classes (1,2,4,5,6,7,9,11)
            INSERT IGNORE INTO `character_page4_talent_backup_20261229`
                (`guid`, `spec_group`, `node_id`, `talent_rank`, `updated_at`)
            SELECT `guid`, `spec_group`, `node_id`, `talent_rank`, `updated_at`
            FROM `character_page4_talent`
            WHERE `node_id` BETWEEN 101 AND 110
               OR `node_id` BETWEEN 201 AND 210
               OR `node_id` BETWEEN 401 AND 410
               OR `node_id` BETWEEN 501 AND 510
               OR `node_id` BETWEEN 601 AND 610
               OR `node_id` BETWEEN 701 AND 710
               OR `node_id` BETWEEN 901 AND 910
               OR `node_id` BETWEEN 1101 AND 1110;

            INSERT IGNORE INTO `character_page4_pending_reset` (`guid`, `spec_group`)
            SELECT DISTINCT `guid`, `spec_group`
            FROM `character_page4_talent`
            WHERE `node_id` BETWEEN 101 AND 110
               OR `node_id` BETWEEN 201 AND 210
               OR `node_id` BETWEEN 401 AND 410
               OR `node_id` BETWEEN 501 AND 510
               OR `node_id` BETWEEN 601 AND 610
               OR `node_id` BETWEEN 701 AND 710
               OR `node_id` BETWEEN 901 AND 910
               OR `node_id` BETWEEN 1101 AND 1110;

            INSERT INTO `soulcore_page4_schema_migrations` (`migration_id`, `notes`)
            VALUES ('2026_12_29_fusion2_all10_28c20',
                    'Backed up remaining 8 classes Page-4 nodes and queued one-time reset for 28-choose-20 layout (Hunter/Mage already migrated by pilot)');
        ELSE
            -- Fresh full-roster migration: snapshot and queue reset for all 10 classes
            INSERT IGNORE INTO `character_page4_talent_backup_20261229`
                (`guid`, `spec_group`, `node_id`, `talent_rank`, `updated_at`)
            SELECT `guid`, `spec_group`, `node_id`, `talent_rank`, `updated_at`
            FROM `character_page4_talent`
            WHERE `node_id` BETWEEN 101 AND 110
               OR `node_id` BETWEEN 201 AND 210
               OR `node_id` BETWEEN 301 AND 310
               OR `node_id` BETWEEN 401 AND 410
               OR `node_id` BETWEEN 501 AND 510
               OR `node_id` BETWEEN 601 AND 610
               OR `node_id` BETWEEN 701 AND 710
               OR `node_id` BETWEEN 801 AND 810
               OR `node_id` BETWEEN 901 AND 910
               OR `node_id` BETWEEN 1101 AND 1110;

            INSERT IGNORE INTO `character_page4_pending_reset` (`guid`, `spec_group`)
            SELECT DISTINCT `guid`, `spec_group`
            FROM `character_page4_talent`
            WHERE `node_id` BETWEEN 101 AND 110
               OR `node_id` BETWEEN 201 AND 210
               OR `node_id` BETWEEN 301 AND 310
               OR `node_id` BETWEEN 401 AND 410
               OR `node_id` BETWEEN 501 AND 510
               OR `node_id` BETWEEN 601 AND 610
               OR `node_id` BETWEEN 701 AND 710
               OR `node_id` BETWEEN 801 AND 810
               OR `node_id` BETWEEN 901 AND 910
               OR `node_id` BETWEEN 1101 AND 1110;

            INSERT INTO `soulcore_page4_schema_migrations` (`migration_id`, `notes`)
            VALUES ('2026_12_29_fusion2_all10_28c20',
                    'Backed up all 10 classes Page-4 nodes and queued one-time reset for 28-choose-20 layout');
        END IF;
    END IF;

    COMMIT;
END$$
DELIMITER ;

CALL `sp_soulcore_fusion2_page4_migrate_20261229`();
DROP PROCEDURE IF EXISTS `sp_soulcore_fusion2_page4_migrate_20261229`;
