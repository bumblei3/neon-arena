#pragma once
// Numbers over a bot for the damage it takes (pure, testable).
//
// They used to be drawn at the bot's world position as if that were a
// screen position, came with kills and specials only, and said "50" for
// every kill. Now every hit of the player counts, and fast hits on the
// same bot (the lightning beam: 20 a second) add up in one number.
#include <cmath>
#include <string>
#include <vector>
#include "core/game_math.h"

namespace DamageNumbers {

constexpr float LIFE = 0.9f;          // seconds on screen after the last hit
constexpr float MERGE_WINDOW = 0.25f; // hits closer together than this add up
constexpr float RISE = 0.9f;          // metres a second, once no hit follows
constexpr size_t MAX_SHOWN = 24;

struct Number {
    int id = 0;
    Vec3 pos;
    float amount = 0.0f;
    float age = 0.0f;  // since the last hit
    bool kill = false;
};

// What a hit took: never more than the bot had left (nukes deal thousands).
inline float taken(float damage, float healthBefore) {
    return std::fmax(0.0f, std::fmin(damage, healthBefore));
}

// botNumber is the bot's own memory of its latest number (0: none).
inline void add(std::vector<Number>& list, int& nextId, int& botNumber, const Vec3& pos, float amount, bool kill) {
    if (amount <= 0.0f) return;
    for (Number& n : list) {
        if (botNumber == 0 || n.id != botNumber || n.kill || n.age > MERGE_WINDOW) continue;
        n.amount += amount;
        n.pos = pos;
        n.age = 0.0f;
        n.kill = kill;
        return;
    }
    if (list.size() >= MAX_SHOWN) list.erase(list.begin());
    Number n;
    n.id = botNumber = ++nextId;
    n.pos = pos;
    n.amount = amount;
    n.kill = kill;
    list.push_back(n);
}

inline void update(std::vector<Number>& list, float dt) {
    size_t kept = 0;
    for (size_t i = 0; i < list.size(); i++) {
        Number n = list[i];
        n.age += dt;
        if (n.age >= LIFE) continue;
        if (n.age > MERGE_WINDOW || n.kill) n.pos.y += RISE * dt;
        list[kept++] = n;
    }
    list.resize(kept);
}

// Full strength for half its life, then it fades.
inline float strength(float age) { return std::fmin(1.0f, std::fmax(0.0f, (LIFE - age) / (LIFE * 0.5f))); }

// A hit that takes something never reads 0.
inline std::string text(float amount) { return std::to_string((int)std::fmax(1.0f, std::round(amount))); }

// Where a world position is on screen, -1..1 both ways. False when it is
// behind the viewer or off the screen.
inline bool onScreen(const Mat4& view, const Mat4& projection, const Vec3& p, float& x, float& y) {
    const float in[4] = {p.x, p.y, p.z, 1.0f};
    float eye[4], clip[4];
    for (int r = 0; r < 4; r++) {
        eye[r] = 0.0f;
        for (int c = 0; c < 4; c++) eye[r] += view(r, c) * in[c];
    }
    for (int r = 0; r < 4; r++) {
        clip[r] = 0.0f;
        for (int c = 0; c < 4; c++) clip[r] += projection(r, c) * eye[c];
    }
    if (clip[3] <= 0.1f) return false;
    x = clip[0] / clip[3];
    y = clip[1] / clip[3];
    return std::fabs(x) <= 1.0f && std::fabs(y) <= 1.0f;
}

}  // namespace DamageNumbers
