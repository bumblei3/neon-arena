#include "sim/wave_stats.h"
#include "sim/playtest.h"
#include <cstdio>

int WaveStats::distBin(float dist) {
    if (dist < 0.0f) return FAR;
    if (dist <= PlaytestSimulator::kAimFalloffStart) return NEAR;
    if (dist <= PlaytestSimulator::kAimFalloffEnd) return MID;
    return FAR;
}

void WaveStats::begin(int wave, const std::string& loadout, const std::string& map, bool resumed) {
    *this = WaveStats();
    active_ = true;
    resumed_ = resumed;
    wave_ = wave;
    loadout_ = loadout;
    map_ = map.empty() ? "flat" : map;
}

void WaveStats::shot(Weapon w, int bin) {
    if (!active_ || w < 0 || w >= NUM_WEAPONS || bin < 0 || bin >= NUM_BINS) return;
    shots_[w][bin]++;
}

void WaveStats::hit(Weapon w, int bin) {
    if (!active_ || w < 0 || w >= NUM_WEAPONS || bin < 0 || bin >= NUM_BINS) return;
    hits_[w][bin]++;
}

std::string WaveStats::end(const char* result) {
    if (!active_) return "";
    static const char* names[NUM_WEAPONS] = {"rail", "lg", "plasma", "sniper"};
    char buf[512];
    snprintf(buf, sizeof(buf), "WaveStats: wave=%d result=%s loadout=%s map=%s time=%.1f kills=%d downs=%d dmg_taken=%.0f",
             wave_, result, loadout_.c_str(), map_.c_str(), time_, kills_, downs_, damage_);
    std::string line = buf;
    if (resumed_) line += " resumed=1";
    if (difficulty_ != "easy") line += " difficulty=" + difficulty_;
    if (!daily_.empty()) line += " daily=" + daily_;
    if (stakes_ > 0) line += " stakes=" + std::to_string(stakes_);
    if (startHp_ >= 0.0f) {
        snprintf(buf, sizeof(buf), " hp_start=%.0f hp_max=%.0f", startHp_, startMaxHp_);
        line += buf;
    }
    if (noShotKills_ > 0) line += " kills_noshot=" + std::to_string(noShotKills_);
    static const char* specialNames[NUM_SPECIALS] = {"nuke", "timeslow", "shield", "scanner", "emp", "tacnuke", "cloak"};
    std::string sp;
    for (int s = 0; s < NUM_SPECIALS; s++) {
        if (!specials_[s]) continue;
        sp += (sp.empty() ? " specials=" : ",") + std::string(specialNames[s]) + ":" + std::to_string(specials_[s]);
    }
    line += sp;
    if (damage_ > 0.0f) {
        snprintf(buf, sizeof(buf), " dmg_melee=%.0f dmg_shot=%.0f dmg_other=%.0f", byKind_[MELEE], byKind_[SHOT],
                 byKind_[OTHER] + byKind_[FALL] + byKind_[OVERCLOCK]);
        line += buf;
        if (byKind_[FALL] > 0.0f) {
            snprintf(buf, sizeof(buf), " dmg_fall=%.0f", byKind_[FALL]);
            line += buf;
        }
        if (byKind_[OVERCLOCK] > 0.0f) {
            snprintf(buf, sizeof(buf), " dmg_oc=%.0f", byKind_[OVERCLOCK]);
            line += buf;
        }
    }
    // Per weapon: shots and hits per band near,mid,far; weapons never
    // fired this wave are left out.
    for (int w = 0; w < NUM_WEAPONS; w++) {
        if (shots_[w][NEAR] + shots_[w][MID] + shots_[w][FAR] == 0) continue;
        snprintf(buf, sizeof(buf), " %s_shots=%d,%d,%d %s_hits=%d,%d,%d", names[w],
                 shots_[w][NEAR], shots_[w][MID], shots_[w][FAR], names[w],
                 hits_[w][NEAR], hits_[w][MID], hits_[w][FAR]);
        line += buf;
    }
    active_ = false;
    return line;
}

bool WaveStats::appendLine(const std::string& path, const std::string& line) {
    FILE* f = fopen(path.c_str(), "a");
    if (!f) return false;
    fprintf(f, "%s\n", line.c_str());
    fclose(f);
    return true;
}
