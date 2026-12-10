// test_map_nav.cpp - MapNav (walk graph + A*) on a synthetic BspData.
// CPU-only: no GL, no pk3s.
#define STB_IMAGE_IMPLEMENTATION
#include "vendor/stb_image.h"
#include <cmath>
#include <cstdio>
#include "../src/map_arena.h"
#include "../src/config.h"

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
    }
    const float target[3] = {0, 0, 400};
    for (int a = 0; a < 3; a++) { jp.minsQ[a] = mins[a]; jp.maxsQ[a] = maxs[a]; jp.targetQ[a] = target[a]; }
    d.jumpPads.push_back(jp);
    return d;
}

// Walks a bot along the graph to `goal` as bots.cpp does (no steering in
// a pad flight, re-plan on launch and landing). True if it got there.
static bool botWalk(const MapArena& arena, MapBody& bot, const Vec3& goal, bool& launched) {
    NavAgent ag;
    const float dt = 1.0f / 60.0f;
    for (int f = 0; f < 60 * 30; f++) {
        Vec3 s = arena.nav().steer(arena.collision(), ag, bot.feet, goal, true, dt);
        float sx = s.x - bot.feet.x, sz = s.z - bot.feet.z, sd = std::sqrt(sx * sx + sz * sz);
        float dx = 0, dz = 0;
        if (sd > 1e-4f) { dx = sx / sd * 3.5f * dt; dz = sz / sd * 3.5f * dt; }
        const bool flying = bot.launched;
        if (flying) dx = dz = 0.0f;
        arena.collision().move(bot, dx, dz, dt, false, JUMP_VELOCITY, PLAYER_GRAVITY);
        if (arena.jumpPad(bot)) { launched = true; ag = NavAgent(); }
        else if (flying && !bot.launched) ag = NavAgent();
        float ex = bot.feet.x - goal.x, ez = bot.feet.z - goal.z;
        if (std::sqrt(ex * ex + ez * ez) < 1.0f && std::fabs(bot.feet.y - goal.y) < 0.5f) return true;
    }
    return false;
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

    // A thin trigger just under the floor still launches a body on it.
    MapArena sunken;
    sunken.initFromData(makePadMap(2));
    MapBody s;
    s.feet = q(-180, 0, 0);
    s.placed = true;
    s.grounded = true;
    T("sunken_trigger_launches", sunken.jumpPads().size() == 1 && sunken.jumpPad(s));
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
    auto run = [&](Vec3 from, Vec3 to, float seconds) {
        MapBody b; b.feet = from; b.placed = true; b.grounded = true;
        col.move(b, 0, 0, 1e-3f, false, 0, 0);
        NavAgent ag; ag.stuckPos = b.feet;
        const float dt = 1.0f / 60.0f;
        for (float t = 0; t < seconds; t += dt) {
            Vec3 st = nav.steer(col, ag, b.feet, to, true, dt);
            float sx = st.x - b.feet.x, sz = st.z - b.feet.z, sd = std::sqrt(sx * sx + sz * sz);
            if (sd > 1e-4f) col.move(b, sx / sd * 6.0f * dt, sz / sd * 6.0f * dt, dt, false, 7.5f, 20.0f);
            Vec3 d = b.feet - to;
            if (std::sqrt(d.x * d.x + d.z * d.z) < 1.0f && std::fabs(d.y) < 0.5f) return true;
        }
        return false;
    };
    T("steer_west_to_east_round_the_divider", run(nav.node(west).feet, nav.node(east).feet, 20.0f));
    T("steer_up_onto_the_platform", run(q(-416, -400, 0), nav.node(top).feet, 20.0f));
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
    testItems();

    printf("\n=== Results: %d passed, %d failed ===\n", passed, failed);
    return failed > 0 ? 1 : 0;
}
