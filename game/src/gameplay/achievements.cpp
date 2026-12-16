#include "gameplay/achievements.h"
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <string>

AchievementSystem::Achievement AchievementSystem::achievements[(int)ID::COUNT];
bool AchievementSystem::initialized = false;
std::vector<AchievementSystem::ID> AchievementSystem::newlyUnlocked_;

void AchievementSystem::initAchievements() {
    if (initialized) return;
    
    achievements[(int)ID::FIRST_BLOOD] = Achievement(ID::FIRST_BLOOD, "First Blood", "Kill your first bot", "ach_firstblood", 5);
    achievements[(int)ID::KILL_100] = Achievement(ID::KILL_100, "Bot Slayer", "Kill 100 bots", "ach_kill100", 10);
    achievements[(int)ID::KILL_1000] = Achievement(ID::KILL_1000, "Bot Annihilator", "Kill 1000 bots", "ach_kill1000", 25);
    achievements[(int)ID::RAILGUN_MASTER] = Achievement(ID::RAILGUN_MASTER, "Railgun Master", "Get 100 railgun kills", "ach_railgun", 15);
    achievements[(int)ID::LIGHTNING_MASTER] = Achievement(ID::LIGHTNING_MASTER, "Storm Bringer", "Get 100 lightning kills", "ach_lightning", 15);
    achievements[(int)ID::PLASMA_MASTER] = Achievement(ID::PLASMA_MASTER, "Plasma Specialist", "Get 100 plasma kills", "ach_plasma", 15);
    achievements[(int)ID::MULTIKILL_3] = Achievement(ID::MULTIKILL_3, "Triple Kill", "Kill 3 bots in 1 second", "ach_triple", 10);
    achievements[(int)ID::MULTIKILL_5] = Achievement(ID::MULTIKILL_5, "Pentakill", "Kill 5 bots in 1 second", "ach_penta", 20);
    
    achievements[(int)ID::WAVE_5] = Achievement(ID::WAVE_5, "Getting Started", "Survive to wave 5", "ach_wave5", 5);
    achievements[(int)ID::WAVE_10] = Achievement(ID::WAVE_10, "Veteran", "Survive to wave 10", "ach_wave10", 10);
    achievements[(int)ID::WAVE_20] = Achievement(ID::WAVE_20, "Survivor", "Survive to wave 20", "ach_wave20", 15);
    achievements[(int)ID::WAVE_30] = Achievement(ID::WAVE_30, "Endurance", "Survive to wave 30", "ach_wave30", 20);
    achievements[(int)ID::WAVE_50] = Achievement(ID::WAVE_50, "Marathon", "Survive to wave 50", "ach_wave50", 30);
    achievements[(int)ID::PERFECT_WAVE] = Achievement(ID::PERFECT_WAVE, "Untouchable", "Clear a wave without taking damage", "ach_perfect", 10);
    
    achievements[(int)ID::ALL_UPGRADES_LV5] = Achievement(ID::ALL_UPGRADES_LV5, "Maxed Out", "Max all upgrade types", "ach_upgrades", 20);
    achievements[(int)ID::ALL_WEAPONS] = Achievement(ID::ALL_WEAPONS, "Arsenal", "Kill with railgun, lightning and plasma in one run", "ach_arsenal", 10);
    achievements[(int)ID::POINTS_100K] = Achievement(ID::POINTS_100K, "High Roller", "Score 100k points in one run", "ach_points", 15);
    
    achievements[(int)ID::NO_DAMAGE_W10] = Achievement(ID::NO_DAMAGE_W10, "Flawless", "Reach wave 10 without damage", "ach_nodmg", 20);
    achievements[(int)ID::SPEEDRUN_5_MIN] = Achievement(ID::SPEEDRUN_5_MIN, "Speedrunner", "Reach wave 20 under 5 minutes", "ach_speed", 25);
    achievements[(int)ID::BOSS_RUSH] = Achievement(ID::BOSS_RUSH, "Boss Rush", "Kill 5 bosses in one run", "ach_boss", 20);
    achievements[(int)ID::COMBO_50] = Achievement(ID::COMBO_50, "Combo King", "Reach 50x combo", "ach_combo", 15);
    achievements[(int)ID::HEADSHOT_100] = Achievement(ID::HEADSHOT_100, "Sharpshooter", "Get 100 Ghost ambush kills", "ach_headshot", 15);
    
    achievements[(int)ID::ECHO_CHAMPIOON] = Achievement(ID::ECHO_CHAMPIOON, "Echo Master", "Touch your echo 10 times in one run", "ach_echo", 15, true);
    achievements[(int)ID::OVERCLOCKED] = Achievement(ID::OVERCLOCKED, "Overclocked", "Use 10 overclocks in one run", "ach_overclock", 15, true);
    achievements[(int)ID::FUSION_DISCOVERER] = Achievement(ID::FUSION_DISCOVERER, "Fusion Scholar", "Clear a wave of every fusion type", "ach_fusion", 20, true);
    
    initialized = true;
}

const AchievementSystem::Achievement& AchievementSystem::getAchievement(ID id) {
    initAchievements();
    return achievements[(int)id];
}

namespace {
struct GermanText { const char* name; const char* description; };
GermanText germanText(AchievementSystem::ID id) {
    using ID = AchievementSystem::ID;
    switch (id) {
        case ID::FIRST_BLOOD: return {"Erstes Blut", "Erledige deinen ersten Bot"};
        case ID::KILL_100: return {"Bot-Jaeger", "Erledige 100 Bots"};
        case ID::KILL_1000: return {"Bot-Vernichter", "Erledige 1000 Bots"};
        case ID::RAILGUN_MASTER: return {"Railgun-Meister", "Schaffe 100 Railgun-Kills"};
        case ID::LIGHTNING_MASTER: return {"Sturmbringer", "Schaffe 100 Blitz-Kills"};
        case ID::PLASMA_MASTER: return {"Plasma-Spezialist", "Schaffe 100 Plasma-Kills"};
        case ID::MULTIKILL_3: return {"Dreifach-Kill", "Erledige 3 Bots in 1 Sekunde"};
        case ID::MULTIKILL_5: return {"Pentakill", "Erledige 5 Bots in 1 Sekunde"};
        case ID::WAVE_5: return {"Aller Anfang", "Erreiche Welle 5"};
        case ID::WAVE_10: return {"Veteran", "Erreiche Welle 10"};
        case ID::WAVE_20: return {"Ueberlebender", "Erreiche Welle 20"};
        case ID::WAVE_30: return {"Ausdauer", "Erreiche Welle 30"};
        case ID::WAVE_50: return {"Marathon", "Erreiche Welle 50"};
        case ID::PERFECT_WAVE: return {"Unantastbar", "Schaffe eine Welle ohne Schaden"};
        case ID::ALL_UPGRADES_LV5: return {"Voll ausgebaut", "Alle Upgrades auf Maximum"};
        case ID::ALL_WEAPONS: return {"Waffenkammer", "Kills mit Railgun, Blitz und Plasma in einem Run"};
        case ID::POINTS_100K: return {"Punktejaeger", "100.000 Punkte in einem Run"};
        case ID::NO_DAMAGE_W10: return {"Makellos", "Erreiche Welle 10 ohne Schaden"};
        case ID::SPEEDRUN_5_MIN: return {"Speedrunner", "Erreiche Welle 20 in unter 5 Minuten"};
        case ID::BOSS_RUSH: return {"Boss-Rausch", "Erledige 5 Bosse in einem Run"};
        case ID::COMBO_50: return {"Combo-Koenig", "Erreiche eine 50er-Combo"};
        case ID::HEADSHOT_100: return {"Scharfschuetze", "Schaffe 100 Ghost-Kills aus dem Hinterhalt"};
        case ID::ECHO_CHAMPIOON: return {"Echo-Meister", "Beruehre dein Echo 10-mal in einem Run"};
        case ID::OVERCLOCKED: return {"Uebertaktet", "Nutze 10 Overclocks in einem Run"};
        case ID::FUSION_DISCOVERER: return {"Fusionsforscher", "Schaffe eine Welle mit jeder Fusion"};
        default: return {nullptr, nullptr};
    }
}
}  // namespace

const char* AchievementSystem::nameOf(ID id, bool german) {
    const GermanText t = germanText(id);
    return german && t.name ? t.name : getAchievement(id).name;
}
const char* AchievementSystem::descriptionOf(ID id, bool german) {
    const GermanText t = germanText(id);
    return german && t.description ? t.description : getAchievement(id).description;
}

void AchievementSystem::unlock(AchievementProgress& p, ID id) {
    initAchievements();
    if (!p.isUnlocked(id)) {
        newlyUnlocked_.push_back(id);
    }
    p.unlock(id);
}

void AchievementSystem::recordKill(AchievementProgress& p, const KillEvent& e) {
    initAchievements();
    p.kills++;
    unlock(p, ID::FIRST_BLOOD);
    if (p.kills >= 100) unlock(p, ID::KILL_100);
    if (p.kills >= 1000) unlock(p, ID::KILL_1000);
    switch (e.weapon) {
        case Weapon::RAIL:
            if (++p.railKills >= 100) unlock(p, ID::RAILGUN_MASTER);
            break;
        case Weapon::LIGHTNING:
            if (++p.lightningKills >= 100) unlock(p, ID::LIGHTNING_MASTER);
            break;
        case Weapon::PLASMA:
            if (++p.plasmaKills >= 100) unlock(p, ID::PLASMA_MASTER);
            break;
        default: break;
    }
    if (e.precision && ++p.precisionKills >= 100) unlock(p, ID::HEADSHOT_100);
    if (e.killsInLastSecond >= 3) unlock(p, ID::MULTIKILL_3);
    if (e.killsInLastSecond >= 5) unlock(p, ID::MULTIKILL_5);
    if (e.comboCount >= 50) unlock(p, ID::COMBO_50);
}

void AchievementSystem::recordWaveClear(AchievementProgress& p, const WaveEvent& e) {
    initAchievements();
    if (e.wave >= 5) unlock(p, ID::WAVE_5);
    if (e.wave >= 10) unlock(p, ID::WAVE_10);
    if (e.wave >= 20) unlock(p, ID::WAVE_20);
    if (e.wave >= 30) unlock(p, ID::WAVE_30);
    if (e.wave >= 50) unlock(p, ID::WAVE_50);
    if (!e.tookDamageThisWave && e.wave > 1) unlock(p, ID::PERFECT_WAVE);
    if (e.wave >= 20 && e.runTimeSec < 300.0f) unlock(p, ID::SPEEDRUN_5_MIN);
    if (e.wave >= 10 && !e.tookDamageThisRun) unlock(p, ID::NO_DAMAGE_W10);
    if (e.runBossKills >= 5) unlock(p, ID::BOSS_RUSH);
    if (e.score >= 100000) unlock(p, ID::POINTS_100K);
    if (e.allUpgradesMaxed) unlock(p, ID::ALL_UPGRADES_LV5);
    if ((e.runWeaponMask & 7) == 7) unlock(p, ID::ALL_WEAPONS);
    if (e.fusion >= 1 && e.fusion <= FUSION_TYPES) p.fusionsSeen |= 1u << e.fusion;
    int seen = 0;
    for (int f = 1; f <= FUSION_TYPES; f++) seen += (p.fusionsSeen >> f) & 1u;
    if (seen >= FUSION_TYPES) unlock(p, ID::FUSION_DISCOVERER);
}

bool AchievementSystem::progressOf(const AchievementProgress& p, ID id, int& current, int& goal) {
    switch (id) {
        case ID::KILL_100:         current = p.kills; goal = 100; break;
        case ID::KILL_1000:        current = p.kills; goal = 1000; break;
        case ID::RAILGUN_MASTER:   current = p.railKills; goal = 100; break;
        case ID::LIGHTNING_MASTER: current = p.lightningKills; goal = 100; break;
        case ID::PLASMA_MASTER:    current = p.plasmaKills; goal = 100; break;
        case ID::HEADSHOT_100:     current = p.precisionKills; goal = 100; break;
        case ID::FUSION_DISCOVERER: {
            current = 0;
            for (int f = 1; f <= FUSION_TYPES; f++) current += (p.fusionsSeen >> f) & 1u;
            goal = FUSION_TYPES;
            break;
        }
        default: return false;
    }
    if (current > goal) current = goal;
    return true;
}

void AchievementSystem::checkSkillAchievements(AchievementProgress& p, int echoCount, int overclockCount) {
    initAchievements();
    if (echoCount >= 10) unlock(p, ID::ECHO_CHAMPIOON);
    if (overclockCount >= 10) unlock(p, ID::OVERCLOCKED);
}

static const char ACH_MAGIC[8] = {'N', 'A', 'A', 'C', 'H', 'V', '0', '1'};

bool AchievementSystem::saveFile(const AchievementProgress& p, const char* path) {
    std::string tmp = std::string(path) + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    const uint32_t count = (uint32_t)ID::COUNT;
    bool ok = fwrite(ACH_MAGIC, sizeof(ACH_MAGIC), 1, f) == 1 &&
              fwrite(&count, sizeof(count), 1, f) == 1 &&
              fwrite(p.unlocked, sizeof(p.unlocked), 1, f) == 1;
    const int32_t counters[5] = {p.kills, p.railKills, p.lightningKills, p.plasmaKills, p.precisionKills};
    ok = ok && fwrite(counters, sizeof(counters), 1, f) == 1 &&
         fwrite(&p.fusionsSeen, sizeof(p.fusionsSeen), 1, f) == 1;
    ok = (fclose(f) == 0) && ok;
    if (!ok) { ::remove(tmp.c_str()); return false; }
    return ::rename(tmp.c_str(), path) == 0;  // a crash mid-write keeps the old file
}

bool AchievementSystem::loadFile(AchievementProgress& p, const char* path) {
    initAchievements();
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    char magic[sizeof(ACH_MAGIC)];
    uint32_t count = 0;
    uint32_t bits[sizeof(p.unlocked) / sizeof(uint32_t)];
    int32_t counters[5];
    uint32_t fusions = 0;
    bool ok = fread(magic, sizeof(magic), 1, f) == 1 && memcmp(magic, ACH_MAGIC, sizeof(magic)) == 0 &&
              fread(&count, sizeof(count), 1, f) == 1 && count == (uint32_t)ID::COUNT &&
              fread(bits, sizeof(bits), 1, f) == 1 && fread(counters, sizeof(counters), 1, f) == 1 &&
              fread(&fusions, sizeof(fusions), 1, f) == 1;
    fclose(f);
    if (!ok) return false;
    AchievementProgress r;
    for (int i = 0; i < (int)ID::COUNT; i++)
        if (bits[i / 32] & (1u << (i % 32))) r.unlock((ID)i);  // recomputes the totals
    r.kills = counters[0]; r.railKills = counters[1]; r.lightningKills = counters[2];
    r.plasmaKills = counters[3]; r.precisionKills = counters[4];
    r.fusionsSeen = fusions;
    p = r;
    return true;
}

void AchievementSystem::saveProgress(const AchievementProgress& p, FILE* f) {
    if (!f) return;
    fwrite(p.unlocked, sizeof(uint32_t), (uint32_t(ID::COUNT) + 31) / 32, f);
    fwrite(&p.totalPoints, sizeof(int), 1, f);
    fwrite(&p.totalAchievements, sizeof(int), 1, f);
}

bool AchievementSystem::loadProgress(AchievementProgress& p, FILE* f) {
    if (!f) return false;
    
    size_t n1 = fread(p.unlocked, sizeof(uint32_t), (uint32_t(ID::COUNT) + 31) / 32, f);
    size_t n2 = fread(&p.totalPoints, sizeof(int), 1, f);
    size_t n3 = fread(&p.totalAchievements, sizeof(int), 1, f);
    
    return n1 == (uint32_t(ID::COUNT) + 31) / 32 && n2 == 1 && n3 == 1;
}

void AchievementSystem::printAchievements() {
    initAchievements();
    printf("\n=== Achievements (%d total) ===\n", (int)ID::COUNT);
    for (int i = 0; i < (int)ID::COUNT; i++) {
        auto& a = achievements[i];
        printf("  [%c] %s: %s (%d pts)%s\n", 
               a.secret ? '?' : ' ', a.name, a.description, a.points,
               a.secret ? " [SECRET]" : "");
    }
    printf("===============================\n");
}

void AchievementSystem::printProgress(const AchievementProgress& p) {
    initAchievements();
    printf("\n=== Achievement Progress ===\n");
    printf("  Unlocked: %d / %d\n", p.totalAchievements, (int)ID::COUNT);
    printf("  Points: %d\n", p.totalPoints);
    printf("  Unlocked: ");
    for (int i = 0; i < (int)ID::COUNT; i++) {
        if (p.isUnlocked((ID)i)) {
            printf("%s ", achievements[i].name);
        }
    }
    printf("\n============================\n");
}

int AchievementSystem::consumeNewlyUnlocked(ID* outArray, int maxCount) {
    initAchievements();
    int count = 0;
    for (auto id : newlyUnlocked_) {
        if (count >= maxCount) break;
        outArray[count++] = id;
    }
    newlyUnlocked_.clear();
    return count;
}

void AchievementSystem::clearNewlyUnlocked() {
    newlyUnlocked_.clear();
}
