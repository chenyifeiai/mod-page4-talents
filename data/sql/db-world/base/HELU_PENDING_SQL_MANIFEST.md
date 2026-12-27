# Soulcore 第 4 页天赋 — 合炉待执行 SQL 清单（`HELU_PENDING_SQL_MANIFEST`）

> **【未执行 / STAGING ONLY — BOSS 合炉令前置】**
> 1. 本清单仅用于登记待合炉 SQL，**严禁在未签发 BOSS 合炉令前连接任何数据库或执行任何 SQL**。
> 2. 故意采用 `.md` 文档格式落位（与 `creature_template_page4_summons.sql` 同目录），**不在任何可执行 `.sql` 文件内直接自动执行**，避免 AzerothCore DBUpdater 扫描 `*.sql` 时误跑。
> 3. 本轮状态：**全部未执行**。

---

## 一、`83224` 地裂震荡减攻速互斥 — `spell_group (1059, 83224)`

- **依据**：`STEP1-README.md §15.4`；`soulcore-full/core/data/sql/base/db_world/spell_group.sql`（表结构 `(id, spell_id)` 主键）；`spell_group_stack_rules.sql:69`（`(1059, 3, 'Attack Speed Debuffs')`，`SPELL_GROUP_STACK_RULE_EXCLUSIVE_SAME_EFFECT=3`）。
- **目的**：与脚本层 `ResolveAttackSpeedSlowExclusiveHighest` 组成引擎级双保险，确保 `83224`（-10% 攻速）与战士雷霆一击全 rank（`6343..47502`）互斥取高不叠加。
- **执行前置**：BOSS 合炉令 + 生产 `Spell.dbc` 已含 `83224`。

### 前置只读查重 SQL（未执行）

```sql
SELECT `id`, `spell_id`
FROM `acore_world`.`spell_group`
WHERE `id` = 1059 AND `spell_id` = 83224;
```

### 待执行 INSERT（未执行，BOSS 合炉令前置）

```sql
INSERT INTO `spell_group` (`id`, `spell_id`) VALUES (1059, 83224);
```

### 回滚 DELETE（未执行）

```sql
DELETE FROM `spell_group` WHERE `id` = 1059 AND `spell_id` = 83224;
```

---

## 二、合炉全套待执行 SQL 汇总清单（全部未执行）

| 序号 | 目标库 | 文件 / 条目 | 内容摘要 | 前置条件 | 当前状态 |
| :---: | :--- | :--- | :--- | :--- | :---: |
| 1 | `acore_characters` | `data/sql/db-characters/base/create_character_page4_talent.sql` | 第 4 页天赋账本表建表 | BOSS 合炉令 | 未执行 |
| 2 | `acore_characters` | `data/sql/db-characters/base/create_character_page4_pending_reset.sql` | 待洗点补偿表建表 | BOSS 合炉令 | 未执行 |
| 3 | `acore_world` | `data/sql/db-world/base/creature_template_page4_summons.sql` | 召唤兽 `83901`/`83902` 四表建表定稿（已回填 `83911`/`83912`，`48/48` 全销账，零 `36213`，零 `<TBD_...>`） | `#1158` 已终审过 + BOSS 合炉令 | 未执行 |
| 4 | `acore_world` | 本清单第一节：`spell_group (1059, 83224)` | `83224` 地裂震荡并入 `Attack Speed Debuffs` 互斥组 | BOSS 合炉令 + 生产 `Spell.dbc` 含 `83224` | 未执行 |
