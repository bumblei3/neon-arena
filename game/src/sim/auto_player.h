// auto_player.h - plays the real game by itself (--autoplay), for balance
// numbers and crash hunting. The --playtest sim only models the fights;
// this one drives the game's own update with the player's inputs: movement
// keys, mouse motion, trigger, specials and shop purchases. Its hands are
// human-like (turning speed, aim error, reaction time), its head is not:
// it cannot tell whether a wave is fun. On a map (--arena-map) it walks
// the map's nav graph, as the bots do, to bots out of sight and to health.
#pragma once
#include <random>
#include <string>
#include "world/map_nav.h"

class Game;
struct Entity;

class AutoPlayer {
public:
    enum Style { LIGHTNING, MIXED, PLASMA, NUM_STYLES };  // Arena weapons; Ghost has one
    struct Config {
        int runs = 0;           // 0: off
        int maxWave = 30;       // a run ends after this wave
        int startWave = 0;
        int lives = 1;          // deaths until the run ends; each goes on at full health
        unsigned seed = 1;      // run i plays with seed + i
        bool ghost = false;
        int style = -1;         // -1: LIGHTNING, the way the real runs are played
        float skill = 1.0f;     // scales turning speed, aim error and reaction time
        int spec = 0;           // weapon path to buy (weapon_spec.h); 0: as the shop offers it, -1: none
        int master = 0;         // masterpiece to save for (masterpiece.h); 0: none, ALL_MASTERS: one after the other
        static constexpr int ALL_MASTERS = 99;
        float dt = 1.0f / 60.0f;
        float stuckAfter = 180.0f;  // seconds in one wave
        std::string map;        // --arena-map: played there (loaded by main.cpp)
    };
    static const char* styleName(int s);

    void startRun(const Config& c, unsigned seed);
    // Before each Game::update.
    void act(Game& game, float dt);

private:
    void fight(Game& game, float dt);
    void shop(Game& game);
    void letGo(Game& game);
    void move(Game& game, float wx, float wz, bool sprint);
    int pickTarget(const Game& game) const;
    // On a map: the way to goal along the nav graph as movement keys,
    // with a jump where the path leaps. False off a map.
    bool walkMap(Game& game, const Vec3& goal, float dt);
    float rnd(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng_); }

    Config c_;
    std::mt19937 rng_;
    int wave_ = -1;
    float waveTime_ = 0.0f;
    int target_ = -1;
    float targetTime_ = 0.0f;    // since it was picked: the reaction time runs
    float strafe_ = 1.0f, strafeT_ = 0.0f;
    float errYaw_ = 0.0f, errPitch_ = 0.0f;
    float blindT_ = 0.0f;        // no sight line to the target
    NavAgent nav_;               // map runs: the path it walks
    Vec3 navGoal_;
    size_t stallIdx_ = 0;        // the waypoint it waits at, and how long
    float stallT_ = 0.0f;
    float offGraphT_ = 0.0f;  // seconds walking where the graph has no node
};
