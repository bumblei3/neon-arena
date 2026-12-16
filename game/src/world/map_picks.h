// map_picks.h - the OpenArena maps worth starting with (pure)
//
// Ten of the 85, shown on top of the MAP page with a level, and the maps
// the daily challenge draws from. Picked from sim runs (2026-12-16,
// --realistic, 15 waves, Arena and Ghost, 15 seeds each): no wave that ran
// into the time limit, few long searches for the last bot, and looks that
// differ. The level is how far the sim gets there, Arena and Ghost waves
// added: 23 and more easy, under 19 hard. Easiest first.
#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace MapPicks {

enum class Level { EASY, MEDIUM, HARD };
struct Pick { const char* name; Level level; };

constexpr Pick PICKS[] = {
    {"ps37ctf", Level::EASY},       // 14.7 + 10.6
    {"wrackdm17", Level::EASY},     // 14.6 + 9.2, floating platforms
    {"am_thornish", Level::EASY},   // 14.0 + 9.3
    {"hydronex", Level::EASY},      // 13.7 + 9.5, wide halls
    {"oa_reptctf11", Level::MEDIUM},// 13.1 + 9.3
    {"oa_dm7", Level::MEDIUM},      // 12.5 + 8.2
    {"oacmpdm2", Level::MEDIUM},    // 12.7 + 7.8, open sky
    {"am_lavactf", Level::HARD},    // 10.8 + 7.3, short waves
    {"oa_dm1", Level::HARD},        // 10.7 + 5.4
    {"oa_dm5", Level::HARD},        // 9.2 + 4.4, tight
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
