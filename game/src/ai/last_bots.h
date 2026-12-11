#pragma once
// The last bots of a wave: on a big map one bot left at low health
// retreats (BotAI RETREAT runs 12 units away from the player) or keeps
// its distance and the wave drags on while the player searches (oa_dm7,
// wave 3: 68 s for the last bot). With at most kMaxLeft bots left, the
// HUD points at them after kArrowAfter seconds, and after kHuntAfter
// they stop retreating, flanking or idling and come for the player.
//
// Pure rules (no SDL/GL): unit-tested in tests/test_last_bots.

namespace LastBots {

constexpr int kMaxLeft = 2;
constexpr float kArrowAfter = 8.0f;
constexpr float kHuntAfter = 20.0f;

// Seconds the wave has had at most kMaxLeft bots left, after at least
// one of the wave's `total` died (wave 1 starts with two); 0 when not in
// a wave or more are left.
inline float advance(float t, bool inWave, int alive, int total, float dt) {
    if (!inWave || alive <= 0 || alive > kMaxLeft || alive >= total) return 0.0f;
    return t + dt;
}

inline bool showArrows(float t) { return t >= kArrowAfter; }
inline bool forceHunt(float t) { return t >= kHuntAfter; }

}  // namespace LastBots
