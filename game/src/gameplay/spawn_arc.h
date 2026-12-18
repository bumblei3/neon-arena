// spawn_arc.h - where a flat-arena wave appears around the player.
//
// Bots spawn on an arc in front of the player (70 degrees, inside the
// view) at `radius`. Points past the arena wall used to be clamped onto
// it, so a player facing a near wall got the whole wave a few units in
// front: with a random place and view, 39 % of wave starts put about six
// of ten bots inside the shooters' 20 u, 15 % one closer than 10 u (deaths
// 1.8-2.3 s into a wave in real runs). Now the arc turns, the least it
// has to, until every bot fits at full radius; where nothing fits (a
// corner) it takes the turn whose nearest bot is farthest away.
#pragma once
#include <cmath>

namespace SpawnArc {

constexpr float kArc = 1.222f;          // 70 degrees
constexpr float kStep = 0.1745f;        // 10 degrees per try
constexpr int kTries = 18;              // each way, up to 180 degrees

inline float angleFor(int i, int count, float centre) {
    if (count <= 1) return centre;
    return centre + ((float)i / (float)(count - 1) - 0.5f) * kArc;
}

inline void place(float angle, float px, float pz, float radius, float lim, float& x, float& z) {
    x = px + cosf(angle) * radius;
    z = pz + sinf(angle) * radius;
    if (x > lim) x = lim; else if (x < -lim) x = -lim;
    if (z > lim) z = lim; else if (z < -lim) z = -lim;
}

// Distance of the nearest bot when the arc is centred on `centre`.
inline float nearest(float centre, float px, float pz, float radius, float lim, int count) {
    float best = 1e9f;
    for (int i = 0; i < (count < 1 ? 1 : count); i++) {
        float x, z;
        place(angleFor(i, count, centre), px, pz, radius, lim, x, z);
        const float d = sqrtf((x - px) * (x - px) + (z - pz) * (z - pz));
        if (d < best) best = d;
    }
    return best;
}

// The arc's centre: `front` if the wave fits there, else the nearest turn
// (alternating sides) where it fits, else the turn with the farthest
// nearest bot.
inline float centre(float front, float px, float pz, float radius, float lim, int count) {
    const float fits = radius * 0.999f;
    float best = front, bestD = nearest(front, px, pz, radius, lim, count);
    if (bestD >= fits) return front;
    for (int k = 1; k <= kTries; k++) {
        for (int side = -1; side <= 1; side += 2) {
            const float c = front + side * k * kStep;
            const float d = nearest(c, px, pz, radius, lim, count);
            if (d >= fits) return c;
            if (d > bestD + 1e-3f) { bestD = d; best = c; }
        }
    }
    return best;
}

}  // namespace SpawnArc
