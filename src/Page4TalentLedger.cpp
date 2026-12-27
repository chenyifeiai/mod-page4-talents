/*
 * Soulcore Page 4 Talents — Authoritative C++ Ledger Implementation (Step 1 closeout)
 *
 * Verified core API references (core HEAD 6975ef2a1cb24e4da8fc1b7557dcad6f438260b3):
 *  - DatabaseWorkerPool::Query(std::string_view, Args&&...) : DatabaseWorkerPool.h:133, .cpp:178-193
 *  - DatabaseWorkerPool::DirectCommitTransaction(...)       : DatabaseWorkerPool.h:182, .cpp:297-325
 *  - DatabaseWorkerPool::TryDirectCommitTransaction(...)    : ADDED BY core/page4-core.patch
 *    (mirrors ModuleDatabasePool::TryDirectCommitTransaction at ModuleDatabasePool.h:134, .cpp:463-494)
 *  - MySQLConnection::ExecuteTransaction(...)               : MySQLConnection.cpp:397-495
 *    (NOTE: lost connection during COMMIT logs error & returns non-zero without retry;
 *     bool TryDirectCommitTransaction cannot distinguish definite failure from unknown outcome,
 *     so ALL false returns are conservatively treated as "freeze spec until relogin".)
 *  - Transaction::Append(std::string_view, Args&&...)       : Transaction.h:46
 *  - Timer helpers getMSTime()/getMSTimeDiff()/GetMSTimeDiffToNow() : core/src/common/Utilities/Timer.h:104-135
 *    (verified module usage: modules/mod-reforging/src/item_reforge.cpp:88,111)
 *  - Table-existence sync query precedent in modules      : modules/mod-legacy/src/Legacy.cpp:478,
 *    modules/mod-forever-journal/src/JournalCollections.cpp:1536
 *  - WorldSession::IsHeadless()                             : WorldSession.h:1282, WorldSession.cpp:148
 *  - Player::OnPlayerLoadFromDB timing                      : PlayerStorage.cpp:5508 (before m_activeSpec :5544, InitTalentForLevel :5577)
 *  - Player::resetTalents flow                              : Player.cpp:3805-3900
 *  - Player::LearnTalent hook                               : Player.cpp:14407, rank loop :14424-14431
 *  - Player::ActivateSpec timing                            : Player.cpp:15788 -> :15849
 *  - Player::DeleteFromDB hook                              : Player.cpp:4341
 *
 * Verified mod-playerbots reference (HEAD d1fee0b222fed07f84d1bbbbd192d96ec2852a16):
 *  - RandomPlayerbotMgr::IsRandomBot(Player*)               : RandomPlayerbotMgr.h:135, .cpp:2660-2682
 */

#include "Page4TalentLedger.h"

#include "DatabaseEnv.h"
#include "DBCStructure.h"
#include "GameTime.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Page4TalentEffects.h"
#include "Player.h"
#include "Timer.h"
#include "WorldSession.h"

#include <algorithm>
#include <set>

#if defined(MOD_PLAYERBOTS)
#include "RandomPlayerbotMgr.h"
#endif

namespace Page4Talents
{
    Page4TalentLedgerMgr* Page4TalentLedgerMgr::instance()
    {
        static Page4TalentLedgerMgr instance;
        return &instance;
    }

    void Page4TalentLedgerMgr::SetConfig(bool enabled,
        bool verbose,
        uint32 learnCooldownMs,
        uint32 slowCommitWarnMs,
        uint32 pendingResetRetryInitialSec,
        uint32 pendingResetRetryMaxSec,
        uint32 pendingResetScanIntervalMs)
    {
        _enabled = enabled;
        _verbose = verbose;
        _learnCooldownMs = learnCooldownMs;
        _slowCommitWarnMs = slowCommitWarnMs;
        _pendingResetRetryInitialSec = pendingResetRetryInitialSec;
        _pendingResetRetryMaxSec = pendingResetRetryMaxSec;
        _pendingResetScanIntervalMs = pendingResetScanIntervalMs;
    }

    bool Page4TalentLedgerMgr::IsHeadlessSession(Player const* player)
    {
        if (!player || !player->GetSession())
            return true;

        return player->GetSession()->IsHeadless();
    }

    bool Page4TalentLedgerMgr::IsRandomBotPlayer(Player* player)
    {
        if (!player)
            return false;

#if defined(MOD_PLAYERBOTS)
        return sRandomPlayerbotMgr.IsRandomBot(player);
#else
        return false;
#endif
    }

    bool Page4TalentLedgerMgr::ShouldApplyEffects(Player* player)
    {
        if (!player)
            return false;

        // Deliberate all-10-class safety rule (#1211 Point 1):
        //   - LoadFromDB ALWAYS loads page4Used counts for ALL sessions (including headless
        //     WarbandAutonomous / AltBot sessions) so talent point accounting never drifts.
        //   - However, Page 4 cross-role combat stances & trade-off penalties (e.g. Paladin -55% melee,
        //     Hunter -55% ranged shots, Priest -40% ally healing, Rogue/Warlock -40% tank DPS)
        //     are mounted ONLY on real human client sessions (!IsRandomBotPlayer && !IsHeadlessSession),
        //     because headless AiFactory rotations only cast vanilla 3-tree spells and would otherwise
        //     suffer Page 4 penalties without executing Page 4 custom 83xxx abilities.
        //   - When the real player logs back into that character, OnPlayerLogin mounts all Page 4 effects.
        return !IsRandomBotPlayer(player) && !IsHeadlessSession(player);
    }

    bool Page4TalentLedgerMgr::CanMutateLedger(Player* player)
    {
        if (!player)
            return false;

        // TBD-02: ledger mutations may ONLY be initiated by real human client sessions.
        // Summoned headless AltBots can retain passive effects (under MOD_PLAYERBOTS) but cannot mutate ledger.
        return !IsRandomBotPlayer(player) && !IsHeadlessSession(player);
    }

    void Page4TalentLedgerMgr::FreezeSpec(uint32 guidLow, uint8 spec, char const* reason)
    {
        if (spec >= PAGE4_MAX_SPEC_SLOTS)
            return;

        _ledgers[guidLow].frozenSpecs[spec] = true;
        LOG_ERROR("module.page4",
            "FreezeSpec: guid={} spec={} frozen until relogin reconciliation. reason={}",
            guidLow, uint32(spec), reason ? reason : "unspecified");
    }

    bool Page4TalentLedgerMgr::IsSpecFrozen(uint32 guidLow, uint8 spec) const
    {
        if (spec >= PAGE4_MAX_SPEC_SLOTS)
            return false;

        auto it = _ledgers.find(guidLow);
        return it != _ledgers.end() && it->second.frozenSpecs[spec];
    }

    void Page4TalentLedgerMgr::ClearFrozenState(uint32 guidLow)
    {
        auto it = _ledgers.find(guidLow);
        if (it == _ledgers.end())
            return;

        it->second.frozenSpecs.fill(false);
    }

    bool Page4TalentLedgerMgr::IsOnMutationCooldown(uint32 guidLow, uint32 nowMs) const
    {
        if (_learnCooldownMs == 0)
            return false;

        auto it = _ledgers.find(guidLow);
        if (it == _ledgers.end() || !it->second.hasMutationTimestamp)
            return false;

        return getMSTimeDiff(it->second.lastMutationMs, nowMs) < _learnCooldownMs;
    }

    void Page4TalentLedgerMgr::TouchMutationCooldown(uint32 guidLow, uint32 nowMs)
    {
        Page4CharacterLedger& ledger = _ledgers[guidLow];
        ledger.lastMutationMs = nowMs;
        ledger.hasMutationTimestamp = true;
    }

    Page4CharacterLedger const* Page4TalentLedgerMgr::GetLedger(uint32 guidLow) const
    {
        auto it = _ledgers.find(guidLow);
        return it != _ledgers.end() ? &it->second : nullptr;
    }

    uint8 Page4TalentLedgerMgr::GetActiveNodeRank(Player const* player, uint16 nodeId) const
    {
        if (!_enabled || !player)
            return 0;

        uint8 const activeSpec = player->GetActiveSpec();
        if (activeSpec >= PAGE4_MAX_SPEC_SLOTS)
            return 0;

        Page4CharacterLedger const* ledger = GetLedger(player->GetGUID().GetCounter());
        if (!ledger)
            return 0;

        auto const& specMap = ledger->specs[activeSpec];
        auto it = specMap.find(nodeId);
        return it != specMap.end() ? it->second : 0;
    }

    void Page4TalentLedgerMgr::LoadFromDB(Player* player)
    {
        if (!player)
            return;

        uint32 const guidLow = player->GetGUID().GetCounter();
        Page4CharacterLedger ledger;

        // Reset core counters first so stale state can never leak across loads.
        for (uint8 spec = 0; spec < PAGE4_MAX_SPEC_SLOTS; ++spec)
            player->SetPage4UsedTalentCount(spec, 0);

        if (!_enabled)
        {
            _ledgers[guidLow] = std::move(ledger);
            return;
        }

        // Layer 3 reset safety net: reconcile pending-reset intent rows BEFORE loading counts.
        // If a pending reset retry succeeds here, that spec is loaded as 0 (NO double-charging).
        // If retry fails, that spec stays frozen with LOG_ERROR alert.
        ReconcilePendingResetsOnLogin(player, ledger);

        // Load BOTH dual-spec slots for ALL characters (including RandomBot/AltBot)
        // per TBD-02 so page4Used counts ALWAYS participate in InitTalentForLevel settlement
        // and prevent duplicate point spending.
        // NOTE: Do NOT mount effects here! PlayerStorage.cpp:5508 fires BEFORE
        // m_activeSpec (:5544), _LoadAuras (:5553), and _LoadInventory (:5585).
        // Effect mounting is deferred to OnPlayerLogin.
        QueryResult result = CharacterDatabase.Query(
            "SELECT spec_group, node_id, talent_rank FROM character_page4_talent WHERE guid = {}", guidLow);

        if (result)
        {
            do
            {
                Field* fields = result->Fetch();
                uint8 const specGroup = fields[0].Get<uint8>();
                uint16 const nodeId = fields[1].Get<uint16>();
                uint8 const talentRank = fields[2].Get<uint8>();

                if (specGroup >= PAGE4_MAX_SPEC_SLOTS)
                {
                    LOG_WARN("module.page4", "LoadFromDB: skipping invalid spec_group={} for guid={}", specGroup, guidLow);
                    continue;
                }

                Page4NodeDef const* def = FindPage4Node(nodeId);
                if (!def || def->classId != player->getClass() || talentRank == 0 || talentRank > def->maxRank)
                {
                    LOG_WARN("module.page4", "LoadFromDB: skipping invalid node_id={} talent_rank={} for guid={} class={}",
                        nodeId, talentRank, guidLow, uint32(player->getClass()));
                    continue;
                }

                if (ledger.specTotals[specGroup] + talentRank > PAGE4_MAX_TOTAL_POINTS)
                {
                    LOG_WARN("module.page4", "LoadFromDB: spec_group={} exceeds {} pts cap for guid={}, skipping node_id={} talent_rank={}",
                        specGroup, uint32(PAGE4_MAX_TOTAL_POINTS), guidLow, nodeId, talentRank);
                    continue;
                }

                auto& specMap = ledger.specs[specGroup];
                if (specMap.find(nodeId) != specMap.end())
                {
                    LOG_WARN("module.page4", "LoadFromDB: duplicate node_id={} spec_group={} for guid={}",
                        nodeId, specGroup, guidLow);
                    continue;
                }

                specMap[nodeId] = talentRank;
                ledger.specTotals[specGroup] += talentRank;
            } while (result->NextRow());
        }

        for (uint8 spec = 0; spec < PAGE4_MAX_SPEC_SLOTS; ++spec)
            player->SetPage4UsedTalentCount(spec, ledger.specTotals[spec]);

        if (_verbose)
        {
            LOG_INFO("module.page4", "LoadFromDB: guid={} totals=[{}, {}] frozen=[{}, {}]",
                guidLow, ledger.specTotals[0], ledger.specTotals[1],
                ledger.frozenSpecs[0], ledger.frozenSpecs[1]);
        }

        _ledgers[guidLow] = std::move(ledger);
    }

    void Page4TalentLedgerMgr::OnPlayerLogin(Player* player)
    {
        if (!_enabled || !player)
            return;

        uint32 const guidLow = player->GetGUID().GetCounter();
        auto it = _ledgers.find(guidLow);
        if (it == _ledgers.end())
            return;

        if (!ShouldApplyEffects(player))
        {
            if (_verbose)
                LOG_INFO("module.page4", "OnPlayerLogin: skip effects for guid={} (bot/headless guard)", guidLow);
            return;
        }

        uint8 const activeSpec = player->GetActiveSpec();
        if (activeSpec >= PAGE4_MAX_SPEC_SLOTS)
            return;

        ApplyActiveSpecEffectsStub(player);
        it->second.appliedSpec = activeSpec;
    }

    void Page4TalentLedgerMgr::OnPlayerJustDied(Player* player)
    {
        if (!player)
            return;

        // Clean up runtime stances, beacons, and tracked summons on death (Step 2b-2).
        sPage4EffectState->CleanupPlayerRuntimeState(player, Page4CleanupReason::DEATH);
    }

    void Page4TalentLedgerMgr::OnLogout(Player* player)
    {
        if (!player)
            return;

        // Clean up runtime stances, beacons, and tracked summons BEFORE erasing ledger (Step 2b-2).
        sPage4EffectState->CleanupPlayerRuntimeState(player, Page4CleanupReason::LOGOUT);

        // Relogin reconciliation point: erasing the in-memory ledger clears frozenSpecs
        // so the next login reloads authoritative state from DB (and runs pending-reset reconciliation).
        uint32 const guidLow = player->GetGUID().GetCounter();
        ClearFrozenState(guidLow);
        _ledgers.erase(guidLow);
    }

    bool Page4TalentLedgerMgr::CheckPage4TableReachableSync(uint32 guidLow, uint8 spec) const
    {
        // Verified core sync query API: DatabaseWorkerPool::Query (DatabaseWorkerPool.h:133, .cpp:178-193).
        // Precedent for module table checks: mod-legacy/src/Legacy.cpp:478,
        // mod-forever-journal/src/JournalCollections.cpp:1536.
        // We use COUNT(*) on the primary key prefix instead of SELECT 1 LIMIT 1 because an empty table
        // would return nullptr on SELECT 1, whereas COUNT(*) returns 1 row whenever the table is reachable
        // and nullptr only if the table is missing or the query fails.
        QueryResult result = CharacterDatabase.Query(
            "SELECT COUNT(*) FROM character_page4_talent WHERE guid = {} AND spec_group = {}",
            guidLow, uint32(spec));
        return result != nullptr;
    }

    bool Page4TalentLedgerMgr::CanResetTalents(Player* player, bool noResetCost)
    {
        // Layer 1 reset safety net: called from core Player::resetTalents() AFTER empty-check
        // and BEFORE mutating vanilla talents or deducting gold.
        if (!_enabled || !player)
            return true;

        // TBD-02: RandomBots never touch Page 4 DB table.
        if (IsRandomBotPlayer(player))
            return true;

        uint8 const activeSpec = player->GetActiveSpec();
        if (activeSpec >= PAGE4_MAX_SPEC_SLOTS)
            return true;

        uint32 const guidLow = player->GetGUID().GetCounter();
        if (IsSpecFrozen(guidLow, activeSpec))
        {
            LOG_WARN("module.page4",
                "CanResetTalents: denied reset for guid={} spec={} (spec is frozen until relogin reconciliation)",
                guidLow, uint32(activeSpec));
            return false;
        }

        // Only perform the synchronous health check when active spec actually holds Page 4 points.
        if (player->GetPage4UsedTalentCount(activeSpec) > 0)
        {
            // Shared cooldown with learning; noResetCost resets (GM / AT_LOGIN_RESET_TALENTS) are exempt.
            if (!noResetCost && IsOnMutationCooldown(guidLow, getMSTime()))
            {
                if (_verbose)
                {
                    LOG_INFO("module.page4",
                        "CanResetTalents: denied reset for guid={} spec={} (cooldown {}ms active)",
                        guidLow, uint32(activeSpec), _learnCooldownMs);
                }
                return false;
            }

            if (!CheckPage4TableReachableSync(guidLow, activeSpec))
            {
                LOG_ERROR("module.page4",
                    "CanResetTalents: DB health check failed for character_page4_talent (guid={} spec={}); aborting entire reset",
                    guidLow, uint32(activeSpec));
                return false;
            }
        }

        return true;
    }

    Page4LearnError Page4TalentLedgerMgr::ValidateLearnNode(Player* player, uint8 requestedSpec, uint16 nodeId) const
    {
        if (!_enabled)
            return Page4LearnError::MODULE_DISABLED;

        if (!player)
            return Page4LearnError::INVALID_PLAYER;

        if (IsRandomBotPlayer(player))
            return Page4LearnError::RANDOM_BOT_DENIED;

        if (IsHeadlessSession(player))
            return Page4LearnError::HEADLESS_WRITE_DENIED;

        Page4NodeDef const* node = FindPage4Node(nodeId);
        if (!node)
            return Page4LearnError::UNKNOWN_NODE;

        if (node->classId != player->getClass())
            return Page4LearnError::WRONG_CLASS;

        // Level unlock gates (finalized #944 / #945):
        //   Regular classes: <20 locked, 20..29 preview-only (gray, no spending), >=30 unlocked.
        //   Death Knight:    <55 locked, >=55 unlocked on birth (NOT blocked by regular level-30 gate).
        uint8 const level = player->GetLevel();
        if (player->getClass() == CLASS_DEATH_KNIGHT)
        {
            if (level < PAGE4_DK_UNLOCK_LEVEL)
                return Page4LearnError::LEVEL_LOCKED;
        }
        else
        {
            if (level < PAGE4_REGULAR_PREVIEW_LEVEL)
                return Page4LearnError::LEVEL_LOCKED;
            if (level < PAGE4_REGULAR_UNLOCK_LEVEL)
                return Page4LearnError::LEVEL_LOCKED_PREVIEW;
        }

        // Only active spec may be modified
        uint8 const activeSpec = player->GetActiveSpec();
        if (activeSpec >= PAGE4_MAX_SPEC_SLOTS || requestedSpec != activeSpec)
            return Page4LearnError::INACTIVE_SPEC_DENIED;

        uint32 const guidLow = player->GetGUID().GetCounter();
        // Freeze guard: block further mutations after failed/unknown DB commit until relogin reconciliation.
        if (IsSpecFrozen(guidLow, activeSpec))
            return Page4LearnError::SPEC_FROZEN;

        // Shared per-player mutation cooldown (learn + reset)
        if (IsOnMutationCooldown(guidLow, getMSTime()))
            return Page4LearnError::COOLDOWN_ACTIVE;

        // Authoritative budget & over-cap lock (TBD-01)
        uint32 const cap = player->CalculateTalentsPoints();
        uint32 const oldUsed = player->GetUsedTalentCount();
        uint32 const page4Used = player->GetPage4UsedTalentCount(activeSpec);
        uint64 const usedTotal = uint64(oldUsed) + uint64(page4Used);

        if (usedTotal >= cap)
            return usedTotal > cap ? Page4LearnError::OVER_CAP_LOCKED : Page4LearnError::NO_FREE_POINTS;

        if (player->GetFreeTalentPoints() == 0)
            return Page4LearnError::NO_FREE_POINTS;

        if (page4Used >= PAGE4_MAX_TOTAL_POINTS)
            return Page4LearnError::PAGE4_CAP_REACHED;

        // Inspect current spec ledger
        uint8 curRank = 0;
        if (Page4CharacterLedger const* ledger = GetLedger(guidLow))
        {
            auto const& specMap = ledger->specs[activeSpec];
            auto nodeIt = specMap.find(nodeId);
            if (nodeIt != specMap.end())
                curRank = nodeIt->second;

            // Prereq check (finalized #944/#945: minRank=1; tier thresholds T2=5/T3=10/T4=15 enforce pacing)
            if (node->prereqNodeId != 0)
            {
                auto prereqIt = specMap.find(node->prereqNodeId);
                uint8 const prereqRank = prereqIt != specMap.end() ? prereqIt->second : 0;
                if (prereqRank < node->prereqMinRank)
                    return Page4LearnError::PREREQ_NOT_MET;
            }

            // Mutual exclusion check (⑨ <-> ⑩)
            if (node->exclusiveNodeId != 0)
            {
                auto exclIt = specMap.find(node->exclusiveNodeId);
                if (exclIt != specMap.end() && exclIt->second > 0)
                    return Page4LearnError::EXCLUSIVE_CONFLICT;
            }
        }
        else if (node->prereqNodeId != 0)
        {
            return Page4LearnError::PREREQ_NOT_MET;
        }

        if (curRank >= node->maxRank)
            return Page4LearnError::NODE_MAX_RANK;

        if (page4Used < node->tierRequiredPoints)
            return Page4LearnError::TIER_THRESHOLD_NOT_MET;

        return Page4LearnError::OK;
    }

    bool Page4TalentLedgerMgr::PersistLearnNodeSync(uint32 guidLow, uint8 spec, uint16 nodeId, uint8 newRank)
    {
        uint32 const now = uint32(GameTime::GetGameTime().count());
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        trans->Append(
            "INSERT INTO character_page4_talent (guid, spec_group, node_id, talent_rank, updated_at) "
            "VALUES ({}, {}, {}, {}, {}) "
            "ON DUPLICATE KEY UPDATE talent_rank = VALUES(talent_rank), updated_at = VALUES(updated_at)",
            guidLow, uint32(spec), uint32(nodeId), uint32(newRank), now);

        uint32 const startMs = getMSTime();
        bool const ok = CharacterDatabase.TryDirectCommitTransaction(trans);
        uint32 const elapsedMs = GetMSTimeDiffToNow(startMs);

        if (_slowCommitWarnMs > 0 && elapsedMs > _slowCommitWarnMs)
        {
            LOG_WARN("module.page4",
                "PersistLearnNodeSync: slow commit {}ms (threshold {}ms) guid={} spec={} node={} talent_rank={} ok={}",
                elapsedMs, _slowCommitWarnMs, guidLow, uint32(spec), uint32(nodeId), uint32(newRank), ok);
        }

        if (!ok)
        {
            // NOTE: TryDirectCommitTransaction's frozen bool contract cannot pass the failure
            // category back to module code. Correlate the immediately preceding sql.sql log
            // (reason=null_transaction|empty_sync_pool|empty_transaction|deadlock_retry_exhausted|connection_lost|sql_error).
            LOG_ERROR("module.page4",
                "PersistLearnNodeSync: commit returned false cause=unknown_at_module_bool_boundary "
                "guid={} spec={} node={} talent_rank={} elapsed={}ms "
                "(correlate preceding sql.sql TryDirectCommitTransaction reason=... log)",
                guidLow, uint32(spec), uint32(nodeId), uint32(newRank), elapsedMs);
        }

        return ok;
    }

    bool Page4TalentLedgerMgr::PersistResetSpecSync(uint32 guidLow, uint8 spec)
    {
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        trans->Append(
            "DELETE FROM character_page4_talent WHERE guid = {} AND spec_group = {}",
            guidLow, uint32(spec));

        uint32 const startMs = getMSTime();
        bool const ok = CharacterDatabase.TryDirectCommitTransaction(trans);
        uint32 const elapsedMs = GetMSTimeDiffToNow(startMs);

        if (_slowCommitWarnMs > 0 && elapsedMs > _slowCommitWarnMs)
        {
            LOG_WARN("module.page4",
                "PersistResetSpecSync: slow commit {}ms (threshold {}ms) guid={} spec={} ok={}",
                elapsedMs, _slowCommitWarnMs, guidLow, uint32(spec), ok);
        }

        if (!ok)
        {
            // NOTE: TryDirectCommitTransaction's frozen bool contract cannot pass the failure
            // category back to module code. Correlate the immediately preceding sql.sql log
            // (reason=null_transaction|empty_sync_pool|empty_transaction|deadlock_retry_exhausted|connection_lost|sql_error).
            LOG_ERROR("module.page4",
                "PersistResetSpecSync: commit returned false cause=unknown_at_module_bool_boundary "
                "guid={} spec={} elapsed={}ms "
                "(correlate preceding sql.sql TryDirectCommitTransaction reason=... log)",
                guidLow, uint32(spec), elapsedMs);
        }

        return ok;
    }

    bool Page4TalentLedgerMgr::PersistResetAndClearIntentSync(uint32 guidLow, uint8 spec)
    {
        // Atomic single-transaction delete: clears BOTH talent rows and pending-reset intent row
        // together so there is zero split-brain window between the two tables.
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        trans->Append(
            "DELETE FROM character_page4_talent WHERE guid = {} AND spec_group = {}",
            guidLow, uint32(spec));
        trans->Append(
            "DELETE FROM character_page4_pending_reset WHERE guid = {} AND spec_group = {}",
            guidLow, uint32(spec));

        uint32 const startMs = getMSTime();
        bool const ok = CharacterDatabase.TryDirectCommitTransaction(trans);
        uint32 const elapsedMs = GetMSTimeDiffToNow(startMs);

        if (_slowCommitWarnMs > 0 && elapsedMs > _slowCommitWarnMs)
        {
            LOG_WARN("module.page4",
                "PersistResetAndClearIntentSync: slow commit {}ms (threshold {}ms) guid={} spec={} ok={}",
                elapsedMs, _slowCommitWarnMs, guidLow, uint32(spec), ok);
        }

        if (!ok)
        {
            LOG_ERROR("module.page4",
                "PersistResetAndClearIntentSync: commit returned false cause=unknown_at_module_bool_boundary "
                "guid={} spec={} elapsed={}ms "
                "(correlate preceding sql.sql TryDirectCommitTransaction reason=... log)",
                guidLow, uint32(spec), elapsedMs);
        }

        return ok;
    }

    bool Page4TalentLedgerMgr::UpsertPendingResetIntentSync(Page4PendingResetJob const& job, char const* lastError)
    {
        char const* safeErr = (lastError && lastError[0] != '\0') ? lastError : "unspecified";
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        trans->Append(
            "INSERT INTO character_page4_pending_reset "
            "(guid, spec_group, created_at, retry_count, next_retry_at, last_error) "
            "VALUES ({}, {}, {}, {}, {}, '{}') "
            "ON DUPLICATE KEY UPDATE retry_count = VALUES(retry_count), "
            "next_retry_at = VALUES(next_retry_at), last_error = VALUES(last_error)",
            job.guidLow,
            uint32(job.specGroup),
            job.createdAt,
            uint32(job.retryCount),
            job.nextRetryAt,
            safeErr);

        uint32 const startMs = getMSTime();
        bool const ok = CharacterDatabase.TryDirectCommitTransaction(trans);
        uint32 const elapsedMs = GetMSTimeDiffToNow(startMs);

        if (_slowCommitWarnMs > 0 && elapsedMs > _slowCommitWarnMs)
        {
            LOG_WARN("module.page4",
                "UpsertPendingResetIntentSync: slow commit {}ms (threshold {}ms) guid={} spec={} ok={}",
                elapsedMs, _slowCommitWarnMs, job.guidLow, uint32(job.specGroup), ok);
        }

        return ok;
    }

    Page4LearnError Page4TalentLedgerMgr::LearnNode(Player* player, uint8 requestedSpec, uint16 nodeId)
    {
        Page4LearnError const err = ValidateLearnNode(player, requestedSpec, nodeId);
        if (err != Page4LearnError::OK)
            return err;

        uint32 const guidLow = player->GetGUID().GetCounter();
        uint8 const spec = player->GetActiveSpec();
        Page4NodeDef const* node = FindPage4Node(nodeId);
        if (!node)
            return Page4LearnError::UNKNOWN_NODE;

        Page4CharacterLedger& ledger = _ledgers[guidLow];
        uint8 const oldRank = ledger.specs[spec].count(nodeId) ? ledger.specs[spec][nodeId] : 0;
        uint8 const newRank = uint8(oldRank + 1);

        // Record shared mutation timestamp before synchronous DB commit.
        TouchMutationCooldown(guidLow, getMSTime());

        // TBD-07: ALWAYS commit to DB synchronously BEFORE mutating memory or auras.
        // Because bool TryDirectCommitTransaction cannot distinguish definite failure from
        // COMMIT-time connection loss (unknown outcome), ANY false return leaves memory
        // untouched AND freezes this spec until relogin reconciliation.
        if (!PersistLearnNodeSync(guidLow, spec, nodeId, newRank))
        {
            FreezeSpec(guidLow, spec, "PersistLearnNodeSync returned false (failed or commit outcome unknown)");
            return Page4LearnError::DB_COMMIT_FAILED;
        }

        // Commit succeeded -> apply memory ledger, core counter, settlement, and effect stub.
        ledger.specs[spec][nodeId] = newRank;
        ledger.specTotals[spec] += 1;
        player->SetPage4UsedTalentCount(spec, ledger.specTotals[spec]);
        player->InitTalentForLevel();
        ApplyNodeEffectStub(player, *node, newRank);

        return Page4LearnError::OK;
    }

    bool Page4TalentLedgerMgr::CanLearnVanillaTalent(Player* player, TalentEntry const* talentInfo, uint32 talentRank) const
    {
        // SINGLE authoritative vanilla talent over-cap lock (called from Player.cpp:14407).
        // Also covers CMSG_LEARN_PREVIEW_TALENTS (SkillHandler.cpp:34-55) which loops LearnTalent().
        // Core Player::LearnTalent() is intentionally NOT patched to avoid dual-implementation conflicts.
        if (!_enabled || !player || !talentInfo)
            return true;

        // Match core Player.cpp:14424-14431 current-rank lookup.
        uint32 currentRank = 0;
        for (uint8 rankIdx = 0; rankIdx < MAX_TALENT_RANK; ++rankIdx)
        {
            if (talentInfo->RankID[rankIdx] && player->HasTalent(talentInfo->RankID[rankIdx], player->GetActiveSpec()))
            {
                currentRank = rankIdx + 1;
                break;
            }
        }

        uint32 const requested = talentRank + 1;
        uint32 const delta = requested > currentRank ? (requested - currentRank) : 0;

        uint32 const cap = player->CalculateTalentsPoints();
        uint32 const oldUsed = player->GetUsedTalentCount();
        uint32 const page4Used = player->GetPage4UsedTalentCount();
        uint64 const usedTotal = uint64(oldUsed) + uint64(page4Used);

        if (usedTotal >= cap || usedTotal + delta > cap)
        {
            if (_verbose)
            {
                LOG_INFO("module.page4",
                    "CanLearnVanillaTalent: denied guid={} oldUsed={} page4Used={} delta={} cap={}",
                    player->GetGUID().GetCounter(), oldUsed, page4Used, delta, cap);
            }
            return false;
        }

        return true;
    }

    void Page4TalentLedgerMgr::OnTalentsReset(Player* player, bool /*noCost*/)
    {
        if (!_enabled || !player)
            return;

        // TBD-02: RandomBots never touch Page 4 DB table.
        if (IsRandomBotPlayer(player))
            return;

        uint32 const guidLow = player->GetGUID().GetCounter();
        uint8 const activeSpec = player->GetActiveSpec();
        if (activeSpec >= PAGE4_MAX_SPEC_SLOTS)
            return;

        // No Page 4 points in active spec -> nothing to delete in DB.
        auto it = _ledgers.find(guidLow);
        bool const hasInMemoryRows = (it != _ledgers.end() && !it->second.specs[activeSpec].empty());
        if (player->GetPage4UsedTalentCount(activeSpec) == 0 && !hasInMemoryRows)
            return;

        TouchMutationCooldown(guidLow, getMSTime());

        // Only clear the ACTIVE spec; leave the inactive spec untouched.
        if (!PersistResetSpecSync(guidLow, activeSpec))
        {
            // Layer 2 reset safety net:
            //   1. Freeze this player's active spec until relogin reconciliation.
            //   2. Keep in-memory Page 4 ledger & page4Used untouched so memory matches conservative DB truth.
            //   3. Re-run InitTalentForLevel() immediately because core resetTalents() already set
            //      freePoints = talentPointsForLevel (Player.cpp:3888) before firing this hook.
            //   4. Alert via LOG_ERROR and enqueue pending-reset compensation stub.
            //   5. Completed compensation MUST NOT charge the player gold again.
            FreezeSpec(guidLow, activeSpec, "PersistResetSpecSync returned false (failed or commit outcome unknown)");
            player->InitTalentForLevel();
            LOG_ERROR("module.page4",
                "OnTalentsReset: DB delete failed/unknown for guid={} spec={}; spec frozen, memory retained, "
                "enqueued pending-reset compensation (NO double-charging on completion)",
                guidLow, uint32(activeSpec));
            EnqueuePendingResetCompensation(guidLow, activeSpec, "persist_reset_failed_or_unknown");
            return;
        }

        RemoveSpecEffectsStub(player, activeSpec);

        it = _ledgers.find(guidLow);
        if (it != _ledgers.end())
        {
            it->second.specs[activeSpec].clear();
            it->second.specTotals[activeSpec] = 0;
            if (it->second.appliedSpec == activeSpec)
                it->second.appliedSpec = 0xFF;
        }

        player->SetPage4UsedTalentCount(activeSpec, 0);
        player->InitTalentForLevel();
    }

    void Page4TalentLedgerMgr::RemovePendingResetJobInMemory(uint32 guidLow, uint8 spec)
    {
        _pendingResetQueue.erase(
            std::remove_if(
                _pendingResetQueue.begin(),
                _pendingResetQueue.end(),
                [guidLow, spec](Page4PendingResetJob const& job)
                {
                    return job.guidLow == guidLow && job.specGroup == spec;
                }),
            _pendingResetQueue.end());
    }

    void Page4TalentLedgerMgr::LoadPendingResetQueueFromDB()
    {
        _pendingResetQueue.clear();
        if (!_enabled)
            return;

        QueryResult result = CharacterDatabase.Query(
            "SELECT guid, spec_group, created_at, retry_count, next_retry_at "
            "FROM character_page4_pending_reset");
        if (!result)
        {
            LOG_WARN("module.page4",
                "LoadPendingResetQueueFromDB: table character_page4_pending_reset empty or unreachable; "
                "relying on runtime enqueue and login reconciliation fallback.");
            return;
        }

        do
        {
            Field* fields = result->Fetch();
            uint32 const guidLow = fields[0].Get<uint32>();
            uint8 const specGroup = fields[1].Get<uint8>();
            if (specGroup >= PAGE4_MAX_SPEC_SLOTS)
            {
                LOG_WARN("module.page4",
                    "LoadPendingResetQueueFromDB: skipping invalid spec_group={} for guid={}",
                    uint32(specGroup), guidLow);
                continue;
            }

            bool duplicate = false;
            for (Page4PendingResetJob const& existing : _pendingResetQueue)
            {
                if (existing.guidLow == guidLow && existing.specGroup == specGroup)
                {
                    duplicate = true;
                    break;
                }
            }
            if (duplicate)
                continue;

            Page4PendingResetJob job;
            job.guidLow = guidLow;
            job.specGroup = specGroup;
            job.createdAt = fields[2].Get<uint32>();
            job.retryCount = fields[3].Get<uint8>();
            job.nextRetryAt = fields[4].Get<uint32>();
            job.persistedToDb = true;
            _pendingResetQueue.push_back(job);
        } while (result->NextRow());

        if (!_pendingResetQueue.empty())
        {
            LOG_INFO("module.page4",
                "LoadPendingResetQueueFromDB: loaded {} pending reset intent job(s).",
                _pendingResetQueue.size());
        }
    }

    void Page4TalentLedgerMgr::EnqueuePendingResetCompensation(uint32 guidLow, uint8 spec, char const* lastError)
    {
        // BILLING INVARIANT: When retry/reconciliation succeeds, NEVER charge the player again!
        if (spec >= PAGE4_MAX_SPEC_SLOTS)
            return;

        for (Page4PendingResetJob const& job : _pendingResetQueue)
        {
            if (job.guidLow == guidLow && job.specGroup == spec)
                return;
        }

        uint32 const nowSec = uint32(GameTime::GetGameTime().count());
        uint32 const initialDelaySec = ComputePendingResetBackoffSec(
            0, _pendingResetRetryInitialSec, _pendingResetRetryMaxSec);

        Page4PendingResetJob job;
        job.guidLow = guidLow;
        job.specGroup = spec;
        job.retryCount = 0;
        job.createdAt = nowSec;
        job.nextRetryAt = nowSec + initialDelaySec;
        job.persistedToDb = UpsertPendingResetIntentSync(job, lastError);
        if (!job.persistedToDb)
        {
            LOG_ERROR("module.page4",
                "EnqueuePendingResetCompensation: failed to persist intent row for guid={} spec={}; "
                "keeping job in memory for retry.",
                guidLow, uint32(spec));
        }

        _pendingResetQueue.push_back(job);
    }

    void Page4TalentLedgerMgr::OnWorldUpdate(uint32 diff)
    {
        // Zero-overhead fast path when disabled or queue is empty.
        if (!_enabled || _pendingResetQueue.empty())
        {
            _pendingResetScanAccumMs = 0;
            return;
        }

        uint32 const intervalMs = _pendingResetScanIntervalMs > 0
            ? _pendingResetScanIntervalMs
            : PAGE4_DEFAULT_PENDING_RESET_SCAN_INTERVAL_MS;

        _pendingResetScanAccumMs += diff;
        if (_pendingResetScanAccumMs < intervalMs)
            return;

        _pendingResetScanAccumMs %= intervalMs;
        ProcessPendingResetQueue(uint32(GameTime::GetGameTime().count()));
    }

    void Page4TalentLedgerMgr::ProcessPendingResetQueue(uint32 nowSec)
    {
        // Zero-overhead fast path when queue is empty.
        if (_pendingResetQueue.empty())
            return;

        // Bound DB work per tick to avoid world-thread stalls after a DB outage recovers.
        std::size_t processed = 0;
        for (std::size_t idx = 0; idx < _pendingResetQueue.size() && processed < PAGE4_PENDING_RESET_MAX_BATCH_PER_TICK; )
        {
            Page4PendingResetJob& job = _pendingResetQueue[idx];
            if (nowSec < job.nextRetryAt)
            {
                ++idx;
                continue;
            }

            ++processed;
            uint32 const guidLow = job.guidLow;
            uint8 const spec = job.specGroup;

            if (PersistResetAndClearIntentSync(guidLow, spec))
            {
                _pendingResetQueue.erase(_pendingResetQueue.begin() + static_cast<std::ptrdiff_t>(idx));

                // If player is still online, reconcile memory/effects/freeze WITHOUT double-charging gold.
                // If offline, next LoadFromDB will read 0 rows for this spec automatically.
                if (Player* player = ObjectAccessor::FindPlayerByLowGUID(guidLow))
                {
                    RemoveSpecEffectsStub(player, spec);
                    auto ledgerIt = _ledgers.find(guidLow);
                    if (ledgerIt != _ledgers.end())
                    {
                        ledgerIt->second.specs[spec].clear();
                        ledgerIt->second.specTotals[spec] = 0;
                        ledgerIt->second.frozenSpecs[spec] = false;
                        if (ledgerIt->second.appliedSpec == spec)
                            ledgerIt->second.appliedSpec = 0xFF;
                    }
                    player->SetPage4UsedTalentCount(spec, 0);
                    player->InitTalentForLevel();
                }

                LOG_INFO("module.page4",
                    "ProcessPendingResetQueue: compensated reset guid={} spec={} (NO double-charging).",
                    guidLow, uint32(spec));
                continue;
            }

            // Failure: saturating retry increment + exponential backoff capped at PendingResetRetryMaxSec.
            if (job.retryCount < 255)
                ++job.retryCount;
            uint32 const delaySec = ComputePendingResetBackoffSec(
                job.retryCount, _pendingResetRetryInitialSec, _pendingResetRetryMaxSec);
            job.nextRetryAt = nowSec + delaySec;
            job.persistedToDb = UpsertPendingResetIntentSync(job, "retry_persist_reset_failed");
            LOG_ERROR("module.page4",
                "ProcessPendingResetQueue: retry failed guid={} spec={} retryCount={} nextDelaySec={} persisted={}",
                guidLow, uint32(spec), uint32(job.retryCount), delaySec, job.persistedToDb);
            ++idx;
        }
    }

    void Page4TalentLedgerMgr::ReconcilePendingResetsOnLogin(Player* player, Page4CharacterLedger& ledger)
    {
        // Layer 3 reset safety net (runs in LoadFromDB BEFORE querying character_page4_talent).
        if (!player)
            return;

        uint32 const guidLow = player->GetGUID().GetCounter();
        std::set<uint8> pendingSpecs;

        for (Page4PendingResetJob const& job : _pendingResetQueue)
        {
            if (job.guidLow == guidLow && job.specGroup < PAGE4_MAX_SPEC_SLOTS)
                pendingSpecs.insert(job.specGroup);
        }

        QueryResult result = CharacterDatabase.Query(
            "SELECT spec_group FROM character_page4_pending_reset WHERE guid = {}", guidLow);
        if (result)
        {
            do
            {
                uint8 const specGroup = result->Fetch()[0].Get<uint8>();
                if (specGroup < PAGE4_MAX_SPEC_SLOTS)
                    pendingSpecs.insert(specGroup);
            } while (result->NextRow());
        }

        for (uint8 spec : pendingSpecs)
        {
            if (PersistResetAndClearIntentSync(guidLow, spec))
            {
                RemovePendingResetJobInMemory(guidLow, spec);
                ledger.frozenSpecs[spec] = false;
                LOG_INFO("module.page4",
                    "ReconcilePendingResetsOnLogin: reconciled guid={} spec={} (NO double-charging).",
                    guidLow, uint32(spec));
            }
            else
            {
                ledger.frozenSpecs[spec] = true;
                EnqueuePendingResetCompensation(guidLow, spec, "login_reconcile_failed");
                LOG_ERROR("module.page4",
                    "ReconcilePendingResetsOnLogin: failed guid={} spec={}; keeping spec frozen until resolved.",
                    guidLow, uint32(spec));
            }
        }
    }

    void Page4TalentLedgerMgr::OnSpecChanged(Player* player, uint8 newSpec)
    {
        if (!_enabled || !player)
            return;

        uint32 const guidLow = player->GetGUID().GetCounter();
        auto it = _ledgers.find(guidLow);
        if (it == _ledgers.end())
            return;

        Page4CharacterLedger& ledger = it->second;
        if (ledger.appliedSpec < PAGE4_MAX_SPEC_SLOTS && ledger.appliedSpec != newSpec)
            RemoveSpecEffectsStub(player, ledger.appliedSpec);

        ledger.appliedSpec = newSpec;

        if (ShouldApplyEffects(player) && newSpec < PAGE4_MAX_SPEC_SLOTS)
            ApplyActiveSpecEffectsStub(player);
    }

    void Page4TalentLedgerMgr::OnDeleteFromDB(CharacterDatabaseTransaction trans, uint32 guid)
    {
        // Executed inside core Player::DeleteFromDB() transaction (Player.cpp:4341).
        if (trans)
        {
            trans->Append("DELETE FROM character_page4_talent WHERE guid = {}", guid);
            trans->Append("DELETE FROM character_page4_pending_reset WHERE guid = {}", guid);
        }

        _pendingResetQueue.erase(
            std::remove_if(
                _pendingResetQueue.begin(),
                _pendingResetQueue.end(),
                [guid](Page4PendingResetJob const& job)
                {
                    return job.guidLow == guid;
                }),
            _pendingResetQueue.end());

        _ledgers.erase(guid);
    }

    void Page4TalentLedgerMgr::OnPlayerEquip(Player* player, Item* item, uint8 /*bag*/, uint8 /*slot*/, bool /*update*/)
    {
        // Step 2b-2: delegate Shaman Earthwarden joint "main-hand + shield" check to effect layer.
        sPage4EffectState->OnPlayerEquip(player, item);
    }

    void Page4TalentLedgerMgr::OnPlayerUnequip(Player* player, Item* item)
    {
        // Step 2b-2: delegate Shaman Earthwarden joint "main-hand + shield" cleanup to effect layer.
        sPage4EffectState->OnPlayerUnequip(player, item);
    }

    void Page4TalentLedgerMgr::ApplyNodeEffectStub(Player* player, Page4NodeDef const& node, uint8 newRank)
    {
        // Step 2b-2: delegate to effect mounting skeleton (safe no-op if 83xxx DBC not yet loaded).
        sPage4EffectState->OnNodeLearned(player, node, newRank);
    }

    void Page4TalentLedgerMgr::ApplyActiveSpecEffectsStub(Player* player)
    {
        // Step 2b-2: mount all learned effects for player->GetActiveSpec() (safe no-op if 83xxx DBC absent).
        sPage4EffectState->MountActiveSpecEffects(player);
    }

    void Page4TalentLedgerMgr::RemoveSpecEffectsStub(Player* player, uint8 spec)
    {
        // Step 2b-2: remove mounted auras & clean runtime state belonging to `spec`.
        sPage4EffectState->RemoveSpecEffects(player, spec);
    }
}
