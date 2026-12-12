#include "gameplay/overclock.h"
#include "core/game.h"
#include "gameplay/overclock_rules.h"
#include "gameplay/arena_weapons.h"

OverclockManager::OverclockManager() {
    init();
}

void OverclockManager::init() {
    // Order = OverclockRules::Id. Numbers live in overclock_rules.h.
    using namespace OverclockRules;
    upgrades.clear();
    upgrades.push_back({
        "Railgun Overclock", "30% more rail/sniper damage",
        "Feedback Loop", "a miss costs 5 HP", 3,
        [](Game& g) { g.railDamageMult *= RAIL_DAMAGE_STEP; },
        [](Game& g) { g.railMissDamage += RAIL_MISS_DAMAGE; },
        [](Game& g) { g.railDamageMult = 1.0f; g.railMissDamage = 0.0f; }
    });
    upgrades.push_back({
        "Plasma Overdrive", "plasma fires 18% faster",
        "Overheat", "6s of fire locks it for 1s", 3,
        [](Game& g) { g.plasmaFireRate *= PLASMA_COOLDOWN_STEP; },
        [](Game& g) { g.plasmaOverheatPenalty += PLASMA_OVERHEAT_LOCK; },
        [](Game& g) {
            g.plasmaFireRate = ArenaWeapons::PLASMA_COOLDOWN;
            g.plasmaOverheatPenalty = 0.0f;
            g.plasmaHeat = 0.0f;
        }
    });
    upgrades.push_back({
        "Lightning Chain+", "lightning chains 1 more bot",
        "Backlash", "shocks you every 4s on target", 3,
        [](Game& g) { g.lightningChainCount++; },
        [](Game& g) { g.lightningBacklashChance += BACKLASH_RATE; },
        [](Game& g) {
            g.lightningChainCount = ArenaWeapons::LIGHTNING_CHAINS;
            g.lightningBacklashChance = 0.0f;
        }
    });
    upgrades.push_back({
        "Adrenaline Rush", "15% faster movement",
        "Fragile", "10% less max HP", 3,
        [](Game& g) { g.playerSpeed *= ADRENALINE_SPEED_STEP; },
        [](Game& g) {
            g.maxHealth *= FRAGILE_HP_STEP;
            if (g.player.health > g.maxHealth) g.player.health = g.maxHealth;
        },
        [](Game& g) {  // what the MAX HEALTH and MOVE SPEED rows alone give
            g.playerSpeed = DEFAULT_PLAYER_SPEED + (g.speedLevel - 1) * ArenaWeapons::SPEED_PER_LEVEL;
            g.maxHealth = DEFAULT_MAX_HEALTH + (g.healthLevel - 1) * ArenaWeapons::HEALTH_PER_LEVEL;
        }
    });
    upgrades.push_back({
        "Shield Glitch", "shield recharges 25% faster",
        "System Crash", "10% chance the shield fails", 3,
        [](Game& g) { g.shieldMaxCooldown *= SHIELD_COOLDOWN_STEP; },
        [](Game& g) { g.shieldCrashChance += SHIELD_CRASH_CHANCE; },
        [](Game& g) { g.shieldMaxCooldown = ArenaWeapons::SHIELD_COOLDOWN; g.shieldCrashChance = 0.0f; }
    });
    upgrades.push_back({
        "Chain Reaction", "kills burst for 25 damage nearby",
        "Friendly Fire", "bursts hit you too", 2,
        [](Game& g) { g.chainBlastLevel++; },
        [](Game& g) { g.chainBlastHurtsPlayer = true; },
        [](Game& g) { g.chainBlastLevel = 0; g.chainBlastHurtsPlayer = false; }
    });
    upgrades.push_back({
        "Risky Multiplier", "1.5x score",
        "Score Leak", "lose 5 score per second", 2,
        [](Game& g) { g.scoreMultiplierFloat *= RISKY_SCORE_STEP; },
        [](Game& g) { g.scoreDecayRate += SCORE_LEAK; },
        [](Game& g) { g.scoreMultiplierFloat = 1.0f; g.scoreDecayRate = 0.0f; g.scoreLeakCarry = 0.0f; }
    });
    upgrades.push_back({
        "Phase Shift", "invulnerable 0.5s after a kill",
        "Phase Lock", "no shooting while phased", 2,
        [](Game& g) { g.phaseShiftKills++; },
        [](Game& g) { g.phaseFireLock = 1.0f; },
        [](Game& g) { g.phaseShiftKills = 0; g.phaseShiftTimer = 0.0f; g.phaseFireLock = 0.0f; }
    });
}

void OverclockManager::applyUpgrade(Game& game, int upgradeIndex) {
    if (upgradeIndex < 0 || upgradeIndex >= (int)upgrades.size()) return;
    if (game.upgradePoints <= 0) return;

    auto& def = upgrades[upgradeIndex];

    // Find existing
    int activeIdx = findActive(upgradeIndex);
    if (activeIdx >= 0) {
        if (activeUpgrades[activeIdx].level >= def.maxLevel) return;
        activeUpgrades[activeIdx].level++;
    } else {
        activeUpgrades.push_back({upgradeIndex, 1});
    }

    // Apply buff
    if (def.buff) def.buff(game);

    // Apply bug
    if (def.bug) def.bug(game);

    game.upgradePoints--;
    useCount++;

    // Add glitch for taking the upgrade
    addGlitch(5.0f * activeUpgrades[findActive(upgradeIndex)].level);
}

bool OverclockManager::removeUpgrade(Game& game, int upgradeIndex) {
    const int idx = findActive(upgradeIndex);
    if (idx < 0) return false;
    activeUpgrades.erase(activeUpgrades.begin() + idx);
    const auto& def = upgrades[upgradeIndex];
    if (def.clear) def.clear(game);
    return true;
}

int OverclockManager::getLevel(int upgradeIndex) const {
    int idx = findActive(upgradeIndex);
    return (idx >= 0) ? activeUpgrades[idx].level : 0;
}

void OverclockManager::reset() {
    activeUpgrades.clear();
    glitchMeter = 0.0f;
}

void OverclockManager::restoreState(const std::vector<ActiveUpgrade>& active, int useCount_, float glitch) {
    activeUpgrades.clear();
    for (const auto& a : active) {
        if (a.defIndex < 0 || a.defIndex >= (int)upgrades.size()) continue;
        int lvl = a.level;
        int maxLvl = upgrades[a.defIndex].maxLevel;
        if (lvl < 1) lvl = 1;
        if (lvl > maxLvl) lvl = maxLvl;
        int idx = findActive(a.defIndex);
        if (idx >= 0) {
            if (lvl > activeUpgrades[idx].level) activeUpgrades[idx].level = lvl;
        } else {
            activeUpgrades.push_back({a.defIndex, lvl});
        }
    }
    useCount = useCount_ < 0 ? 0 : useCount_;
    glitchMeter = glitch < 0.0f ? 0.0f : (glitch > 100.0f ? 100.0f : glitch);
}

void OverclockManager::addGlitch(float amount) {
    glitchMeter += amount;
    if (glitchMeter > 100.0f) glitchMeter = 100.0f;
}

bool OverclockManager::spendGlitch(float amount) {
    if (glitchMeter >= amount) {
        glitchMeter -= amount;
        return true;
    }
    return false;
}

int OverclockManager::findActive(int defIndex) const {
    for (int i = 0; i < (int)activeUpgrades.size(); i++) {
        if (activeUpgrades[i].defIndex == defIndex) return i;
    }
    return -1;
}

int OverclockManager::getTotalBugCount() const {
    int total = 0;
    for (auto& active : activeUpgrades) {
        total += active.level;
    }
    return total;
}
