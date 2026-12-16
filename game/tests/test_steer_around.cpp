// test_steer_around.cpp - bots walk around the flat arena's cover blocks
#include <cstdio>
#include <cstdlib>
#include "../src/ai/steer_around.h"

static int passed = 0, failed = 0;

#define T(name, expr) do { \
    printf("  Running %s... ", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); passed++; } \
    else { printf("FAILED\n"); failed++; } \
} while (0)

struct Box { float cx, cz, hx, hz; };
using SteerAround::Point;

// Walks like a bot: steps of `step`, pushed out of blocks as
// Game::resolveCover does. Seconds at 60 steps each, or -1.
static float walk(const std::vector<Box>& blocks, Point p, Point to, float step, float reach = 2.0f) {
    for (int i = 0; i < 60 * 60; i++) {
        if (std::hypot(to.x - p.x, to.z - p.z) < reach) return i / 60.0f;
        const Point n = SteerAround::next(blocks, p, to, 0.8f, 38.0f);
        const float d = std::hypot(n.x - p.x, n.z - p.z);
        if (d > 1e-4f) { p.x += (n.x - p.x) / d * step; p.z += (n.z - p.z) / d * step; }
        for (const Box& b : blocks) {
            const float nx = std::fmax(b.cx - b.hx, std::fmin(b.cx + b.hx, p.x));
            const float nz = std::fmax(b.cz - b.hz, std::fmin(b.cz + b.hz, p.z));
            const float l = std::hypot(p.x - nx, p.z - nz);
            if (l < 0.8f && l > 1e-4f) { p.x = nx + (p.x - nx) / l * 0.8f; p.z = nz + (p.z - nz) / l * 0.8f; }
        }
    }
    return -1.0f;
}

int main() {
    const std::vector<Box> one = {{0, 0, 2, 1}}, none;
    printf("\n[Steering]\n");
    Point p = SteerAround::next(none, {0, 10}, {0, -10}, 0.8f, 38.0f);
    T("straight_without_blocks", p.x == 0 && p.z == -10);
    p = SteerAround::next(one, {10, 10}, {10, -10}, 0.8f, 38.0f);
    T("straight_past_a_block", p.x == 10 && p.z == -10);
    p = SteerAround::next(one, {0.5f, 10}, {0.5f, -10}, 0.8f, 38.0f);
    T("round_the_nearer_side", p.x > 2.8f && p.z > 1.0f);
    p = SteerAround::next(std::vector<Box>{{36, 0, 1.5f, 1}}, {36.5f, 10}, {36.5f, -10}, 0.8f, 38.0f);
    T("not_out_of_the_arena", p.x < 34.0f);

    printf("\n[Walking]\n");
    T("head_on", walk(one, {0, 10}, {0, -10}, 0.1f) > 0);
    T("pressed_against_it", walk(one, {0, 1.8f}, {0, -10}, 0.1f) > 0);
    T("fast_bot", walk(one, {0, 10}, {0, -10}, 0.33f) > 0);
    T("goal_inside_a_block", walk(one, {0, 10}, {0, 0.2f}, 0.1f) > 0);
    srand(7);
    int stuck = 0;
    for (int n = 0; n < 3000; n++) {
        auto r = [](float a, float b) { return a + (b - a) * (rand() % 10000) / 10000.0f; };
        std::vector<Box> blocks;
        for (int tries = 0; tries < 200 && blocks.size() < 10; tries++) {  // gaps as in world/cover.cpp
            const Box b = {r(-35, 35), r(-35, 35), r(1.5f, 3.5f), r(1.5f, 3.5f)};
            bool ok = std::hypot(b.cx, b.cz) >= 10.0f && std::fabs(b.cx) + b.hx < 37.5f && std::fabs(b.cz) + b.hz < 37.5f;
            for (const Box& o : blocks) ok = ok && (std::fabs(b.cx - o.cx) > b.hx + o.hx + 1.0f || std::fabs(b.cz - o.cz) > b.hz + o.hz + 1.0f);
            if (ok) blocks.push_back(b);
        }
        auto open = [&] {
            for (;;) {
                const Point q = {r(-36, 36), r(-36, 36)};
                bool ok = true;
                for (const Box& b : blocks) ok = ok && !SteerAround::inside(b, q, 0.9f);
                if (ok) return q;
            }
        };
        const Point a = open(), b = open();
        if (walk(blocks, a, b, r(0.05f, 0.33f), 1.0f) < 0) stuck++;
    }
    printf("  stuck walks: %d of 3000\n", stuck);
    T("every_walk_arrives", stuck == 0);

    printf("\n%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
