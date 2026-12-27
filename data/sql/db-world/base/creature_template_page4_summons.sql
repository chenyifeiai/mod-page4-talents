-- ============================================================================
-- Soulcore 第 4 页天赋召唤兽建表定稿 SQL（83901 / 83902）
--
-- 【未执行 / STAGING ONLY — 严严正声明】
-- 1. 本文件状态为**未执行**暂存定稿件，严禁在本轮连接数据库或直接执行 SQL。
-- 2. 执行前置（缺一不可）：
--      (a) 经大肥鱼终审本包全部 SQL / 专属脚本 / 83004 / 83224 实装内容（#1158 已终审通过）；
--      (b) 经 BOSS 签发合炉令；
--      (c) 子法术 ID 已由大肥鱼 #1158 定版分配并回填（TBD-S10 48/48 全销账，
--          现网 Spell.dbc 49971 行与草案 50027 行零占用，83001..83999 注册表零冲突）：
--            - 83911（83901 精锐骸骨法师「暗影箭齐射」零 proc 暗影箭子法术）
--            - 83912（83902 灵界精锐土元「大地微盾」6% MaxHP SPELL_AURA_SCHOOL_ABSORB 子法术）
--          [风险提醒] 占位符清零后本文件已成为语法合法 SQL，失去语法报错防误跑机械锁；
--          正式合炉前严禁自动导表脚本扫描执行！
--      (d) 在目标库正式执行建表 SQL（creature_template + creature_template_model
--          + creature_template_spell + creature_template_locale）；
--      (e) 只读复核 `SELECT entry, name FROM acore_world.creature_template
--          WHERE entry IN (83901, 83902);` 返回 2 行；
--      (f) step2/05-spell-dbc-spec.json 满格 58/58 且本文件定稿后，83024 与 83228 的
--          external_blockers 已解除；注意解除≠上现网，生产 Spell.dbc 构建与切流仍须等合炉令。
-- 3. 对应召唤法术与 SummonProperties：
--      - 83024（霜骸领主·精锐骸骨法师召唤）-> entry=83901, SummonProperties=61
--        （cat=1, type=2, flags=0x2 守卫不顶主宠；#1108 现网 83000..83999 零冲突，#1110 定版）
--      - 83228（灵界精锐土元守护）-> entry=83902, SummonProperties=61
--        （cat=1, type=2, flags=0x2 守卫不顶主宠/图腾；#1108/#1110 定版）
-- 4. [禁嘲讽红线] 83902 强制剥离原版 15352 群嘲法术（36213 零挂载），所有可执行
--    SQL 语句中严禁出现 36213 或任何嘲讽法术；83901 同样禁嘲讽、禁饰品/词缀 proc。
--
-- 【Schema 来源（只读核自 soulcore-full）】
--   - core/data/sql/base/db_world/creature_template.sql:23-78 (55 列)
--   - core/data/sql/base/db_world/creature_template_model.sql (6 列)
--   - core/data/sql/base/db_world/creature_template_spell.sql (4 列)
--   - core/data/sql/base/db_world/creature_template_locale.sql (5 列)
--   - modules/mod-reagent-bank/data/sql/db-world/base/reagent_bank_NPC.sql (写法先例)
--
-- 【克隆源出处（只读核自 soulcore-full）】
--   - 83901 精锐骸骨法师：
--       * 数值/远程守卫框架克隆自 27829 Ebon Gargoyle
--         (core/data/sql/base/db_world/creature_template.sql:21624,
--          creature_immunities.sql:377 mech=0x800010(FEAR|HORROR),
--          type_flags=12288 = 0x1000|0x2000 = CAN_ASSIST|NO_PET_BAR, SharedDefines.h:2701-2702)
--       * 外观模型克隆自 203 Skeletal Mage
--         (core/data/sql/base/db_world/creature_template_model.sql:145 -> CreatureDisplayID=9783)
--       * 中文名对齐 locale 惯例 (creature_template_locale.sql:150705)
--       * ScriptName 改为专属脚本 'npc_page4_dk_elite_skeletal_mage'
--       * 伤害严控（1 分钟木桩总伤占比 <=7%、并入 5s 爆发 <=+10%）由脚本单一可调常量控制
--   - 83902 灵界精锐土元：
--       * 数值/属性框架与模型克隆自 15352 Greater Earth Elemental
--         (core/data/sql/base/db_world/creature_template.sql:9622,
--          creature_template_model.sql:11638 -> CreatureDisplayID=14511,
--          creature_immunities.sql:465 school=0x8(NATURE))
--       * minlevel/maxlevel=80、exp=2 按 WotLK 80 级与 27829 口径对齐（原版 15352 为 TBC 66/66，
--         运行时由 Guardian::InitStatsForLevel 按主人等级缩放）
--       * 中文名对齐 locale 惯例 (creature_template_locale.sql:71395)
--       * ScriptName 改为专属脚本 'npc_page4_shaman_spirit_earth_elem'
--
-- 【48 项原占位销账汇总（详见 STEP1-README.md §15.2 逐项附表）】
--   - 总计 48 项（83901: 24 项，83902: 24 项）
--   - 已销账定值：48 项（83901: 24/24，83902: 24/24；48/48 全销账）
--   - 原待补 2 项（TBD-S10）已由大肥鱼 #1158 定版分配并回填（现网 49971 行与草案 50027 行零占用）：
--       * 83911：83901 精锐骸骨法师「暗影箭齐射」（零 proc、暗影学派，伤害走单一可调常量校准）。
--       * 83912：83902 灵界精锐土元「大地微盾」（SPELL_AURA_SCHOOL_ABSORB，6% MaxHP，每 3s 刷 15 码最多 5 队友）。
-- ============================================================================

-- 前置只读查重 SQL（正式落库前必跑，本轮未执行）：
-- SELECT entry, name FROM `acore_world`.`creature_template`
-- WHERE `entry` IN (83901, 83902) OR `entry` BETWEEN 83000 AND 83999;

-- ============================================================================
-- INSERT 定稿（幂等前置清理 + 四表落库；回滚段已迁至 data/sql/uninstall/drop_creature_template_page4_summons.sql）
-- ============================================================================

DELETE FROM `creature_template_spell` WHERE `CreatureID` IN (83901, 83902, 83903);
DELETE FROM `creature_template_model` WHERE `CreatureID` IN (83901, 83902, 83903);
DELETE FROM `creature_template_locale` WHERE `entry` IN (83901, 83902, 83903);
DELETE FROM `creature_template` WHERE `entry` IN (83901, 83902, 83903);

INSERT INTO `creature_template` (
    `entry`, `difficulty_entry_1`, `difficulty_entry_2`, `difficulty_entry_3`,
    `KillCredit1`, `KillCredit2`, `name`, `subname`, `IconName`, `gossip_menu_id`,
    `minlevel`, `maxlevel`, `exp`, `faction`, `npcflag`,
    `speed_walk`, `speed_run`, `speed_swim`, `speed_flight`, `detection_range`,
    `rank`, `dmgschool`, `DamageModifier`, `BaseAttackTime`, `RangeAttackTime`,
    `BaseVariance`, `RangeVariance`, `unit_class`, `unit_flags`, `unit_flags2`,
    `dynamicflags`, `family`, `type`, `type_flags`,
    `lootid`, `pickpocketloot`, `skinloot`, `PetSpellDataId`, `VehicleId`,
    `mingold`, `maxgold`, `AIName`, `MovementType`, `HoverHeight`,
    `HealthModifier`, `ManaModifier`, `ArmorModifier`, `ExperienceModifier`,
    `RacialLeader`, `movementId`, `RegenHealth`, `CreatureImmunitiesId`,
    `flags_extra`, `ScriptName`, `VerifiedBuild`
) VALUES
-- 83901: 精锐骸骨法师（83024 霜骸领主召唤 x2，驻场 18s，每 2.0s 齐射暗影箭，禁嘲讽/禁 proc）
(
    83901, 0, 0, 0,
    0, 0, 'Elite Skeletal Mage', '', NULL, 0,
    80, 80, 2, 14, 0,
    1, 1.14286, 1, 1, 20,
    0, 0, 1, 2000, 2000,
    1, 1, 1, 0, 2048,
    0, 0, 6, 12288,
    0, 0, 0, 0, 0,
    0, 0, '', 0, 1,
    1, 1, 1, 1,
    0, 0, 1, -93,
    0, 'npc_page4_dk_elite_skeletal_mage', NULL
),
-- 83902: 灵界精锐土元（83228 灵界精锐土元守护召唤 x1，驻场 15s，强制禁嘲讽，分摊 25%/PVP 12.5% 伤，每 3s 15 码 5 队友 6% MaxHP 微盾）
(
    83902, 0, 0, 0,
    0, 0, 'Spirit Elite Earth Elemental', '', NULL, 0,
    80, 80, 2, 14, 0,
    1.55556, 1.14286, 1, 1, 20,
    0, 0, 1.5, 2000, 2000,
    1, 1, 1, 0, 2048,
    0, 0, 4, 0,
    0, 0, 0, 0, 0,
    0, 0, '', 0, 1,
    1.3, 1, 1, 1,
    0, 0, 1, -5,
    0, 'npc_page4_shaman_spirit_earth_elem', NULL
),
-- 83903: 远古树卫（84121 呼唤远古树卫召唤，驻场 18s，每 2.0s 发射荆棘飞刺 83913，强制禁嘲讽、禁饰品/词缀二次 proc；模型克隆自 1964 Treant displayid=18922）
(
    83903, 0, 0, 0,
    0, 0, 'Ancient Grove Guardian', '', NULL, 0,
    80, 80, 2, 14, 0,
    1, 1.14286, 1, 1, 20,
    0, 0, 1, 2000, 2000,
    1, 1, 1, 0, 2048,
    0, 0, 4, 12288,
    0, 0, 0, 0, 0,
    0, 0, '', 0, 1,
    1, 1, 1, 1,
    0, 0, 1, -5,
    0, 'npc_page4_druid_ancient_treant', NULL
);

-- 外观模型映射（creature_template_model）
-- 83901 -> 203 Skeletal Mage displayid=9783 (creature_template_model.sql:145)
-- 83902 -> 15352 Greater Earth Elemental displayid=14511 (creature_template_model.sql:11638)
-- 83903 -> 1964 Treant displayid=18922
INSERT INTO `creature_template_model` (`CreatureID`, `Idx`, `CreatureDisplayID`, `DisplayScale`, `Probability`, `VerifiedBuild`) VALUES
(83901, 0, 9783, 1.0, 1.0, NULL),
(83902, 0, 14511, 1.0, 1.0, NULL),
(83903, 0, 18922, 1.15, 1.0, NULL);

-- 技能模板映射（creature_template_spell）
-- 注意：83901/83902/83903 强制禁嘲讽，严禁在此填入任何嘲讽法术！
INSERT INTO `creature_template_spell` (`CreatureID`, `Index`, `Spell`, `VerifiedBuild`) VALUES
(83901, 0, 83911, NULL),
(83902, 0, 83912, NULL),
(83903, 0, 83913, NULL);

-- 中文本地化（creature_template_locale，对齐 27829/15352/1964 惯例）
INSERT INTO `creature_template_locale` (`entry`, `locale`, `Name`, `Title`, `VerifiedBuild`) VALUES
(83901, 'zhCN', '精锐骸骨法师', '', NULL),
(83902, 'zhCN', '灵界精锐土元', '', NULL),
(83903, 'zhCN', '远古树卫', '', NULL);

-- Rollback DELETE statements moved to data/sql/uninstall/drop_creature_template_page4_summons.sql
