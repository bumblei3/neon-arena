#pragma once
// What the game over page tells about a run, and the runs before it.
// Pure rules and text files (tests/test_run_results.cpp).
//
// A run counts once, when it is really over: the player died, or left it
// for a new one. One that can still be continued (savegame) does not; its
// numbers travel at the end of the savegame (core/savegame.cpp).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "gameplay/death_cause.h"
#include "gameplay/rival.h"

namespace RunResults {

constexpr int WEAPONS = 4;   // order of WaveStats::Weapon
constexpr int CAUSES = 15;   // order of DeathCause::HitCause

struct Run {
    int loadout = 0, onMap = 0, difficulty = 0;
    int waves = 0;  // cleared
    int score = 0, kills = 0;
    float time = 0.0f;  // in waves, without the shop
    int shots[WEAPONS] = {}, hits[WEAPONS] = {};
    float damage[CAUSES] = {};
    int skip = 0;   // not for the list: tutorial, daily, --start-wave
    int over = 0;   // already in the list
    Rival::Pace pace;  // time and score at each wave clear (rival.h)

    void shot(int w) { if (w >= 0 && w < WEAPONS) shots[w]++; }
    void hit(int w) { if (w >= 0 && w < WEAPONS) hits[w]++; }
    void hurt(int cause, float d) { if (cause >= 0 && cause < CAUSES && d > 0.0f) damage[cause] += d; }
};

// Percent of shots that hit, -1 for a weapon never fired.
inline int accuracy(const Run& r, int w) {
    if (w < 0 || w >= WEAPONS || r.shots[w] <= 0) return -1;
    return (int)std::lround(100.0 * std::min(r.hits[w], r.shots[w]) / r.shots[w]);
}

// Shots and hits without the lightning gun (weapon 1), which aims by itself.
inline void aimed(const Run& r, int& shots, int& hits) {
    shots = hits = 0;
    for (int w = 0; w < WEAPONS; w++) {
        if (w == 1) continue;
        shots += r.shots[w];
        hits += r.hits[w];
    }
}

// The cause that took the most health, its share in percent; -1 if unhurt.
inline int worstCause(const Run& r, int* percent) {
    int best = -1;
    float all = 0.0f;
    for (int c = 0; c < CAUSES; c++) {
        all += r.damage[c];
        if (r.damage[c] > 0.0f && (best < 0 || r.damage[c] > r.damage[best])) best = c;
    }
    if (percent) *percent = best < 0 ? 0 : (int)std::lround(100.0f * r.damage[best] / all);
    return best;
}

// Where the lost health went, in percent (adding up to 100; all 0 if unhurt).
enum Source { BOTS, FALLS, OVERCLOCKS, REST, SOURCES };  // REST: lava, traps, the own nuke ...
inline Source sourceOf(int cause) {
    using HC = DeathCause::HitCause;
    if (cause >= (int)HC::Melee && cause <= (int)HC::Detector) return BOTS;
    if (cause == (int)HC::Fall) return FALLS;
    return cause == (int)HC::Overclock ? OVERCLOCKS : REST;
}
struct Split { int percent[SOURCES] = {}; };
inline Split damageSplit(const Run& r) {
    Split s;
    float sum[SOURCES] = {}, all = 0.0f;
    for (int c = 0; c < CAUSES; c++) {
        sum[sourceOf(c)] += r.damage[c];
        all += r.damage[c];
    }
    if (all <= 0.0f) return s;
    int left = 100, most = 0;
    for (int k = 0; k < SOURCES; k++) {
        s.percent[k] = (int)std::lround(100.0f * sum[k] / all);
        left -= s.percent[k];
        if (sum[k] > sum[most]) most = k;
    }
    s.percent[most] += left;  // rounding
    return s;
}
inline std::string splitText(const Split& s, bool german) {
    static const char* const en[SOURCES] = {"BOTS", "FALLS", "OVERCLOCKS", "OTHER"};
    static const char* const de[SOURCES] = {"BOTS", "STÜRZE", "OVERCLOCKS", "SONSTIGES"};
    std::string out;
    for (int k = 0; k < SOURCES; k++)
        if (s.percent[k] > 0) out += (out.empty() ? "" : "   ") + std::string((german ? de : en)[k]) + " " + std::to_string(s.percent[k]) + "%";
    return out;
}

inline std::string timeText(float seconds) {
    const int s = (int)std::fmax(0.0f, seconds);
    char b[24];
    if (s >= 3600) std::snprintf(b, sizeof b, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else std::snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
    return b;
}

// --- The list: oldest first.
struct Past { int loadout = 0, onMap = 0, difficulty = 0, waves = 0, score = 0, kills = 0, seconds = 0; };
constexpr size_t KEEP = 200;

inline bool sameKind(const Past& p, const Run& r) {
    return p.loadout == r.loadout && p.onMap == r.onMap && p.difficulty == r.difficulty;
}
// The waves of earlier runs of the same kind, oldest first.
inline std::vector<int> wavesBefore(const std::vector<Past>& all, const Run& r) {
    std::vector<int> out;
    for (const auto& p : all) if (sameKind(p, r)) out.push_back(p.waves);
    return out;
}

// Puts an ended run into the list. Left before clearing a wave: a false
// start, not a run.
inline bool record(std::vector<Past>& all, Run& r, bool died) {
    if (r.over || r.skip || (!died && r.waves <= 0)) return false;
    r.over = 1;
    all.push_back({r.loadout, r.onMap, r.difficulty, r.waves, r.score, r.kills, (int)r.time});
    if (all.size() > KEEP) all.erase(all.begin(), all.end() - KEEP);
    return true;
}

struct Compare { bool first = true, best = false; int bestBefore = 0; float average = 0.0f; };
inline Compare compare(const std::vector<int>& before, int waves) {
    Compare c;
    if (before.empty()) return c;
    c.first = false;
    c.bestBefore = *std::max_element(before.begin(), before.end());
    c.best = waves > c.bestBefore;
    const size_t n = std::min<size_t>(before.size(), 10);  // how you play lately
    for (size_t i = before.size() - n; i < before.size(); i++) c.average += before[i];
    c.average /= (float)n;
    return c;
}

inline bool save(const std::vector<Past>& all, const std::string& path) {
    const std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "w");
    if (!f) return false;
    bool ok = true;
    for (const auto& p : all)
        ok = std::fprintf(f, "%d %d %d %d %d %d %d\n", p.loadout, p.onMap, p.difficulty, p.waves, p.score, p.kills, p.seconds) > 0 && ok;
    ok = std::fclose(f) == 0 && ok;
    if (!ok) { std::remove(tmp.c_str()); return false; }
#ifdef _WIN32
    std::remove(path.c_str());  // rename does not replace there
#endif
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}
inline std::vector<Past> load(const std::string& path) {
    std::vector<Past> all;
    FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return all;
    char line[160];
    while (std::fgets(line, sizeof line, f)) {  // a broken line costs itself only
        Past p;
        if (std::sscanf(line, "%d %d %d %d %d %d %d", &p.loadout, &p.onMap, &p.difficulty, &p.waves, &p.score, &p.kills, &p.seconds) == 7 &&
            p.waves >= 0 && p.seconds >= 0) all.push_back(p);
    }
    std::fclose(f);
    if (all.size() > KEEP) all.erase(all.begin(), all.end() - KEEP);
    return all;
}

}  // namespace RunResults
