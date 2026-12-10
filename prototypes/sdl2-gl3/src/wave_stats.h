#pragma once
// Per-wave playtest stats: shots and hits per weapon, binned by the
// distance to the aimed bot in the same bands as the sim's aim model
// (PlaytestSimulator::hitChance), so real play can calibrate
// --accuracy. One "WaveStats:" line per wave is appended to
// neon-wave-stats.log; tools/wave_stats.py reads it.
//
// Pure bookkeeping (no SDL/GL): unit-tested in tests/test_wave_stats.
#include <string>

class WaveStats {
public:
    enum Weapon { RAIL, LIGHTNING, PLASMA, SNIPER, NUM_WEAPONS };
    enum { NEAR, MID, FAR, NUM_BINS };

    // Distance band: NEAR <= kAimFalloffStart < MID <= kAimFalloffEnd < FAR.
    // A negative distance (no bot alive to aim at) counts as FAR.
    static int distBin(float dist);

    // Starts a wave. `resumed`: the wave was already running (savegame),
    // so its numbers cover only part of it.
    void begin(int wave, const std::string& loadout, const std::string& map, bool resumed = false);
    bool active() const { return active_; }
    int wave() const { return wave_; }

    void tick(float dt) { if (active_) time_ += dt; }
    void shot(Weapon w, int bin);
    void hit(Weapon w, int bin);
    void kill() { if (active_) kills_++; }
    // Damage by kind, logged as dmg_melee/dmg_shot/dmg_other when some was
    // taken: where real play loses health the sim may not.
    enum DamageKind { MELEE, SHOT, OTHER, NUM_DAMAGE_KINDS };
    void damageTaken(float d, DamageKind k = OTHER) {
        if (!active_ || d <= 0.0f) return;
        damage_ += d;
        if (k >= 0 && k < NUM_DAMAGE_KINDS) byKind_[k] += d;
    }
    void down() { if (active_) downs_++; }  // a player went down (death, coop down)

    // Ends the wave and returns its log line (without the trailing
    // newline); "" when no wave was active. result: cleared, failed, quit.
    std::string end(const char* result);

    int shots(Weapon w, int bin) const { return shots_[w][bin]; }
    int hits(Weapon w, int bin) const { return hits_[w][bin]; }

    // Appends line + '\n' to path. False if the file cannot be opened.
    static bool appendLine(const std::string& path, const std::string& line);

private:
    bool active_ = false;
    bool resumed_ = false;
    int wave_ = 0;
    std::string loadout_, map_;
    float time_ = 0.0f;
    int kills_ = 0, downs_ = 0;
    float damage_ = 0.0f;
    float byKind_[NUM_DAMAGE_KINDS] = {};
    int shots_[NUM_WEAPONS][NUM_BINS] = {};
    int hits_[NUM_WEAPONS][NUM_BINS] = {};
};
