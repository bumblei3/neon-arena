#pragma once
// overclock_text.h - shop lines of the overclocks, with the numbers the
// player has AT a level (pure; numbers from overclock_rules.h).
//
// The lines used to be fixed: RAILGUN OVERCLOCK said "a miss costs 5 HP"
// when buying level 3, where it costs 15.
#include <cmath>
#include <cstdio>
#include <string>
#include "arena_weapons.h"
#include "overclock_rules.h"

namespace OverclockRules {

// Seconds of steady fire until the plasma rifle overheats at a level.
inline float plasmaOverheatAfter(int lv) {
    const float cooldown = ArenaWeapons::PLASMA_COOLDOWN * powf(PLASMA_COOLDOWN_STEP, (float)lv);
    return PLASMA_HEAT_MAX / (1.0f / cooldown - PLASMA_HEAT_DECAY);
}

// German names by Id; the English ones stay in overclock.cpp.
inline std::string nameText(int id, const std::string& english, bool german) {
    static const char* const de[COUNT] = {"Railgun Overclock", "Plasma-Schnellfeuer", "Blitzkette+", "Adrenalinrausch",
                                          "Schild-Glitch", "Kettenreaktion", "Riskante Punkte", "Phasensprung"};
    return german && id >= 0 && id < COUNT ? de[id] : english;
}
inline std::string bugNameText(int id, const std::string& english, bool german) {
    static const char* const de[COUNT] = {"Rueckkopplung", "Ueberhitzung", "Rueckschlag", "Zerbrechlich",
                                          "Systemabsturz", "Eigenbeschuss", "Punkteleck", "Phasensperre"};
    return german && id >= 0 && id < COUNT ? de[id] : english;
}

// The weapon an overclock makes stronger, as a WaveStats::Weapon index
// (rail 0, lightning 1, plasma 2, sniper 3); -1 when it is not a weapon's.
inline int weaponOf(int id, bool ghost) {
    if (id == RAIL) return ghost ? 3 : 0;
    if (id == PLASMA) return 2;
    if (id == CHAIN) return 1;
    return -1;
}
// A shop line for an offer whose weapon has not fired this run, "" when
// it has (a real run bought Plasma Overdrive three times and fired no
// plasma). shots: the run's shots by weapon index.
inline std::string unusedWeaponText(int id, bool ghost, const int shots[4], bool german) {
    const int w = weaponOf(id, ghost);
    if (w < 0 || shots[w] > 0) return std::string();
    static const char* const en[4] = {"RAILGUN", "LIGHTNING GUN", "PLASMA RIFLE", "SNIPER"};
    static const char* const de[4] = {"DIE RAILGUN", "DEN BLITZ", "DAS PLASMA", "DAS SNIPER"};
    return german ? std::string("NUR FÜR ") + de[w] + ", IN DIESEM RUN NOCH NICHT BENUTZT"
                  : std::string("ONLY FOR THE ") + en[w] + ", NOT FIRED THIS RUN";
}

inline std::string buffText(int id, int lv, bool german = false) {
    auto pct = [](float f) { return (int)lroundf(f * 100.0f); };
    const float n = (float)lv;
    char b[80] = "";
    switch (id) {
        case RAIL:       snprintf(b, sizeof b, german ? "%d%% mehr Rail-/Sniper-Schaden" : "%d%% more rail/sniper damage", pct(powf(RAIL_DAMAGE_STEP, n) - 1.0f)); break;
        case PLASMA:     snprintf(b, sizeof b, german ? "Plasma feuert %d%% schneller" : "plasma fires %d%% faster", pct(1.0f / powf(PLASMA_COOLDOWN_STEP, n) - 1.0f)); break;
        case CHAIN:      snprintf(b, sizeof b, german ? "Blitz springt auf %d Bot%s mehr" : "lightning chains %d more bot%s", lv, lv == 1 ? "" : "s"); break;
        case ADRENALINE: snprintf(b, sizeof b, german ? "%d%% schnellere Bewegung" : "%d%% faster movement", pct(powf(ADRENALINE_SPEED_STEP, n) - 1.0f)); break;
        case SHIELD:     snprintf(b, sizeof b, german ? "Schild %d%% schneller bereit" : "shield cooldown %d%% shorter", pct(1.0f - powf(SHIELD_COOLDOWN_STEP, n))); break;
        case BLAST:      snprintf(b, sizeof b, german ? "Kills reissen Nachbarn mit: %d Schaden" : "kills burst for %d damage nearby", (int)(BLAST_DAMAGE * n)); break;
        case RISKY:      snprintf(b, sizeof b, german ? "%.3gx Punkte" : "%.3gx score", (double)powf(RISKY_SCORE_STEP, n)); break;
        case PHASE:      snprintf(b, sizeof b, german ? "%.1fs unverwundbar nach Kill" : "invulnerable %.1fs after a kill", (double)(PHASE_TIME * n)); break;
        default: break;
    }
    return b;
}

inline std::string bugText(int id, int lv, bool german = false) {
    auto pct = [](float f) { return (int)lroundf(f * 100.0f); };
    const float n = (float)lv;
    char b[80] = "";
    switch (id) {
        case RAIL:       snprintf(b, sizeof b, german ? "daneben -%d HP, nächster Treffer +%d" : "miss -%d HP, next hit +%d", (int)railMissDamageAt(lv), (int)railMissDamageAt(lv)); break;
        case PLASMA:     snprintf(b, sizeof b, german ? "%.0fs Dauerfeuer sperrt es %.0fs" : "%.0fs of fire locks it for %.0fs", (double)plasmaOverheatAfter(lv), (double)(PLASMA_OVERHEAT_LOCK * n)); break;
        case CHAIN:      snprintf(b, sizeof b, german ? "%d HP alle %.2gs am Ziel" : "%d HP every %.2gs on target", (int)BACKLASH_DAMAGE, (double)(1.0f / (BACKLASH_RATE * n))); break;
        case ADRENALINE: snprintf(b, sizeof b, german ? "%d%% weniger max. HP" : "%d%% less max HP", pct(1.0f - powf(FRAGILE_HP_STEP, n))); break;
        case SHIELD:     snprintf(b, sizeof b, german ? "%d%% Chance: Schild fällt aus" : "%d%% chance the shield fails", pct(SHIELD_CRASH_CHANCE * n)); break;
        case BLAST:      snprintf(b, sizeof b, german ? "nahe Explosionen kosten %d HP" : "near bursts cost you %d HP", (int)BLAST_SELF_DAMAGE); break;
        case RISKY:      snprintf(b, sizeof b, german ? "%d Punkte weniger pro Sekunde" : "lose %d score per second", (int)(SCORE_LEAK * n)); break;
        case PHASE:      snprintf(b, sizeof b, german ? "kein Schiessen in der Phase" : "no shooting while phased"); break;
        default: break;
    }
    return b;
}

}  // namespace OverclockRules
