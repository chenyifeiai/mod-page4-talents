-- ============================================================================
-- DRAFT DDL (TBD-06) - 待大肥鱼审定, Step 1 只落文件不执行
-- 严禁在本步直接执行 SQL 或连接数据库。
--
-- Ref: modules/mod-reagent-bank/data/sql/db-characters/base/create_table.sql
-- Purpose: Independent authoritative ledger storage for Page 4 talents
--          (does NOT modify Talent.dbc or core character_talent).
-- Concurrency (TBD-07): PRIMARY KEY (guid, spec_group, node_id) enforces
--          uniqueness alongside world-thread serialized processing.
-- ============================================================================

CREATE TABLE IF NOT EXISTS `character_page4_talent` (
    `guid` INT UNSIGNED NOT NULL COMMENT 'Character low GUID',
    `spec_group` TINYINT UNSIGNED NOT NULL COMMENT 'Dual-spec slot index (0 or 1, < MAX_TALENT_SPECS)',
    `node_id` SMALLINT UNSIGNED NOT NULL COMMENT 'Stable encoding: class_id * 100 + slot_index (e.g. 601..610, 701..710, 801..810)',
    `talent_rank` TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'Learned talent rank for this node (1..max_rank)',
    `updated_at` INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'Unix timestamp of last ledger write',
    PRIMARY KEY (`guid`, `spec_group`, `node_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Page 4 talent ledger (DRAFT TBD-06)';
