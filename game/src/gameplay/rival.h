#pragma once
// rival.h - the pace rival: your best run of the same kind as a yardstick.
// Pure rules and a text file (tests/test_rival.cpp).
//
// A kind is loadout, difficulty and map ("flat" for the flat arena). Its
// best run (most waves, then the higher score) keeps the run time and
// score at each wave it cleared. A later run of that kind is held against
// it wave by wave: the HUD shows how far ahead or behind it is, and when
// it clears more waves than the rival did, the rival is beaten and the
// run becomes the new one when it ends. No figure in the arena: the waves
// differ from run to run, so a replay of the old movement would not fit
// (Milestone 5, "Rival ghost"; the player chose this over a visible ghost
// on 2026-12-18).
//
// Runs that skip waves or play other rules (tutorial, daily, --start-wave)
// never count, as for the run list (run_results.h). A run continued from
// a savegame keeps its pace in the savegame's run numbers.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace Rival {

constexpr int MAX_WAVES = 100;  // waves kept per run; later ones are not compared

// The current run's pace: run time (fighting, without the shop) and score
// right after each wave clear. `waves` counts the ones kept from wave 1 on.
struct Pace {
    int waves = 0;
    float time[MAX_WAVES] = {};
    int score[MAX_WAVES] = {};

    // Wave `wave` was cleared. Only the next one in order is kept, so a
    // run that jumped waves has a gap and is never a rival.
    void clear(int wave, float t, int s) {
        if (wave != waves + 1 || wave > MAX_WAVES) return;
        time[wave - 1] = t;
        score[wave - 1] = s;
        waves = wave;
    }
};

struct Entry {
    int loadout = 0, difficulty = 0;
    std::string map;  // "flat" or the OA map's name
    std::vector<float> time;
    std::vector<int> score;
    int waves() const { return (int)time.size(); }
    int finalScore() const { return score.empty() ? 0 : score.back(); }
};

inline std::string mapKey(const std::string& map) { return map.empty() ? "flat" : map; }

inline const Entry* find(const std::vector<Entry>& all, int loadout, int difficulty, const std::string& map) {
    const std::string key = mapKey(map);
    for (const auto& e : all)
        if (e.loadout == loadout && e.difficulty == difficulty && e.map == key) return &e;
    return nullptr;
}

// Takes an ended run in as its kind's rival if it beat the old one: more
// waves, or as many with a higher score. `cleared` is the waves the run
// cleared; its pace must hold all of them.
inline bool record(std::vector<Entry>& all, int loadout, int difficulty, const std::string& map,
                   const Pace& pace, int cleared) {
    if (cleared <= 0 || (pace.waves < cleared && pace.waves < MAX_WAVES)) return false;
    const int n = cleared < MAX_WAVES ? cleared : MAX_WAVES;
    const int finalScore = pace.score[n - 1];
    Entry* e = nullptr;
    for (auto& x : all)
        if (x.loadout == loadout && x.difficulty == difficulty && x.map == mapKey(map)) e = &x;
    if (e && (n < e->waves() || (n == e->waves() && finalScore <= e->finalScore()))) return false;
    if (!e) {
        all.push_back({});
        e = &all.back();
        e->loadout = loadout;
        e->difficulty = difficulty;
        e->map = mapKey(map);
    }
    e->time.assign(pace.time, pace.time + n);
    e->score.assign(pace.score, pace.score + n);
    return true;
}

// How the run stands against the rival after `cleared` waves.
struct Gap {
    enum Kind { NONE, AHEAD_OF_START, AT_WAVE, BEATEN } kind = NONE;
    int wave = 0;      // AT_WAVE: the wave compared; BEATEN: waves past the rival
    float seconds = 0; // AT_WAVE: run time minus the rival's (less is faster)
    int points = 0;    // AT_WAVE: score minus the rival's
};
inline Gap gap(const Entry* rival, const Pace& pace, int cleared) {
    Gap g;
    if (!rival || rival->waves() == 0) return g;
    if (cleared <= 0) { g.kind = Gap::AHEAD_OF_START; return g; }
    if (cleared > rival->waves()) { g.kind = Gap::BEATEN; g.wave = cleared - rival->waves(); return g; }
    if (cleared > pace.waves) return g;  // resumed without its pace, or past MAX_WAVES
    g.kind = Gap::AT_WAVE;
    g.wave = cleared;
    g.seconds = pace.time[cleared - 1] - rival->time[cleared - 1];
    g.points = pace.score[cleared - 1] - rival->score[cleared - 1];
    return g;
}

// "-0:05" (faster) or "+1:12" (slower).
inline std::string secondsText(float s) {
    const int t = (int)std::lround(std::fabs(s));
    char b[24];
    std::snprintf(b, sizeof b, "%c%d:%02d", s < 0.0f ? '-' : '+', t / 60, t % 60);
    return b;
}
inline std::string pointsText(int p) { return (p < 0 ? "-" : "+") + std::to_string(p < 0 ? -p : p); }

// The HUD line, empty without a rival.
inline std::string line(const Entry* rival, const Gap& g, bool german) {
    switch (g.kind) {
    case Gap::AHEAD_OF_START:
        return std::string(german ? "RIVALE: " : "RIVAL: ") + std::to_string(rival->waves()) +
               (german ? " WELLEN, " : " WAVES, ") + std::to_string(rival->finalScore());
    case Gap::AT_WAVE:
        return std::string(german ? "RIVALE W" : "RIVAL W") + std::to_string(g.wave) + "  " +
               secondsText(g.seconds) + "  " + pointsText(g.points);
    case Gap::BEATEN:
        return std::string(german ? "RIVALE GESCHLAGEN  +" : "RIVAL BEATEN  +") + std::to_string(g.wave) +
               (german ? (g.wave == 1 ? " WELLE" : " WELLEN") : (g.wave == 1 ? " WAVE" : " WAVES"));
    default:
        return "";
    }
}
// Ahead: faster at the same wave (time decides; score shown as well).
inline bool ahead(const Gap& g) { return g.kind == Gap::BEATEN || (g.kind == Gap::AT_WAVE && g.seconds <= 0.0f); }

// The game over page: the run against the rival it had (`before`, null
// if it had none). Empty for a run that does not count.
struct Outcome {
    enum Kind { NONE, FIRST, BEATEN, SHORT } kind = NONE;
    int waves = 0;  // BEATEN: waves past it; SHORT: waves behind it
};
inline Outcome outcome(const Entry* before, int cleared, int score) {
    Outcome o;
    if (cleared <= 0) return o;
    if (!before) { o.kind = Outcome::FIRST; return o; }
    if (cleared > before->waves() || (cleared == before->waves() && score > before->finalScore())) {
        o.kind = Outcome::BEATEN;
        o.waves = cleared - before->waves();
        return o;
    }
    o.kind = Outcome::SHORT;
    o.waves = before->waves() - cleared;
    return o;
}
inline std::string outcomeText(const Outcome& o, bool german) {
    switch (o.kind) {
    case Outcome::FIRST:
        return german ? "DEIN ERSTER RIVALE DIESER ART" : "YOUR FIRST RIVAL OF THIS KIND";
    case Outcome::BEATEN:
        if (o.waves == 0) return german ? "RIVALE GESCHLAGEN: GLEICHE WELLEN, MEHR PUNKTE" : "RIVAL BEATEN: SAME WAVES, MORE POINTS";
        return (german ? "RIVALE GESCHLAGEN: +" : "RIVAL BEATEN: +") + std::to_string(o.waves) +
               (german ? (o.waves == 1 ? " WELLE" : " WELLEN") : (o.waves == 1 ? " WAVE" : " WAVES"));
    case Outcome::SHORT:
        if (o.waves == 0) return german ? "RIVALE: GLEICHE WELLEN, WENIGER PUNKTE" : "RIVAL: SAME WAVES, FEWER POINTS";
        return std::to_string(o.waves) + (german ? (o.waves == 1 ? " WELLE HINTER DEINEM RIVALEN" : " WELLEN HINTER DEINEM RIVALEN")
                                                 : (o.waves == 1 ? " WAVE SHORT OF YOUR RIVAL" : " WAVES SHORT OF YOUR RIVAL"));
    default:
        return "";
    }
}

// --- rival.dat: "loadout difficulty map n t1 s1 t2 s2 ..." per line.
inline bool save(const std::vector<Entry>& all, const std::string& path) {
    const std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "w");
    if (!f) return false;
    bool ok = true;
    for (const auto& e : all) {
        ok = std::fprintf(f, "%d %d %s %d", e.loadout, e.difficulty, e.map.c_str(), e.waves()) > 0 && ok;
        for (int i = 0; i < e.waves(); i++) ok = std::fprintf(f, " %.1f %d", e.time[i], e.score[i]) > 0 && ok;
        ok = std::fprintf(f, "\n") > 0 && ok;
    }
    ok = std::fclose(f) == 0 && ok;
    if (!ok) { std::remove(tmp.c_str()); return false; }
#ifdef _WIN32
    std::remove(path.c_str());  // rename does not replace there
#endif
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}
inline std::vector<Entry> load(const std::string& path) {
    std::vector<Entry> all;
    FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return all;
    int loadout, difficulty, n;
    char map[128];
    // A broken line ends the file there; what came before stays.
    while (std::fscanf(f, "%d %d %127s %d", &loadout, &difficulty, map, &n) == 4) {
        if (n <= 0 || n > MAX_WAVES) break;
        Entry e;
        e.loadout = loadout;
        e.difficulty = difficulty;
        e.map = map;
        bool ok = true;
        for (int i = 0; i < n && ok; i++) {
            float t;
            int s;
            ok = std::fscanf(f, "%f %d", &t, &s) == 2 && t >= 0.0f;
            e.time.push_back(t);
            e.score.push_back(s);
        }
        if (!ok) break;
        if (!find(all, e.loadout, e.difficulty, e.map)) all.push_back(e);
    }
    std::fclose(f);
    return all;
}

}  // namespace Rival
