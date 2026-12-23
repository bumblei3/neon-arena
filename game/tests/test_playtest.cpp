// playtest_tests.cpp - Balancing analysis and playtest simulation
#include <algorithm>
#include <cstdio>
#include <cassert>
#include "../src/gameplay/balancing.h"
#include "../src/sim/playtest.h"
#include "../src/gameplay/arena_weapons.h"

static int testsPassed = 0, testsFailed = 0;

#define TEST(name, expr) do { \
    printf("  [%s] %s... ", (expr) ? "PASS" : "FAIL", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); testsPassed++; } \
    else { printf("FAILED\n"); testsFailed++; } \
} while(0)

void testLightningTooFar() {
    printf("\n=== Lightning out of reach (HUD hint) ===\n");
    const float r = ArenaWeapons::lightningRange(1);
    TEST("too_far_beyond_reach", ArenaWeapons::lightningTooFar(r + 0.5f, r));
    TEST("not_too_far_within_reach", !ArenaWeapons::lightningTooFar(r - 0.5f, r));
    TEST("no_bot_in_crosshair_no_hint", !ArenaWeapons::lightningTooFar(-1.0f, r));
}

void testBalancingDB() {
    printf("\n=== Balancing Database ===\n");
    
    const BalancingDB& db = BalancingDB::get();
    
    // Weapon tests
    {
        auto* railgun = db.getWeapon("Railgun");
        TEST("railgun_exists", railgun != nullptr);
        if (railgun) {
            TEST("railgun_dps", railgun->dps() > 100.0f);
            TEST("railgun_dps_value", railgun->dps() == 50.0f * 3.3f);
            TEST("railgun_range", railgun->range >= 80.0f);
        }
    }
    
    {
        auto* lightning = db.getWeapon("Lightning Gun");
        TEST("lightning_exists", lightning != nullptr);
        if (lightning) {
            TEST("lightning_fire_rate", lightning->fireRate >= 8.0f);
            TEST("lightning_range_low", lightning->range < 20.0f);
        }
    }
    
    {
        auto* plasma = db.getWeapon("Plasma Rifle");
        TEST("plasma_exists", plasma != nullptr);
        if (plasma) {
            TEST("plasma_high_damage", plasma->damage >= 70.0f);
        }
    }
    
    // Bot tests
    {
        auto* melee = db.getBot("Melee");
        TEST("melee_exists", melee != nullptr);
        if (melee) {
            TEST("melee_high_spawn", melee->spawnWeight >= 0.3f);
        }
    }
    
    {
        auto* boss = db.getBot("Boss");
        TEST("boss_exists", boss != nullptr);
        if (boss) {
            TEST("boss_high_health", boss->baseHealth >= 400.0f);
            TEST("boss_low_spawn", boss->spawnWeight <= 0.1f);
        }
    }
    
    // Wave tests
    {
        auto w1 = db.getWave(1);
        TEST("wave_1_not_boss", !w1.isBoss);
        TEST("wave_1_bot_count", w1.botCount >= 1);
        TEST("wave_1_health_mult", w1.healthMultiplier >= 1.0f);
    }
    
    {
        auto w5 = db.getWave(5);
        TEST("wave_5_is_boss", w5.isBoss);
        TEST("wave_5_boss_count", w5.bossCount >= 1);
        TEST("wave_5_minions", w5.minionCount >= 1);
    }
    
    {
        auto w10 = db.getWave(10);
        TEST("wave_10_is_boss", w10.isBoss);
        TEST("wave_10_more_health", w10.healthMultiplier > db.getWave(5).healthMultiplier);
    }
    
    {
        auto w20 = db.getWave(20);
        TEST("wave_20_is_boss", w20.isBoss);
        TEST("wave_20_high_health", w20.healthMultiplier > 2.0f);
    }
    
    // Balance report
    {
        auto report = db.analyze();
        TEST("report_dps_positive", report.totalDpsP1 > 0);
        TEST("report_dps_w10_higher", report.totalDpsP10 > report.totalDpsP1);
        TEST("report_bot_health_increases", report.botHealthW10 > report.botHealthW1);
        TEST("report_ttk_positive", report.timeToKillW1 > 0);
        TEST("report_bot_cap_reasonable", report.recommendedBotCap >= 10 && report.recommendedBotCap <= 20);
    }
    
    // Difficulty curve
    {
        float d1 = db.getDifficulty(1);
        float d10 = db.getDifficulty(10);
        float d20 = db.getDifficulty(20);
        TEST("difficulty_increases", d10 > d1 && d20 > d10);
    }
    
    // Player power
    {
        float p1 = db.getPlayerPower(1, 1, 1, 1);
        float p10 = db.getPlayerPower(10, 3, 2, 2);
        TEST("player_power_increases", p10 > p1);
    }
}

void testPlaytestSimulation() {
    printf("\n=== Playtest Simulation ===\n");
    
    // Run simulation for 20 waves
    auto result = PlaytestSimulator::run(20);
    
    TEST("sim_completed", result.maxWaveReached >= 1);
    {
        // Flat arena: nobody gets stuck, so no timeouts and the clean max
        // wave is the max wave.
        bool anyTimedOut = false;
        for (const auto& w : result.waves) anyTimedOut |= w.timedOut;
        TEST("sim_no_timeouts_flat", result.waveTimeouts == 0 && !anyTimedOut &&
             result.maxWaveCleanlyCleared == result.maxWaveReached);
    }
    TEST("sim_has_kills", result.totalKills > 0);
    TEST("sim_damage_dealt", result.totalDamageDealt > 0);
    TEST("sim_game_time", result.gameTimeSeconds > 0);
    TEST("sim_dps_efficiency", result.dpsEfficiency > 0.0f && result.dpsEfficiency <= 1.0f);
    TEST("sim_no_nonsense_deaths", result.deaths <= 3);
    TEST("sim_upgrade_levels", result.railgunLevel >= 1 && result.plasmaLevel >= 1 && result.lightningLevel >= 1);

    // One weapon in hand: the railgun out-damages plasma at every
    // level, so the sim never holds plasma; lightning damage is a
    // positive, proper subset of the total.
    TEST("sim_plasma_not_held", result.plasmaDamageDealt == 0.0f && result.plasmaTime == 0.0f);
    TEST("sim_lightning_subset", result.lightningDamageDealt > 0.0f &&
         result.lightningDamageDealt < result.totalDamageDealt);

    // bossKills[] was never written before; a run clearing boss waves
    // (5/10/15...) must report at least one boss kill.
    int bossKillSum = 0;
    for (int i = 0; i < 10; i++) bossKillSum += result.bossKills[i];
    TEST("sim_boss_kills_tracked", bossKillSum >= 1);

    // Avg bot alive time: kills happen inside the 120s wave cap.
    TEST("sim_avg_alive_time_sane", result.avgBotAliveTime > 0.0f && result.avgBotAliveTime <= 120.0f);

    // Fixed seed: identical reruns must reproduce identical results.
    auto resultAgain = PlaytestSimulator::run(20);
    TEST("sim_deterministic", resultAgain.maxWaveReached == result.maxWaveReached &&
         resultAgain.totalKills == result.totalKills &&
         resultAgain.totalDamageDealt >= result.totalDamageDealt - 0.001f &&
         resultAgain.totalDamageDealt <= result.totalDamageDealt + 0.001f);

    // Regression: revives were unreachable before (inner loop exited on
    // death), so waves after the first death completed instantly with no
    // kills/time and 20w/50w reports were identical. Invariant now:
    // every death below the 3-death cap is followed by a revive.
    auto result50 = PlaytestSimulator::run(50, 1, SimLoadout::Arena, 3);  // revives need >1 life
    TEST("sim_revives_after_death",
         result50.revives == (result50.deaths == 3 ? 2 : result50.deaths));
    
    // Print detailed report
    PlaytestSimulator::printReport(result);

    TEST("arena_is_default_loadout", result.loadout == SimLoadout::Arena);
    TEST("arena_no_ghost_fields", result.ghostEmpUses == 0 && result.ghostNukeUses == 0 &&
         result.ghostCloakUses == 0);
}

void testGhostSimulation() {
    printf("\n=== Ghost Playtest Simulation ===\n");

    // 30 waves: with sniper damage levels in the shop, perfect aim clears
    // waves 1-20 without needing EMP or nuke; the pressure that makes the
    // sim policy use them comes after wave 20.
    auto ghost = PlaytestSimulator::run(30, 1, SimLoadout::Ghost);

    TEST("ghost_loadout_recorded", ghost.loadout == SimLoadout::Ghost);
    TEST("ghost_has_kills", ghost.totalKills > 0 && ghost.maxWaveReached >= 1);
    // Ghost-kit damage (sniper + nuke) is the only damage source.
    TEST("ghost_damage_is_kit_only",
         ghost.ghostDamageDealt > 0.0f &&
         ghost.ghostDamageDealt >= ghost.totalDamageDealt - 0.001f &&
         ghost.ghostDamageDealt <= ghost.totalDamageDealt + 0.001f);
    TEST("ghost_no_plasma", ghost.plasmaDamageDealt == 0.0f);
    // Start energy (40) exactly affords one cloak; the sim policy
    // cloaks inside kite range, so the run must use it.
    TEST("ghost_cloak_used", ghost.ghostCloakUses > 0);
    TEST("ghost_emp_used", ghost.ghostEmpUses > 0);
    // The nuke needs 4 bots clustered while cloaked; that pressure only
    // builds after wave 20. A one-life run from wave 1 reaches it barely
    // (it dies around wave 26), so whether it nukes there hung on float
    // noise: 2 nukes locally, 0 on CI for the same commit (PR #60). A run
    // that starts at wave 21 and keeps reviving stays in that range:
    // 11 nukes locally.
    auto ghostLate = PlaytestSimulator::run(40, 21, SimLoadout::Ghost, 99);
    TEST("ghost_nuke_used", ghostLate.ghostNukeUses > 0);
    TEST("ghost_combo_chains", ghost.ghostComboPeak >= 2);
    TEST("ghost_no_nonsense_deaths", ghost.deaths <= 3);

    auto ghostAgain = PlaytestSimulator::run(30, 1, SimLoadout::Ghost);
    TEST("ghost_deterministic",
         ghostAgain.totalKills == ghost.totalKills &&
         ghostAgain.ghostDamageDealt >= ghost.ghostDamageDealt - 0.001f &&
         ghostAgain.ghostDamageDealt <= ghost.ghostDamageDealt + 0.001f);

    auto ghost50 = PlaytestSimulator::run(50, 1, SimLoadout::Ghost, 3);  // revives need >1 life
    TEST("ghost_revives_after_death",
         ghost50.revives == (ghost50.deaths == 3 ? 2 : ghost50.deaths));

    PlaytestSimulator::printReport(ghost);
}

void testModifierProfiles() {
    printf("\n=== Modifier Profiles ===\n");

    auto none = PlaytestSimulator::buildModifierProfile(EnemyModifier::NONE,
                                                        WaveFusion::NONE);
    TEST("profile_none_neutral",
         none.playerSpeedScale == 1.0f && none.botSpeedScale == 1.0f &&
         none.playerDamageScale == 1.0f && none.botDamageScale == 1.0f &&
         none.arenaShrinkRate == 0.0f && none.attackSpeedScale == 1.0f &&
         none.vampireHealPerHit == 0);

    auto frost = PlaytestSimulator::buildModifierProfile(EnemyModifier::FROST,
                                                         WaveFusion::NONE);
    TEST("profile_frost_slows_player", frost.playerSpeedScale == 0.7f);
    TEST("profile_frost_only",
         frost.attackSpeedScale == 1.0f && frost.vampireHealPerHit == 0 &&
         frost.arenaShrinkRate == 0.0f && frost.botSpeedScale == 1.0f);

    auto frenzy = PlaytestSimulator::buildModifierProfile(EnemyModifier::FRENZY,
                                                          WaveFusion::NONE);
    TEST("profile_frenzy_faster_attacks", frenzy.attackSpeedScale == 0.75f);
    TEST("profile_frenzy_only",
         frenzy.playerSpeedScale == 1.0f && frenzy.arenaShrinkRate == 0.0f &&
         frenzy.vampireHealPerHit == 0);

    auto vampire = PlaytestSimulator::buildModifierProfile(EnemyModifier::VAMPIRE,
                                                           WaveFusion::NONE);
    TEST("profile_vampire_heal", vampire.vampireHealPerHit == 2);
    TEST("profile_vampire_only",
         vampire.arenaShrinkRate == 0.0f && vampire.attackSpeedScale == 1.0f &&
         vampire.playerSpeedScale == 1.0f);

    auto timelapse = PlaytestSimulator::buildModifierProfile(EnemyModifier::TIMELAPSE,
                                                             WaveFusion::NONE);
    TEST("profile_timelapse_shrinks", timelapse.arenaShrinkRate == 0.3f);
    TEST("profile_timelapse_only",
         timelapse.playerSpeedScale == 1.0f && timelapse.attackSpeedScale == 1.0f &&
         timelapse.vampireHealPerHit == 0);

    auto bullet = PlaytestSimulator::buildModifierProfile(
        static_cast<EnemyModifier>(EnemyModifier::FRENZY | EnemyModifier::TIMELAPSE),
        WaveFusion::BULLET_HELL);
    TEST("profile_bullet_hell",
         bullet.attackSpeedScale == 0.75f && bullet.arenaShrinkRate == 0.5f &&
         bullet.playerDamageScale == 1.5f);

    auto eternal = PlaytestSimulator::buildModifierProfile(
        static_cast<EnemyModifier>(EnemyModifier::FROST | EnemyModifier::TIMELAPSE),
        WaveFusion::ETERNAL_WINTER);
    TEST("profile_eternal_winter",
         eternal.playerSpeedScale == 0.7f && eternal.arenaShrinkRate == 0.3f &&
         eternal.attackSpeedScale == 1.0f);

    // TIMESHIFT's fusion table has no shrink; the TIMELAPSE flag must
    // still shrink the arena (0.3 u/s).
    auto timeshift = PlaytestSimulator::buildModifierProfile(
        static_cast<EnemyModifier>(EnemyModifier::SPEED_BOOST | EnemyModifier::TIMELAPSE),
        WaveFusion::TIMESHIFT);
    TEST("profile_timeshift_shrinks", timeshift.arenaShrinkRate == 0.3f);

    auto blood = PlaytestSimulator::buildModifierProfile(
        static_cast<EnemyModifier>(EnemyModifier::VAMPIRE | EnemyModifier::SPLITTER),
        WaveFusion::BLOOD_MOON);
    TEST("profile_blood_moon",
         blood.vampireHealPerHit == 2 && blood.botSpeedScale == 1.2f &&
         blood.botDamageScale == 1.0f);
}

void testModifierIntegration() {
    printf("\n=== Modifier Integration ===\n");

    // Forced FRENZY on top of the normal late-wave modifier set must raise
    // the damage the player takes versus the same run without it (bots
    // attack 25% faster). Comparing augmented sets keeps bot count/health
    // identical so only the attack cadence differs.
    const auto baseMods = static_cast<EnemyModifier>(
        EnemyModifier::SPEED_BOOST | EnemyModifier::SHIELD |
        EnemyModifier::REGENERATION);
    const auto frenzyMods = static_cast<EnemyModifier>(baseMods | EnemyModifier::FRENZY);
    auto base = PlaytestSimulator::run(20, 20, SimLoadout::Arena, 100, true, baseMods, false);
    auto frenzy = PlaytestSimulator::run(20, 20, SimLoadout::Arena, 100, true, frenzyMods, false);
    TEST("frenzy_raises_damage_taken", frenzy.totalDamageTaken > base.totalDamageTaken);
    TEST("frenzy_deterministic",
         [&] {
             auto again = PlaytestSimulator::run(20, 20, SimLoadout::Arena, 100, true,
                                                 frenzyMods, false);
             return again.totalDamageTaken == frenzy.totalDamageTaken;
         }());
}

void testBalanceGoal() {
    printf("\n=== Balance Goal ===\n");

    // 50 waves with a 15-death budget must complete on the tuned
    // 6%/wave Arena HP curve (baseline: 13 deaths / 904 s).
    auto full = PlaytestSimulator::run(50, 1, SimLoadout::Arena, 15, true);
    TEST("balance_50_waves_within_15_deaths",
         full.maxWaveReached >= 50 && full.deaths <= 15);

    // 10-death budget: the wall is late-game, but the run still
    // reaches wave 48 before the cap.
    auto tight = PlaytestSimulator::run(50, 1, SimLoadout::Arena, 10, true);
    TEST("balance_10_deaths_reaches_48", tight.maxWaveReached >= 48);
}

void testAimAccuracy() {
    printf("\n=== Aim Accuracy ===\n");

    // hitChance: 1 is perfect aim at any range, aimed shots fall off
    // with distance.
    TEST("aim_perfect_always_hits",
         PlaytestSimulator::hitChance(1.0f, 49.0f) == 1.0f &&
         PlaytestSimulator::hitChance(1.0f, 5.0f) == 1.0f);
    TEST("aim_close_range_is_base",
         PlaytestSimulator::hitChance(0.5f, 10.0f) == 0.5f);
    float farP = PlaytestSimulator::hitChance(0.5f, PlaytestSimulator::kAimFalloffEnd);
    TEST("aim_far_range_falls_off",
         farP > 0.299f && farP < 0.301f);  // 0.5 * kAimFalloffMin

    // Lightning does not aim (as in the game): it deals the same damage
    // at any accuracy, and its shots are not counted as aimed shots.
    auto lgPerfect = PlaytestSimulator::run(20, 1, SimLoadout::Arena, 3, false,
                                            EnemyModifier::NONE, true, 1.0f);
    auto lgPoor = PlaytestSimulator::run(5, 1, SimLoadout::Arena, 3, false,
                                         EnemyModifier::NONE, true, 0.1f);
    TEST("lightning_deals_damage", lgPerfect.lightningDamageDealt > 0.0f);
    TEST("lightning_ignores_accuracy", lgPoor.lightningDamageDealt > 0.0f &&
         lgPoor.shotsFired > 0 && lgPoor.shotsHit < lgPoor.shotsFired);

    // accuracy 1 must be the old perfect-aim sim, number for number.
    auto def = PlaytestSimulator::run(20);
    auto perfect = PlaytestSimulator::run(20, 1, SimLoadout::Arena, 3, false,
                                          EnemyModifier::NONE, true, 1.0f);
    TEST("aim_accuracy_1_matches_default",
         def.maxWaveReached == perfect.maxWaveReached &&
         def.totalKills == perfect.totalKills &&
         def.deaths == perfect.deaths &&
         def.gameTimeSeconds == perfect.gameTimeSeconds &&
         perfect.shotsHit == perfect.shotsFired && perfect.shotsFired > 0);

    // Lower accuracy: shots miss, reproducibly, and the run gets harder.
    auto half = PlaytestSimulator::run(50, 1, SimLoadout::Arena, 15, true,
                                       EnemyModifier::NONE, true, 0.5f);
    auto halfAgain = PlaytestSimulator::run(50, 1, SimLoadout::Arena, 15, true,
                                            EnemyModifier::NONE, true, 0.5f);
    TEST("aim_half_accuracy_misses",
         half.shotsHit < half.shotsFired && half.shotsHit > 0);
    TEST("aim_half_accuracy_reproducible",
         half.maxWaveReached == halfAgain.maxWaveReached &&
         half.shotsHit == halfAgain.shotsHit && half.deaths == halfAgain.deaths);
    auto full = PlaytestSimulator::run(50, 1, SimLoadout::Arena, 15, true);
    // Harder: a lower wave, or (since the game-accurate lightning lets
    // Arena clear all 50) the same wave taking clearly longer. Damage
    // taken no longer tells them apart since bots attack at the game's
    // cadence (750 vs 771 at 0.5 vs 1.0, with 1103 s vs 874 s).
    TEST("aim_half_accuracy_is_harder",
         half.maxWaveReached < full.maxWaveReached ||
         (half.maxWaveReached == full.maxWaveReached &&
          half.gameTimeSeconds > full.gameTimeSeconds * 1.1f));

    // Ghost: a sniper miss costs the long miss lockout.
    auto ghostHalf = PlaytestSimulator::run(20, 1, SimLoadout::Ghost, 3, false,
                                            EnemyModifier::NONE, true, 0.5f);
    TEST("aim_ghost_misses_cost_progress",
         ghostHalf.shotsHit < ghostHalf.shotsFired && ghostHalf.maxWaveReached < 20);
}

void testReactionTime() {
    printf("\n=== Reaction Time (--reaction) ===\n");
    // 0 is the old instant aim: same numbers as a run without the argument.
    auto base = PlaytestSimulator::run(20, 1, SimLoadout::Arena, 3, false,
                                       EnemyModifier::NONE, true, 0.6f);
    auto zero = PlaytestSimulator::run(20, 1, SimLoadout::Arena, 3, false,
                                       EnemyModifier::NONE, true, 0.6f, nullptr, 0.0f);
    TEST("reaction_0_matches_default",
         zero.maxWaveReached == base.maxWaveReached && zero.totalKills == base.totalKills &&
         zero.shotsFired == base.shotsFired && zero.targetAcquisitions == 0);

    auto slow = PlaytestSimulator::run(20, 1, SimLoadout::Arena, 3, false,
                                       EnemyModifier::NONE, true, 0.6f, nullptr, 2.0f);
    TEST("reaction_recorded", slow.reaction == 2.0f);
    // Each wave lines up at least one target (one lightning chain can
    // kill several bots, so kills may outnumber acquisitions).
    TEST("reaction_acquires_targets", slow.targetAcquisitions >= slow.maxWaveReached);
    TEST("reaction_is_harder",
         slow.maxWaveReached < base.maxWaveReached ||
         (slow.maxWaveReached == base.maxWaveReached &&
          slow.totalDamageTaken > base.totalDamageTaken &&
          slow.gameTimeSeconds > base.gameTimeSeconds));
    auto slowAgain = PlaytestSimulator::run(20, 1, SimLoadout::Arena, 3, false,
                                            EnemyModifier::NONE, true, 0.6f, nullptr, 2.0f);
    TEST("reaction_deterministic",
         slowAgain.maxWaveReached == slow.maxWaveReached &&
         slowAgain.totalKills == slow.totalKills &&
         slowAgain.targetAcquisitions == slow.targetAcquisitions);

    auto ghostSlow = PlaytestSimulator::run(20, 1, SimLoadout::Ghost, 3, false,
                                            EnemyModifier::NONE, true, 0.6f, nullptr, 2.0f);
    auto ghostBase = PlaytestSimulator::run(20, 1, SimLoadout::Ghost, 3, false,
                                            EnemyModifier::NONE, true, 0.6f);
    TEST("reaction_slows_ghost",
         ghostSlow.targetAcquisitions > 0 &&
         (ghostSlow.maxWaveReached < ghostBase.maxWaveReached ||
          ghostSlow.gameTimeSeconds > ghostBase.gameTimeSeconds));
}

void testKiteSpeedAndFatalWave() {
    printf("\n=== Kite Speed (--kite-speed) + fatal wave in the report ===\n");
    auto base = PlaytestSimulator::run(20, 1, SimLoadout::Arena, 3, false,
                                       EnemyModifier::NONE, true, 0.6f, nullptr, 2.0f);
    auto six = PlaytestSimulator::run(20, 1, SimLoadout::Arena, 3, false,
                                      EnemyModifier::NONE, true, 0.6f, nullptr, 2.0f, 6.0f);
    TEST("kite_6_matches_default",
         six.maxWaveReached == base.maxWaveReached && six.totalKills == base.totalKills &&
         six.totalDamageTaken == base.totalDamageTaken && six.kiteSpeed == 6.0f);

    // Standing still lets the melee bots close in: more damage per wave.
    auto still = PlaytestSimulator::run(20, 1, SimLoadout::Arena, 3, false,
                                        EnemyModifier::NONE, true, 0.6f, nullptr, 2.0f, 0.0f);
    auto perWave = [](const PlaytestSimulator::SimulationResult& r) {
        return r.totalDamageTaken / std::max(1, (int)r.waves.size());
    };
    TEST("kite_0_takes_more_damage", perWave(still) > perWave(base));
    auto stillAgain = PlaytestSimulator::run(20, 1, SimLoadout::Arena, 3, false,
                                             EnemyModifier::NONE, true, 0.6f, nullptr, 2.0f, 0.0f);
    TEST("kite_deterministic",
         stillAgain.maxWaveReached == still.maxWaveReached &&
         stillAgain.totalDamageTaken == still.totalDamageTaken);

    // A run that ends in a death lists that wave too, marked failed;
    // every earlier entry is a cleared wave.
    auto dies = PlaytestSimulator::run(50, 1, SimLoadout::Arena, 1, false,
                                       EnemyModifier::NONE, true, 0.6f, nullptr, 2.0f, 0.0f);
    bool earlierCleared = true;
    for (size_t i = 0; i + 1 < dies.waves.size(); i++)
        if (dies.waves[i].failed) earlierCleared = false;
    TEST("fatal_wave_recorded",
         dies.deaths == 1 && !dies.waves.empty() && dies.waves.back().failed &&
         dies.waves.back().wave == dies.maxWaveReached + 1 &&
         (int)dies.waves.size() == dies.maxWaveReached + 1 && earlierCleared);
}

void testArenaWeapons() {
    printf("\n=== Arena Weapons (shared game/sim numbers) ===\n");
    TEST("lightning_level1", ArenaWeapons::lightningDamage(1) == 25.0f &&
                             ArenaWeapons::lightningRange(1) == 15.0f);
    TEST("lightning_level3", ArenaWeapons::lightningDamage(3) == 35.0f &&
                             ArenaWeapons::lightningRange(3) == 19.0f);
    TEST("lightning_reaches_further_on_maps", ArenaWeapons::lightningRange(1, true) == 20.0f &&
                             ArenaWeapons::lightningRange(3, true) == 24.0f);
    TEST("lightning_rate_20_per_s", ArenaWeapons::LIGHTNING_COOLDOWN == 0.05f);
    TEST("rail_levels", ArenaWeapons::railDamage(1) == 50.0f && ArenaWeapons::railDamage(5) == 110.0f);

    // One weapon in hand: lightning in its range, else the railgun (it
    // out-damages plasma at every level).
    using W = ArenaWeapons::Weapon;
    TEST("choose_lightning_in_range", ArenaWeapons::chooseWeapon(10.0f, 1, 1) == W::Lightning);
    TEST("choose_rail_out_of_range", ArenaWeapons::chooseWeapon(20.0f, 1, 1) == W::Railgun);
    TEST("choose_range_grows_with_level", ArenaWeapons::chooseWeapon(20.0f, 1, 4) == W::Lightning);
    TEST("choose_lightning_further_on_maps", ArenaWeapons::chooseWeapon(18.0f, 1, 1) == W::Railgun &&
                             ArenaWeapons::chooseWeapon(18.0f, 1, 1, true) == W::Lightning);
    TEST("choose_rail_without_bots", ArenaWeapons::chooseWeapon(-1.0f, 1, 1) == W::Railgun);

    // Shop: points per wave and the level cap, as in the game.
    TEST("points_wave_1", ArenaWeapons::upgradePointsForWave(1) == 1);
    TEST("points_boss_wave_5", ArenaWeapons::upgradePointsForWave(5) == 1 + 1 + 3);
    TEST("points_wave_9", ArenaWeapons::upgradePointsForWave(9) == 4);
    // Wave clear tops health up to half of max, never lowers it
    TEST("wave_clear_heals_to_half", ArenaWeapons::healthAfterWaveClear(10.0f, 100.0f) == 50.0f);
    TEST("wave_clear_keeps_higher_health", ArenaWeapons::healthAfterWaveClear(80.0f, 100.0f) == 80.0f);
    TEST("wave_clear_scales_with_max", ArenaWeapons::healthAfterWaveClear(30.0f, 150.0f) == 75.0f);
    TEST("wave_clear_full_before_boss", ArenaWeapons::healthAfterWaveClear(30.0f, 150.0f, true) == 150.0f);
    TEST("boss_waves_every_fifth", isBossWaveNumber(5) && isBossWaveNumber(10) && !isBossWaveNumber(4) && !isBossWaveNumber(6));

    auto r = PlaytestSimulator::run(50, 1, SimLoadout::Arena, 3, true);
    TEST("sim_levels_capped", r.railgunLevel <= ArenaWeapons::UPGRADE_MAX_LEVEL &&
                              r.lightningLevel <= ArenaWeapons::UPGRADE_MAX_LEVEL &&
                              r.healthLevel <= ArenaWeapons::UPGRADE_MAX_LEVEL);
    TEST("sim_no_plasma_upgrades", r.plasmaLevel == 1);
    TEST("sim_one_weapon_in_hand", r.railgunTime > 0.0f && r.lightningTime > 0.0f &&
                                   r.plasmaDamageDealt == 0.0f);
}

int main() {
    testLightningTooFar();
    testArenaWeapons();
    testBalancingDB();
    testPlaytestSimulation();
    testGhostSimulation();
    testModifierProfiles();
    testModifierIntegration();
    testBalanceGoal();
    testAimAccuracy();
    testReactionTime();
    testKiteSpeedAndFatalWave();
    
    printf("\n=== Results: %d passed, %d failed ===\n", testsPassed, testsFailed);
    return testsFailed > 0 ? 1 : 0;
}
