/*
 * Soulcore Page 4 Talents — Authoritative C++ Ledger Manager (Step 1 closeout)
 *
 * Responsibilities:
 *  - Load both dual-spec Page 4 counts for ALL characters in OnPlayerLoadFromDB
 *    (PlayerStorage.cpp:5508, BEFORE m_activeSpec at :5544 and InitTalentForLevel at :5577).
 *  - Reconcile any pending-reset intent rows before loading spec counts (Step 2 stub).
 *  - Defer effect mounting to OnPlayerLogin (after m_activeSpec & _LoadInventory are ready).
 *  - Enforce fail-closed validation (level/class/spec/frozen/cooldown/tier/prereq/exclusive/cap/over-cap/bot/session).
 *  - Provide the SINGLE authoritative over-cap lock for vanilla talent learning via
 *    OnPlayerCanLearnTalent (Player.cpp:14407) — no duplicate core LearnTalent lock.
 *  - Write-DB-before-memory transactional contract (TBD-07) using patched
 *    DatabaseWorkerPool::TryDirectCommitTransaction (DatabaseWorkerPool.h/.cpp).
 *    Any false return (definite error OR unknown commit outcome) leaves memory unchanged
 *    and freezes that player's spec until logout/relogin reconciliation.
 *  - Three-layer talent-reset safety net:
 *      1. Pre-check hook OnPlayerCanResetTalents (table reachability + frozen + cooldown check).
 *      2. Post-reset failure freeze + InitTalentForLevel recalibration + pending-reset compensation stub
 *         (NO double-charging when compensation completes).
 *      3. Login reconciliation before LoadFromDB counts.
 *  - Clean up character_page4_talent in OnPlayerDeleteFromDB inside core's transaction.
 */

#ifndef PAGE4_TALENT_LEDGER_H
#define PAGE4_TALENT_LEDGER_H

#include "DatabaseEnvFwd.h"
#include "Define.h"
#include "Page4TalentDefs.h"

#include <array>
#include <unordered_map>
#include <vector>

struct TalentEntry;
class Item;
class Player;

namespace Page4Talents
{
    struct Page4CharacterLedger
    {
        std::array<std::unordered_map<uint16, uint8>, PAGE4_MAX_SPEC_SLOTS> specs{};
        std::array<uint32, PAGE4_MAX_SPEC_SLOTS> specTotals{ 0, 0 };
        std::array<bool, PAGE4_MAX_SPEC_SLOTS> frozenSpecs{ false, false };
        uint32 lastMutationMs = 0;
        bool hasMutationTimestamp = false;
        uint8 appliedSpec = 0xFF; // 0xFF = effects not yet mounted
    };

    // Finalized default config values (must match conf/page4_talents.conf.dist)
    constexpr uint32 PAGE4_DEFAULT_LEARN_COOLDOWN_MS = 250;
    constexpr uint32 PAGE4_DEFAULT_SLOW_COMMIT_WARN_MS = 50;
    constexpr uint32 PAGE4_DEFAULT_PENDING_RESET_RETRY_INITIAL_SEC = 5;
    constexpr uint32 PAGE4_DEFAULT_PENDING_RESET_RETRY_MAX_SEC = 300;
    constexpr uint32 PAGE4_DEFAULT_PENDING_RESET_SCAN_INTERVAL_MS = 1000;
    // Cap pending-reset DB retries per WorldScript::OnUpdate tick to avoid recovery bursts.
    constexpr std::size_t PAGE4_PENDING_RESET_MAX_BATCH_PER_TICK = 8;

    // Mirrored to table character_page4_pending_reset (name & columns finalized #948/#950).
    // Timestamps use Unix seconds (matching DB columns) to avoid 49-day uint32 ms wraparound.
    // Completed compensation MUST NOT re-charge the player.
    struct Page4PendingResetJob
    {
        uint32 guidLow = 0;
        uint8 specGroup = 0;
        uint8 retryCount = 0;
        uint32 createdAt = 0;
        uint32 nextRetryAt = 0;
        bool persistedToDb = false;
    };

    class Page4TalentLedgerMgr
    {
    public:
        static Page4TalentLedgerMgr* instance();

        // Configuration
        void SetConfig(bool enabled,
            bool verbose,
            uint32 learnCooldownMs = PAGE4_DEFAULT_LEARN_COOLDOWN_MS,
            uint32 slowCommitWarnMs = PAGE4_DEFAULT_SLOW_COMMIT_WARN_MS,
            uint32 pendingResetRetryInitialSec = PAGE4_DEFAULT_PENDING_RESET_RETRY_INITIAL_SEC,
            uint32 pendingResetRetryMaxSec = PAGE4_DEFAULT_PENDING_RESET_RETRY_MAX_SEC,
            uint32 pendingResetScanIntervalMs = PAGE4_DEFAULT_PENDING_RESET_SCAN_INTERVAL_MS);
        [[nodiscard]] bool IsEnabled() const { return _enabled; }
        [[nodiscard]] bool IsVerbose() const { return _verbose; }
        [[nodiscard]] uint32 GetLearnCooldownMs() const { return _learnCooldownMs; }
        [[nodiscard]] uint32 GetSlowCommitWarnMs() const { return _slowCommitWarnMs; }
        [[nodiscard]] uint32 GetPendingResetRetryInitialSec() const { return _pendingResetRetryInitialSec; }
        [[nodiscard]] uint32 GetPendingResetRetryMaxSec() const { return _pendingResetRetryMaxSec; }
        [[nodiscard]] uint32 GetPendingResetScanIntervalMs() const { return _pendingResetScanIntervalMs; }

        // Pure exponential backoff helper for pending-reset retries (default: 5, 10, 20, 40, 80, 160, 300, ...).
        [[nodiscard]] static constexpr uint32 ComputePendingResetBackoffSec(
            uint8 retryCount,
            uint32 initialSec = PAGE4_DEFAULT_PENDING_RESET_RETRY_INITIAL_SEC,
            uint32 maxSec = PAGE4_DEFAULT_PENDING_RESET_RETRY_MAX_SEC)
        {
            if (initialSec == 0 || maxSec == 0)
                return 0;

            uint32 const effectiveMax = maxSec < initialSec ? initialSec : maxSec;
            uint32 delay = initialSec;
            for (uint8 i = 0; i < retryCount; ++i)
            {
                if (delay > effectiveMax / 2)
                    return effectiveMax;
                delay *= 2;
            }
            return delay > effectiveMax ? effectiveMax : delay;
        }

        // Bot & session classification (TBD-02)
        // - Under MOD_PLAYERBOTS: uses sRandomPlayerbotMgr.IsRandomBot(player)
        //   (RandomPlayerbotMgr.h:135, .cpp:2660-2682) to early-out ONLY RandomBots
        //   while keeping counts & passive effects for summoned headless AltBots.
        // - Without MOD_PLAYERBOTS: falls back conservatively to WorldSession::IsHeadless()
        //   (WorldSession.h:1282, .cpp:148) for effect mounting (counts STILL loaded).
        // - Ledger mutations (learn/reset via UI) are ONLY allowed from real human client sessions
        //   (!IsRandomBot && !IsHeadless).
        [[nodiscard]] static bool IsHeadlessSession(Player const* player);
        [[nodiscard]] static bool IsRandomBotPlayer(Player* player);
        [[nodiscard]] static bool ShouldApplyEffects(Player* player);
        [[nodiscard]] static bool CanMutateLedger(Player* player);

        // Freeze state guards (prevents divergent writes after failed/unknown DB commits until relogin)
        void FreezeSpec(uint32 guidLow, uint8 spec, char const* reason);
        [[nodiscard]] bool IsSpecFrozen(uint32 guidLow, uint8 spec) const;
        void ClearFrozenState(uint32 guidLow);

        // Shared per-player mutation cooldown guards (learn + reset, default 250ms)
        [[nodiscard]] bool IsOnMutationCooldown(uint32 guidLow, uint32 nowMs) const;
        void TouchMutationCooldown(uint32 guidLow, uint32 nowMs);

        // Lifecycle hooks
        void LoadFromDB(Player* player);
        void OnPlayerLogin(Player* player);
        void OnPlayerJustDied(Player* player);
        void OnLogout(Player* player);
        [[nodiscard]] bool CanResetTalents(Player* player, bool noResetCost);
        void OnTalentsReset(Player* player, bool noCost);
        void OnSpecChanged(Player* player, uint8 newSpec);
        void OnDeleteFromDB(CharacterDatabaseTransaction trans, uint32 guid);

        // Step 2 stubs for Shaman shield/main-hand joint check (OnPlayerEquip / OnPlayerUnequip)
        void OnPlayerEquip(Player* player, Item* item, uint8 bag, uint8 slot, bool update);
        void OnPlayerUnequip(Player* player, Item* item);

        // Authoritative validation & mutation
        [[nodiscard]] Page4LearnError ValidateLearnNode(Player* player, uint8 requestedSpec, uint16 nodeId) const;
        [[nodiscard]] Page4LearnError LearnNode(Player* player, uint8 requestedSpec, uint16 nodeId);

        // Single authoritative vanilla talent over-cap lock (called from OnPlayerCanLearnTalent)
        [[nodiscard]] bool CanLearnVanillaTalent(Player* player, TalentEntry const* talentInfo, uint32 talentRank) const;

        // Read-only ledger snapshot & active node rank helpers
        [[nodiscard]] Page4CharacterLedger const* GetLedger(uint32 guidLow) const;
        [[nodiscard]] uint8 GetActiveNodeRank(Player const* player, uint16 nodeId) const;

        // Reset pre-check table health probe (Layer 1)
        [[nodiscard]] bool CheckPage4TableReachableSync(uint32 guidLow, uint8 spec) const;

        // Pending-reset compensation queue & login reconciliation DB wiring (NO double-charging on completion)
        [[nodiscard]] bool HasPendingResetJobs() const { return !_pendingResetQueue.empty(); }
        void LoadPendingResetQueueFromDB();
        void OnWorldUpdate(uint32 diff);
        void ProcessPendingResetQueue(uint32 nowSec);

    private:
        Page4TalentLedgerMgr() = default;

        // Synchronous DB persistence via patched DatabaseWorkerPool::TryDirectCommitTransaction.
        // Returns true ONLY when the transaction commit is confirmed successful.
        // Both definite errors and COMMIT-time connection drops return false; callers MUST
        // leave memory unchanged and freeze the affected spec until relogin reconciliation.
        bool PersistLearnNodeSync(uint32 guidLow, uint8 spec, uint16 nodeId, uint8 newRank);
        bool PersistResetSpecSync(uint32 guidLow, uint8 spec);
        bool PersistResetAndClearIntentSync(uint32 guidLow, uint8 spec);
        bool UpsertPendingResetIntentSync(Page4PendingResetJob const& job, char const* lastError);

        // Compensation queue & login reconciliation (real DB reads/writes wired in staging)
        void EnqueuePendingResetCompensation(uint32 guidLow, uint8 spec, char const* lastError);
        void RemovePendingResetJobInMemory(uint32 guidLow, uint8 spec);
        void ReconcilePendingResetsOnLogin(Player* player, Page4CharacterLedger& ledger);

        // Step 2 effect mounting stubs (NO fabricated spell IDs)
        void ApplyNodeEffectStub(Player* player, Page4NodeDef const& node, uint8 newRank);
        void ApplyActiveSpecEffectsStub(Player* player);
        void RemoveSpecEffectsStub(Player* player, uint8 spec);

        bool _enabled = true;
        bool _verbose = false;
        uint32 _learnCooldownMs = PAGE4_DEFAULT_LEARN_COOLDOWN_MS;
        uint32 _slowCommitWarnMs = PAGE4_DEFAULT_SLOW_COMMIT_WARN_MS;
        uint32 _pendingResetRetryInitialSec = PAGE4_DEFAULT_PENDING_RESET_RETRY_INITIAL_SEC;
        uint32 _pendingResetRetryMaxSec = PAGE4_DEFAULT_PENDING_RESET_RETRY_MAX_SEC;
        uint32 _pendingResetScanIntervalMs = PAGE4_DEFAULT_PENDING_RESET_SCAN_INTERVAL_MS;
        uint32 _pendingResetScanAccumMs = 0;
        std::unordered_map<uint32, Page4CharacterLedger> _ledgers;
        std::vector<Page4PendingResetJob> _pendingResetQueue;
    };
}

#define sPage4TalentLedger Page4Talents::Page4TalentLedgerMgr::instance()

#endif // PAGE4_TALENT_LEDGER_H
