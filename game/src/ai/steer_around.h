#pragma once
// Walking around cover blocks on the flat arena. The path grid there
// (world/pathfinding.h) knows no blocks, and a block only pushes a bot
// straight back: one that came head-on stood there for good, and as the
// last of its wave it never came for the player (found by --autoplay).
//
// Pure rules (no SDL/GL): unit-tested in tests/test_steer_around.

#include <cmath>
#include <vector>

namespace SteerAround {

struct Point { float x, z; };

constexpr float kTouch = 0.05f;   // pressed against a block is still outside
constexpr float kCorner = 0.35f;  // how wide a corner is taken

// Block: cx, cz, hx, hz (centre and half extents). grow: the walker's radius.
template <class Block>
bool inside(const Block& b, Point p, float grow) {
    return std::fabs(p.x - b.cx) < b.hx + grow && std::fabs(p.z - b.cz) < b.hz + grow;
}

// Where the way from `from` to `to` enters the grown block (0..1), or -1.
template <class Block>
float entry(const Block& b, Point from, Point to, float grow) {
    float t0 = 0.0f, t1 = 1.0f;
    const float o[2] = {from.x - b.cx, from.z - b.cz}, d[2] = {to.x - from.x, to.z - from.z};
    const float h[2] = {b.hx + grow, b.hz + grow};
    for (int i = 0; i < 2; i++) {
        if (std::fabs(d[i]) < 1e-6f) {
            if (std::fabs(o[i]) >= h[i]) return -1.0f;
            continue;
        }
        float a = (-h[i] - o[i]) / d[i], c = (h[i] - o[i]) / d[i];
        if (a > c) { const float s = a; a = c; c = s; }
        if (a > t0) t0 = a;
        if (c < t1) t1 = c;
        if (t0 >= t1) return -1.0f;
    }
    return t0;
}

// The point to head for: `to` itself when the way is free, else the first
// corner of the shortest way round (A* over the blocks' corners; blocks can
// stand too close together to pass between). `limit`: how far out from the
// middle a walker gets.
template <class Block>
Point next(const std::vector<Block>& blocks, Point from, Point to, float radius, float limit) {
    const float body = radius - kTouch;
    auto blocked = [&](Point a, Point b) {
        for (const Block& k : blocks)
            if (!inside(k, a, body) && entry(k, a, b, body) >= 0.0f) return true;
        return false;
    };
    auto within = [&](Point p) {
        for (const Block& k : blocks) if (inside(k, p, body)) return true;
        return false;
    };
    // A goal inside a block (a grid point, the player on top): beside it.
    for (const Block& b : blocks) {
        if (!inside(b, to, body)) continue;
        Point side[4] = {{b.cx - b.hx - radius, to.z}, {b.cx + b.hx + radius, to.z}, {to.x, b.cz - b.hz - radius}, {to.x, b.cz + b.hz + radius}};
        float least = 1e9f;
        const Point goal = to;
        for (const Point& p : side) {
            const float d = std::hypot(p.x - goal.x, p.z - goal.z);
            if (d < least && !within(p) && std::fabs(p.x) <= limit && std::fabs(p.z) <= limit) { least = d; to = p; }
        }
        break;
    }
    if (!blocked(from, to)) return to;

    struct Node { Point p; float cost; int first; bool done; };
    std::vector<Node> nodes;
    nodes.reserve(blocks.size() * 4 + 1);
    nodes.push_back({to, 1e9f, -1, false});
    for (const Block& b : blocks)
        for (int k = 0; k < 4; k++) {
            const Point c = {b.cx + (k & 1 ? 1.0f : -1.0f) * (b.hx + radius + kCorner),
                             b.cz + (k & 2 ? 1.0f : -1.0f) * (b.hz + radius + kCorner)};
            if (std::fabs(c.x) <= limit && std::fabs(c.z) <= limit && !within(c)) nodes.push_back({c, 1e9f, -1, false});
        }
    auto reach = [&](Point at, float cost, int first) {
        for (int i = 0; i < (int)nodes.size(); i++) {
            Node& n = nodes[(size_t)i];
            const float c = cost + std::hypot(n.p.x - at.x, n.p.z - at.z);
            if (n.done || c >= n.cost || blocked(at, n.p)) continue;
            n.cost = c;
            n.first = first < 0 ? i : first;
        }
    };
    reach(from, 0.0f, -1);
    for (;;) {
        int best = -1;
        float least = 1e9f;
        for (int i = 0; i < (int)nodes.size(); i++) {
            const Node& n = nodes[(size_t)i];
            if (n.done || n.cost >= 1e9f) continue;
            const float f = n.cost + std::hypot(to.x - n.p.x, to.z - n.p.z);
            if (f < least) { least = f; best = i; }
        }
        if (best < 0) return to;  // no way round: as before
        if (best == 0) return nodes[(size_t)nodes[0].first].p;
        nodes[(size_t)best].done = true;
        const Node n = nodes[(size_t)best];
        reach(n.p, n.cost, n.first);
    }
}

}  // namespace SteerAround
