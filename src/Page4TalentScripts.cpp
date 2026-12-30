/*
 * Soulcore Page 4 Talents — Script Registrations (Step 1 skeleton)
 *
 * Ref: modules/mod-warband-camp/src/warband_camp.cpp:3650-3665
 * Ref: core/src/server/game/Scripting/ScriptDefines/PlayerScript.h:293,296,299,358,367,449,452,557
 * Ref: core/src/server/game/Scripting/ScriptDefines/WorldScript.h:28,35
 */

#include "Configuration/Config.h"
#include "Log.h"
#include "Page4GlyphEffects.h"
#include "Page4TalentCoefficients.h"
#include "Page4TalentEffects.h"
#include "Page4TalentLedger.h"
#include "Player.h"
#include "ScriptMgr.h"

namespace
{
    class Page4TalentWorldScript : public WorldScript
    {
    public:
        Page4TalentWorldScript()
            : WorldScript("Page4TalentWorldScript", {
                WORLDHOOK_ON_AFTER_CONFIG_LOAD,
                WORLDHOOK_ON_UPDATE,
                WORLDHOOK_ON_STARTUP
            })
        {
        }

        void OnAfterConfigLoad(bool /*reload*/) override
        {
            bool const enabled = sConfigMgr->GetOption<bool>("Page4Talents.Enable", true);
            bool const verbose = sConfigMgr->GetOption<bool>("Page4Talents.LogVerbose", false);
            uint32 const learnCooldownMs = sConfigMgr->GetOption<uint32>(
                "Page4Talents.LearnCooldownMs", Page4Talents::PAGE4_DEFAULT_LEARN_COOLDOWN_MS);
            uint32 const slowCommitWarnMs = sConfigMgr->GetOption<uint32>(
                "Page4Talents.SlowCommitWarnMs", Page4Talents::PAGE4_DEFAULT_SLOW_COMMIT_WARN_MS);
            uint32 const pendingResetRetryInitialSec = sConfigMgr->GetOption<uint32>(
                "Page4Talents.PendingResetRetryInitialSec", Page4Talents::PAGE4_DEFAULT_PENDING_RESET_RETRY_INITIAL_SEC);
            uint32 const pendingResetRetryMaxSec = sConfigMgr->GetOption<uint32>(
                "Page4Talents.PendingResetRetryMaxSec", Page4Talents::PAGE4_DEFAULT_PENDING_RESET_RETRY_MAX_SEC);
            uint32 const pendingResetScanIntervalMs = sConfigMgr->GetOption<uint32>(
                "Page4Talents.PendingResetScanIntervalMs", Page4Talents::PAGE4_DEFAULT_PENDING_RESET_SCAN_INTERVAL_MS);
            uint32 const shamanStancePollIntervalMs = sConfigMgr->GetOption<uint32>(
                "Page4Talents.ShamanStancePollIntervalMs", Page4Talents::PAGE4_DEFAULT_SHAMAN_STANCE_POLL_INTERVAL_MS);
            sPage4TalentLedger->SetConfig(
                enabled,
                verbose,
                learnCooldownMs,
                slowCommitWarnMs,
                pendingResetRetryInitialSec,
                pendingResetRetryMaxSec,
                pendingResetScanIntervalMs);
            sPage4EffectState->SetStancePollIntervalMs(shamanStancePollIntervalMs);

            // Step 2b-2: Load all 19 tunable balance coefficients into Page4RuntimeCoefficients.
            // NOTE: ConfigMgr::GetOption<double> is NOT explicitly instantiated in core
            // (core/src/common/Configuration/Config.cpp:807-820); read floats and widen to double.
            Page4Talents::Page4RuntimeCoefficients runtimeCoeffs;

            // ---- Mage: Timeweaver (7) ----
            runtimeCoeffs.mageDmgCut = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.Mage.DmgCut", static_cast<float>(runtimeCoeffs.mageDmgCut)));
            runtimeCoeffs.mageConvBase = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.Mage.ConvBase", static_cast<float>(runtimeCoeffs.mageConvBase)));
            runtimeCoeffs.mageSoftCapBase = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.Mage.SoftCapBase", static_cast<float>(runtimeCoeffs.mageSoftCapBase)));
            runtimeCoeffs.mageSoftCapSpCoeff = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.Mage.SoftCapSpCoeff", static_cast<float>(runtimeCoeffs.mageSoftCapSpCoeff)));
            runtimeCoeffs.mageSoftCapSlope = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.Mage.SoftCapSlope", static_cast<float>(runtimeCoeffs.mageSoftCapSlope)));
            runtimeCoeffs.mageHardCapSingle = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.Mage.HardCapSingle", static_cast<float>(runtimeCoeffs.mageHardCapSingle)));
            runtimeCoeffs.mageEvocationConvMult = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.Mage.EvocationConvMult", static_cast<float>(runtimeCoeffs.mageEvocationConvMult)));

            // ---- Death Knight: Necromancer (5) ----
            runtimeCoeffs.dkBoneBoltSpCoeff = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.DK.BoneBoltSpCoeff", static_cast<float>(runtimeCoeffs.dkBoneBoltSpCoeff)));
            runtimeCoeffs.dkStrToSpRatio = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.DK.StrToSpRatio", static_cast<float>(runtimeCoeffs.dkStrToSpRatio)));
            runtimeCoeffs.dkRpCap60s = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.DK.RpCap60s", static_cast<float>(runtimeCoeffs.dkRpCap60s)));
            runtimeCoeffs.dkPlagueConsumeSec = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.DK.PlagueConsumeSec", static_cast<float>(runtimeCoeffs.dkPlagueConsumeSec)));
            runtimeCoeffs.dkPlagueTargetIcdSec = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.DK.PlagueTargetIcdSec", static_cast<float>(runtimeCoeffs.dkPlagueTargetIcdSec)));

            // ---- Shaman: Earthwarden (7) ----
            runtimeCoeffs.shamanNonArmorDrCap = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.Shaman.NonArmorDrCap", static_cast<float>(runtimeCoeffs.shamanNonArmorDrCap)));
            runtimeCoeffs.shamanThreatMultCap = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.Shaman.ThreatMultCap", static_cast<float>(runtimeCoeffs.shamanThreatMultCap)));
            runtimeCoeffs.shamanAoeTargetCap = sConfigMgr->GetOption<uint32>(
                "Page4Talents.Shaman.AoeTargetCap", runtimeCoeffs.shamanAoeTargetCap);
            runtimeCoeffs.shamanManaCap60sPct = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.Shaman.ManaCap60sPct", static_cast<float>(runtimeCoeffs.shamanManaCap60sPct)));
            runtimeCoeffs.shamanSelfHealCap60sPct = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.Shaman.SelfHealCap60sPct", static_cast<float>(runtimeCoeffs.shamanSelfHealCap60sPct)));
            runtimeCoeffs.shamanTankHealScale = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.Shaman.TankHealScale", static_cast<float>(runtimeCoeffs.shamanTankHealScale)));
            runtimeCoeffs.shamanTankHealPvpMult = static_cast<double>(sConfigMgr->GetOption<float>(
                "Page4Talents.Shaman.TankHealPvpMult", static_cast<float>(runtimeCoeffs.shamanTankHealPvpMult)));

            runtimeCoeffs = Page4Talents::SanitizeRuntimeCoefficients(
                runtimeCoeffs,
                [](Page4Talents::CoefficientFallbackRecord const& rec)
                {
                    LOG_WARN("module.page4",
                        "OnAfterConfigLoad: invalid config value for {} (received={}, expected={}); "
                        "falling back to code default {}",
                        rec.confKey, rec.receivedValue, rec.expectedRange, rec.fallbackDefault);
                });

            Page4Talents::SetRuntimeCoefficients(runtimeCoeffs);

            int32 const rawShamanStancePollMaxPerTick = sConfigMgr->GetOption<int32>(
                "Page4Talents.ShamanStancePollMaxPerTick",
                static_cast<int32>(Page4Talents::PAGE4_DEFAULT_SHAMAN_STANCE_POLL_MAX_PER_TICK));
            uint32 shamanStancePollMaxPerTick = Page4Talents::PAGE4_DEFAULT_SHAMAN_STANCE_POLL_MAX_PER_TICK;
            if (rawShamanStancePollMaxPerTick < static_cast<int32>(Page4Talents::PAGE4_SHAMAN_STANCE_POLL_MAX_PER_TICK_MIN)
                || rawShamanStancePollMaxPerTick > static_cast<int32>(Page4Talents::PAGE4_SHAMAN_STANCE_POLL_MAX_PER_TICK_MAX))
            {
                LOG_WARN("module.page4",
                    "OnAfterConfigLoad: invalid config value for {} (received={}, expected=[{}, {}]); "
                    "falling back to code default {}",
                    "Page4Talents.ShamanStancePollMaxPerTick",
                    rawShamanStancePollMaxPerTick,
                    Page4Talents::PAGE4_SHAMAN_STANCE_POLL_MAX_PER_TICK_MIN,
                    Page4Talents::PAGE4_SHAMAN_STANCE_POLL_MAX_PER_TICK_MAX,
                    Page4Talents::PAGE4_DEFAULT_SHAMAN_STANCE_POLL_MAX_PER_TICK);
            }
            else
            {
                shamanStancePollMaxPerTick = static_cast<uint32>(rawShamanStancePollMaxPerTick);
            }
            sPage4EffectState->SetStancePollMaxPerTick(shamanStancePollMaxPerTick);
        }

        void OnUpdate(uint32 diff) override
        {
            sPage4TalentLedger->OnWorldUpdate(diff);
            sPage4EffectState->OnWorldUpdate(diff);
            Page4Glyphs::OnGlyphWorldUpdate(diff);
        }

        void OnStartup() override
        {
            if (!sPage4TalentLedger->IsEnabled())
            {
                LOG_INFO("module.page4", "[mod-page4-talents] Disabled by config (Page4Talents.Enable = 0).");
                return;
            }

            sPage4TalentLedger->LoadPendingResetQueueFromDB();

#if defined(MOD_PLAYERBOTS)
            LOG_INFO("module.page4",
                "[mod-page4-talents] Started (Step 1 skeleton). Bot guard: MOD_PLAYERBOTS active "
                "(IsRandomBot early-out; AltBot/SelfBot retain counts & passive effects; human-only mutations).");
#else
            // TBD-02 explicit degraded fallback warning when MOD_PLAYERBOTS is not compiled in.
            LOG_WARN("module.page4",
                "[mod-page4-talents] DEGRADED BOT GUARD: MOD_PLAYERBOTS is NOT defined! "
                "Falling back conservatively to WorldSession::IsHeadless() — effects will NOT mount on "
                "headless sessions (including summoned AltBots), while page4Used counts STILL load for settlement.");
#endif
        }
    };

    class Page4TalentPlayerScript : public PlayerScript
    {
    public:
        Page4TalentPlayerScript()
            : PlayerScript("Page4TalentPlayerScript", {
                PLAYERHOOK_ON_LOAD_FROM_DB,
                PLAYERHOOK_ON_LOGIN,
                PLAYERHOOK_CAN_LEARN_TALENT,
                PLAYERHOOK_CAN_RESET_TALENTS,
                PLAYERHOOK_ON_TALENTS_RESET,
                PLAYERHOOK_ON_AFTER_SPEC_SLOT_CHANGED,
                PLAYERHOOK_ON_DELETE_FROM_DB,
                PLAYERHOOK_ON_LOGOUT,
                PLAYERHOOK_ON_PLAYER_JUST_DIED,
                PLAYERHOOK_ON_PLAYER_RESURRECT,
                PLAYERHOOK_ON_SPELL_CAST,
                PLAYERHOOK_ON_EQUIP,
                PLAYERHOOK_ON_UNEQUIP_ITEM,
                PLAYERHOOK_ON_LEVEL_CHANGED,
                PLAYERHOOK_ON_AFTER_UPDATE_MAX_HEALTH
            })
        {
        }

        void OnPlayerLoadFromDB(Player* player) override
        {
            sPage4TalentLedger->LoadFromDB(player);
        }

        void OnPlayerLogin(Player* player) override
        {
            sPage4TalentLedger->OnPlayerLogin(player);
        }

        bool OnPlayerCanLearnTalent(Player* player, TalentEntry const* talentInfo, uint32 talentRank) override
        {
            return sPage4TalentLedger->CanLearnVanillaTalent(player, talentInfo, talentRank);
        }

        bool OnPlayerCanResetTalents(Player* player, bool noCost) override
        {
            return sPage4TalentLedger->CanResetTalents(player, noCost);
        }

        void OnPlayerTalentsReset(Player* player, bool noCost) override
        {
            sPage4TalentLedger->OnTalentsReset(player, noCost);
        }

        void OnPlayerAfterSpecSlotChanged(Player* player, uint8 newSpec) override
        {
            sPage4TalentLedger->OnSpecChanged(player, newSpec);
        }

        void OnPlayerDeleteFromDB(CharacterDatabaseTransaction trans, uint32 guid) override
        {
            sPage4TalentLedger->OnDeleteFromDB(trans, guid);
        }

        void OnPlayerLogout(Player* player) override
        {
            sPage4TalentLedger->OnLogout(player);
        }

        void OnPlayerJustDied(Player* player) override
        {
            sPage4TalentLedger->OnPlayerJustDied(player);
        }

        void OnPlayerResurrect(Player* player, float restore_percent, bool& /*applySickness*/) override
        {
            sPage4EffectState->OnPlayerResurrect(player, restore_percent);
        }

        void OnPlayerSpellCast(Player* player, Spell* spell, bool /*skipCheck*/) override
        {
            sPage4EffectState->OnPlayerSpellCast(player, spell);
        }

        void OnPlayerEquip(Player* player, Item* item, uint8 bag, uint8 slot, bool update) override
        {
            sPage4TalentLedger->OnPlayerEquip(player, item, bag, slot, update);
        }

        void OnPlayerUnequip(Player* player, Item* item) override
        {
            sPage4TalentLedger->OnPlayerUnequip(player, item);
        }

        void OnPlayerLevelChanged(Player* player, uint8 /*oldLevel*/) override
        {
            sPage4EffectState->OnPlayerLevelChanged(player);
        }

        void OnPlayerAfterUpdateMaxHealth(Player* player, float& value) override
        {
            sPage4EffectState->OnPlayerAfterUpdateMaxHealth(player, value);
        }
    };
}

void AddSC_mod_page4_talents()
{
    new Page4TalentWorldScript();
    new Page4TalentPlayerScript();
}
