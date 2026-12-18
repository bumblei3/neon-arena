// map_picks.h - the OpenArena maps worth starting with (pure)
//
// Ten of the 85, shown on top of the MAP page with a level, and the maps
// the daily challenge draws from. Picked from sim runs (2026-12-16,
// --realistic, 15 waves, Arena and Ghost, 15 seeds each): no wave that ran
// into the time limit, few long searches for the last bot, and looks that
// differ. The level is how far the sim gets there, Arena and Ghost waves
// added (each capped at 15). Re-measured 2026-12-18 after the refit
// --realistic (a stronger player: every map moved up) and the map spawn
// fix: 27 and more easy, under 25 hard. Easiest first.
#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace MapPicks {

enum class Level { EASY, MEDIUM, HARD };
struct Pick { const char* name; Level level; };

constexpr Pick PICKS[] = {
    {"ps37ctf", Level::EASY},       // 15.0 + 13.7
    {"am_thornish", Level::EASY},   // 14.7 + 13.2
    {"hydronex", Level::EASY},      // 15.0 + 12.6, wide halls
    {"wrackdm17", Level::EASY},     // 14.9 + 12.1, floating platforms
    {"oa_reptctf11", Level::MEDIUM},// 14.7 + 11.7
    {"oacmpdm2", Level::MEDIUM},    // 14.5 + 11.8, open sky
    {"oa_dm1", Level::HARD},        // 14.6 + 9.5
    {"oa_dm5", Level::HARD},        // 14.6 + 9.0, tight
    {"oa_dm7", Level::HARD},        // 14.3 + 9.1
    {"am_lavactf", Level::HARD},    // 13.7 + 7.9
};
constexpr int COUNT = (int)(sizeof(PICKS) / sizeof(PICKS[0]));

inline const Pick* find(const std::string& name) {
    for (const Pick& p : PICKS) if (name == p.name) return &p;
    return nullptr;
}

// The picks that are installed first, in their order, then the others as
// they came.
inline std::vector<std::string> sorted(const std::vector<std::string>& maps) {
    std::vector<std::string> out;
    for (const Pick& p : PICKS)
        if (std::find(maps.begin(), maps.end(), p.name) != maps.end()) out.push_back(p.name);
    for (const auto& m : maps) if (!find(m)) out.push_back(m);
    return out;
}
inline int installed(const std::vector<std::string>& maps) {
    return (int)std::count_if(maps.begin(), maps.end(), [](const std::string& m) { return find(m) != nullptr; });
}

// Pick number n in turn, or the next one installed; "" when none is.
inline std::string turn(int n, const std::vector<std::string>& maps) {
    for (int k = 0; k < COUNT; k++) {
        const char* m = PICKS[(((n + k) % COUNT) + COUNT) % COUNT].name;
        if (std::find(maps.begin(), maps.end(), m) != maps.end()) return m;
    }
    return "";
}

}  // namespace MapPicks
