-- ============================================================================
-- DRAFT DDL (待审定) - 待大肥鱼审定, Step 1 只落文件不执行
-- 严禁在本步直接执行 SQL 或连接数据库。
--
-- Table name & columns are DRAFT / 待审定: character_page4_pending_reset
-- Purpose: Pending-reset intent ledger for two-phase compensation & login
--          reconciliation when Player::resetTalents() succeeds on vanilla
--          talents/gold deduction but Page 4 deletion returns false/unknown.
-- Billing rule (MUST HOLD): When a pending reset is finally completed by the
--          background retry queue or login reconciliation, the player MUST NOT
--          be charged gold again.
-- ============================================================================

CREATE TABLE IF NOT EXISTS `character_page4_pending_reset` (
    `guid` INT UNSIGNED NOT NULL COMMENT 'Character low GUID (待审定)',
    `spec_group` TINYINT UNSIGNED NOT NULL COMMENT 'Dual-spec slot index 0 or 1 (待审定)',
    `created_at` INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'Unix timestamp when reset intent was recorded (待审定)',
    `retry_count` TINYINT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'Number of compensation retry attempts (待审定)',
    `next_retry_at` INT UNSIGNED NOT NULL DEFAULT 0 COMMENT 'Unix timestamp of next scheduled retry (待审定)',
    `last_error` VARCHAR(255) NOT NULL DEFAULT '' COMMENT 'Last failure summary for audit/alerting (待审定)',
    PRIMARY KEY (`guid`, `spec_group`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COMMENT='Page 4 pending reset intent table (DRAFT 待审定; no double-charging)';
