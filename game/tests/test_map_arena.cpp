// test_map_arena.cpp - MapCollision / MapArena on a synthetic BspData
// (no GL: build(), traces, movement and spawns are CPU-only).
#define STB_IMAGE_IMPLEMENTATION
#include <algorithm>
#include "vendor/stb_image.h"
#include <cmath>
#include <cstdio>
#include "../src/world/map_arena.h"
#include "../src/core/config.h"

static int passed = 0, failed = 0;

#define T(name, expr) do { \
    bool ok_ = (expr); \
    printf("  [%s] %s\n", ok_ ? "PASS" : "FAIL", name); \
    if (ok_) passed++; else failed++; \
} while (0)

static bool near(float a, float b, float eps = 0.02f) { return std::fabs(a - b) < eps; }

// Axis-aligned brush from Q3 mins/maxs: six planes n.p = d.
static void addBox(BspData& d, float x0, float y0, float z0, float x1, float y1, float z1,
                   bool clip = false, int model = 0) {
    int first = (int)d.brushSides.size();
    const float pl[6][4] = {{-1, 0, 0, -x0}, {1, 0, 0, x1}, {0, -1, 0, -y0},
                            {0, 1, 0, y1},   {0, 0, -1, -z0}, {0, 0, 1, z1}};
    for (auto& p : pl) {
        d.planes.push_back({{p[0], p[1], p[2]}, p[3]});
        d.brushSides.push_back({(int)d.planes.size() - 1});
    }
    d.solidBrushes.push_back({first, 6, model, clip});
}

// Q3 layout (z up): floor z<=0 everywhere, wall at x 200..232, a 16 u
// stair step west, a 40 u block north-west, player clip at y 400..432,
// and a door-like brush model that must be ignored.
static BspData makeMap() {
    BspData d;
    addBox(d, -1000, -1000, -64, 1000, 1000, 0);   // floor
    addBox(d, 200, -1000, 0, 232, 1000, 256);      // wall
    addBox(d, -200, -50, 0, -100, 50, 16);         // stair step (climbable)
    addBox(d, -200, 100, 0, -100, 200, 40);        // high block (not climbable)
    addBox(d, -1000, 400, 0, 1000, 432, 256, true); // player clip
    addBox(d, 0, -300, 0, 32, -200, 128, false, 1); // brush model (door)
    // trigger_hurt: a death floor east (a pit's, dmg 9999) and a slow trap
    // west; neither is solid.
    BspData::HurtZone pit;
    const float pitLo[3] = {500, -100, -8}, pitHi[3] = {600, 100, 24};
    std::copy(pitLo, pitLo + 3, pit.minsQ);
    std::copy(pitHi, pitHi + 3, pit.maxsQ);
    pit.dmg = 9999;
    d.hurtZones.push_back(pit);
    BspData::HurtZone trap;
    const float trapLo[3] = {-500, -100, -8}, trapHi[3] = {-450, 100, 24};
    std::copy(trapLo, trapLo + 3, trap.minsQ);
    std::copy(trapHi, trapHi + 3, trap.maxsQ);
    trap.dmg = 5;
    trap.slow = true;
    d.hurtZones.push_back(trap);
    d.spawnPointsQ.push_back({{0, 0, 40}});         // on the floor
    d.spawnPointsQ.push_back({{-600, 0, 40}});      // far west
    d.spawnPointsQ.push_back({{0, 0, 5000}});       // intermission camera
    // a few verts (GL = Qx, Qz, -Qy) for the extent
    const float vq[2][3] = {{-1000, -1000, 0}, {1000, 1000, 0}};
    for (auto& v : vq) {
        float row[10] = {v[0], v[2], -v[1], 0, 1, 0, 0, 0, 0, 0};
        d.verts.insert(d.verts.end(), row, row + 10);
    }
    return d;
}

static float qx(const Vec3& g) { return g.x * 32.0f; }
static float qy(const Vec3& g) { return -g.z * 32.0f; }
static float qz(const Vec3& g) { return g.y * 32.0f; }

// Walk a body for `seconds` toward (dirX, dirZ) at 10 units/s.
static void walk(const MapCollision& c, MapBody& b, float dirX, float dirZ, float seconds) {
    const float dt = 1.0f / 60.0f;
    for (float t = 0; t < seconds; t += dt)
        c.move(b, dirX * 10.0f * dt, dirZ * 10.0f * dt, dt, false, 7.5f, 20.0f);
}

int main() {
    printf("\n=== Map Arena Tests ===\n");
    BspData data = makeMap();
    MapArena arena;
    T("init_from_data", arena.initFromData(data));
    const MapCollision& c = arena.collision();
    T("brush_models_skipped", c.brushCount() == 5);

    printf("\n[Marooned bots]\n");
    {
        // Steps the clock for `secs`; `at` places the body each step.
        auto run = [&](MapBody& b, const Vec3& goal, float secs, auto at) {
            for (int i = 0; i < (int)(secs * 60.0f); i++) {
                at(b, (float)i / 60.0f);
                if (arena.marooned(b, goal, 1.0f / 60.0f)) return true;
            }
            return false;
        };
        auto still = [](MapBody&, float) {};
        const Vec3 behindWall(10.0f, 0.0f, 0.0f);  // the wall is at x 6.25..7.25
        MapBody b;
        b.placed = true;
        T("marooned_not_early", !run(b, behindWall, MapArena::kMaroonedTime - 1.0f, still));
        T("marooned_after_time", run(b, behindWall, 2.0f, still));
        MapBody sees;
        sees.placed = true;
        T("marooned_not_with_goal_in_sight", !run(sees, Vec3(-10.0f, 0.0f, 0.0f), 40.0f, still));
        MapBody there;
        there.placed = true;
        there.feet = Vec3(5.7f, 0.0f, 0.0f);
        T("marooned_behind_the_wall_beside_goal", run(there, Vec3(7.6f, 0.0f, 0.0f), 40.0f, still));
        MapBody walks;
        walks.placed = true;
        T("marooned_not_while_walking",
          !run(walks, behindWall, 40.0f, [](MapBody& w, float t) { w.feet.x = -t; }));
        // Tossed up and down by a pad: height is no progress.
        MapBody bounce;
        bounce.placed = true;
        T("marooned_bouncing", run(bounce, behindWall, 14.0f, [](MapBody& w, float t) {
              w.feet.y = 3.0f + 3.0f * std::sin(t * 3.0f);
          }));
        MapBody fresh;
        T("marooned_not_before_placed", !run(fresh, behindWall, 40.0f, still));
    }

    printf("\n[Holes]\n");
    {
        // A floor 64 u thick with a hole 32 u wide (a body is 30) and as
        // deep, more than a jump.
        BspData d;
        addBox(d, -640, -640, -128, 640, 640, -64);
        addBox(d, -640, -640, -64, -16, 640, 0);
        addBox(d, 16, -640, -64, 640, 640, 0);
        addBox(d, -16, -640, -64, 16, -16, 0);
        addBox(d, -16, 16, -64, 16, 640, 0);
        d.spawnPointsQ.push_back({200, 200, 24});
        MapArena a;
        a.initFromData(d);
        auto stay = [&](MapBody& b, bool trying, float seconds) {
            for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f) {
                a.collision().move(b, 0, 0, 1.0f / 60.0f, false, JUMP_VELOCITY, PLAYER_GRAVITY);
                if (a.unwedge(b, trying, 1.0f / 60.0f)) return true;
            }
            return false;
        };
        MapBody in;
        in.feet = mapQToGame(0, 0, -60);
        in.placed = true;
        MapBody idle = in;
        T("hole_not_while_standing_still", !stay(idle, false, 5.0f));
        T("hole_lifted_out", stay(in, true, 5.0f) && std::fabs(in.feet.y) < 0.1f && std::fabs(in.feet.x) + std::fabs(in.feet.z) > 0.5f);
        MapBody open;
        open.feet = mapQToGame(200, 200, 2);
        open.placed = true;
        T("open_floor_left_alone", !stay(open, true, 5.0f) && std::fabs(open.feet.x - 6.25f) < 0.01f);
    }

    printf("\n[Units]\n");
    Vec3 g = mapQToGame(64, 32, 96);
    float q[3];
    mapGameToQ(g, q);
    T("q3_game_roundtrip", near(q[0], 64) && near(q[1], 32) && near(q[2], 96));
    T("q3_z_is_game_y", near(g.y, 3.0f) && near(g.z, -1.0f));

    printf("\n[Trace]\n");
    const float a[3] = {100, 0, 32}, b[3] = {300, 0, 32};
    T("trace_hits_wall_face", near(c.traceQ(a, b), 0.5f, 1e-4f));
    const float a2[3] = {100, 0, 300}, b2[3] = {300, 0, 300};
    T("trace_over_wall_clear", c.traceQ(a2, b2) == 1.0f);
    const float a3[3] = {210, 0, 32};
    T("trace_from_inside_is_zero", c.traceQ(a3, b) == 0.0f);
    const float a4[3] = {0, 350, 32}, b4[3] = {0, 500, 32};
    T("player_clip_lets_shots_through", c.traceQ(a4, b4) == 1.0f);
    T("player_clip_blocks_bodies", c.bodyBlocked(mapQToGame(0, 416, 0)));
    const float a5[3] = {0, -250, 32}, b5[3] = {64, -250, 32};
    T("brush_model_not_solid", c.traceQ(a5, b5) == 1.0f);

    printf("\n[Curved surfaces]\n");
    {
        // A ramp from z 0 (x 0) to z 100 (x 200), y -100..100, as two
        // patch triangles with nothing under it; a player clip triangle
        // and a brush model triangle beside it.
        BspData pd;
        auto tri = [&](std::initializer_list<float> v) { pd.patchTrisQ.insert(pd.patchTrisQ.end(), v); };
        tri({0, -100, 0, 200, -100, 100, 0, 100, 0});
        tri({200, -100, 100, 200, 100, 100, 0, 100, 0});
        pd.patchSolids.push_back({0, 2, 0, false});
        tri({0, 300, 0, 0, 400, 0, 0, 300, 100});   // clip wall at x 0
        pd.patchSolids.push_back({2, 1, 0, true});
        tri({0, -400, 0, 0, -300, 0, 0, -400, 100});  // model 1 wall at x 0
        pd.patchSolids.push_back({3, 1, 1, false});
        pd.patchTrisQ.insert(pd.patchTrisQ.end(), {0, 0, 0, 0, 0, 0, 1, 1, 1});  // degenerate
        pd.patchSolids.push_back({4, 1, 0, false});
        pd.modelOffsetsQ.resize(2);
        MapCollision pc;
        pc.build(pd);
        T("patch_brushes_built", pc.patchBrushCount() == 4 && pc.brushCount() == 2);
        // Down at x 100: the ramp is at z 50 (plus half the thickness).
        const float d0[3] = {100, 0, 200}, d1[3] = {100, 0, -100};
        T("shot_stops_at_curve", near(200.0f - 300.0f * pc.traceQ(d0, d1), 50.0f + std::sqrt(1.25f), 0.05f));
        const float u0[3] = {100, 0, -50}, u1[3] = {100, 0, 200};
        T("curve_solid_from_behind", pc.traceQ(u0, u1) < 1.0f);
        const float m0[3] = {100, 150, 200}, m1[3] = {100, 150, -100};
        T("shot_past_curve_edge_clear", pc.traceQ(m0, m1) == 1.0f);
        Vec3 onRamp = mapQToGame(100, 0, 150);
        T("body_settles_on_curve", pc.settle(onRamp, 200.0f) && qz(onRamp) > 40.0f && qz(onRamp) < 70.0f);
        T("body_in_curve_blocked", pc.bodyBlocked(mapQToGame(100, 0, 30)));
        const float c0[3] = {-50, 350, 32}, c1[3] = {50, 350, 32};
        T("clip_curve_lets_shots_through", pc.traceQ(c0, c1) == 1.0f);
        T("clip_curve_blocks_bodies", pc.bodyBlocked(mapQToGame(0, 330, 0)));
        const float k0[3] = {-50, -370, 32}, k1[3] = {50, -370, 32};
        T("model_curve_off_until_active", pc.traceQ(k0, k1) == 1.0f);
        pc.setModelActive(1, true);
        T("model_curve_solid_when_active", near(pc.traceQ(k0, k1), 0.49f, 1e-3f));
    }

    printf("\n[Hurt zones]\n");
    T("hurt_zones_loaded", arena.hurtZones().size() == 2);
    T("pit_is_lethal_trap_not", arena.hurtZones()[0].lethal() && !arena.hurtZones()[1].lethal() &&
                                    arena.hurtZones()[1].slow);
    T("in_pit", arena.inLethalZone(mapQToGame(550, 0, 0)) && arena.hurtZoneAt(mapQToGame(550, 0, 0)) == 0);
    T("in_trap", arena.hurtZoneAt(mapQToGame(-475, 0, 0)) == 1 && !arena.inLethalZone(mapQToGame(-475, 0, 0)));
    T("outside_zones", arena.hurtZoneAt(mapQToGame(0, 0, 0)) == -1);
    T("collision_knows_death_floor", c.inDeathZone(mapQToGame(550, 0, 0)) &&
                                         !c.inDeathZone(mapQToGame(-475, 0, 0)));
    bool navInPit = false;
    for (int i = 0; i < arena.nav().nodeCount(); i++)
        navInPit |= c.inDeathZone(arena.nav().node(i).feet);
    T("nav_keeps_off_death_floor", arena.nav().nodeCount() > 0 && !navInPit);

    printf("\n[Edge guard]\n");
    {
        // As the player walks: guarded, 36 units/s (every speed upgrade).
        auto guarded = [&](MapBody& b, float dirX, float dirZ, float seconds) {
            const float dt = 1.0f / 60.0f;
            for (float t = 0; t < seconds; t += dt) {
                float dx = dirX * 36.0f * dt, dz = dirZ * 36.0f * dt;
                arena.guardEdge(b, dx, dz);
                c.move(b, dx, dz, dt, false, 7.5f, 20.0f);
            }
        };
        T("over_pit", arena.overPit(mapQToGame(550, 0, 0)) && arena.overPit(mapQToGame(-1100, 0, 0)) &&
                          !arena.overPit(mapQToGame(0, 0, 0)));
        MapBody pitWalk;
        pitWalk.feet = mapQToGame(300, 0, 0);
        guarded(pitWalk, 1, 0, 2.0f);
        T("stops_before_pit", !arena.inLethalZone(pitWalk.feet) && qx(pitWalk.feet) > 440.0f && qx(pitWalk.feet) < 500.0f);
        MapBody rim;
        rim.feet = mapQToGame(-900, 0, 0);
        guarded(rim, -1, 0, 2.0f);
        T("stops_at_map_edge", rim.grounded && qx(rim.feet) < -980.0f && near(qz(rim.feet), 0.0f, 0.2f));
        const float y0 = qy(rim.feet);
        guarded(rim, -0.7f, 0.7f, 0.5f);
        T("slides_along_edge", rim.grounded && qy(rim.feet) < y0 - 200.0f);
        MapBody free;
        free.feet = mapQToGame(-900, 0, 0);
        walk(c, free, -1, 0, 2.0f);
        T("unguarded_falls", !free.grounded && qz(free.feet) < -100.0f);
        MapBody ledge;
        ledge.feet = mapQToGame(-150, 150, 40);
        guarded(ledge, 0, 1, 0.5f);
        T("steps_down_to_lower_floor", near(qz(ledge.feet), 0.0f, 0.2f) && qy(ledge.feet) < 90.0f);
        // Down onto a 100 u wide step in the void, far too fast for it.
        {
            BspData sd;
            addBox(sd, -200, -100, 0, 0, 100, 64);
            addBox(sd, 0, -100, -300, 100, 100, -200);
            sd.spawnPointsQ.push_back({{-100, 0, 100}});
            const float vq[2][3] = {{-200, -100, -300}, {100, 100, 64}};
            for (auto& v : vq) {
                float row[10] = {v[0], v[2], -v[1], 0, 1, 0, 0, 0, 0, 0};
                sd.verts.insert(sd.verts.end(), row, row + 10);
            }
            MapArena step;
            step.initFromData(sd);
            auto fall = [&](bool guard) {
                MapBody b;
                b.feet = mapQToGame(-100, 0, 64);
                bool off = false;
                for (int i = 0; i < 120; i++) {
                    float dx = 36.0f / 60.0f, dz = 0.0f;
                    const bool was = b.grounded;
                    if (guard) step.guardEdge(b, dx, dz, off);
                    step.collision().move(b, dx, dz, 1.0f / 60.0f, false, 7.5f, 20.0f);
                    off = !b.grounded && (off || was);
                }
                return b;
            };
            T("falls_onto_lower_step", fall(true).grounded && near(qz(fall(true).feet), -200.0f, 0.3f));
            T("unguarded_flies_past_step", !fall(false).grounded);
        }
        MapBody mid;
        mid.feet = mapQToGame(0, 0, 0);
        walk(c, mid, 0, 0, 0.1f);
        T("safe_ground_not_at_edge", arena.safeGround(mid) && !arena.safeGround(rim) && !arena.safeGround(free));
    }

    printf("\n[Settle / Spawns]\n");
    Vec3 f = mapQToGame(0, 0, 70);
    T("settle_drops_to_floor", c.settle(f) && near(qz(f), 0.0f, 0.2f));
    T("spawns_on_floor_camera_dropped",
      arena.spawns().size() == 2 && near(qz(arena.spawns()[0]), 0.0f, 0.2f));
    Vec3 far = arena.botSpawn(mapQToGame(0, 0, 0), 0);
    T("bot_spawn_prefers_far", near(qx(far), -600.0f, 1.0f));
    {
        // Open floor, x/y -2000..2000 Q (62.5 u): the deathmatch spawns
        // all in view within 20 u of the middle, team spawns farther out.
        BspData o;
        addBox(o, -2000, -2000, -64, 2000, 2000, 0);
        addBox(o, 1100, -2000, 0, 1132, 2000, 256);      // wall: hides x > 1132
        o.spawnPointsQ.push_back({{300, 0, 40}});        // 9.4 u, in view
        o.spawnPointsQ.push_back({{-400, 0, 40}});       // 12.5 u, in view
        o.teamSpawnPointsQ.push_back({{0, 900, 40}});    // 28 u, in view
        o.teamSpawnPointsQ.push_back({{1300, 0, 40}});   // 40.6 u, behind the wall
        o.teamSpawnPointsQ.push_back({{0, 400, 40}});    // 12.5 u, in view: never
        o.teamSpawnPointsQ.push_back({{-1800, 0, 40}});  // 56 u
        MapArena open;
        T("open_map_init", open.initFromData(o));
        const Vec3 mid = mapQToGame(0, 0, 0);
        bool noneClose = true, usedTeam = true;
        for (int i = 0; i < 8; i++) {
            const Vec3 b = open.botSpawn(mid, i);
            noneClose &= std::hypot(b.x - mid.x, b.z - mid.z) > MapArena::kExposedSpawnDist;
            usedTeam &= std::fabs(qx(b) - 300.0f) > 64.0f && std::fabs(qx(b) + 400.0f) > 64.0f;
        }
        T("all_dm_spawns_exposed_uses_team_spawns", usedTeam && noneClose);
        T("team_fallback_nearest_first", near(qy(open.botSpawn(mid, 0)), 900.0f, 1.0f));
        // A player far east, behind the wall: the deathmatch spawns are
        // out of view and far, so they are used as before.
        const Vec3 east = mapQToGame(1600, 0, 0);
        const Vec3 b0 = open.botSpawn(east, 0);
        T("dm_spawns_when_free", near(qx(b0), -400.0f, 1.0f));
        T("player_start_never_a_team_spawn", open.spawns().size() == 2);
    }
    T("extent_covers_map", arena.extent() >= 1000.0f / 32.0f);

    printf("\n[Movement]\n");
    MapBody body;
    body.feet = mapQToGame(100, 0, 0);
    walk(c, body, 1.0f, 0.0f, 1.0f);  // east into the wall
    T("wall_stops_body", near(qx(body.feet), 200.0f - MapCollision::kHalfWidthQ, 0.5f));
    T("stays_grounded_at_wall", body.grounded && near(qz(body.feet), 0.0f, 0.2f));

    body = MapBody();
    body.feet = mapQToGame(100, 0, 0);
    walk(c, body, 0.7071f, -0.7071f, 1.0f);  // diagonal into the wall: slides north
    T("slides_along_wall", near(qx(body.feet), 185.0f, 0.5f) && qy(body.feet) > 100.0f);

    body = MapBody();
    body.feet = mapQToGame(-40, 0, 0);
    walk(c, body, -1.0f, 0.0f, 0.5f);  // west onto the 16 u step
    T("climbs_stair_step", qx(body.feet) < -110.0f && near(qz(body.feet), 16.0f, 0.3f));

    body = MapBody();
    body.feet = mapQToGame(-150, 60, 0);
    walk(c, body, 0.0f, -1.0f, 0.5f);  // north (-z game) into the 40 u block
    T("high_block_not_climbed",
      near(qy(body.feet), 100.0f - MapCollision::kHalfWidthQ, 0.5f) && near(qz(body.feet), 0.0f, 0.3f));

    body = MapBody();
    body.feet = mapQToGame(0, 0, 160);
    body.placed = true;  // start mid-air on purpose
    walk(c, body, 0.0f, 0.0f, 1.5f);
    T("gravity_lands_on_floor", body.grounded && near(qz(body.feet), 0.0f, 0.2f));

    body = MapBody();
    body.feet = mapQToGame(0, 0, 0);
    const float dt = 1.0f / 60.0f;
    c.move(body, 0, 0, dt, false, 7.5f, 20.0f);
    c.move(body, 0, 0, dt, true, 7.5f, 20.0f);
    float peak = 0.0f;
    for (int i = 0; i < 120; i++) {
        c.move(body, 0, 0, dt, false, 7.5f, 20.0f);
        peak = std::max(peak, qz(body.feet));
    }
    // Q3: 270 u/s jump at 800 u/s^2 peaks at ~45 u; 7.5 / 20 game units match.
    T("jump_peaks_like_q3", peak > 40.0f && peak < 50.0f);
    T("jump_lands_again", body.grounded && near(qz(body.feet), 0.0f, 0.2f));

    body = MapBody();
    body.feet = mapQToGame(-150, 0, 16);  // on the step
    walk(c, body, 1.0f, 0.0f, 0.5f);      // walk east off it
    T("steps_down_without_airtime", body.grounded && near(qz(body.feet), 0.0f, 0.2f));

    printf("\n=== Map Arena tests: %d passed, %d failed ===\n", passed, failed);
    return failed ? 1 : 0;
}
