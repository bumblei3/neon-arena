#include <type_traits>
#include "gameplay/wave_editor.h"
#include "core/savegame.h"
#include "core/game.h"
#include "ai/bots.h"
#include "gameplay/weapons.h"
#include "gameplay/powerups.h"
#include "gameplay/specials.h"
#include "gameplay/score.h"
#include "gameplay/balancing.h"
#include "gameplay/overclock_rules.h"
#include "gameplay/weapon_spec.h"
#include "gameplay/modifier.h"
#include <cstdio>
#include <cstring>

std::string SavegameManager::lastError_;

// Helper: write a value safely
template<typename T>
static bool writeVal(FILE* f, const T& val) {
    return fwrite(&val, sizeof(T), 1, f) == 1;
}

template<typename T>
static bool readVal(FILE* f, T& val) {
    return fread(&val, sizeof(T), 1, f) == 1;
}

// Helper: write vector size + elements
template<typename T>
static bool writeVec(FILE* f, const std::vector<T>& vec) {
    // Raw bytes: only for types without pointers inside. KillFeedEntry
    // (a std::string) was written this way, so a continue read back a
    // dangling string pointer and crashed in renderKillFeed.
    static_assert(std::is_trivially_copyable<T>::value, "writeVec: raw bytes of a non-trivial type");
    size_t s = vec.size();
    if (!writeVal(f, s)) return false;
    if (s > 0) {
        if (fwrite(vec.data(), sizeof(T), s, f) != s) return false;
    }
    return true;
}

template<typename T>
static bool readVec(FILE* f, std::vector<T>& vec) {
    static_assert(std::is_trivially_copyable<T>::value, "readVec: raw bytes of a non-trivial type");
    size_t s = 0;
    if (!readVal(f, s)) return false;
    vec.resize(s);
    if (s > 0) {
        if (fread(vec.data(), sizeof(T), s, f) != s) return false;
    }
    return true;
}

bool SavegameManager::exists(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (f) { fclose(f); return true; }
    return false;
}

const std::string& SavegameManager::getLastError() { return lastError_; }
void SavegameManager::clearError() { lastError_.clear(); }

static const unsigned MISSION_MAGIC = 0x4e4d4931;  // "NMI1"
static const unsigned MAP_MAGIC = 0x4e4d5031;  // "NMP1"
static const unsigned REST_MAGIC = 0x4e525331;  // "NRS1"
static const unsigned MASTER_MAGIC = 0x4e4d5333;  // "NMS3": the bit set
static const unsigned MASTER_ONE_MAGIC = 0x4e4d5332;  // "NMS2": only one (test builds of 2026-12-31)
static const unsigned SURGE_MAGIC = 0x4e535531;  // "NSU1"
static const unsigned RUN_MAGIC = 0x324E5552;  // "RUN2": with the rival pace (rival.h); a RUN1 save loads without its run numbers

// What a continued wave needs besides the older fields (2026-12-16). Without
// it the copies and tempers of the bots were gone, a mission "unhurt" or
// "within 10 seconds" and the achievements for unhurt runs started afresh.
namespace {
struct RestOfWave {
    int mimicUpgrade = 0;
    int offers[2] = {-1, -1};
    float fusionTime = 0.0f;
    int shots0 = 0, hits0 = 0;
    int weaponMask = 0, bossKills = 0;
    int hurtWave = 0, hurtRun = 0;
    int bots = 0;  // BotRest each, in the order of the bots
};
struct BotRest {
    float spawnHealth = 0.0f, damageScale = 1.0f, reachScale = 1.0f;
    int temper = 0;
};
bool sane(float v, float lo, float hi) { return v >= lo && v <= hi; }  // false for NaN
constexpr size_t MAP_NAME = 64;
// Magic, version and (version 3) the map; false with a reason in `error`.
bool readHead(FILE* f, int& version, std::string& map, std::string& error) {
    char magic[16] = {0};
    if (fread(magic, strlen(SAVEGAME_MAGIC), 1, f) != 1 || memcmp(magic, SAVEGAME_MAGIC, strlen(SAVEGAME_MAGIC)) != 0) {
        error = "Invalid savegame file (bad magic)";
        return false;
    }
    if (!readVal(f, version) || version < 1 || version > SAVEGAME_VERSION_MAP) {
        error = "Incompatible savegame version";
        return false;
    }
    map.clear();
    if (version < SAVEGAME_VERSION_MAP) return true;
    char name[MAP_NAME] = {0};
    bool ok = fread(name, sizeof(name), 1, f) == 1 && name[0] && !name[MAP_NAME - 1];
    // The name is looked up as a file: nothing that leads out of maps/.
    for (const char* c = name; ok && *c; c++) ok = (unsigned char)*c > ' ' && *c != '/' && *c != '\\';
    if (!ok) {
        error = "Bad map name in the savegame";
        return false;
    }
    map = name;
    return true;
}
bool sanePos(const Vec3& p) { return sane(p.x, -1e5f, 1e5f) && sane(p.y, -1e5f, 1e5f) && sane(p.z, -1e5f, 1e5f); }
}

bool SavegameManager::save(const Game& game, const std::string& path) {
    if (game.dailyKey) {
        lastError_ = "A daily challenge is not saved";
        return false;
    }
    char mapName[MAP_NAME] = {0};
    if (game.mapArena) {
        const std::string& name = game.mapArena->name();
        if (name.empty() || name.size() >= MAP_NAME) {
            lastError_ = "Map name too long for a savegame: " + name;
            return false;
        }
        memcpy(mapName, name.data(), name.size());
    }
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) {
        lastError_ = "Cannot open file for writing: " + path;
        return false;
    }

    // Magic number + version
    fwrite(SAVEGAME_MAGIC, strlen(SAVEGAME_MAGIC), 1, f);
    writeVal(f, game.mapArena ? SAVEGAME_VERSION_MAP : SAVEGAME_VERSION);
    if (game.mapArena) writeVal(f, mapName);

    // Game state
    writeVal(f, game.wave);
    writeVal(f, game.score);
    writeVal(f, game.highScore);
    writeVal(f, game.kills);
    writeVal(f, game.gameTime);
    writeVal(f, game.gameOver);
    writeVal(f, game.waveComplete);
    writeVal(f, game.waveBreak);

    // Player
    writeVal(f, game.player.pos);
    writeVal(f, game.player.health);
    writeVal(f, game.player.yaw);
    writeVal(f, game.player.pitch);

    // Config
    writeVal(f, game.playerSpeed);
    writeVal(f, game.playerHeight);
    writeVal(f, game.mouseSensitivity);
    writeVal(f, game.maxHealth);
    writeVal(f, game.arenaSize);

    // Weapon system
    int weaponIdx = static_cast<int>(game.currentWeapon);
    writeVal(f, weaponIdx);
    writeVal(f, game.railgunCooldown);
    writeVal(f, game.lightningCooldown);
    writeVal(f, game.plasmaCooldown);
    writeVal(f, game.lightningRange);
    writeVal(f, game.railgunLevel);
    writeVal(f, game.lightningLevel);

    // Specials
    writeVal(f, game.nuclearBlastCooldown);
    writeVal(f, game.timeSlowCooldown);
    writeVal(f, game.shieldCooldown);
    writeVal(f, game.timeSlowTimer);
    writeVal(f, game.shieldTimer);
    writeVal(f, game.hasShield);

    // Upgrades
    writeVal(f, game.upgradePoints);
    writeVal(f, game.healthLevel);
    writeVal(f, game.speedLevel);

    // Score system
    writeVal(f, game.scoreMultiplier);
    writeVal(f, game.killStreak);
    writeVal(f, game.comboCount);
    writeVal(f, game.multiplierTimer);

    // HUD state
    writeVal(f, game.hitFeedbackTimer);
    writeVal(f, game.waveAnnounceTimer);

    // Bots (save alive bots with their full state)
    // Note: We need to save bot-specific fields. Since Entity has splitters and botType,
    // we need to save those too.
    size_t botCount = game.bots.size();
    writeVal(f, botCount);
    for (const auto& bot : game.bots) {
        writeVal(f, bot.pos);
        writeVal(f, bot.health);
        writeVal(f, bot.alive);
        writeVal(f, bot.yaw);
        writeVal(f, bot.botType);
        writeVal(f, bot.moveSpeed);
        writeVal(f, bot.splitters);
        writeVal(f, bot.hiveDrone);  // version 2
        writeVal(f, bot.droneLife);
    }

    // Projectiles
    writeVec(f, game.projectiles);

    // Power-ups
    writeVec(f, game.powerUps);
    writeVal(f, game.damageBoostTimer);

    // Kill Feed: not saved (on-screen messages; they held std::strings,
    // written as raw pointer bytes). An empty list keeps the layout.
    writeVal(f, (size_t)0);

    // Damage Numbers
    // Not saved, they last a second. An empty list keeps the layout.
    writeVal(f, (size_t)0);

    // Achievement progress
    AchievementSystem::saveProgress(game.achievementProgress, f);

    // Extended state, appended after the v1 achievement progress:
    // loadout + ghost timers/energy, the Game scalars that overclock
    // buffs/bugs mutate, and the overclock manager's bookkeeping.
    // Older v1 saves end at saveProgress; load() treats missing
    // appended bytes as "keep defaults" (failure-atomic temps).
    int loadoutIdx = static_cast<int>(game.loadout);
    writeVal(f, loadoutIdx);
    writeVal(f, game.ghostEnergy);
    writeVal(f, game.ghostCooldown);
    writeVal(f, game.ghostAmbushTimer);
    writeVal(f, game.ghostAmbushActive);
    writeVal(f, game.cloakTimer);
    writeVal(f, game.cloakCooldown);
    writeVal(f, game.scannerCooldown);
    writeVal(f, game.empCooldown);
    writeVal(f, game.nukeCooldown);
    writeVal(f, game.nukePaintTimer);
    writeVal(f, game.nukeInboundTimer);
    writeVal(f, game.empStunTimer);
    writeVal(f, game.plasmaFireRate);
    writeVal(f, game.lightningChainCount);
    writeVal(f, game.shieldMaxCooldown);
    writeVal(f, game.chainBlastLevel);
    writeVal(f, game.chainBlastHurtsPlayer);
    writeVal(f, game.scoreMultiplierFloat);
    writeVal(f, game.scoreDecayRate);
    writeVal(f, game.phaseShiftKills);
    writeVal(f, game.phaseFireLock);
    writeVal(f, game.railMissDamage);
    writeVal(f, game.plasmaOverheatPenalty);
    writeVal(f, game.lightningBacklashChance);
    writeVal(f, game.shieldCrashChance);
    int ocUses = game.overclock ? game.overclock->getUseCount() : 0;
    // Was the overclock glitch meter (filled, never read; removed
    // 2026-12-18). The slot stays so the format does not change.
    const float unusedGlitch = 0.0f;
    writeVal(f, ocUses);
    writeVal(f, unusedGlitch);
    size_t ocCount = game.overclock ? game.overclock->getActiveUpgrades().size() : 0;
    writeVal(f, ocCount);
    if (game.overclock) {
        for (const auto& a : game.overclock->getActiveUpgrades()) {
            writeVal(f, a.defIndex);
            writeVal(f, a.level);
        }
    }
    // Appended after the overclock list (2026-12-11): saves from before
    // end here and keep the default 1.0.
    writeVal(f, game.railDamageMult);
    // Stakes (stakes.h), appended 2026-12-12: older saves end here.
    writeVal(f, game.stakesNext);
    writeVal(f, game.stakesWave);
    writeVal(f, game.stakesBought);
    // Weapon path (weapon_spec.h), appended 2026-12-16: older saves end here.
    writeVal(f, game.specPath);
    writeVal(f, game.specLevel);
    // Missions, appended 2026-12-16. With a mark of their own: in older saves
    // the run's numbers follow here.
    writeVal(f, MISSION_MAGIC);
    writeVal(f, game.missions);
    {
        RestOfWave r;
        r.mimicUpgrade = game.modifierState.mimicUpgrade;
        r.offers[0] = game.ocOffers[0];
        r.offers[1] = game.ocOffers[1];
        r.fusionTime = game.fusionTime;
        r.shots0 = game.waveShots0;
        r.hits0 = game.waveHits0;
        r.weaponMask = (int)game.runWeaponMask;
        r.bossKills = game.runBossKills;
        r.hurtWave = game.tookDamageThisWave;
        r.hurtRun = game.tookDamageThisRun;
        r.bots = (int)game.bots.size();
        writeVal(f, REST_MAGIC);
        writeVal(f, r);
        for (const auto& bot : game.bots) {
            BotRest b;
            b.spawnHealth = bot.spawnHealth;
            b.damageScale = bot.damageScale;
            b.reachScale = bot.reachScale;
            b.temper = bot.temper;
            writeVal(f, b);
        }
    }
    if (game.mapArena) {  // doors, lifts and trains start at rest again
        writeVal(f, MAP_MAGIC);
        writeVal(f, game.playerBody.feet);
        writeVal(f, game.armor);
        writeVal(f, (int)game.mapItems.size());
        for (const auto& it : game.mapItems) writeVal(f, it.respawn);
        for (const auto& bot : game.bots) writeVal(f, bot.groundY);
    }
    // Masterpiece (masterpiece.h), appended 2026-12-31: in older saves the
    // run's numbers follow here.
    writeVal(f, MASTER_MAGIC);
    writeVal(f, game.masters);
    writeVal(f, (int)game.masterUsed);
    // The surge still to come (surge.h), appended 2026-12-31.
    writeVal(f, SURGE_MAGIC);
    writeVal(f, game.surgesLeft);
    writeVal(f, game.surgeBots);
    // The run's numbers, always last: readRun() finds them from the end.
    RunResults::Run run = game.runTotals;
    run.loadout = loadoutIdx;
    run.onMap = game.mapArena ? 1 : 0;
    run.difficulty = game.difficulty;
    run.waves = game.waveComplete ? game.wave : (game.wave > 0 ? game.wave - 1 : 0);
    run.score = game.score;
    run.kills = game.kills;
    writeVal(f, RUN_MAGIC);
    writeVal(f, run);

    fclose(f);
    return true;
}

bool SavegameManager::load(Game& game, const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) {
        lastError_ = "Cannot open file for reading: " + path;
        return false;
    }

    int version = 0;
    std::string map;
    if (!readHead(f, version, map, lastError_)) {
        fclose(f);
        return false;
    }
    if (map != (game.mapArena ? game.mapArena->name() : std::string())) {
        lastError_ = "The savegame is from another map: " + (map.empty() ? std::string("flat arena") : map);
        fclose(f);
        return false;
    }

    // Game state
    readVal(f, game.wave);
    readVal(f, game.score);
    int savedHigh = 0;
    readVal(f, savedHigh);
    if (savedHigh > game.highScore) game.highScore = savedHigh;  // never down to an old one
    readVal(f, game.kills);
    readVal(f, game.gameTime);
    readVal(f, game.gameOver);
    readVal(f, game.waveComplete);
    readVal(f, game.waveBreak);

    // Player
    readVal(f, game.player.pos);
    readVal(f, game.player.health);
    readVal(f, game.player.yaw);
    readVal(f, game.player.pitch);

    // Config
    readVal(f, game.playerSpeed);
    readVal(f, game.playerHeight);
    float oldSensitivity = 0.0f;  // an option: the one set now counts, not the one back then
    readVal(f, oldSensitivity);
    readVal(f, game.maxHealth);
    readVal(f, game.arenaSize);

    // Weapon system
    int weaponIdx = 0;
    readVal(f, weaponIdx);
    game.currentWeapon = static_cast<WeaponType>(weaponIdx);
    readVal(f, game.railgunCooldown);
    readVal(f, game.lightningCooldown);
    readVal(f, game.plasmaCooldown);
    readVal(f, game.lightningRange);
    readVal(f, game.railgunLevel);
    readVal(f, game.lightningLevel);

    // Specials
    readVal(f, game.nuclearBlastCooldown);
    readVal(f, game.timeSlowCooldown);
    readVal(f, game.shieldCooldown);
    readVal(f, game.timeSlowTimer);
    readVal(f, game.shieldTimer);
    readVal(f, game.hasShield);

    // Upgrades
    readVal(f, game.upgradePoints);
    readVal(f, game.healthLevel);
    readVal(f, game.speedLevel);

    // Score system
    readVal(f, game.scoreMultiplier);
    readVal(f, game.killStreak);
    readVal(f, game.comboCount);
    readVal(f, game.multiplierTimer);

    // HUD state
    readVal(f, game.hitFeedbackTimer);
    readVal(f, game.waveAnnounceTimer);

    // Bots
    size_t botCount = 0;
    readVal(f, botCount);
    game.bots.resize(botCount);
    for (auto& bot : game.bots) {
        readVal(f, bot.pos);
        readVal(f, bot.health);
        readVal(f, bot.alive);
        readVal(f, bot.yaw);
        readVal(f, bot.botType);
        readVal(f, bot.moveSpeed);
        readVal(f, bot.splitters);
        if (version >= 2) {
            readVal(f, bot.hiveDrone);
            readVal(f, bot.droneLife);
        }
        bot.isBoss = bot.botType == 4;
        if (bot.botType == 4) bot.bossKind = (int)bossKindForWave(game.wave);  // not saved: follows the wave
        // Not saved: a continued wave starts like a fresh spawn instead
        // of every shooter firing on the first frame.
        bot.attackCooldown = randomFirstAttackDelay();
    }

    // Projectiles
    readVec(f, game.projectiles);
    for (auto& p : game.projectiles) p.sourceBot = -1;  // padding bytes in older saves

    // Power-ups
    readVec(f, game.powerUps);
    readVal(f, game.damageBoostTimer);

    // Kill Feed: older saves hold raw KillFeedEntry bytes (dangling string
    // pointers): skip them; the feed starts empty.
    {
        size_t n = 0;
        readVal(f, n);
        if (n > 1000 || fseek(f, (long)(n * sizeof(KillFeedEntry)), SEEK_CUR) != 0) {
            fclose(f);
            lastError_ = "Corrupt kill feed in " + path;
            return false;
        }
        game.killFeed.clear();
    }

    // Damage Numbers
    {
        struct Old { Vec3 pos; int damage; float life, vy; };  // up to version 0.5
        std::vector<Old> old;
        readVec(f, old);
        game.damageNumbers.clear();
    }

    // Achievement progress. save() has written this since v1, but
    // load() used to stop before it — unlocked achievements were
    // silently lost on every continue.
    // The run's copy of the achievement bits: achievements.dat holds the
    // real progress (kept across runs), so this copy is read and dropped.
    {
        AchievementSystem::AchievementProgress savedCopy;
        AchievementSystem::loadProgress(savedCopy, f);
    }

    RestOfWave rest;
    bool haveRest = false;
    std::vector<BotRest> botRest;
    // Extended state appended by newer saves (see save()). Read into
    // temps first and apply only if every read succeeded: v1 files
    // end after the achievements above and simply keep defaults.
    {
        bool ok = true;
        auto rd = [&](auto& v) { ok = readVal(f, v) && ok; };
        int loadoutIdx = 0;
        float ghostEnergy = 0, ghostCooldown = 0, ghostAmbushTimer = 0;
        bool ghostAmbushActive = false;
        float cloakTimer = 0, cloakCooldown = 0, scannerCooldown = 0;
        float empCooldown = 0, nukeCooldown = 0, nukePaintTimer = 0;
        float nukeInboundTimer = 0, empStunTimer = 0;
        float plasmaFireRate = 0, shieldMaxCooldown = 0;
        int lightningChainCount = 0, chainBlastLevel = 0;
        bool chainBlastHurtsPlayer = false;
        float scoreMultiplierFloat = 0, scoreDecayRate = 0;
        int phaseShiftKills = 0;
        float phaseFireLock = 0, railMissDamage = 0;
        float plasmaOverheatPenalty = 0, lightningBacklashChance = 0;
        float shieldCrashChance = 0;
        int ocUses = 0;
        float ocGlitch = 0;  // the removed glitch meter: read and dropped
        size_t ocCount = 0;
        rd(loadoutIdx);
        rd(ghostEnergy); rd(ghostCooldown); rd(ghostAmbushTimer); rd(ghostAmbushActive);
        rd(cloakTimer); rd(cloakCooldown); rd(scannerCooldown);
        rd(empCooldown); rd(nukeCooldown); rd(nukePaintTimer);
        rd(nukeInboundTimer); rd(empStunTimer);
        rd(plasmaFireRate); rd(lightningChainCount); rd(shieldMaxCooldown);
        rd(chainBlastLevel); rd(chainBlastHurtsPlayer);
        rd(scoreMultiplierFloat); rd(scoreDecayRate); rd(phaseShiftKills);
        rd(phaseFireLock); rd(railMissDamage);
        rd(plasmaOverheatPenalty); rd(lightningBacklashChance); rd(shieldCrashChance);
        rd(ocUses); rd(ocGlitch); rd(ocCount);
        std::vector<ActiveUpgrade> ocActive;
        if (ocCount > 64) {
            ok = false;
        } else {
            for (size_t i = 0; i < ocCount; i++) {
                ActiveUpgrade a{};
                rd(a.defIndex);
                rd(a.level);
                ocActive.push_back(a);
            }
        }
        if (ok) {
            if (loadoutIdx == 0 || loadoutIdx == 1)
                game.loadout = static_cast<Loadout>(loadoutIdx);
            game.ghostEnergy = ghostEnergy;
            game.ghostCooldown = ghostCooldown;
            game.ghostAmbushTimer = ghostAmbushTimer;
            game.ghostAmbushActive = ghostAmbushActive;
            game.cloakTimer = cloakTimer;
            game.cloakCooldown = cloakCooldown;
            game.scannerCooldown = scannerCooldown;
            game.empCooldown = empCooldown;
            game.nukeCooldown = nukeCooldown;
            game.nukePaintTimer = nukePaintTimer;
            game.nukeInboundTimer = nukeInboundTimer;
            game.empStunTimer = empStunTimer;
            game.plasmaFireRate = plasmaFireRate;
            game.lightningChainCount = lightningChainCount;
            game.shieldMaxCooldown = shieldMaxCooldown;
            game.chainBlastLevel = chainBlastLevel;
            game.chainBlastHurtsPlayer = chainBlastHurtsPlayer;
            game.scoreMultiplierFloat = scoreMultiplierFloat;
            game.scoreDecayRate = scoreDecayRate;
            game.phaseShiftKills = phaseShiftKills;
            game.phaseFireLock = phaseFireLock;
            game.railMissDamage = railMissDamage;
            game.plasmaOverheatPenalty = plasmaOverheatPenalty;
            game.lightningBacklashChance = lightningBacklashChance;
            game.shieldCrashChance = shieldCrashChance;
            if (game.overclock) {
                game.overclock->restoreState(ocActive, ocUses);
                // From the level, not the file: older saves hold 5 HP a level.
                game.railMissDamage = OverclockRules::railMissDamageAt(
                    game.overclock->getLevel(OverclockRules::RAIL));
            }
            float railDamageMult = 1.0f;
            if (readVal(f, railDamageMult) && railDamageMult > 0.0f && railDamageMult < 10.0f)
                game.railDamageMult = railDamageMult;
            int next = 0, wave = 0, bought = 0;
            const bool haveStakes = readVal(f, next) && readVal(f, wave) && readVal(f, bought);
            game.stakesNext = haveStakes ? Stakes::validLevel(next) : 0;
            game.stakesWave = haveStakes ? Stakes::validLevel(wave) : 0;
            game.stakesBought = haveStakes && bought > 0 ? bought : 0;
            int path = 0, specLevel = 0;
            const bool specRead = readVal(f, path) && readVal(f, specLevel);
            const bool haveSpec = specRead && WeaponSpec::validState(game.loadout == Loadout::GHOST, path, specLevel);
            game.specPath = haveSpec ? path : 0;
            game.specLevel = haveSpec ? specLevel : 0;
            game.specChoice = haveSpec ? path : 1;
            unsigned missionMark = 0;
            Missions::State missions;
            game.missions = specRead && readVal(f, missionMark) && missionMark == MISSION_MAGIC && readVal(f, missions) && Missions::valid(missions)
                                ? missions : Missions::State();
            unsigned restMark = 0;
            if (missionMark == MISSION_MAGIC && readVal(f, restMark) && restMark == REST_MAGIC &&
                readVal(f, rest) && rest.bots == (int)game.bots.size()) {
                haveRest = true;
                for (int i = 0; i < rest.bots && haveRest; i++) {
                    BotRest b;
                    haveRest = readVal(f, b) && sane(b.spawnHealth, 0.0f, 1e6f) && sane(b.damageScale, 0.0f, 100.0f) && sane(b.reachScale, 0.0f, 100.0f);
                    botRest.push_back(b);
                }
            }
        }
    }

    game.savedGround = false;
    if (haveRest && game.mapArena) {
        unsigned mark = 0;
        Vec3 feet;
        float armor = 0.0f;
        int items = 0;
        if (readVal(f, mark) && mark == MAP_MAGIC && readVal(f, feet) && sanePos(feet) && readVal(f, armor) &&
            readVal(f, items) && items >= 0 && items <= 4096) {
            std::vector<float> wait((size_t)items), ground(game.bots.size());
            bool ok = true;
            for (float& w : wait) ok = ok && readVal(f, w) && sane(w, 0.0f, 1e4f);
            for (float& g : ground) ok = ok && readVal(f, g) && sane(g, -1e5f, 1e5f);
            if (ok) {
                game.playerBody = MapBody();
                game.playerBody.feet = feet;
                game.armor = sane(armor, 0.0f, MapItems::ARMOR_MAX) ? armor : 0.0f;
                // Another number of pickups: the map was changed, all are back.
                if (wait.size() == game.mapItems.size())
                    for (size_t i = 0; i < wait.size(); i++) game.mapItems[i].respawn = wait[i];
                for (size_t i = 0; i < ground.size(); i++) game.bots[i].groundY = ground[i];
                game.savedGround = true;
            }
        }
    }

    game.surgesLeft = 0;
    game.masters = 0;
    game.masterUsed = false;
    game.masterChoice = 1;
    if (haveRest && (!game.mapArena || game.savedGround)) {
        unsigned mark = 0;
        int m = 0, used = 0;
        if (readVal(f, mark) && (mark == MASTER_MAGIC || mark == MASTER_ONE_MAGIC) && readVal(f, m) && readVal(f, used)) {
            if (mark == MASTER_ONE_MAGIC) m = m > 0 && m < 31 ? Masterpiece::with(0, m) : 0;
            for (int k = 1; k < 31 && Masterpiece::count(game.masters) < Masterpiece::MAX; k++)
                if (Masterpiece::has(m, k) && Masterpiece::valid(k, game.hasLightning(), game.specCount(), game.specPath))
                    game.masters = Masterpiece::with(game.masters, k);
            game.masterUsed = used != 0;
            game.stepMasterChoice(0);
            int left = 0, count = 0;
            if (mark == MASTER_MAGIC && readVal(f, mark) && mark == SURGE_MAGIC && readVal(f, left) && readVal(f, count) &&
                left >= 0 && left <= 1 && count > 0 && count <= 200 && !game.waveComplete) {
                game.surgesLeft = left;
                game.surgeBots = count;
            }
        }
    }

    // Cover layout is deterministic per wave; regenerate on load.
    if (game.wave > 0) generateCoverBlocks(game);

    fclose(f);
    game.runTotals = RunResults::Run();
    readRun(game.runTotals, path);
    RunResults::aimed(game.runTotals, game.waveShots0, game.waveHits0);
    // Not in the file: the wave number gives it. Without this a continued
    // fusion wave was a plain one.
    game.currentFusion = game.wave > 0 ? detectFusion(WaveEditor::configWithOverrides(game.wave).modifiers) : WaveFusion::NONE;
    game.fusionTime = 0.0f;
    // Neither are the wave's modifiers, they follow from its number too.
    // They used to be off: no low gravity, no extra points.
    game.modifierState = ModifierState();
    if (game.wave > 0) {
        SelectModifiers(game.modifierState, game.wave, 0, game.modifierForce1, game.modifierForce2, game.mimicLevels().any(), ModifierPlan());  // a daily run is never saved
        ApplyModifiers(game.modifierState);
    }
    game.ocOffersLoaded = haveRest;
    if (haveRest) {
        for (int i = 0; i < rest.bots; i++) {
            Entity& bot = game.bots[(size_t)i];
            bot.spawnHealth = botRest[(size_t)i].spawnHealth;
            bot.damageScale = botRest[(size_t)i].damageScale;
            bot.reachScale = botRest[(size_t)i].reachScale;
            bot.temper = botRest[(size_t)i].temper;
        }
        game.modifierState.mimicUpgrade = rest.mimicUpgrade;
        for (int k = 0; k < 2; k++)
            game.ocOffers[k] = rest.offers[k] >= 0 && rest.offers[k] < OverclockRules::COUNT ? rest.offers[k] : -1;
        game.fusionTime = sane(rest.fusionTime, 0.0f, 1e5f) ? rest.fusionTime : 0.0f;
        if (rest.shots0 >= 0 && rest.shots0 <= game.waveShots0 && rest.hits0 >= 0 && rest.hits0 <= game.waveHits0) {
            game.waveShots0 = rest.shots0;
            game.waveHits0 = rest.hits0;
        }
        game.runWeaponMask = (decltype(game.runWeaponMask))rest.weaponMask;
        game.runBossKills = rest.bossKills;
        game.tookDamageThisWave = rest.hurtWave != 0;
        game.tookDamageThisRun = rest.hurtRun != 0;
    }

    return true;
}

bool SavegameManager::readRun(RunResults::Run& run, const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    unsigned magic = 0;
    RunResults::Run r;
    const bool ok = fseek(f, -(long)(sizeof(magic) + sizeof(r)), SEEK_END) == 0 && readVal(f, magic) &&
                    magic == RUN_MAGIC && readVal(f, r) && r.waves >= 0 && r.time >= 0.0f;
    fclose(f);
    if (ok) run = r;
    return ok;
}

bool SavegameManager::readMap(std::string& map, const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    int version = 0;
    const bool ok = readHead(f, version, map, lastError_);
    fclose(f);
    return ok;
}

bool SavegameManager::remove(const std::string& path) {
    return ::remove(path.c_str()) == 0;
}
