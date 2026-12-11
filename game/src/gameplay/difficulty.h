// difficulty.h - Opt-in difficulty levels (pure, testable)
//
// EASY is the game as it always played (the player likes it easy; see
// ROADMAP "At a glance", item 1): every factor is 1. NORMAL and HARD
// scale bot health, the damage bots deal and the number of bots per
// wave. The simulator (--playtest) always runs at EASY.
#pragma once
#include <cmath>

enum class Difficulty { EASY = 0, NORMAL = 1, HARD = 2 };
constexpr int kDifficultyCount = 3;

struct DifficultyScale {
    float health;  // bot health
    float damage;  // damage bots deal to the player
    float count;   // bots per wave (also raises the per-wave cap)
};

inline DifficultyScale difficultyScale(Difficulty d) {
    switch (d) {
        case Difficulty::NORMAL: return {1.35f, 1.3f, 1.2f};
        case Difficulty::HARD: return {1.8f, 1.6f, 1.4f};
        case Difficulty::EASY: default: return {1.0f, 1.0f, 1.0f};
    }
}

inline Difficulty difficultyFromInt(int v) {
    return (v >= 0 && v < kDifficultyCount) ? (Difficulty)v : Difficulty::EASY;
}

inline Difficulty stepDifficulty(Difficulty d, int dir) {
    const int i = (((int)d + dir) % kDifficultyCount + kDifficultyCount) % kDifficultyCount;
    return (Difficulty)i;
}

// Bots in a wave: the base count scaled and rounded, at least the base.
inline int scaledBotCount(int base, Difficulty d) {
    const int n = (int)std::lround(base * difficultyScale(d).count);
    return n < base ? base : n;
}

inline const char* difficultyName(Difficulty d, bool german) {
    switch (d) {
        case Difficulty::NORMAL: return "NORMAL";
        case Difficulty::HARD: return german ? "SCHWER" : "HARD";
        case Difficulty::EASY: default: return german ? "LEICHT" : "EASY";
    }
}

// Lowercase key for logs (WaveStats / ShopStats) and the options file.
inline const char* difficultyKey(Difficulty d) {
    switch (d) {
        case Difficulty::NORMAL: return "normal";
        case Difficulty::HARD: return "hard";
        case Difficulty::EASY: default: return "easy";
    }
}
