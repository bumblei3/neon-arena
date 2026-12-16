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
    BLOOD_MOON = 2,       // VAMPIRE + SPLITTER: Kills heal, bots faster
    BULLET_HELL = 3,      // FRENZY + TIMELAPSE: +50% fire rate, arena shrinks
    UNSTOPPABLE = 4,      // SPEED_BOOST + REGENERATION: Bots fast + regen
    GLASS_RAIN = 5,       // FRENZY + SPLITTER: Explosive splitter chaos
    ETERNAL_WINTER = 6,   // FROST + TIMELAPSE: Slow + shrinking arena
    LEECH_SWARM = 7,      // VAMPIRE + SPLITTER: Splitters heal on hit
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
        { WaveFusion::PERMAFROST, "Permafrost", "Bots freezable, player -20% speed", 0.8f, 1.0f, 1.0f, 1.0f, 0.0f, 50,
          "Permafrost", "Bots einfrierbar, du bist 20% langsamer" },
        { WaveFusion::BLOOD_MOON, "Blood Moon", "Kills heal you, bots become faster", 1.0f, 1.3f, 1.0f, 1.2f, 0.0f, 75,
          "Blutmond", "Kills heilen dich, Bots werden schneller" },
        { WaveFusion::BULLET_HELL, "Bullet Hell", "+50% fire rate, arena shrinks!", 1.0f, 1.0f, 1.5f, 1.0f, 0.5f, 100,
          "Kugelhagel", "+50% Feuerrate, Arena schrumpft!" },
        { WaveFusion::UNSTOPPABLE, "Unstoppable", "Fast bots that regenerate", 1.0f, 1.5f, 1.0f, 1.0f, 0.0f, 60,
          "Unaufhaltsam", "Schnelle Bots, die sich heilen" },
        { WaveFusion::GLASS_RAIN, "Glass Rain", "Explosive splitter chaos", 1.0f, 1.0f, 1.0f, 1.3f, 0.0f, 80,
          "Glasregen", "Explosives Splitter-Chaos" },
        { WaveFusion::ETERNAL_WINTER, "Eternal Winter", "Slow + shrinking arena", 0.7f, 0.8f, 1.0f, 1.0f, 0.3f, 90,
          "Ewiger Winter", "Langsam, und die Arena schrumpft" },
        { WaveFusion::LEECH_SWARM, "Leech Swarm", "Splitters heal on hit", 1.0f, 1.0f, 1.0f, 1.1f, 0.0f, 70,
          "Egelschwarm", "Splitter heilen sich bei Treffern" },
        { WaveFusion::FRENZY_FROST, "Frost Frenzy", "Fast bots, slow player", 0.75f, 1.4f, 1.0f, 1.0f, 0.0f, 65,
          "Frostrausch", "Schnelle Bots, langsamer Spieler" },
        { WaveFusion::OVERCHARGE, "Overcharge", "Double HP regen on bots", 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 55,
          "Ueberladung", "Bots heilen sich doppelt so schnell" },
        { WaveFusion::TIMESHIFT, "Timeshift", "Speed boost accelerates over time", 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 85,
          "Zeitsprung", "Tempo steigt mit der Zeit" }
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
    if (vampire && splitter) return WaveFusion::BLOOD_MOON;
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

// Generate wave config for a given wave number
inline WaveConfig generateWaveConfig(int wave) {
    WaveConfig config;
    
    if (wave % 5 == 0) {
        config.isBossWave = true;
        config.bossCount = 1;
        config.minionCount = 1 + wave / 5;
        config.healthMultiplier = botHealthMultiplier(wave);
        
        if (wave >= 10) {
            config.modifiers = static_cast<EnemyModifier>(EnemyModifier::SHIELD | EnemyModifier::REGENERATION);
        }
        if (wave >= 20) {
            config.modifiers = static_cast<EnemyModifier>(config.modifiers | EnemyModifier::SPEED_BOOST);
        }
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
        if (wave >= 9) {
            config.modifiers = static_cast<EnemyModifier>(EnemyModifier::SPEED_BOOST | EnemyModifier::SHIELD | EnemyModifier::REGENERATION);
        }
        if (wave >= 12) {
            // SPLITTER stays out until the fusion waves: it doubles the
            // spawn count and, measured with --modifiers, was the
            // wall at wave 12-13.
            config.modifiers = static_cast<EnemyModifier>(
                EnemyModifier::SPEED_BOOST | EnemyModifier::SHIELD | EnemyModifier::REGENERATION);
        }
        if (wave >= 14) {
            // SPEED+SHIELD only — no fusion, no splitter
            config.modifiers = static_cast<EnemyModifier>(EnemyModifier::SPEED_BOOST | EnemyModifier::SHIELD);
        }
        if (wave >= 16 && wave < 21) {
            // ETERNAL_WINTER: FROST + TIMELAPSE. The earlier
            // "all modifiers" bitfield applied every effect at once
            // (SPLITTER/REGEN/SHIELD/...) and was the wave-16 wall;
            // the fusion is the intended set.
            config.modifiers = static_cast<EnemyModifier>(
                EnemyModifier::FROST | EnemyModifier::TIMELAPSE);
        }
        if (wave >= 21) {
            // BULLET_HELL: FRENZY + TIMELAPSE.
            config.modifiers = static_cast<EnemyModifier>(
                EnemyModifier::FRENZY | EnemyModifier::TIMELAPSE);
        }
    }
    
    return config;
}

// Static array of modifier names for debugging
const char* const ENEMY_MODIFIERS[] = {
    "NONE", "SPEED_BOOST", "SHIELD", "REGENERATION", "SPLITTER",
    "FROST", "FRENZY", "VAMPIRE", "TIMELAPSE"
};
