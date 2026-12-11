// death_cause.h - What killed the player (game-over screen)
//
// notifyPlayerHit records the last hit: what dealt it and from which side
// of the view it came. The game-over panel names it, with the health the
// player entered the wave with. Pure data + text, no GL; unit-tested in
// tests/test_death_cause.cpp.
#pragma once
#include <cmath>

namespace DeathCause {

enum class HitCause : signed char {
    Unknown, Melee, Shooter, Tank, Flanker, Boss, Stealth, Detector, Nuke, Lava, Slime, Drown,
    Overclock,  // an overclock drawback (Feedback Loop, Backlash, Friendly Fire)
    Fall,       // a pit's death floor (map trigger_hurt)
    Hazard,     // a smaller trigger_hurt (traps)
};

// Bot types as in bots.cpp / BotAI::shouldAttack.
inline HitCause causeForBotType(int botType) {
    switch (botType) {
        case 0: return HitCause::Melee;
        case 1: return HitCause::Shooter;
        case 2: return HitCause::Tank;
        case 3: return HitCause::Flanker;
        case 4: return HitCause::Boss;
        case 5: return HitCause::Stealth;
        case 6: return HitCause::Detector;
        default: return HitCause::Unknown;
    }
}

// Menu text is ASCII upper case (Orbitron atlas), as elsewhere ("MENUE").
inline const char* causeName(HitCause c, bool german) {
    switch (c) {
        case HitCause::Melee:    return german ? "NAHKAMPF-BOT" : "MELEE BOT";
        case HitCause::Shooter:  return german ? "SCHUETZEN-BOT" : "SHOOTER BOT";
        case HitCause::Tank:     return german ? "TANK-BOT" : "TANK BOT";
        case HitCause::Flanker:  return german ? "FLANKER-BOT" : "FLANKER BOT";
        case HitCause::Boss:     return "BOSS";
        case HitCause::Stealth:  return german ? "TARN-BOT" : "STEALTH BOT";
        case HitCause::Detector: return german ? "DETEKTOR-BOT" : "DETECTOR BOT";
        case HitCause::Nuke:     return german ? "EIGENE NUKE" : "YOUR OWN NUKE";
        case HitCause::Lava:     return "LAVA";
        case HitCause::Slime:    return german ? "SCHLEIM" : "SLIME";
        case HitCause::Drown:    return german ? "ERTRUNKEN" : "DROWNED";
        case HitCause::Overclock: return german ? "EIGENER OVERCLOCK" : "YOUR OWN OVERCLOCK";
        case HitCause::Fall:     return german ? "ABGESTUERZT" : "FELL";
        case HitCause::Hazard:   return german ? "FALLE" : "TRAP";
        default:                 return german ? "UNBEKANNT" : "UNKNOWN";
    }
}

// Side of the view a hit came from, from a hit_direction.h screen angle
// (0 = ahead, +pi/2 = right, +-pi = behind): eight 45-degree sectors.
inline const char* directionName(float screenAngle, bool german) {
    static const char* en[8] = {"AHEAD", "AHEAD RIGHT", "RIGHT", "BEHIND RIGHT",
                                "BEHIND", "BEHIND LEFT", "LEFT", "AHEAD LEFT"};
    static const char* de[8] = {"VORN", "VORN RECHTS", "RECHTS", "HINTEN RECHTS",
                                "HINTEN", "HINTEN LINKS", "LINKS", "VORN LINKS"};
    const float sector = 0.78539816f;  // 45 deg
    float a = std::fmod(screenAngle + sector * 0.5f, 6.28318531f);
    if (a < 0.0f) a += 6.28318531f;
    int i = (int)(a / sector);
    if (i < 0) i = 0;
    if (i > 7) i = 7;
    return german ? de[i] : en[i];
}

struct LastHit {
    bool valid = false;
    HitCause cause = HitCause::Unknown;
    bool hasDirection = false;
    float screenAngle = 0.0f;  // at the moment of the hit, relative to the view
    float damage = 0.0f;
};

}  // namespace DeathCause
