// daily.h - the daily challenge: one run setup per calendar day (pure)
//
// A day is a key, YYYYMMDD in local time. It fixes the rule of the day,
// the rotation of the wave modifiers, the cover layout, Chaos' and Mimic's
// draws and the overclock offers of every shop. Not fixed: aim wander of
// the bots, drops and their first shots. Results are kept in daily.dat;
// a daily run touches neither the savegame nor the high score, and its
// difficulty is the rule's, not the option's, so results compare.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>
#include "gameplay/difficulty.h"

namespace Daily {

struct Rule {
    const char* key;   // for the logs, no spaces
    const char* name;
    const char* nameDe;
    const char* text;
    const char* textDe;
    bool ghost = false;
    float health = 1.0f;       // starting max health factor
    float score = 1.0f;
    int startPoints = 0;       // upgrade points, spent in the first shop
    bool railOnly = false;
    bool onMap = false;        // on one of the recommended maps (map_picks.h)
    bool lowGravity = false;   // in every wave, next to the rotation's modifier
    int modsFrom = 5;          // first wave with a modifier, and with two
    int twoModsFrom = 8;
    Difficulty difficulty = Difficulty::EASY;
};

constexpr int RULES = 8;
inline const Rule& rule(int i) {
    static const std::vector<Rule> r = [] {
        std::vector<Rule> v(RULES);
        auto set = [&](int n, const char* key, const char* en, const char* de, const char* t, const char* td) -> Rule& {
            v[n].key = key; v[n].name = en; v[n].nameDe = de; v[n].text = t; v[n].textDe = td;
            return v[n];
        };
        { Rule& x = set(0, "sharpshooter", "SHARPSHOOTER", "SCHARFSCHÜTZE", "GHOST KIT, 3 EXTRA POINTS", "GHOST-AUSRÜSTUNG, 3 EXTRA-PUNKTE");
          x.ghost = true; x.startPoints = 3; }
        { Rule& x = set(1, "glass", "MADE OF GLASS", "AUS GLAS", "HALF HEALTH, DOUBLE SCORE", "HALBES LEBEN, DOPPELTE PUNKTE");
          x.health = 0.5f; x.score = 2.0f; }
        { Rule& x = set(2, "double", "DOUBLE TROUBLE", "DOPPELTER ÄRGER", "TWO MODIFIERS FROM WAVE 3", "ZWEI MODIFIER AB WELLE 3");
          x.modsFrom = 3; x.twoModsFrom = 3; }
        { Rule& x = set(3, "map", "MAP OF THE DAY", "KARTE DES TAGES", "ON AN OPENARENA MAP", "AUF EINER OPENARENA-KARTE");
          x.onMap = true; }
        { Rule& x = set(4, "rail", "RAIL ONLY", "NUR RAILGUN", "NO LIGHTNING, NO PLASMA", "KEIN LIGHTNING, KEIN PLASMA");
          x.railOnly = true; }
        { Rule& x = set(5, "moon", "MOON WALK", "MONDSPAZIERGANG", "GHOST KIT, LOW GRAVITY ALWAYS", "GHOST-AUSRÜSTUNG, IMMER LOW GRAVITY");
          x.ghost = true; x.lowGravity = true; }
        { Rule& x = set(6, "hard", "HARD DAY", "HARTER TAG", "HARD DIFFICULTY, SCORE X1.5", "SCHWIERIGKEIT SCHWER, PUNKTE X1.5");
          x.difficulty = Difficulty::HARD; x.score = 1.5f; }
        { Rule& x = set(7, "rich", "RICH START", "REICHER START", "8 EXTRA POINTS FOR THE FIRST UPGRADES", "8 EXTRA-PUNKTE FÜR DIE ERSTEN UPGRADES");
          x.startPoints = 8; }
        return v;
    }();
    return r[(size_t)(((i % RULES) + RULES) % RULES)];
}

// Days since 1970-01-01 (proleptic Gregorian), and back.
inline int dayNumber(int key) {
    int y = key / 10000;
    const int m = key / 100 % 100, d = key % 100;
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const int yoe = y - era * 400;
    const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
inline int keyOfDay(int days) {
    const int z = days + 719468;
    const int era = (z >= 0 ? z : z - 146096) / 146097;
    const int doe = z - era * 146097;
    const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int mp = (5 * doy + 2) / 153;
    const int d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
    return (yoe + era * 400 + (m <= 2)) * 10000 + m * 100 + d;
}
inline bool validKey(int key) { return key >= 20200101 && key <= 99991231 && keyOfDay(dayNumber(key)) == key; }

inline int today() {
    const std::time_t t = std::time(nullptr);
    const std::tm* l = std::localtime(&t);
    return l ? (l->tm_year + 1900) * 10000 + (l->tm_mon + 1) * 100 + l->tm_mday : 20200101;
}

// In turn. Eight rules against seven weekdays: each comes back after eight
// days, on the next weekday.
constexpr int SHIFT = 7;
inline int ruleIndex(int key) { return (dayNumber(key) + SHIFT) % RULES; }
// How often the rotation has come round: the map of the day moves on by one.
inline int ruleRound(int key) { return (dayNumber(key) + SHIFT) / RULES; }
inline const Rule& ruleOf(int key) { return rule(ruleIndex(key)); }

// Small generator for the day's fixed draws. Seeded per wave and purpose,
// so what the player does in between does not shift the next draw.
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 1u) {}
    int operator()() {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (int)(s >> 1);
    }
};
inline uint32_t mix(int key, int wave, int salt) {
    uint32_t h = (uint32_t)key * 2654435761u;
    h ^= (uint32_t)wave * 2246822519u + (h << 6) + (h >> 2);
    h ^= (uint32_t)salt * 3266489917u + (h << 6) + (h >> 2);
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    return h;
}

inline std::string dateText(int key, bool german) {
    char b[24];
    if (german) snprintf(b, sizeof b, "%02d.%02d.%04d", key % 100, key / 100 % 100, key / 10000);
    else snprintf(b, sizeof b, "%04d-%02d-%02d", key / 10000, key / 100 % 100, key % 100);
    return b;
}

// --- Results: one per day, the best score with its waves, and the tries.
struct Result { int key = 0, score = 0, waves = 0, tries = 0; };
constexpr size_t KEEP = 60;

inline const Result* find(const std::vector<Result>& all, int key) {
    for (const auto& r : all) if (r.key == key) return &r;
    return nullptr;
}
// Returns true for a new best of that day. Newest day first.
inline bool record(std::vector<Result>& all, int key, int score, int waves) {
    auto it = std::find_if(all.begin(), all.end(), [&](const Result& r) { return r.key == key; });
    if (it == all.end()) {
        all.push_back({key, score, waves, 1});
        std::sort(all.begin(), all.end(), [](const Result& a, const Result& b) { return a.key > b.key; });
        if (all.size() > KEEP) all.resize(KEEP);
        return true;
    }
    it->tries++;
    if (score <= it->score) return false;
    it->score = score;
    it->waves = waves;
    return true;
}
inline bool save(const std::vector<Result>& all, const std::string& path) {
    const std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "w");
    if (!f) return false;
    bool ok = true;
    for (const auto& r : all) ok = std::fprintf(f, "%d %d %d %d\n", r.key, r.score, r.waves, r.tries) > 0 && ok;
    ok = std::fclose(f) == 0 && ok;
    if (!ok) { std::remove(tmp.c_str()); return false; }
#ifdef _WIN32
    std::remove(path.c_str());  // rename does not replace there
#endif
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}
inline std::vector<Result> load(const std::string& path) {
    std::vector<Result> all;
    FILE* f = std::fopen(path.c_str(), "r");
    if (!f) return all;
    Result r;
    while (all.size() < KEEP && std::fscanf(f, "%d %d %d %d", &r.key, &r.score, &r.waves, &r.tries) == 4)
        if (validKey(r.key) && r.score >= 0 && r.waves >= 0 && r.tries > 0 && !find(all, r.key)) all.push_back(r);
    std::fclose(f);
    std::sort(all.begin(), all.end(), [](const Result& a, const Result& b) { return a.key > b.key; });
    return all;
}

}  // namespace Daily
