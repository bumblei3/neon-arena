// game_runs.cpp - a run from start to result: daily, missions, statistics
#include "world/map_picks.h"
#include "core/game.h"
#include "core/savegame.h"
#include "gameplay/surge.h"
#include "gameplay/unlocks.h"
#include <cstring>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <algorithm>

void Game::startNewRun(Loadout kit) {
    resetGame();
    beginRun(kit);
}

void Game::beginRun(Loadout kit) {
    if (dailyKey) {
        maxHealth = player.health = baseMaxHealth();
        upgradePoints = dailyRule().startPoints;
    }
    loadout = kit;
    adsHeld = false;
    if (kit == Loadout::GHOST) {
        currentWeapon = WeaponType::GHOST_SNIPER;
        ghostEnergy = GhostRules::ENERGY_START;
    } else {
        currentWeapon = WeaponType::RAILGUN;
        ghostEnergy = 0.0f;
    }
    state = GameState::PLAYING;
    SDL_SetWindowRelativeMouseMode(window_, true);
    nextWave();
}

void Game::continueRun() {
    // The save's own map, not the one chosen in the menu.
    std::string map;
    mapStatus.clear();
    auto unreadable = [&] {
        printf("Continue: %s\n", SavegameManager::getLastError().c_str());
        mapStatus = tr("SAVEGAME CANNOT BE READ", "SPIELSTAND NICHT LESBAR");
        updateMenuItems();
    };
    if (!SavegameManager::readMap(map)) {
        unreadable();
        return;
    }
    if (!useMap(map)) {  // not installed any more: the save stays
        mapStatus = std::string(tr("MAP FAILED: ", "KARTE FEHLGESCHLAGEN: ")) + mapChoiceLabel(map, german);
        updateMenuItems();
        return;
    }
    // First everything the session left behind, then the file: a tutorial
    // left through the pause menu used to stay on in the continued run.
    resetGame();
    if (!SavegameManager::load(*this)) {
        unreadable();
        return;
    }
    if (mapArena) placeSavedBodies();
    loadout = currentWeapon == WeaponType::GHOST_SNIPER ? Loadout::GHOST : Loadout::ARENA;
    // Saved between two waves, the shop is open again, with its offers:
    // rolling new ones costs points.
    if (waveComplete && wave > 0) {
        showUpgradeMenu = true;
        waveBreak = 0;
        if (ocOffersLoaded) stepDropChoice(0);
        else rollOverclockOffers();
        openShopStats();
    }
    if (g_music) g_music->playScene(wave % 5 == 0 ? MusicScene::BOSS : MusicScene::GAMEPLAY);
    state = GameState::PLAYING;
    SDL_SetWindowRelativeMouseMode(window_, true);
}

void Game::openDaily() {
    dailyPageKey = Daily::today();
    state = GameState::DAILY;
}

void Game::startDaily(int key) {
    const Daily::Rule& r = Daily::ruleOf(key);
    // The flat arena or the map of the day; chosenMap is kept.
    const std::string map = dailyMap(key);
    if (!useMap(map)) fprintf(stderr, "map %s failed to load, daily on the flat arena\n", map.c_str());
    resetGame();
    dailyKey = key;
    dailyOffset = Daily::dayNumber(key);
    printf("Daily challenge %d: %s%s%s\n", key, r.key, mapArena ? " on " : "", mapArena ? mapArena->name().c_str() : "");
    beginRun(r.ghost ? Loadout::GHOST : Loadout::ARENA);
}

std::string Game::dailyMap(int key) {
    if (!Daily::ruleOf(key).onMap) return "";
    findMaps();
    return MapPicks::turn(Daily::ruleRound(key), mapList);
}

std::string Game::dailyText(int key) {
    const Daily::Rule& r = Daily::ruleOf(key);
    if (!r.onMap) return tr(r.text, r.textDe);
    const std::string map = dailyMap(key);
    if (map.empty()) return tr("NO MAPS FOUND: FLAT ARENA", "KEINE KARTEN GEFUNDEN: FLACHE ARENA");
    return mapChoiceLabel(map, german);
}

ModifierPlan Game::modifierPlan() const {
    ModifierPlan p;
    if (!dailyKey) return p;
    p.firstWave = dailyRule().modsFrom;
    p.twoFrom = dailyRule().twoModsFrom;
    if (dailyRule().lowGravity) p.always = MOD_LOWGRAV;
    return p;
}

int Game::dailyBest() const {
    const Daily::Result* r = Daily::find(dailyResults, dailyKey);
    return std::max(score, r ? r->score : 0);
}

void Game::stampRun(RunResults::Run& r) const {
    r.loadout = loadout == Loadout::GHOST ? 1 : 0;
    r.difficulty = difficulty;
    r.waves = waveComplete ? wave : std::max(0, wave - 1);
    r.score = score;
    r.kills = kills;
}

// The run is dropped for another one or the program ends. One with a
// savegame can still go on (the menu removes the save before a new run).
void Game::leaveRun() {
    if (dailyKey || !SavegameManager::exists()) endRun(false);
}

void Game::endRun(bool died) {
    if (runTotals.over) return;
    stampRun(runTotals);
    if (runTotals.waves > 0) saveHighScore(*this);  // was written on death only
    if (dailyKey || tutorialActive) runTotals.skip = 1;
    runWavesBefore = RunResults::wavesBefore(pastRuns, runTotals);
    rivalOutcome = runTotals.skip ? Rival::Outcome() : Rival::outcome(rival(), runTotals.waves, runTotals.score);
    if (!runTotals.skip) recordRival(runTotals, runMap);
    keepRun(runTotals, died);
}

// An ended run that counts becomes its kind's rival if it beat it. Also
// for a saved run left from the menu for a new one (menu_system.cpp),
// which does not pass endRun: that was how most runs ended, and none of
// them set a rival.
void Game::recordRival(const RunResults::Run& r, const std::string& map) {
    if (r.skip || !Rival::record(rivals, r.loadout, r.difficulty, map, r.pace, r.waves)) return;
    if (!Rival::save(rivals, UserPaths::file("rival.dat"))) printf("Rival: could not write rival.dat\n");
    else printf("Rival: new best for %s, %d waves\n", Rival::mapKey(map).c_str(), r.waves);
}

void Game::keepRun(RunResults::Run& r, bool died) {
    if (!RunResults::record(pastRuns, r, died)) return;
    if (!RunResults::save(pastRuns, UserPaths::file("runs.dat"))) printf("Runs: could not write runs.dat\n");
    printf("Run ended: %d waves, score %d, %s (%zu in the list)\n", r.waves, r.score, died ? "died" : "left", pastRuns.size());
}

void Game::recordDaily() {
    if (!dailyKey || dailyRecorded) return;
    dailyRecorded = true;
    const int cleared = waveComplete ? wave : std::max(0, wave - 1);
    dailyNewBest = Daily::record(dailyResults, dailyKey, score, cleared);
    if (!Daily::save(dailyResults, UserPaths::file("daily.dat"))) printf("Daily: could not write daily.dat\n");
    printf("Daily %d: score %d, waves %d%s\n", dailyKey, score, cleared, dailyNewBest ? " (best of the day)" : "");
}

void Game::resetGame() {
    finishShopStats();  // left through the menu with the shop open: its purchases still get logged
    missions = Missions::State();
    missionDoneShown = false;
    waveShots0 = waveHits0 = 0;
    currentFusion = WaveFusion::NONE;  // a run left in a fusion wave kept it
    fusionTime = 0.0f;
    finishWaveStats("quit");  // a run abandoned mid-wave
    leaveRun();
    runTotals = RunResults::Run();
    recordDaily();
    clearDaily();
    gameOver = false;
    wave = 0;
    score = 0;
    kills = 0;
    killStreak = 0;
    player.health = DEFAULT_MAX_HEALTH;
    player.alive = true;
    hitDirs.clear();
    shake.clear();
    shockRings.clear();
    killmarkerTimer = 0.0f;
    padHeld.sprint = padHeld.crouch = false;
    lastHit = DeathCause::LastHit();
    tutorialActive = false;
    tutorial = Tutorial::State();
    mapItems = mapArena ? mapArena->items() : std::vector<MapItems::Item>();  // all back
    armor = 0.0f;
    pickupMsgTimer = 0.0f;
    railKillsTotal = lightningKillsTotal = specialsUsed = 0;
    player.pos = Vec3(0, playerHeight, 0);
    player.yaw = player.pitch = 0.0f;  // the same view every time; a map turns it
    playerVy = 0.0f;
    playerGrounded = true;
    if (mapArena) placePlayerOnMap();
    waveComplete = true;
    surgesLeft = 0;
    waveBreak = 0;
    projectiles.clear();
    particles.clear();
    if (particleSystem) particleSystem->clear();
    resetUpgrades(*this);
    if (overclock) overclock->reset();
    if (echoSystem) echoSystem->reset();
    // Reset ghost mode
    loadout = Loadout::ARENA;
    currentWeapon = WeaponType::RAILGUN;
    adsHeld = false;
    ghostEnergy = 0.0f;
    ghostCooldown = 0.0f;
    ghostComboCount = 0;
    ghostComboTimer = 0.0f;
    ghostAmbushActive = false;
    ghostAmbushTimer = 0.0f;
    cloakTimer = 0.0f;
    cloakCooldown = 0.0f;
    scannerCooldown = 0.0f;
    empCooldown = 0.0f;
    nukeCooldown = 0.0f;
    scannerTimer = 0.0f;
    empTimer = 0.0f;
    nukePaintTimer = 0.0f;
    nukeInboundTimer = 0.0f;
    nukeFlashTimer = 0.0f;
    detectorSwarmTimer = 0.0f;
    comboBonusDamage = 1.0f;
    lastKnownPlayerX = 0.0f;
    lastKnownPlayerZ = 0.0f;
    for (auto& b : bots) {
        b.ghostMarked = 0;
        b.ghostMarkTimer = 0.0f;
    }
    // Reset bug effects
    railMissDamage = 0.0f;
    railMissOwed = 0.0f;
    plasmaOverheatPenalty = 0.0f;
    lightningBacklashChance = 0.0f;
    shieldCrashChance = 0.0f;
    chainBlastLevel = 0;
    chainBlastHurtsPlayer = false;
    scoreMultiplierFloat = 1.0f;
    scoreDecayRate = 0.0f;
    phaseFireLock = 0.0f;
    phaseShiftKills = 0;
    phaseShiftTimer = 0.0f;
    tookDamageThisRun = false;
    runWeaponMask = 0;
    runBossKills = 0;
    recentKillTimes.clear();
    railDamageMult = 1.0f;
    plasmaHeat = 0.0f;
    // A run used to start with what the one before it had left: its combo,
    // shield, damage boost, pickups on the floor and specials on cooldown.
    scoreMultiplier = 1;
    comboCount = 0;
    multiplierTimer = 0.0f;
    railgunCooldown = lightningCooldown = plasmaCooldown = 0.0f;
    nuclearBlastCooldown = timeSlowCooldown = shieldCooldown = 0.0f;
    timeSlowTimer = shieldTimer = empStunTimer = damageBoostTimer = 0.0f;
    hasShield = false;
    shootRequested = shootLightning = false;
    powerUps.clear();
    lightningArcs.clear();
    mirrorHits.clear();
    killFeed.clear();
    specialTip = SpecialTips::State();
    for (int i = 0; i < 4; i++) { specialFlash[i] = 0.0f; specialWasReady[i] = true; }
    damageNumbers.clear();
    hitFeedbackTimer = hitmarkerTimer = lastBotsT = stealthHintTimer = 0.0f;
    scoreLeakCarry = 0.0f;
    ocOffers[0] = ocOffers[1] = -1;
    ocUnlockedAtRunStart = Unlocks::unlockedMask(achievementProgress);
    if (g_music) g_music->playScene(MusicScene::MENU);
}

void Game::offerMission(int nextWave) {
    if (!Missions::needsNew(missions, nextWave)) return;
    Daily::Rng rnd = drawRng(200 + nextWave);
    Missions::assign(missions, (unsigned)rnd(), nextWave, loadout == Loadout::GHOST, railOnly());
    printf("Mission: %s\n", Missions::text(missions.kind, loadout == Loadout::GHOST, false).c_str());
}

// Advancing a mission clears it; what is left is to say so.
void Game::missionDone() {
    missionDoneShown = true;
    pickupMsg = std::string(tr("MISSION DONE: SCORE ", "AUFTRAG GESCHAFFT: PUNKTE ")) + "+" + std::to_string(Missions::percent(missions)) + "%";
    pickupMsgTimer = 3.0f;
    if (g_audio) g_audio->playAchievement();
    printf("Mission done: %d in this run, score +%d%%\n", missions.done, Missions::percent(missions));
}

void Game::checkWaveComplete() {
    int alive = 0;
    for (auto& bot : bots) alive += bot.alive ? 1 : 0;
    if (!waveComplete && !gameOver && !bots.empty() && Surge::due(surgesLeft, alive)) {
        waveSystem.spawnSurge(*this);
        pickupMsg = tr("SECOND SURGE!", "ZWEITER SCHUB!");
        pickupMsgTimer = 2.0f;
        if (g_audio) g_audio->playExplosion();
        return;
    }
    if (alive > 0 || bots.empty()) return;

    waveComplete = true;
    if (!tutorialActive) {
        Missions::Wave w;
        w.hurt = tookDamageThisWave;
        w.seconds = fusionTime;
        RunResults::aimed(runTotals, w.shots, w.hits);
        w.shots -= waveShots0;
        w.hits -= waveHits0;
        w.ghost = loadout == Loadout::GHOST;
        if (Missions::onWaveClear(missions, w)) missionDone();
        offerMission(wave + 1);  // shown in the shop, to plan for
    }
    finishWaveStats("cleared");
    // Top health up to half, to full before a boss wave (arena_weapons.h).
    if (player.health > 0)
        player.health = ArenaWeapons::healthAfterWaveClear(player.health, maxHealth, isBossWaveNumber(wave + 1));
    waveBreak = 0;
    killStreak = 0;
    if (echoSystem) echoSystem->stopRecording();
    score += (int)(wave * 100 * ModifierPointsScale(modifierState) * Stakes::scoreScale(stakesWave) * Missions::scoreScale(missions) * dailyScoreScale());
    score += FusionBonusPoints(currentFusion); // fusion clear bonus
    raiseHighScore(*this);  // only kills did: the bonus was missing from HIGH
    runTotals.pace.clear(wave, runTotals.time, score);
    if (const Rival::Entry* r = rival(); r && !runTotals.skip && wave == r->waves() + 1) {
        const std::string msg = tr("RIVAL BEATEN!", "RIVALE GESCHLAGEN!");
        pickupMsg = pickupMsgTimer > 0.0f ? pickupMsg + "   " + msg : msg;
        pickupMsgTimer = 3.0f;
        if (g_audio) g_audio->playAchievement();
        printf("Rival beaten: wave %d (rival %d)\n", wave, r->waves());
    }
    upgradePoints += ArenaWeapons::upgradePointsForWave(wave) * ModifierPointsScale(modifierState);
    showUpgradeMenu = true;
    rollOverclockOffers();
    openShopStats();
    {
        AchievementSystem::WaveEvent e;
        e.wave = wave;
        e.runTimeSec = runTotals.time;  // fighting; gameTime also counted menus and the runs before
        e.tookDamageThisWave = tookDamageThisWave;
        e.tookDamageThisRun = tookDamageThisRun;
        e.runBossKills = runBossKills;
        e.score = score;
        e.allUpgradesMaxed = railgunLevel >= maxUpgradeLevel && healthLevel >= maxUpgradeLevel &&
                             speedLevel >= maxUpgradeLevel &&
                             (loadout == Loadout::GHOST || lightningLevel >= maxUpgradeLevel);
        e.runWeaponMask = runWeaponMask;
        e.fusion = (int)currentFusion;
        if (!tutorialActive) AchievementSystem::recordWaveClear(achievementProgress, e);
        saveAchievements();
    }
    if (wave % 5 == 0) {  // the boss bonus is part of upgradePointsForWave
        printf("BOSS KILLED! Wave %d cleared! Score: %d\n", wave, score);
    } else {
        printf("Wave %d cleared! Score: %d\n", wave, score);
    }
}

void Game::checkPlayerDeath() {
    if (player.health > 0) return;
    if (Masterpiece::saves(masters, masterUsed) && !gameOver) {
        masterUsed = true;
        waveStats.down();
        player.health = maxHealth * Masterpiece::CHANCE_HEALTH;
        shieldTimer = Masterpiece::CHANCE_SHIELD;
        hasShield = true;
        if (mapArena && (playerBody.liquid == MapCollision::kLava || playerBody.liquid == MapCollision::kSlime)) placePlayerOnMap();
        flashScreen(0.6f, Vec3(1.0f, 0.85f, 0.3f), 0.0f);
        addShockRing(player.pos, Vec3(1.0f, 0.85f, 0.3f), 9.0f);
        addKillFeed(*this, tr("SECOND CHANCE!", "ZWEITE CHANCE!"), Vec3(1.0f, 0.85f, 0.3f));
        if (g_audio) g_audio->playPowerUp();
        printf("Masterpiece: second chance used (health %.0f)\n", player.health);
        return;
    }
    if (autoLives > 0 && !gameOver) {  // --autoplay --lives: the wave goes on
        autoLives--;
        waveStats.down();
        player.health = maxHealth;
        shieldTimer = 2.0f;  // not into the same pile again
        hasShield = true;
        // Out of a lava pool too deep to climb out of: it died there for
        // each of its lives (oa_dm2).
        if (mapArena && (playerBody.liquid == MapCollision::kLava || playerBody.liquid == MapCollision::kSlime)) placePlayerOnMap();
        return;
    }
    bool wasGameOver = gameOver;

    if (!wasGameOver) waveStats.down();
    gameOver = true;
    saveHighScore(*this);
    recordDaily();
    if (!wasGameOver) endRun(true);
    saveAchievements();
    printf("Game Over! Waves survived: %d, Kills: %d\n", wave - 1, kills);

    if (gameOver && !wasGameOver && g_audio) g_audio->playGameOver();
}


void Game::nextWave() {
    dailyDraws = 0;
    // The shop closes with the break. When the break timed out instead
    // of TAB, the (hidden) menu stayed up all wave: TAB skipped the live
    // wave, SPACE could not jump and Enter bought upgrades mid-fight.
    finishShopStats();
    showUpgradeMenu = false;
    waveSystem.nextWave(*this);
    // Nothing else tells the player what the dark, silent bots are.
    int& hintsShown = stealthHintsShown[loadout == Loadout::GHOST];
    stealthHintTimer = 0.0f;
    if (GhostRules::stealthHintDue(std::any_of(bots.begin(), bots.end(), [](const Entity& b) {
            return b.botType == GhostRules::STEALTH_BOT; }), hintsShown)) {
        stealthHintTimer = GhostRules::STEALTH_HINT_TIME;
        hintsShown++;
        saveOptions();
    }
    beginWaveStats(false);

    // Detect wave fusion (same config the spawner used, editor overrides included)
    WaveConfig config = WaveEditor::configWithOverrides(wave);
    currentFusion = detectFusion(config.modifiers);
    fusionTime = 0.0f;
    missionDoneShown = false;
    RunResults::aimed(runTotals, waveShots0, waveHits0);
    if (!tutorialActive) offerMission(wave);
    const FusionEffect* fusion = getFusionEffect(currentFusion);
    if (currentFusion != WaveFusion::NONE) {
        printf("⚡ FUSION: %s — %s\n", fusion->name, fusion->description);
        fusionDisplayTimer = 3.0f;
        // Apply bot speed multiplier to the just-spawned wave
        float botSpeed = FusionBotSpeedScale(currentFusion);
        if (botSpeed != 1.0f) {
            for (auto& bot : bots) bot.moveSpeed *= botSpeed;
        }
        if (fusion->arenaShrinkRate > 0) {
            printf("⚠️ ARENA SHRINKING!\n");
        }
    } else {
        fusionDisplayTimer = 0.0f;  // no stale banner from a previous fusion wave
    }

    if (g_music) {
        g_music->playScene(wave % 5 == 0 ? MusicScene::BOSS : MusicScene::GAMEPLAY);
    }
}

WaveStats::Weapon weaponStat(WeaponType w) {
    switch (w) {
    case WeaponType::LIGHTNING_GUN: return WaveStats::LIGHTNING;
    case WeaponType::PLASMA_RIFLE: return WaveStats::PLASMA;
    case WeaponType::GHOST_SNIPER: return WaveStats::SNIPER;
    default: return WaveStats::RAIL;
    }
}

void Game::beginWaveStats(bool resumed) {
    finishWaveStats("skipped");  // TAB skipped a wave that was still running
    waveStartHealth = player.health;  // after the wave-clear heal (game-over panel)
    runMap = mapArena ? mapArena->name() : std::string();
    waveStats.begin(wave, loadout == Loadout::GHOST ? "ghost" : "arena",
                    mapArena ? mapArena->name() : std::string(), resumed);
    waveStats.setDifficulty(difficultyKey(runDifficulty()));
    waveStats.setStakes(stakesWave);
    waveStats.setStartHealth(player.health, maxHealth);
    runTotals.onMap = mapArena ? 1 : 0;  // here: the map is gone when the run is left
    if (dailyKey) waveStats.setDaily(dailyRule().key);
}

void Game::finishWaveStats(const char* result) {
    std::string line = waveStats.end(result);
    if (line.empty()) return;
    printf("%s\n", line.c_str());
    const std::string statsPath = UserPaths::file("neon-wave-stats.log");
    if (!WaveStats::appendLine(statsPath, line))
        fprintf(stderr, "wave stats: cannot write %s\n", statsPath.c_str());
}
