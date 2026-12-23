// test_map_nav.cpp - MapNav (walk graph + A*) on a synthetic BspData.
// CPU-only: no GL, no pk3s.
#define STB_IMAGE_IMPLEMENTATION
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

static void addBox(BspData& d, float x0, float y0, float z0, float x1, float y1, float z1) {
    int first = (int)d.brushSides.size();
    const float pl[6][4] = {{-1, 0, 0, -x0}, {1, 0, 0, x1}, {0, -1, 0, -y0},
                            {0, 1, 0, y1},   {0, 0, -1, -z0}, {0, 0, 1, z1}};
    for (auto& p : pl) {
        d.planes.push_back({{p[0], p[1], p[2]}, p[3]});
        d.brushSides.push_back({(int)d.planes.size() - 1});
    }
    d.solidBrushes.push_back({first, 6, 0, false});
}

// Q3 layout (z up), arena x/y -640..640 with outer walls:
// - divider x 0..32 from the south wall up to y 448: west <-> east only
//   through the 6-unit gap at the north end (y 448..640)
// - platform P x -480..-352, y -640..-480, top 48 (1.5 units), with two
//   16-unit steps on its east side; its north face is a 48 u wall, so
//   from the north it can only be left (drop), not climbed
// - sealed room interior x 384..576, y 192..384 with its own spawn
static BspData makeMap() {
    BspData d;
    addBox(d, -640, -640, -64, 640, 640, 0);       // floor
    addBox(d, -672, -672, 0, 672, -640, 256);      // south wall
    addBox(d, -672, 640, 0, 672, 672, 256);        // north wall
    addBox(d, -672, -640, 0, -640, 640, 256);      // west wall
    addBox(d, 640, -640, 0, 672, 640, 256);        // east wall
    addBox(d, 0, -640, 0, 32, 448, 256);           // divider
    addBox(d, -480, -640, 0, -352, -480, 48);      // platform P
    addBox(d, -352, -640, 0, -320, -480, 32);      // step 2
    addBox(d, -320, -640, 0, -288, -480, 16);      // step 1
    addBox(d, 352, 160, 0, 608, 192, 256);         // room south wall
    addBox(d, 352, 384, 0, 608, 416, 256);         // room north wall
    addBox(d, 352, 192, 0, 384, 384, 256);         // room west wall
    addBox(d, 576, 192, 0, 608, 384, 256);         // room east wall
    d.spawnPointsQ.push_back({{-320, -320, 40}});  // west
    d.spawnPointsQ.push_back({{320, -320, 40}});   // east
    d.spawnPointsQ.push_back({{480, 288, 40}});    // inside the sealed room
    const float vq[2][3] = {{-672, -672, 0}, {672, 672, 0}};
    for (auto& v : vq) {
        float row[10] = {v[0], v[2], -v[1], 0, 1, 0, 0, 0, 0, 0};
        d.verts.insert(d.verts.end(), row, row + 10);
    }
    return d;
}

static Vec3 q(float x, float y, float z) { return mapQToGame(x, y, z); }
static float qX(const Vec3& g) { return g.x * 32.0f; }
static float qY(const Vec3& g) { return -g.z * 32.0f; }

static bool connected(const Vec3& start, const std::vector<Vec3>& path) {
    Vec3 prev = start;
    for (const Vec3& w : path) {
        float dx = w.x - prev.x, dz = w.z - prev.z;
        if (std::sqrt(dx * dx + dz * dz) > 1.5f) return false;  // lattice step is 1 or 1.41
        prev = w;
    }
    return true;
}

// Two halves split by a full wall (no gap): only the west half has a
// spawn. A teleporter in the west half sends you to the east half.
// Q3: arena x/y -640..640, wall x 0..32 the whole way; trigger x
// -300..-260, y -20..20, z 0..64; exit (320, 0, 64) facing west (180).
static BspData makeSplitMap(bool withTeleporter) {
    BspData d;
    addBox(d, -640, -640, -64, 640, 640, 0);       // floor
    addBox(d, -672, -672, 0, 672, -640, 256);      // south wall
    addBox(d, -672, 640, 0, 672, 672, 256);        // north wall
    addBox(d, -672, -640, 0, -640, 640, 256);      // west wall
    addBox(d, 640, -640, 0, 672, 640, 256);        // east wall
    addBox(d, 0, -640, 0, 32, 640, 256);           // full divider
    d.spawnPointsQ.push_back({{-480, 0, 40}});     // west only
    if (withTeleporter) {
        BspData::Teleporter tp;
        const float mins[3] = {-300, -20, 0}, maxs[3] = {-260, 20, 64}, dest[3] = {320, 0, 64};
        for (int a = 0; a < 3; a++) { tp.minsQ[a] = mins[a]; tp.maxsQ[a] = maxs[a]; tp.destQ[a] = dest[a]; }
        tp.destYawDeg = 180.0f;
        d.teleporters.push_back(tp);
    }
    const float vq[2][3] = {{-672, -672, 0}, {672, 672, 0}};
    for (auto& v : vq) {
        float row[10] = {v[0], v[2], -v[1], 0, 1, 0, 0, 0, 0, 0};
        d.verts.insert(d.verts.end(), row, row + 10);
    }
    return d;
}

// West half with the spawn, a full divider at x 0..32 (256 high), and a
// jump pad on the west floor aimed over it. kind 0: on the floor;
// 1: on a 48 u block (too high to walk onto); 2: a thin trigger just
// under the floor's surface (as on some OA maps).
static BspData makePadMap(int kind) {
    BspData d = makeSplitMap(false);
    BspData::JumpPad jp;
    float mins[3] = {-200, -20, 0}, maxs[3] = {-160, 20, 16};
    if (kind == 1) {
        addBox(d, -208, -28, 0, -152, 28, 48);  // the block
        mins[2] = 48; maxs[2] = 64;
    } else if (kind == 2) {
        mins[2] = -8; maxs[2] = -4;
    } else if (kind == 3) {
        addBox(d, -172, -28, 64, -100, 28, 80);  // a low slab over the trigger's east edge
    }
    const float target[3] = {0, 0, 400};
    for (int a = 0; a < 3; a++) { jp.minsQ[a] = mins[a]; jp.maxsQ[a] = maxs[a]; jp.targetQ[a] = target[a]; }
    d.jumpPads.push_back(jp);
    return d;
}

// Walks a bot along the graph to `goal` as bots.cpp does (no steering in
// a pad flight or leap, re-plan on launch and landing). True if it got
// there. leaps (optional) counts the leaps it made.
static bool botWalk(const MapArena& arena, MapBody& bot, const Vec3& goal, bool& launched,
                    float speed = 3.5f, int* leaps = nullptr) {
    NavAgent ag;
    const float dt = 1.0f / 60.0f;
    for (int f = 0; f < 60 * 30; f++) {
        NavLeap lp;
        Vec3 s = arena.nav().steer(arena.collision(), ag, bot.feet, goal, true, dt, &lp);
        float sx = s.x - bot.feet.x, sz = s.z - bot.feet.z, sd = std::sqrt(sx * sx + sz * sz);
        float dx = 0, dz = 0;
        if (sd > 1e-4f) { dx = sx / sd * speed * dt; dz = sz / sd * speed * dt; }
        if (lp.go && bot.grounded && !bot.launched) {
            MapNav::startLeap(bot, lp);
            if (leaps) (*leaps)++;
        }
        const bool flying = bot.launched;
        if (flying) dx = dz = 0.0f;
        arena.collision().move(bot, dx, dz, dt, false, JUMP_VELOCITY, PLAYER_GRAVITY);
        if (arena.jumpPad(bot, true)) { launched = true; ag = NavAgent(); }
        else if (flying && !bot.launched) ag = NavAgent();
        float ex = bot.feet.x - goal.x, ez = bot.feet.z - goal.z;
        if (std::sqrt(ex * ex + ez * ez) < 1.0f && std::fabs(bot.feet.y - goal.y) < 0.5f) return true;
    }
    return false;
}

// Leaps (see map_nav.h). Q3 layout: floor x -640..640, y -256..256
// at z 0, walls round it, spawn at (-480, 0). Pieces, west to east:
// - ledge L x -320..-192, 40 high (above a stair step, below a jump:
//   only a leap gets on it), sealed on its other three sides by walls
// - wall W x -64..-32, 256 high across the whole width, with a gap: none
//   (the east is reached over the gap below)
// For the gap: the floor stops at x 128 and starts again at x 224 (a
// 3-unit gap over a pit under killY), east floor x 224..640.
static BspData makeLeapMap() {
    BspData d;
    addBox(d, -640, -256, -64, 128, 256, 0);       // west floor
    addBox(d, 224, -256, -64, 640, 256, 0);        // east floor (over the gap)
    addBox(d, -672, -288, -64, 672, -256, 256);    // south wall
    addBox(d, -672, 256, -64, 672, 288, 256);      // north wall
    addBox(d, -672, -256, -64, -640, 256, 256);    // west wall
    addBox(d, 640, -256, -64, 672, 256, 256);      // east wall
    addBox(d, -320, -64, 0, -192, 64, 40);         // ledge L
    addBox(d, -320, 64, 0, -192, 96, 160);         // L's north wall
    addBox(d, -320, -96, 0, -192, -64, 160);       // L's south wall
    addBox(d, -192, -96, 0, -160, 96, 160);        // L's east wall
    d.spawnPointsQ.push_back({{-480, 0, 40}});
    const float vq[2][3] = {{-672, -672, -400}, {672, 672, 0}};  // pit bottom: killY far below
    for (auto& v : vq) {
        float row[10] = {v[0], v[2], -v[1], 0, 1, 0, 0, 0, 0, 0};
        d.verts.insert(d.verts.end(), row, row + 10);
    }
    return d;
}

// A step (8 high) under a low ceiling (66 above the floor: 10 u of
// room over a standing body, less than a full 18 u step lift).
static void testLowCeilingStep() {
    printf("\n[Low ceiling step]\n");
    BspData d;
    addBox(d, -256, -256, -64, 256, 256, 0);     // floor
    addBox(d, 0, -256, 0, 256, 256, 8);          // the step, x 0..256
    addBox(d, -256, -256, 66, 256, 256, 128);    // the ceiling
    MapCollision col;
    col.build(d);
    for (float step : {0.2f, 0.05f, 0.02f}) {
        MapBody b;
        b.feet = mapQToGame(-64, 0, 0);
        b.placed = true;
        b.grounded = true;
        for (int i = 0; i < (int)(4.0f / step); i++)
            col.move(b, step, 0.0f, 1.0f / 60.0f, false, JUMP_VELOCITY, PLAYER_GRAVITY);
        char name[64];
        snprintf(name, sizeof name, "steps_up_under_low_ceiling_move_%.2f", step);
        T(name, b.feet.x * 32.0f > 32.0f && std::fabs(b.feet.y * 32.0f - 8.0f) < 0.5f);
    }
}

static void addLiquid(BspData& d, float x0, float y0, float z0, float x1, float y1, float z1, int contents) {
    addBox(d, x0, y0, z0, x1, y1, z1);
    BspData::BrushSolid b = d.solidBrushes.back();
    d.solidBrushes.pop_back();
    d.liquidBrushes.push_back({b.firstSide, b.numSides, 0, contents});
}

// West and east floors (top 0) split by a water trench x -128..128 the
// whole length (bottom -160, surface -16: a floating body's feet are 52
// under the lip); a lava pit x -512..-384, y -128..128 in the west floor.
static BspData makeLiquidMap() {
    BspData d;
    addBox(d, -672, -672, -64, 672, -640, 256);  // south wall
    addBox(d, -672, 640, -64, 672, 672, 256);    // north wall
    addBox(d, -672, -640, -64, -640, 640, 256);  // west wall
    addBox(d, 640, -640, -64, 672, 640, 256);    // east wall
    addBox(d, -640, -640, -224, 640, 640, -160);  // trench and pit bottom
    addBox(d, 128, -640, -160, 640, 640, 0);       // east floor
    addBox(d, -384, -640, -160, -128, 640, 0);     // west floor east of the pit
    addBox(d, -640, -640, -160, -512, 640, 0);     // west floor west of it
    addBox(d, -512, -640, -160, -384, -128, 0);    // south of the pit
    addBox(d, -512, 128, -160, -384, 640, 0);      // north of it
    addLiquid(d, -128, -640, -160, 128, 640, -16, MapCollision::kWater);
    addLiquid(d, -512, -128, -160, -384, 128, -16, MapCollision::kLava);
    d.spawnPointsQ.push_back({{-256, -320, 40}});  // west
    d.spawnPointsQ.push_back({{384, -320, 40}});   // east
    const float vq[2][3] = {{-672, -672, -224}, {672, 672, 256}};
    for (auto& v : vq) {
        float row[10] = {v[0], v[2], -v[1], 0, 1, 0, 0, 0, 0, 0};
        d.verts.insert(d.verts.end(), row, row + 10);
    }
    return d;
}

static void testLiquids() {
    printf("\n[Liquids]\n");
    MapArena arena;
    T("liquid_map_loaded", arena.initFromData(makeLiquidMap()));
    const MapCollision& col = arena.collision();
    const MapNav& nav = arena.nav();
    T("liquid_brushes_loaded", col.liquidCount() == 2);
    int kind = -1;
    T("dry_floor_level_0", col.waterLevel(q(256, 0, 0), &kind) == 0 && kind == 0);
    T("trench_bottom_level_3", col.waterLevel(q(0, 0, -160), &kind) == 3 && kind == MapCollision::kWater);
    T("float_height_level_2", col.waterLevel(q(0, 0, -52)) == 2);
    T("lava_kind", col.waterLevel(q(-448, 0, -160), &kind) == 3 && kind == MapCollision::kLava &&
                   col.harmfulLiquid(q(-448, 0, -160)));

    // Swimming: off the floor, up to the float height; not swimming up
    // (the player without the jump key), down again. On the bottom a body
    // walks (underwater stairs and tunnels).
    MapBody bottom;
    bottom.feet = q(0, 0, -160);
    bottom.placed = true;
    bottom.grounded = true;
    for (int i = 0; i < 60; i++) col.move(bottom, 0, 0, 1.0f / 60.0f, false, JUMP_VELOCITY, PLAYER_GRAVITY);
    T("walks_on_the_bottom", bottom.grounded && !bottom.floating && std::fabs(bottom.feet.y * 32.0f + 160.0f) < 0.5f);
    MapBody b;
    b.feet = q(0, 0, -120);
    b.placed = true;
    for (int i = 0; i < 60 * 3; i++) col.move(b, 0, 0, 1.0f / 60.0f, false, JUMP_VELOCITY, PLAYER_GRAVITY);
    T("swims_up_to_float_height", b.floating && b.grounded && std::fabs(b.feet.y * 32.0f + 52.0f) < 0.5f);
    b.swimUp = false;
    for (int i = 0; i < 60 * 5; i++) col.move(b, 0, 0, 1.0f / 60.0f, false, JUMP_VELOCITY, PLAYER_GRAVITY);
    T("sinks_without_swim_up", !b.floating && b.grounded && std::fabs(b.feet.y * 32.0f + 160.0f) < 0.5f);
    // Falling in from the lip: caught at the float height.
    MapBody fall;
    fall.feet = q(0, 0, 64);
    fall.placed = true;
    for (int i = 0; i < 60 * 3; i++) col.move(fall, 0, 0, 1.0f / 60.0f, false, JUMP_VELOCITY, PLAYER_GRAVITY);
    T("falls_in_and_floats", fall.floating && std::fabs(fall.feet.y * 32.0f + 52.0f) < 0.5f);
    // Swim-up pressed waist deep, above the float height (feet 30 under the
    // surface, not 36): settles onto it instead of bobbing over it, so
    // it can climb out with the key still held (ps37ctf's pools).
    MapBody bob;
    bob.placed = true;
    bob.feet = q(0, 0, -46);
    for (int i = 0; i < 180; i++) col.move(bob, 0, 0, 1.0f / 60.0f, false, JUMP_VELOCITY, PLAYER_GRAVITY);
    T("settles_down_to_float_height", bob.floating && std::fabs(bob.feet.y * 32.0f + 52.0f) < 0.5f);
    // Floating against the trench wall: climbs out onto the east floor.
    MapBody out = fall;
    for (int i = 0; i < 60 * 4; i++) col.move(out, 3.0f / 60.0f, 0, 1.0f / 60.0f, false, JUMP_VELOCITY, PLAYER_GRAVITY);
    T("climbs_out_of_the_water", !out.floating && out.grounded && qX(out.feet) > 140.0f &&
                                 std::fabs(out.feet.y) < 0.05f);
    // A dry body (not swimming up) at the wall stays in.
    MapBody stay = fall;
    stay.swimUp = false;
    stay.floating = false;
    for (int i = 0; i < 60; i++) col.move(stay, 3.0f / 60.0f, 0, 1.0f / 60.0f, false, JUMP_VELOCITY, PLAYER_GRAVITY);
    T("no_climb_out_while_sinking", qX(stay.feet) < 128.0f);

    // Graph: float nodes over the trench, none in the lava, east reached.
    const int swim = nav.nearestNode(q(0, 0, -52), 0.5f, 0);
    T("float_node_in_the_trench", swim >= 0 && std::fabs(nav.node(swim).feet.y * 32.0f + 52.0f) < 0.5f);
    bool lavaNode = false;
    for (int n = 0; n < nav.nodeCount(); n++) lavaNode |= col.harmfulLiquid(nav.node(n).feet);
    T("no_node_in_lava", !lavaNode);
    const int west = nav.nearestNode(q(-256, -320, 0)), east = nav.nearestNode(q(384, -320, 0));
    std::vector<Vec3> path;
    T("east_reached_across_the_water", west >= 0 && east >= 0 && nav.findPath(west, east, path));
    MapBody bot;
    bot.feet = nav.node(west).feet;
    bot.placed = true;
    bot.grounded = true;
    bool launched = false;
    T("bot_swims_across_and_climbs_out", east >= 0 && botWalk(arena, bot, nav.node(east).feet, launched) &&
                                         std::fabs(bot.feet.y) < 0.05f);
}

// Unstick hop: a bot the watchdog found stuck below its next waypoint,
// a little higher and near (a step proven from the cell center, the bot
// a few units lower beside it), is given a hop toward it; not when it is
// not stuck, the waypoint is level or far, and not twice in a row.
static void testUnstickHop(const MapArena& arena) {
    printf("\n[Unstick hop]\n");
    const MapNav& nav = arena.nav();
    const Vec3 feet = q(-320, -320, 0);
    const Vec3 goal = q(-320, 320, 0);
    auto stuckAgent = [&](const Vec3& w, int stuck) {
        NavAgent a;
        a.path = {w};
        a.leap = {0.0f};
        a.portal = {-1};
        a.goal = goal;
        a.repath = 10.0f;
        a.directT = 10.0f;
        a.stuckT = 0.0f;
        a.stuckPos = feet;
        a.stuckCount = stuck;
        return a;
    };
    const float dt = 1.0f / 60.0f;
    const Vec3 up = feet + Vec3(0.0f, 0.55f, 1.0f);
    NavAgent a = stuckAgent(up, 1);
    NavLeap lp;
    nav.steer(arena.collision(), a, feet, goal, true, dt, &lp);
    T("stuck_below_a_step_hops", lp.go && std::fabs(lp.vz - 1.0f / MapNav::kHopTime) < 0.01f &&
                                 std::fabs(lp.vx) < 0.01f);
    NavLeap again;
    nav.steer(arena.collision(), a, feet, goal, true, dt, &again);
    T("no_second_hop_right_away", !again.go);
    NavAgent moving = stuckAgent(up, 0);
    NavLeap m;
    nav.steer(arena.collision(), moving, feet, goal, true, dt, &m);
    T("no_hop_when_not_stuck", !m.go);
    NavAgent level = stuckAgent(feet + Vec3(0.0f, 0.0f, 1.0f), 1);
    NavLeap l;
    nav.steer(arena.collision(), level, feet, goal, true, dt, &l);
    T("no_hop_to_a_level_waypoint", !l.go);
    NavAgent far = stuckAgent(feet + Vec3(0.0f, 0.55f, 3.0f), 1);
    NavLeap f;
    nav.steer(arena.collision(), far, feet, goal, true, dt, &f);
    T("no_hop_to_a_far_waypoint", !f.go);
}

// Down across a gap: a west floor 48 high (1.5 u) ending at x 128, the
// east floor at 0 from x 224 (3 u over a pit). oa_dm7's channel had its
// only way out like that, and the graph took leaps across a gap only when
// they landed less than 0.6 lower.
static void testDownLeap() {
    printf("\n[Leap down across a gap]\n");
    BspData d;
    addBox(d, -640, -256, -64, 128, 256, 48);      // high west floor
    addBox(d, 224, -256, -64, 640, 256, 0);        // low east floor
    addBox(d, -672, -288, -64, 672, -256, 256);    // south wall
    addBox(d, -672, 256, -64, 672, 288, 256);      // north wall
    addBox(d, -672, -256, -64, -640, 256, 256);    // west wall
    addBox(d, 640, -256, -64, 672, 256, 256);      // east wall
    d.spawnPointsQ.push_back({{-480, 0, 88}});
    const float vq[2][3] = {{-672, -672, -400}, {672, 672, 0}};
    for (auto& v : vq) {
        float row[10] = {v[0], v[2], -v[1], 0, 1, 0, 0, 0, 0, 0};
        d.verts.insert(d.verts.end(), row, row + 10);
    }
    MapArena arena;
    arena.initFromData(d);
    const MapNav& nav = arena.nav();
    const int west = nav.nearestNode(q(-480, 0, 48), 0.5f);
    const int east = nav.nearestNode(q(480, 0, 0), 0.5f);
    std::vector<Vec3> path;
    std::vector<float> leaps;
    const bool ok = west >= 0 && east >= 0 && nav.findPath(west, east, path, &leaps);
    int nLeaps = 0;
    for (float t : leaps) nLeaps += t > 0.0f;
    T("path_down_across_the_gap", ok && nLeaps == 1);
    MapBody b;
    b.feet = q(-480, 0, 48);
    b.placed = true;
    b.grounded = true;
    bool pad = false;
    int n = 0;
    T("bot_leaps_down_across_the_gap", east >= 0 && botWalk(arena, b, nav.node(east).feet, pad, 3.5f, &n) && n >= 1 &&
                                           b.feet.y > arena.killY());
}

static void testLeaps() {
    printf("\n[Leaps]\n");
    BspData d = makeLeapMap();
    MapArena arena;
    arena.initFromData(d);
    const MapNav& nav = arena.nav();
    T("leap_edges_built", nav.leapEdgeCount() > 0);
    const int top = nav.nearestNode(q(-256, 0, 40), 0.5f);
    const int east = nav.nearestNode(q(480, 0, 0), 0.5f);
    T("ledge_on_the_graph", top >= 0 && std::fabs(nav.node(top).feet.y - 1.25f) < 0.05f);
    T("far_side_of_the_gap_on_the_graph", east >= 0);
    const int west = nav.nearestNode(q(-480, 0, 0), 0.5f);
    std::vector<Vec3> path;
    std::vector<float> leaps;
    bool ok = west >= 0 && top >= 0 && nav.findPath(west, top, path, &leaps);
    int nLeaps = 0;
    for (float t : leaps) nLeaps += t > 0.0f;
    T("path_up_the_ledge_has_one_leap", ok && leaps.size() == path.size() && nLeaps == 1);
    // Walking only (as before leaps): the ledge is cut off.
    bool walkOnly = true;
    for (int i = 0; i < nav.nodeCount() && walkOnly; i++) {
        const MapNav::Edge* e = nav.edgesOf(i);
        for (int k = 0; k < nav.node(i).edgeCount; k++)
            if (e[k].to == top && e[k].leapT <= 0.0f && nav.node(i).feet.y < 1.0f) walkOnly = false;
    }
    T("no_walk_edge_up_the_ledge", walkOnly);

    // Bots at their real speeds (tank 1.5 .. flanker 5) leap up and across.
    for (float speed : {1.5f, 3.5f, 5.0f}) {
        MapBody b;
        b.feet = q(-480, 0, 0);
        b.placed = true;
        b.grounded = true;
        bool pad = false;
        int n = 0;
        char name[64];
        snprintf(name, sizeof name, "bot_leaps_onto_the_ledge_speed_%.1f", speed);
        T(name, botWalk(arena, b, nav.node(top).feet, pad, speed, &n) && n >= 1);
        MapBody c;
        c.feet = q(-480, 0, 0);
        c.placed = true;
        c.grounded = true;
        n = 0;
        snprintf(name, sizeof name, "bot_leaps_the_gap_speed_%.1f", speed);
        T(name, botWalk(arena, c, nav.node(east).feet, pad, speed, &n) && n >= 1 &&
                 c.feet.y > arena.killY());
    }
    // steer() asks for the leap only at its start, with a velocity that
    // lands on the waypoint in the edge's flight time.
    NavAgent ag;
    NavLeap lp;
    MapBody b;
    b.feet = q(-480, 0, 0);
    b.placed = true;
    b.grounded = true;
    nav.steer(arena.collision(), ag, b.feet, nav.node(top).feet, true, 1.0f / 60.0f, &lp);
    T("no_leap_far_from_its_start", !lp.go);
}

static void testJumpPads() {
    printf("\n[Jump pads]\n");
    // Q3 AimAtTarget: the top of the arc is at the target.
    Vec3 vel;
    T("pad_velocity", MapArena::padVelocity(Vec3(0, 0, 0), Vec3(3, 5, -4), 20.0f, vel) &&
                      std::fabs(vel.y * vel.y / (2 * 20.0f) - 5.0f) < 1e-3f &&
                      std::fabs(vel.x * vel.y / 20.0f - 3.0f) < 1e-3f &&
                      std::fabs(vel.z * vel.y / 20.0f + 4.0f) < 1e-3f);
    T("pad_aimed_down_rejected", !MapArena::padVelocity(Vec3(0, 5, 0), Vec3(3, 4, 0), 20.0f, vel));

    MapArena arena;
    T("init_with_pad", arena.initFromData(makePadMap(0)));
    T("pad_loaded", arena.jumpPads().size() == 1);
    if (arena.jumpPads().size() != 1) return;
    const MapJumpPad& p = arena.jumpPads()[0];
    // The flight from the center clears the divider and comes down east.
    T("pad_lands_east_of_divider", qX(p.land) > 40.0f && std::fabs(p.land.y) < 0.05f && p.flightTime > 1.0f);
    const Vec3 eastPoint = q(320, 0, 0);
    const int eastNode = arena.nav().nearestNode(eastPoint);
    T("east_half_reached_over_the_pad", eastNode >= 0);

    // jumpPad(): launches a body touching the trigger, once per climb.
    MapBody b;
    b.feet = q(-165, 10, 0);  // near the trigger's edge
    b.placed = true;
    b.grounded = true;
    T("pad_launches", arena.jumpPad(b) && b.launched && !b.grounded && b.vy > 10.0f && b.vx > 0.0f);
    const float vy = b.vy;
    b.vy = vy * 0.5f;
    T("no_relaunch_while_rising", !arena.jumpPad(b) && b.vy == vy * 0.5f);
    MapBody away;
    away.feet = q(-480, 0, 0);
    away.placed = true;
    T("no_launch_away_from_pad", !arena.jumpPad(away) && !away.launched);
    // Launched from the edge it still comes down at the landing spot.
    b.vy = vy;
    for (int f = 0; f < 600 && b.launched; f++)
        arena.collision().move(b, 0, 0, 1.0f / 60.0f, false, JUMP_VELOCITY, PLAYER_GRAVITY);
    float lx = b.feet.x - p.land.x, lz = b.feet.z - p.land.z;
    T("edge_launch_lands_at_landing_spot", !b.launched && b.grounded && std::sqrt(lx * lx + lz * lz) < 0.6f);

    // Falling through a trigger in a pad's flight: a player is thrown
    // on (Q3), a bot comes down where its edge was proven (czest1tourney).
    MapBody fall;
    fall.feet = q(-180, 0, 8);
    fall.placed = true;
    fall.launched = true;
    fall.vy = -5.0f;
    MapBody fallBot = fall;
    T("player_falling_through_is_thrown", arena.jumpPad(fall));
    T("bot_falling_through_is_not", !arena.jumpPad(fallBot, true) && fallBot.vy == -5.0f);

    // A bot walking from the west spawn to the east half takes the pad.
    MapBody bot;
    bot.feet = arena.nav().node(arena.nav().nearestNode(q(-480, 0, 0))).feet;
    bot.placed = true;
    bot.grounded = true;
    bool launched = false;
    T("bot_takes_the_pad", eastNode >= 0 && botWalk(arena, bot, arena.nav().node(eastNode).feet, launched) &&
                           launched);

    // A pad on a block too high to walk onto is not on the bots' way.
    MapArena raised;
    raised.initFromData(makePadMap(1));
    T("raised_pad_loaded", raised.jumpPads().size() == 1);
    T("raised_pad_not_walked_onto", raised.nav().nearestNode(eastPoint) < 0);

    // A bot touching the trigger under an overhang (kaos) is launched
    // from the center, where the column is clear; a player is not moved.
    MapArena over;
    over.initFromData(makePadMap(3));
    MapBody ob;
    ob.feet = q(-163, 0, 0);
    ob.placed = true;
    ob.grounded = true;
    MapBody op = ob;
    T("bot_under_overhang_launched_from_center", over.jumpPad(ob, true) && std::fabs(qX(ob.feet) + 180.0f) < 0.5f);
    T("player_under_overhang_not_moved", over.jumpPad(op) && std::fabs(qX(op.feet) + 163.0f) < 0.01f);
    MapBody clear;
    clear.feet = q(-163, 0, 0);
    clear.placed = true;
    clear.grounded = true;
    T("bot_without_overhang_not_moved", arena.jumpPad(clear, true) && std::fabs(qX(clear.feet) + 163.0f) < 0.01f);

    // A thin trigger just under the floor still launches a body on it.
    MapArena sunken;
    sunken.initFromData(makePadMap(2));
    MapBody s;
    s.feet = q(-180, 0, 0);
    s.placed = true;
    s.grounded = true;
    T("sunken_trigger_launches", sunken.jumpPads().size() == 1 && sunken.jumpPad(s));

    // A pad that throws straight up (oacmpdm8, oa_dm7) next to a ledge
    // (x -140..-60, top 192) that only the pad reaches: a player steers
    // onto it in the air; a bot is given that drift, the player is not.
    BspData vd = makeSplitMap(false);
    addBox(vd, -140, -40, 0, -60, 40, 192);
    BspData::JumpPad vp;
    const float vmins[3] = {-200, -20, 0}, vmaxs[3] = {-160, 20, 16}, vtarget[3] = {-180, 0, 400};
    for (int a = 0; a < 3; a++) { vp.minsQ[a] = vmins[a]; vp.maxsQ[a] = vmaxs[a]; vp.targetQ[a] = vtarget[a]; }
    vd.jumpPads.push_back(vp);
    MapArena vert;
    vert.initFromData(vd);
    T("vertical_pad_loaded", vert.jumpPads().size() == 1);
    if (vert.jumpPads().size() != 1) return;
    const MapJumpPad& v = vert.jumpPads()[0];
    T("vertical_pad_lands_back_on_itself", std::fabs(v.land.y) < 0.05f && std::fabs(qX(v.land) + 180.0f) < 40.0f);
    T("vertical_pad_bots_land_on_the_ledge", std::fabs(v.botLand.y - 6.0f) < 0.05f && v.botFlightTime > 0.3f);
    const int ledge = vert.nav().nearestNode(q(-100, 0, 192), 0.5f);
    T("ledge_reached_over_the_vertical_pad", ledge >= 0);
    MapBody vb;
    vb.feet = q(-480, 0, 0);
    vb.placed = true;
    vb.grounded = true;
    bool vl = false;
    T("bot_rides_the_vertical_pad_onto_the_ledge",
      ledge >= 0 && botWalk(vert, vb, vert.nav().node(ledge).feet, vl) && vl);
    MapBody pl;  // the player's launch is the plain one: straight up
    pl.feet = q(-180, 0, 0);
    pl.placed = true;
    pl.grounded = true;
    T("player_launch_straight_up", vert.jumpPad(pl) && std::fabs(pl.vx) < 0.5f && std::fabs(pl.vz) < 0.5f);
    T("vertical_pad_with_ledge_launches_bots", !v.botWalksOver);

    // The same pad with no ledge in reach: every flight comes back down on
    // it, so bots walk over it (they bounced on it for good) and it is no
    // portal; a player is still thrown up.
    BspData nd = makeSplitMap(false);
    nd.jumpPads.push_back(vp);
    MapArena noLedge;
    noLedge.initFromData(nd);
    T("ledgeless_pad_loaded", noLedge.jumpPads().size() == 1);
    if (noLedge.jumpPads().size() != 1) return;
    T("ledgeless_pad_bots_walk_over", noLedge.jumpPads()[0].botWalksOver);
    MapBody nb;
    nb.feet = q(-180, 0, 0);
    nb.placed = true;
    nb.grounded = true;
    T("ledgeless_pad_does_not_launch_bots", !noLedge.jumpPad(nb, true));
    T("ledgeless_pad_launches_the_player", noLedge.jumpPad(nb));
    int padPortals = 0;
    for (int n = 0; n < noLedge.nav().nodeCount(); n++) padPortals += noLedge.nav().node(n).portal ? 1 : 0;
    T("ledgeless_pad_is_no_portal", padPortals == 0);
}

static void testItems() {
    printf("\n[Map items]\n");
    BspData d = makeSplitMap(false);
    auto add = [&](const char* cn, float x, float y, float z, bool suspended) {
        BspData::ItemSpawn is;
        is.classname = cn;
        is.originQ[0] = x; is.originQ[1] = y; is.originQ[2] = z;
        is.suspended = suspended;
        d.itemSpawns.push_back(is);
    };
    add("item_health", -400, 100, 40, false);     // drops to the floor
    add("weapon_railgun", -400, -100, 200, true); // floats
    add("item_armor_body", 2000, 0, 40, false);   // outside the map: no floor
    add("item_haste", -300, 0, 40, false);        // not a pickup here
    MapArena arena;
    arena.initFromData(d);
    T("items_loaded", arena.items().size() == 2);
    if (arena.items().size() != 2) return;
    const MapItems::Item& h = arena.items()[0];
    const MapItems::Item& w = arena.items()[1];
    T("health_on_floor", h.kind == MapItems::Kind::Health && std::fabs(h.pos.y) < 0.05f &&
                         std::fabs(qX(h.pos) + 400.0f) < 0.5f && std::fabs(qY(h.pos) - 100.0f) < 0.5f);
    T("suspended_weapon_floats", w.kind == MapItems::Kind::Weapon && std::fabs(w.pos.y * 32.0f - 185.0f) < 0.5f);
    T("items_start_available", h.available() && w.available());
}

static void testTeleporters() {
    printf("\n[Teleporters]\n");
    const float PI = 3.14159265f;
    // Q3 angle 0 = +x (east) = game yaw pi/2 (forward (1, 0)); 90 = +y
    // (north) = game -z = yaw 0; 180 = west = yaw -pi/2.
    T("yaw_east", std::fabs(MapArena::yawFromQ3Angle(0.0f) - PI / 2) < 1e-4f);
    T("yaw_north", std::fabs(MapArena::yawFromQ3Angle(90.0f)) < 1e-4f);
    T("yaw_west", std::fabs(MapArena::yawFromQ3Angle(180.0f) + PI / 2) < 1e-4f);

    MapArena plain;
    plain.initFromData(makeSplitMap(false));
    const Vec3 eastPoint = q(320, 0, 0);
    T("no_teleporter_east_unreachable", plain.nav().nearestNode(eastPoint) < 0);

    MapArena arena;
    T("init_with_teleporter", arena.initFromData(makeSplitMap(true)));
    T("teleporter_loaded", arena.teleporters().size() == 1);
    if (arena.teleporters().size() != 1) return;
    const MapTeleporter& tp = arena.teleporters()[0];
    // Exit settled on the floor (Q3 z 64 - 24 -> drops to z 0).
    T("exit_on_floor", std::fabs(qX(tp.dest) - 320.0f) < 0.5f && std::fabs(tp.dest.y) < 0.05f);
    T("exit_yaw", std::fabs(tp.destYaw + PI / 2) < 1e-4f);
    // The fill went through the teleporter: the east half is on the graph.
    const int eastNode = arena.nav().nearestNode(eastPoint);
    T("east_half_reached_through_teleporter", eastNode >= 0 &&
                                               arena.nav().nodeCount() > plain.nav().nodeCount());
    int portals = 0;
    for (int n = 0; n < arena.nav().nodeCount(); n++) {
        const auto& nd = arena.nav().node(n);
        if (nd.portal) portals += (nd.edgeCount == 1) ? 1 : 0;
    }
    T("portal_nodes_with_one_exit_edge", portals > 0);
    const int westNode = arena.nav().nearestNode(q(-480, 0, 0));
    std::vector<Vec3> path;
    T("path_west_to_east", westNode >= 0 && eastNode >= 0 &&
                           arena.nav().findPath(westNode, eastNode, path) && !path.empty());

    // teleport(): a body touching the trigger comes out at the exit.
    MapBody b;
    b.feet = q(-280, 0, 0);
    b.placed = true;
    b.vy = -3.0f;
    float yaw = 0.0f;
    T("teleport_moves_body", arena.teleport(b, &yaw) && std::fabs(qX(b.feet) - 320.0f) < 0.5f &&
                             b.vy == 0.0f && std::fabs(yaw + PI / 2) < 1e-4f);
    MapBody away;
    away.feet = q(-480, 0, 0);
    away.placed = true;
    T("no_teleport_away_from_trigger", !arena.teleport(away));

    // A bot walking the graph from the west spawn to the east half uses it
    // (steer + move + teleport, as bots.cpp does).
    MapBody bot;
    bot.feet = arena.nav().node(westNode).feet;
    bot.placed = true;
    bot.grounded = true;
    NavAgent ag;
    const Vec3 goal = arena.nav().node(eastNode).feet;
    bool teleported = false, arrived = false;
    const float dt = 1.0f / 60.0f;
    for (int f = 0; f < 60 * 30 && !arrived; f++) {
        Vec3 s = arena.nav().steer(arena.collision(), ag, bot.feet, goal, true, dt);
        float sx = s.x - bot.feet.x, sz = s.z - bot.feet.z, sd = std::sqrt(sx * sx + sz * sz);
        float dx = 0, dz = 0;
        if (sd > 1e-4f) { dx = sx / sd * 3.5f * dt; dz = sz / sd * 3.5f * dt; }
        arena.collision().move(bot, dx, dz, dt, false, 9.0f, 25.0f);
        if (arena.teleport(bot)) { teleported = true; ag = NavAgent(); }
        float ex = bot.feet.x - goal.x, ez = bot.feet.z - goal.z;
        arrived = std::sqrt(ex * ex + ez * ez) < 1.0f;
    }
    T("bot_walks_through_teleporter", teleported && arrived);

    // Portal nodes stay at the cell center the walk proved; a bot standing
    // there without touching the trigger (the cell only touches it with
    // the build's half-cell margin) is led on into it, not routed from
    // the nearest other node (oa_dm2: through the wall beside it).
    int side = -1;
    for (int n = 0; n < arena.nav().nodeCount() && side < 0; n++) {
        const auto& nd = arena.nav().node(n);
        if (nd.portal && !bodyTouches(tp.lo, tp.hi, nd.feet)) side = n;
    }
    T("portal_cell_beside_trigger_exists", side >= 0);
    if (side < 0) return;
    const auto& sn = arena.nav().node(side);
    const float fx = sn.feet.x - std::floor(sn.feet.x), fz = sn.feet.z - std::floor(sn.feet.z);
    T("portal_node_at_cell_center", std::fabs(fx - 0.5f) < 1e-3f && std::fabs(fz - 0.5f) < 1e-3f);
    T("portal_into_is_trigger_center", std::fabs(qX(sn.into) + 280.0f) < 0.5f && std::fabs(qY(sn.into)) < 0.5f);
    MapBody bs;
    bs.feet = sn.feet;
    bs.placed = true;
    bs.grounded = true;
    NavAgent as;
    bool in = false;
    for (int f = 0; f < 60 * 3 && !in; f++) {
        Vec3 s = arena.nav().steer(arena.collision(), as, bs.feet, goal, true, dt);
        float sx = s.x - bs.feet.x, sz = s.z - bs.feet.z, sd = std::sqrt(sx * sx + sz * sz);
        float dx = 0, dz = 0;
        if (sd > 1e-4f) { dx = sx / sd * 3.5f * dt; dz = sz / sd * 3.5f * dt; }
        arena.collision().move(bs, dx, dz, dt, false, 9.0f, 25.0f);
        in = arena.teleport(bs);
    }
    T("bot_beside_trigger_walks_into_it", in);
}

int main() {
    printf("\n=== Map Nav Tests ===\n");
    BspData data = makeMap();
    MapArena arena;
    T("init_from_data", arena.initFromData(data));
    const MapNav& nav = arena.nav();
    const MapCollision& col = arena.collision();

    printf("\n[Graph]\n");
    T("graph_built", nav.nodeCount() > 500 && nav.edgeCount() > nav.nodeCount());
    bool allFree = true, onLattice = true;
    for (int i = 0; i < nav.nodeCount(); i++) {
        const Vec3& f = nav.node(i).feet;
        if (col.bodyBlocked(f)) allFree = false;
        float fx = f.x - std::floor(f.x), fz = f.z - std::floor(f.z);
        if (std::fabs(fx - 0.5f) > 0.01f || std::fabs(fz - 0.5f) > 0.01f) onLattice = false;
    }
    T("nodes_not_in_solid", allFree);
    T("nodes_on_cell_centers", onLattice);
    T("no_node_on_far_side_of_outer_wall", nav.nearestNode(q(800, 0, 0), 2.0f, 1) < 0);

    printf("\n[Levels]\n");
    int top = nav.nearestNode(q(-416, -560, 48));
    T("platform_top_has_node", top >= 0 && std::fabs(nav.node(top).feet.y - 1.5f) < 0.05f);
    int stepNode = nav.nearestNode(q(-304, -560, 16));
    T("step_has_node_at_step_height",
      stepNode >= 0 && std::fabs(nav.node(stepNode).feet.y - 0.5f) < 0.05f);

    printf("\n[Paths]\n");
    std::vector<Vec3> path;
    int west = nav.nearestNode(q(-320, -320, 0));
    int east = nav.nearestNode(q(320, -320, 0));
    bool ok = west >= 0 && east >= 0 && nav.findPath(west, east, path);
    T("west_reaches_east", ok);
    bool viaGap = false;
    for (const Vec3& w : path) if (qY(w) > 448.0f) viaGap = true;
    T("route_goes_round_the_divider", ok && viaGap);
    T("path_is_connected", ok && connected(nav.node(west).feet, path));
    T("path_ends_at_goal", ok && !path.empty() &&
      (path.back() - nav.node(east).feet).length() < 1e-4f);

    int north = nav.nearestNode(q(-416, -416, 0));  // floor just north of P
    std::vector<Vec3> up, down;
    bool upOk = north >= 0 && top >= 0 && nav.findPath(north, top, up);
    bool viaSteps = false;
    for (const Vec3& w : up) if (qX(w) > -352.0f) viaSteps = true;
    T("climb_uses_the_stairs", upOk && viaSteps && connected(nav.node(north).feet, up));
    bool downOk = nav.findPath(top, north, down);
    T("drop_off_the_ledge_is_short", downOk && down.size() < up.size() && down.size() <= 6);

    printf("\n[Unreachable]\n");
    int room = nav.nearestNode(q(480, 288, 0));
    T("sealed_room_has_nodes", room >= 0);
    std::vector<Vec3> part;
    bool reached = nav.findPath(east, room, part);
    T("sealed_room_unreachable", room >= 0 && !reached);
    float before = (nav.node(east).feet - nav.node(room).feet).length();
    float after = part.empty() ? before : (part.back() - nav.node(room).feet).length();
    T("partial_path_gets_closer", !part.empty() && after < before - 5.0f);
    T("partial_path_is_connected", connected(nav.node(east).feet, part));

    printf("\n[Ledge choice]\n");
    // Standing on the floor right at P's north face, the platform-top node
    // of the same cell is a ledge 1.5 up: the floor node next door wins.
    Vec3 atFace = q(-416, -464, 0);  // body touching P's north face (y -480)
    MapBody fb; fb.feet = atFace; fb.placed = true; fb.grounded = true;
    col.move(fb, 0, 0, 1e-3f, false, 0, 0);
    int nf = nav.nearestNode(fb.feet);
    T("nearest_prefers_own_level_over_ledge", nf >= 0 && std::fabs(nav.node(nf).feet.y) < 0.05f);

    printf("\n[Walkable]\n");
    T("walkable_open_floor", MapNav::walkable(col, q(-320, 0, 0), q(-320, 200, 0)));
    T("walkable_blocked_by_divider", !MapNav::walkable(col, q(-64, 0, 0), q(96, 0, 0)));
    T("walkable_up_the_stairs", MapNav::walkable(col, q(-256, -560, 0), q(-416, -560, 48)));
    T("walking_off_the_ledge_is_not_walkable", !MapNav::walkable(col, q(-416, -560, 48), q(-416, -400, 0)));

    printf("\n[Steer]\n");
    // A bot walking with steer() reaches the east spawn from the west one
    // (around the divider) and the platform top from its north side.
    auto run = [&](Vec3 from, Vec3 to, float seconds, float speed = 6.0f) {
        MapBody b; b.feet = from; b.placed = true; b.grounded = true;
        col.move(b, 0, 0, 1e-3f, false, 0, 0);
        NavAgent ag; ag.stuckPos = b.feet;
        const float dt = 1.0f / 60.0f;
        for (float t = 0; t < seconds; t += dt) {
            NavLeap lp;
            Vec3 st = nav.steer(col, ag, b.feet, to, true, dt, &lp);
            float sx = st.x - b.feet.x, sz = st.z - b.feet.z, sd = std::sqrt(sx * sx + sz * sz);
            float mx = sd > 1e-4f ? sx / sd * speed * dt : 0.0f, mz = sd > 1e-4f ? sz / sd * speed * dt : 0.0f;
            if (lp.go && b.grounded && !b.launched) MapNav::startLeap(b, lp);  // as bots.cpp
            const bool flying = b.launched;
            if (flying) mx = mz = 0.0f;
            col.move(b, mx, mz, dt, false, 7.5f, 20.0f);
            if (flying && !b.launched) ag = NavAgent();
            Vec3 d = b.feet - to;
            if (std::sqrt(d.x * d.x + d.z * d.z) < 1.0f && std::fabs(d.y) < 0.5f) return true;
        }
        return false;
    };
    T("steer_west_to_east_round_the_divider", run(nav.node(west).feet, nav.node(east).feet, 20.0f));
    T("steer_up_onto_the_platform", run(q(-416, -400, 0), nav.node(top).feet, 20.0f));
    // A slow bot (a tank walks 1.5) takes longer to walk off P's north
    // edge than the 0.4 s between re-plans: each re-plan used to send it
    // back to its cell's center, so it never got off.
    T("slow_bot_drops_off_the_ledge", run(nav.node(top).feet, q(-416, -400, 0), 20.0f, 1.0f));
    // Goal in the sealed room: hold at the closest reachable point
    // instead of pushing into the wall forever.
    {
        MapBody b; b.feet = nav.node(east).feet; b.placed = true; b.grounded = true;
        NavAgent ag; ag.stuckPos = b.feet;
        const float dt = 1.0f / 60.0f;
        Vec3 st;
        for (float t = 0; t < 15.0f; t += dt) {
            st = nav.steer(col, ag, b.feet, nav.node(room).feet, true, dt);
            float sx = st.x - b.feet.x, sz = st.z - b.feet.z, sd = std::sqrt(sx * sx + sz * sz);
            if (sd > 1e-4f) col.move(b, sx / sd * 6.0f * dt, sz / sd * 6.0f * dt, dt, false, 7.5f, 20.0f);
        }
        float left = (b.feet - nav.node(room).feet).length();
        T("unreachable_goal_holds_near_it", left < before - 5.0f && (st - b.feet).length() < 0.5f);
    }

    printf("\n[Repeat]\n");
    std::vector<Vec3> again;
    nav.findPath(west, east, again);
    T("search_is_repeatable", again.size() == path.size());
    nav.findPath(east, room, again);
    T("partial_search_is_repeatable", again.size() == part.size());

    testTeleporters();
    testJumpPads();
    testLeaps();
    testDownLeap();
    testLowCeilingStep();
    testLiquids();
    testUnstickHop(arena);
    testItems();

    printf("\n=== Results: %d passed, %d failed ===\n", passed, failed);
    return failed > 0 ? 1 : 0;
}
