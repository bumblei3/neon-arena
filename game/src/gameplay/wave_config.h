// wave_config.h - Wave configuration and modifiers for neon arena
#pragma once
#include <vector>
#include <string>
#include <cstring>
#include <cstdint>
#include "gameplay/balancing.h"

// Hard cap for normal-wave drone counts. Past this the wave stays at the
// cap instead of growing with the wave number (the mod does the same:
// its endless formula stops at 15 before the 8-default runtime cap).
constexpr int kMaxBotsPerWave = 15;

// The break after a cleared wave: the next wave starts by itself once it
// reaches the delay (Game::nextWaveDelay, 3 s). While the shop is open
// with points left it holds at 0 and waits for TAB / pad START; 3 s was
// too short to read the shop, and no overclock was ever bought. After
// the last point is spent the usual delay runs from there.
inline float advanceWaveBreak(float waveBreak, float dt, bool shopOpen, int points) {
    return (shopOpen && points > 0) ? 0.0f : waveBreak + dt;
}

// Enemy modifiers that can be applied to waves (bit flags)
enum EnemyModifier : uint32_t {
    NONE = 0,
    SPEED_BOOST = 1,      // +20% move speed
    SHIELD = 2,           // Absorbs one hit (extra HP)
    REGENERATION = 4,     // +1 HP/sec
    SPLITTER = 8,         // Spawns 2 mini-bots on death
    FROST = 16,           // Slows player on hit
    FRENZY = 32,          // Bots attack faster
    VAMPIRE = 64,         // Bots heal on player hit
    TIMELAPSE = 128       // Arena shrinks over time
};

// Fusion effects - emerge from modifier combinations
enum class WaveFusion : uint32_t {
    NONE = 0,
    PERMAFROST = 1,       // FROST + SHIELD: Bots freezable, player -20% speed
    BLOOD_MOON = 2,       // VAMPIRE + FROST/FRENZY/TIMELAPSE: kills heal, bots faster
    BULLET_HELL = 3,      // FRENZY + TIMELAPSE: +50% fire rate, arena shrinks
    UNSTOPPABLE = 4,      // SPEED_BOOST + REGENERATION: Bots fast + regen
    GLASS_RAIN = 5,       // FRENZY + SPLITTER: Explosive splitter chaos
    ETERNAL_WINTER = 6,   // FROST + TIMELAPSE: Slow + shrinking arena
    LEECH_SWARM = 7,      // VAMPIRE + SPLITTER: bots split and heal when they hit
    FRENZY_FROST = 8,     // FRENZY + FROST: Fast + slow player
    OVERCHARGE = 9,       // SHIELD + REGENERATION: Double HP regen
    TIMESHIFT = 10        // SPEED_BOOST + TIMELAPSE: Speed boost accelerates
};

// Fusion effect data structure
struct FusionEffect {
    WaveFusion fusion;
    const char* name;
    const char* description;
    float playerSpeedMult;      // Multiplier for player speed
    float botSpeedMult;         // Multiplier for bot speed
    float playerDamageMult;     // Multiplier for player damage
    float botDamageMult;        // Multiplier for bot damage
    float arenaShrinkRate;      // Arena shrink per second (0 = no shrink)
    int bonusPoints;            // Bonus points for surviving this fusion
    const char* nameDe;
    const char* descriptionDe;
};

inline const FusionEffect* getFusionEffect(WaveFusion fusion) {
    static const FusionEffect effects[] = {
        { WaveFusion::NONE, "None", "No fusion active", 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0,
          "Keine", "Keine Fusion aktiv" },
        { WaveFusion::PERMAFROST, "Permafrost", "Hits freeze bots, you are 20% slower", 0.8f, 1.0f, 1.0f, 1.0f, 0.0f, 50,
          "Permafrost", "Treffer frieren Bots ein, Tempo -20%" },
        { WaveFusion::BLOOD_MOON, "Blood Moon", "Kills heal you, bots become faster", 1.0f, 1.2f, 1.0f, 1.0f, 0.0f, 75,
          "Blutmond", "Kills heilen dich, Bots werden schneller" },
        { WaveFusion::BULLET_HELL, "Bullet Hell", "+50% damage, arena shrinks!", 1.0f, 1.0f, 1.5f, 1.0f, 0.5f, 100,
          "Kugelhagel", "+50% Schaden, Arena schrumpft!" },
        { WaveFusion::UNSTOPPABLE, "Unstoppable", "Fast bots that regenerate", 1.0f, 1.5f, 1.0f, 1.0f, 0.0f, 60,
          "Unaufhaltsam", "Schnelle Bots, die sich heilen" },
        { WaveFusion::GLASS_RAIN, "Glass Rain", "Killed bots split and explode", 1.0f, 1.0f, 1.0f, 1.3f, 0.0f, 80,
          "Glasregen", "Bots teilen sich und explodieren" },
        { WaveFusion::ETERNAL_WINTER, "Eternal Winter", "Slow + shrinking arena", 0.7f, 0.8f, 1.0f, 1.0f, 0.3f, 90,
          "Ewiger Winter", "Langsam, und die Arena schrumpft" },
        { WaveFusion::LEECH_SWARM, "Leech Swarm", "Bots split and heal when they hit you", 1.0f, 1.0f, 1.0f, 1.1f, 0.0f, 70,
          "Egelschwarm", "Bots teilen sich, Treffer heilen sie" },
        { WaveFusion::FRENZY_FROST, "Frost Frenzy", "Fast bots, slow player", 0.85f, 1.2f, 1.0f, 1.0f, 0.0f, 65,
          "Frostrausch", "Schnelle Bots, langsamer Spieler" },
        { WaveFusion::OVERCHARGE, "Overcharge", "Double HP regen on bots", 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 55,
          "Ueberladung", "Bots heilen sich doppelt so schnell" },
        { WaveFusion::TIMESHIFT, "Timeshift", "You and the bots get faster and faster", 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 85,
          "Zeitsprung", "Du und die Bots werden immer schneller" }
    };
    
    for (const auto& e : effects) {
        if (e.fusion == fusion) return &e;
    }
    return &effects[0];
}

inline bool hasModifier(EnemyModifier flags, EnemyModifier mod) {
    return (static_cast<uint32_t>(flags) & static_cast<uint32_t>(mod)) != 0;
}

// Detect fusion from modifier combination
// Returns the FIRST matching fusion (priority order as defined)
inline WaveFusion detectFusion(EnemyModifier mods) {
    uint32_t flags = static_cast<uint32_t>(mods);
    bool frost = (flags & EnemyModifier::FROST) != 0;
    bool frenzy = (flags & EnemyModifier::FRENZY) != 0;
    bool vampire = (flags & EnemyModifier::VAMPIRE) != 0;
    bool timelapse = (flags & EnemyModifier::TIMELAPSE) != 0;
    bool shield = (flags & EnemyModifier::SHIELD) != 0;
    bool regen = (flags & EnemyModifier::REGENERATION) != 0;
    bool speed = (flags & EnemyModifier::SPEED_BOOST) != 0;
    bool splitter = (flags & EnemyModifier::SPLITTER) != 0;
    
    // Priority order as defined in FusionEffect enum
    if (frenzy && timelapse) return WaveFusion::BULLET_HELL;
    if (frost && timelapse) return WaveFusion::ETERNAL_WINTER;
    if (vampire && splitter) return WaveFusion::LEECH_SWARM;
    if (frenzy && splitter) return WaveFusion::GLASS_RAIN;
    if (speed && timelapse) return WaveFusion::TIMESHIFT;
    if (vampire && timelapse) return WaveFusion::BLOOD_MOON;
    if (vampire && frost) return WaveFusion::BLOOD_MOON;
    if (vampire && frenzy) return WaveFusion::BLOOD_MOON;
    if (speed && regen) return WaveFusion::UNSTOPPABLE;
    if (shield && regen) return WaveFusion::OVERCHARGE;
    if (frost && shield) return WaveFusion::PERMAFROST;
    if (frenzy && frost) return WaveFusion::FRENZY_FROST;
    if (speed && frost) return WaveFusion::ETERNAL_WINTER;
    if (speed && frost && splitter) return WaveFusion::GLASS_RAIN;
    
    return WaveFusion::NONE;
}

// Consumed fusion multipliers (gameplay wiring). NONE maps to neutral
// values in the effect table, so waves without a fusion are unchanged.
inline float FusionPlayerSpeedScale(WaveFusion f) { return getFusionEffect(f)->playerSpeedMult; }
inline float FusionPlayerDamageScale(WaveFusion f) { return getFusionEffect(f)->playerDamageMult; }
inline float FusionBotSpeedScale(WaveFusion f) { return getFusionEffect(f)->botSpeedMult; }
inline float FusionBotDamageScale(WaveFusion f) { return getFusionEffect(f)->botDamageMult; }

// What the fusion texts promise beyond the table (until 2026-12-16 some
// of them had no effect at all).
constexpr float PERMAFROST_FREEZE = 0.6f;  // seconds a hit freezes a bot
constexpr float PERMAFROST_PAUSE = 2.5f;   // before the same bot can freeze again
constexpr int BLOOD_MOON_HEAL = 8;         // HP per kill
constexpr float LEECH_HEAL = 0.2f;         // share of its health a bot gets back per hit on you
// Share of full health a bot with REGENERATION heals per second, on top
// of the flag's flat 1 HP.
inline float FusionBotRegenShare(WaveFusion f) {
    return f == WaveFusion::OVERCHARGE ? 0.04f : f == WaveFusion::UNSTOPPABLE ? 0.02f : 0.0f;
}
// TIMESHIFT: speed of player and bots after `seconds` of the wave.
inline float FusionTimeSpeedScale(WaveFusion f, float seconds) {
    if (f != WaveFusion::TIMESHIFT || seconds <= 0.0f) return 1.0f;
    return seconds * 0.03f < 0.5f ? 1.0f + seconds * 0.03f : 1.5f;
}

// Flags that form a fusion (detectFusion gives the same one back).
inline EnemyModifier fusionModifiers(WaveFusion f) {
    uint32_t m = 0;
    switch (f) {
        case WaveFusion::PERMAFROST:     m = FROST | SHIELD; break;
        case WaveFusion::BLOOD_MOON:     m = VAMPIRE | FROST; break;
        case WaveFusion::BULLET_HELL:    m = FRENZY | TIMELAPSE; break;
        case WaveFusion::UNSTOPPABLE:    m = SPEED_BOOST | SHIELD | REGENERATION; break;
        case WaveFusion::GLASS_RAIN:     m = FRENZY | SPLITTER; break;
        case WaveFusion::ETERNAL_WINTER: m = FROST | TIMELAPSE; break;
        case WaveFusion::LEECH_SWARM:    m = VAMPIRE | SPLITTER; break;
        case WaveFusion::FRENZY_FROST:   m = FRENZY | FROST; break;
        case WaveFusion::OVERCHARGE:     m = SHIELD | REGENERATION; break;
        case WaveFusion::TIMESHIFT:      m = SPEED_BOOST | TIMELAPSE; break;
        default: break;
    }
    return static_cast<EnemyModifier>(m);
}

// The fusion of a wave. Waves 16-20 used to be ETERNAL_WINTER and all from
// 21 on BULLET_HELL; six of the ten never came, so the achievement for
// all of them could not be earned. Now every one is seen by wave 24 and
// none twice in a row.
inline WaveFusion fusionForWave(int wave) {
    if (wave < 9 || wave == 14) return WaveFusion::NONE;
    if (wave % 5 == 0)
        return wave >= 20 && wave % 10 == 0 ? WaveFusion::UNSTOPPABLE : WaveFusion::OVERCHARGE;
    if (wave == 11) return WaveFusion::PERMAFROST;
    if (wave == 13) return WaveFusion::BLOOD_MOON;
    if (wave < 16) return WaveFusion::UNSTOPPABLE;
    static const WaveFusion turns[] = {
        WaveFusion::ETERNAL_WINTER, WaveFusion::TIMESHIFT, WaveFusion::PERMAFROST, WaveFusion::LEECH_SWARM,
        WaveFusion::BULLET_HELL, WaveFusion::BLOOD_MOON, WaveFusion::GLASS_RAIN, WaveFusion::FRENZY_FROST};
    const int normalWaves = (wave - 16) - (wave / 5 - 3);  // without the boss waves
    return turns[normalWaves % 8];
}

// A splitter bot is five in the end (itself, two, and one more from each).
constexpr int kSplitterWaveBots = 3;

// Bot damage ramp for the first waves: 50 % in wave 1, +10 % per wave,
// full damage from wave 6 on. Real runs (2026-12-10 wave-stats) mostly
// ended in waves 2-3 after 60-100 damage from one or two bots; the ramp
// gives a new player time to learn the map before hits count fully.
// Applies to bot melee and bot shots, in the game and in the sim; not to
// the player's own nuke.
inline float EarlyWaveBotDamageScale(int wave) {
    if (wave < 1) wave = 1;
    if (wave >= 6) return 1.0f;
    return 0.5f + 0.1f * (float)(wave - 1);
}
inline float FusionArenaShrinkRate(WaveFusion f) { return getFusionEffect(f)->arenaShrinkRate; }
inline int FusionBonusPoints(WaveFusion f) { return getFusionEffect(f)->bonusPoints; }

// Wave configuration - defines what spawns in a wave
struct WaveConfig {
    int baseBotCount = 0;
    float healthMultiplier = 1.0f;
    EnemyModifier modifiers = EnemyModifier::NONE;
    bool isBossWave = false;
    int bossCount = 0;
    int minionCount = 0;
    // WaveEditor overrides only: extra factors applied on top of the
    // balanced per-bot stats in wave_system.cpp. 1.0 = no-op, so the
    // formula/default path is unchanged unless a wave is overridden.
    float healthFactor = 1.0f;
    float speedFactor = 1.0f;
};

// MOD_SWARM: twice the drones, but only half as many more in a shrinking
// arena: 30 drones with no room to back off cost three times the damage of
// the waves around it (waves 21 and 26, real runs and --autoplay).
inline int swarmBotCount(int count, bool arenaShrinks) {
    return arenaShrinks ? count + count / 2 : count * 2;
}

inline bool isBossWaveNumber(int wave) { return wave % 5 == 0; }

// Generate wave config for a given wave number
inline WaveConfig generateWaveConfig(int wave) {
    WaveConfig config;
    
    if (isBossWaveNumber(wave)) {
        config.isBossWave = true;
        config.bossCount = 1;
        config.minionCount = 1 + wave / 5;
        config.healthMultiplier = botHealthMultiplier(wave);
        
    } else {
        // Normal waves grow with the wave number, but stay capped: an
        // uncapped curve (wave+1) hit 22 drones at wave 21 and became
        // unwinnable; the mod caps late-game drones the same way.
        config.baseBotCount = (wave + 1 > kMaxBotsPerWave)
                                 ? kMaxBotsPerWave
                                 : (wave + 1);
        config.healthMultiplier = botHealthMultiplier(wave);
        
        if (wave >= 3) {
            config.modifiers = EnemyModifier::SPEED_BOOST;
        }
        if (wave >= 6) {
            config.modifiers = static_cast<EnemyModifier>(EnemyModifier::SPEED_BOOST | EnemyModifier::SHIELD);
        }
        if (wave == 14)  // a breather before the boss: no fusion
            config.modifiers = static_cast<EnemyModifier>(EnemyModifier::SPEED_BOOST | EnemyModifier::SHIELD);
    }
    const WaveFusion fusion = fusionForWave(wave);
    if (fusion != WaveFusion::NONE) config.modifiers = fusionModifiers(fusion);
    if (!config.isBossWave && (config.modifiers & EnemyModifier::SPLITTER)) config.baseBotCount = kSplitterWaveBots;

    return config;
}

// Static array of modifier names for debugging
const char* const ENEMY_MODIFIERS[] = {
    "NONE", "SPEED_BOOST", "SHIELD", "REGENERATION", "SPLITTER",
    "FROST", "FRENZY", "VAMPIRE", "TIMELAPSE"
};
