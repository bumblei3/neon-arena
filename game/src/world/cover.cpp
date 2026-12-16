// cover.cpp - Procedural per-wave cover blocks (seeded layout).
// Kept in its own TU so savegame.cpp (and its tests) can regenerate
// the layout on load without linking the whole game.
#include "core/game.h"
#include <cmath>
#include <cstdint>

void generateCoverBlocks(Game& game) {
    game.coverBlocks.clear();
    if (game.mapArena) return;  // the BSP map brings its own cover
    uint32_t state = (uint32_t)game.wave * 2654435761u + 12345u;
    if (game.dailyKey) state = Daily::mix(game.dailyKey, game.wave, 0);  // a layout per day
    auto rnd = [&]() {
        state = state * 1664525u + 1013904223u;
        return (float)((state >> 8) & 0xFFFFFF) / 16777216.0f;
    };
    int count = 3 + game.wave / 2;
    if (count > 10) count = 10;
    float lim = game.baseArenaSize - 2.5f;
    for (int i = 0; i < count; i++) {
        for (int tries = 0; tries < 24; tries++) {
            CoverBlock b;
            b.hx = 1.5f + rnd() * 2.0f;
            b.hz = 1.5f + rnd() * 2.0f;
            b.h = rnd() < 0.4f ? 2.2f : 1.2f;
            b.cx = (rnd() * 2.0f - 1.0f) * (lim - b.hx);
            b.cz = (rnd() * 2.0f - 1.0f) * (lim - b.hz);
            if (sqrtf(b.cx * b.cx + b.cz * b.cz) < 10.0f) continue; // keep center clear
            bool overlap = false;
            for (const auto& o : game.coverBlocks) {
                if (fabsf(b.cx - o.cx) < b.hx + o.hx + 1.0f &&
                    fabsf(b.cz - o.cz) < b.hz + o.hz + 1.0f) { overlap = true; break; }
            }
            if (overlap) continue;
            game.coverBlocks.push_back(b);
            break;
        }
    }
}
