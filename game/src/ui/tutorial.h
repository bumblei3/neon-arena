// tutorial.h - Guided first run (main menu: TUTORIAL)
//
// Steps the player through the Arena kit on the flat arena: look, move,
// jump, railgun on a standing target, lightning gun on a close one, an
// attacker from behind (the red hit arc), the specials. No waves, no
// death, no savegame and no wave-stats line. Pure logic, no GL/SDL: the
// game feeds one Frame per update and performs the returned Action;
// unit-tested in tests/test_tutorial.cpp.
#pragma once
#include <cmath>
#include <string>

namespace Tutorial {

enum class Step { Look, Move, Jump, Railgun, Lightning, Behind, Specials, Done };
constexpr int STEP_COUNT = 7;  // steps before Done (shown as "n/7")

enum class Action {
    None,
    SpawnRailTarget,       // standing target ~14 units ahead
    SpawnLightningTarget,  // standing target ~6 units ahead
    SpawnAttackerBehind,   // a melee bot ~7 units behind that comes for you
};

constexpr float LOOK_NEEDED = 2.5f;   // rad of mouse look (yaw + pitch)
constexpr float MOVE_NEEDED = 6.0f;   // units walked
constexpr float CLEARED_PAUSE = 1.2f; // "done" check shown before the next step

// What happened this frame (the game measures it).
struct Frame {
    float lookDelta = 0.0f;   // |yaw change| + |pitch change|, rad
    float moveDelta = 0.0f;   // horizontal distance moved
    bool airborne = false;
    int railKills = 0;        // running totals since the tutorial started
    int lightningKills = 0;
    int kills = 0;
    bool botsAlive = false;   // any bot alive
    bool tookHit = false;     // health dropped this frame
    int specialsUsed = 0;     // running total of specials activated
};

struct State {
    Step step = Step::Look;
    float progress = 0.0f;    // Look/Move: accumulated amount
    float cleared = 0.0f;     // > 0: the step is done, showing the check
    bool spawned = false;     // this step's bot is out
    bool hitSeen = false;     // Behind: the attacker has hit (arc shown)
    bool wrongWeapon = false; // Railgun/Lightning: the target died to another weapon
    int killsAtStart = 0, railAtStart = 0, lightningAtStart = 0, specialsAtStart = 0;

    bool done() const { return step == Step::Done; }
    int number() const { return (int)step + 1; }  // 1-based for "n/7"

    // 0..1 for the steps with an amount (Look, Move), else 0.
    float fraction() const {
        if (step == Step::Look) return std::fmin(1.0f, progress / LOOK_NEEDED);
        if (step == Step::Move) return std::fmin(1.0f, progress / MOVE_NEEDED);
        return 0.0f;
    }

    Action update(const Frame& f, float dt) {
        if (done()) return Action::None;
        if (cleared > 0.0f) {  // pause on the check, then the next step
            cleared -= dt;
            if (cleared > 0.0f) return Action::None;
            cleared = 0.0f;
            enter((Step)((int)step + 1), f);
            return spawnFor(step);
        }
        bool complete = false;
        switch (step) {
        case Step::Look:
            progress += f.lookDelta;
            complete = progress >= LOOK_NEEDED;
            break;
        case Step::Move:
            progress += f.moveDelta;
            complete = progress >= MOVE_NEEDED;
            break;
        case Step::Jump:
            complete = f.airborne;
            break;
        case Step::Railgun:
            complete = f.railKills > railAtStart;
            break;
        case Step::Lightning:
            complete = f.lightningKills > lightningAtStart;
            break;
        case Step::Behind:
            if (f.tookHit) hitSeen = true;
            complete = f.kills > killsAtStart && !f.botsAlive;
            break;
        case Step::Specials:
            complete = f.specialsUsed > specialsAtStart;
            break;
        case Step::Done:
            break;
        }
        if (complete) {
            cleared = CLEARED_PAUSE;
            return Action::None;
        }
        // The step's bot died another way (wrong weapon, a special): a new one.
        if (spawned && !f.botsAlive &&
            (step == Step::Railgun || step == Step::Lightning)) {
            killsAtStart = f.kills;
            wrongWeapon = true;
            return spawnFor(step);
        }
        return Action::None;
    }

    // Jump straight to step s (scene option --tutorial-step, tests);
    // returns the step's spawn, like a normal step change.
    Action skipTo(Step s, const Frame& f) {
        cleared = 0.0f;
        enter(s, f);
        return spawnFor(s);
    }

private:
    void enter(Step s, const Frame& f) {
        step = s;
        progress = 0.0f;
        spawned = false;
        hitSeen = false;
        wrongWeapon = false;
        killsAtStart = f.kills;
        railAtStart = f.railKills;
        lightningAtStart = f.lightningKills;
        specialsAtStart = f.specialsUsed;
    }
    Action spawnFor(Step s) {
        Action a = Action::None;
        if (s == Step::Railgun) a = Action::SpawnRailTarget;
        else if (s == Step::Lightning) a = Action::SpawnLightningTarget;
        else if (s == Step::Behind) a = Action::SpawnAttackerBehind;
        if (a != Action::None) spawned = true;
        return a;
    }
};

// Key names as the player has them bound (SDL scancode names).
struct Keys {
    std::string move = "W A S D", jump = "SPACE", weapon1 = "1", weapon2 = "2";
    std::string blast = "E", slow = "R", shield = "F";
    std::string fire = "RT", leave = "Y";  // pad only
    bool pad = false;  // the pad was used last
};

inline std::string upper(std::string s) {
    for (auto& c : s) if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    return s;
}

// Instruction for the HUD: up to two lines (ASCII upper case, the menu
// font has no umlauts). line 0 is the task, line 1 the hint.
inline std::string text(const State& st, int line, bool de, const Keys& k) {
    const bool l0 = line == 0;
    switch (st.step) {
    case Step::Look:
        if (l0 && k.pad) return de ? "SCHAU DICH MIT DEM RECHTEN STICK UM" : "LOOK AROUND WITH THE RIGHT STICK";
        return l0 ? (de ? "SCHAU DICH MIT DER MAUS UM" : "LOOK AROUND WITH THE MOUSE")
                  : (de ? "OPTIONEN: EMPFINDLICHKEIT UND INVERTIEREN" : "OPTIONS: SENSITIVITY AND INVERT");
    case Step::Move:
        return l0 ? (de ? "LAUF MIT " : "MOVE WITH ") + upper(k.move)
                  : std::string(de ? "LAUFEN RICHTET SICH NACH DEM BLICK" : "MOVEMENT FOLLOWS WHERE YOU LOOK");
    case Step::Jump:
        return l0 ? (de ? "SPRING MIT " : "JUMP WITH ") + upper(k.jump)
                  : std::string(de ? "SPRUENGE BRINGEN DICH UEBER KANTEN" : "JUMPS GET YOU OVER LEDGES");
    case Step::Railgun:
        if (!l0 && st.wrongWeapon)
            return (de ? "MIT DER RAILGUN (" : "WITH THE RAILGUN (") + upper(k.weapon1) + ")";
        return l0 ? (de ? "RAILGUN (" : "RAILGUN (") + upper(k.weapon1) +
                        (k.pad ? (de ? "): ZIELEN, DANN " : "): AIM AT THE TARGET, ") + k.fire
                               : std::string(de ? "): ZIEL ANVISIEREN, KLICKEN" : "): AIM AT THE TARGET, CLICK"))
                  : std::string(de ? "PRAEZISE AUF JEDE DISTANZ, KURZE NACHLADEZEIT"
                                   : "ACCURATE AT ANY RANGE, SHORT RELOAD");
    case Step::Lightning:
        if (!l0 && st.wrongWeapon)
            return (de ? "WECHSLE MIT " : "SWITCH WITH ") + upper(k.weapon2) +
                   (de ? " ZUR LIGHTNING GUN" : " TO THE LIGHTNING GUN");
        return l0 ? (de ? "LIGHTNING GUN (" : "LIGHTNING GUN (") + upper(k.weapon2) +
                        (de ? "): FEUER HALTEN" : "): HOLD FIRE")
                  : std::string(de ? "NUR AUF KURZE DISTANZ, TRIFFT DAFUER IMMER"
                                   : "SHORT RANGE ONLY, BUT IT NEVER MISSES");
    case Step::Behind:
        if (!st.hitSeen)
            return l0 ? (de ? "ACHTUNG, HINTER DIR!" : "LOOK OUT, BEHIND YOU!")
                      : (de ? "DREH DICH UM" : "TURN AROUND");
        return l0 ? (de ? "DER ROTE BOGEN ZEIGT, WOHER DER TREFFER KAM"
                        : "THE RED ARC SHOWS WHERE THE HIT CAME FROM")
                  : (de ? "DREH DICH DORTHIN UND ERLEDIGE IHN" : "TURN THAT WAY AND TAKE IT OUT");
    case Step::Specials:
        return l0 ? (de ? "SPEZIAL: " : "SPECIALS: ") + upper(k.blast) +
                        (de ? " NUKE  " : " NUKE  ") + upper(k.slow) + (de ? " ZEITLUPE  " : " SLOW-MO  ") +
                        upper(k.shield) + (de ? " SCHILD" : " SHIELD")
                  : std::string(de ? "BENUTZ EINES. SIE LADEN SICH WIEDER AUF"
                                   : "USE ONE. THEY RECHARGE");
    case Step::Done:
        return l0 ? (de ? "TUTORIAL GESCHAFFT!" : "TUTORIAL COMPLETE!")
                  : k.pad ? (de ? "START: ARENA STARTEN   " : "START: START ARENA   ") + k.leave + (de ? ": MENUE" : ": MENU")
                  : std::string(de ? "ENTER: ARENA STARTEN   ESC: MENUE" : "ENTER: START ARENA   ESC: MENU");
    }
    return "";
}

}  // namespace Tutorial
