// test_map_movers.cpp - doors, lifts, buttons, triggers (map_movers.h) on a
// synthetic BspData, through MapArena: collision, nav graph, updates.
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

static void addBox(BspData& d, float x0, float y0, float z0, float x1, float y1, float z1,
                   int model = 0) {
    int first = (int)d.brushSides.size();
    const float pl[6][4] = {{-1, 0, 0, -x0}, {1, 0, 0, x1}, {0, -1, 0, -y0},
                            {0, 1, 0, y1},   {0, 0, -1, -z0}, {0, 0, 1, z1}};
    for (auto& p : pl) {
        d.planes.push_back({{p[0], p[1], p[2]}, p[3]});
        d.brushSides.push_back({(int)d.planes.size() - 1});
    }
    d.solidBrushes.push_back({first, 6, model, false});
}

// Brush entity with one box brush as its model.
static void addMover(BspData& d, const char* cls, int model, float x0, float y0, float z0,
                     float x1, float y1, float z1,
                     std::vector<std::pair<std::string, std::string>> keys) {
    if (model > 0 && std::string(cls) != "trigger_multiple")  // triggers are not solid
        addBox(d, x0, y0, z0, x1, y1, z1, model);
    BspData::MoverEntity e;
    e.classname = cls;
    e.model = model;
    e.keys = keys;
    e.keys.push_back({"classname", cls});
    e.minsQ[0] = x0; e.minsQ[1] = y0; e.minsQ[2] = z0;
    e.maxsQ[0] = x1; e.maxsQ[1] = y1; e.maxsQ[2] = z1;
    d.moverEntities.push_back(e);
}

// Q3 layout (z up), arena x/y -640..640, floor top at 0:
// - divider x 0..32 with a doorway y -64..64 (128 high), shut by door *1
//   (slides +y, 120 u, opens by itself)
// - ledge x -640..-384, y 256..640, 256 high; lift *2 beside it (x -384..
//   -256, y 384..512) rests flush with the floor and rises 256 to the ledge
// - button *3 on the east wall (y -16..16, z 32..64, pressed toward +x)
//   opens door *4 "bdoor" (elsewhere, slides up)
// - trigger_multiple *5 (x 300..400, y -400..-300) -> relay -> door *6 "tdoor"
// - func_static *7: a pillar x 200..264, y 200..264
// - door *8 and *9: one "team", far south-east, open by themselves together
static BspData makeMap(std::vector<std::pair<std::string, std::string>> door1Extra = {}) {
    BspData d;
    d.modelOffsetsQ.assign(10, {0, 0, 0});
    addBox(d, -640, -640, -64, 640, 640, 0);         // floor
    addBox(d, -672, -672, 0, 672, -640, 256);        // walls
    addBox(d, -672, 640, 0, 672, 672, 256);
    addBox(d, -672, -640, 0, -640, 640, 256);
    addBox(d, 640, -640, 0, 672, 640, 256);
    addBox(d, 0, -640, 0, 32, -64, 256);             // divider south
    addBox(d, 0, 64, 0, 32, 640, 256);               // divider north
    addBox(d, 0, -64, 128, 32, 64, 256);             // over the doorway
    addBox(d, -640, 256, 0, -384, 640, 256);         // ledge
    std::vector<std::pair<std::string, std::string>> k1 = {{"angle", "90"}};
    for (auto& kv : door1Extra) k1.push_back(kv);
    addMover(d, "func_door", 1, 8, -64, 0, 24, 64, 128, k1);
    addMover(d, "func_plat", 2, -384, 384, 240, -256, 512, 256, {{"height", "256"}});
    addMover(d, "func_button", 3, 600, -16, 32, 616, 16, 64, {{"angle", "0"}, {"target", "b"}});
    addMover(d, "func_door", 4, -200, -600, 0, -136, -584, 128,
             {{"angle", "-1"}, {"targetname", "b"}});
    addMover(d, "trigger_multiple", 5, 300, -400, 0, 400, -300, 64, {{"target", "r"}});
    addMover(d, "trigger_relay", -1, 0, 0, 0, 0, 0, 0, {{"targetname", "r"}, {"target", "t"}});
    addMover(d, "func_door", 6, -200, -400, 0, -136, -384, 128,
             {{"angle", "-1"}, {"targetname", "t"}});
    addMover(d, "func_static", 7, 200, 200, 0, 264, 264, 128, {});
    addMover(d, "func_door", 8, 500, -620, 0, 516, -560, 128, {{"angle", "90"}, {"team", "pair"}});
    addMover(d, "func_door", 9, 500, -560, 0, 516, -500, 128, {{"angle", "270"}, {"team", "pair"}});
    d.spawnPointsQ.push_back({{-320, -320, 40}});    // west
    d.spawnPointsQ.push_back({{320, 320, 40}});      // east
    const float vq[2][3] = {{-672, -672, -64}, {672, 672, 256}};
    for (auto& v : vq) {
        float row[10] = {v[0], v[2], -v[1], 0, 1, 0, 0, 0, 0, 0};
        d.verts.insert(d.verts.end(), row, row + 10);
    }
    return d;
}

static Vec3 G(float qx, float qy, float qz) { return mapQToGame(qx, qy, qz); }

static void run(MapArena& a, float seconds, std::vector<MapArena::MoverBody> bodies) {
    for (float t = 0; t < seconds; t += 1.0f / 60.0f) a.updateMovers(1.0f / 60.0f, bodies);
}

static const MapMover& M(const MapArena& a, int model) {
    return a.movers().movers()[(size_t)a.movers().moverOfModel(model)];
}

// Button-door map (Q3, z up): divider x 0..32 with a doorway y -64..64
// shut by door *1 "bd" (slides +y); button *2 on the west wall opens it.
static BspData makeButtonDoorMap() {
    BspData d;
    d.modelOffsetsQ.assign(3, {0, 0, 0});
    addBox(d, -640, -640, -64, 640, 640, 0);
    addBox(d, -672, -672, 0, 672, -640, 256);
    addBox(d, -672, 640, 0, 672, 672, 256);
    addBox(d, -672, -640, 0, -640, 640, 256);
    addBox(d, 640, -640, 0, 672, 640, 256);
    addBox(d, 0, -640, 0, 32, -64, 256);
    addBox(d, 0, 64, 0, 32, 640, 256);
    addBox(d, 0, -64, 128, 32, 64, 256);
    addMover(d, "func_door", 1, 8, -64, 0, 24, 64, 128, {{"angle", "90"}, {"targetname", "bd"}});
    addMover(d, "func_button", 2, -640, -16, 32, -624, 16, 64, {{"angle", "180"}, {"target", "bd"}});
    d.spawnPointsQ.push_back({{-320, -320, 40}});
    d.spawnPointsQ.push_back({{320, 320, 40}});
    const float vq[2][3] = {{-672, -672, -64}, {672, 672, 256}};
    for (auto& v : vq) {
        float row[10] = {v[0], v[2], -v[1], 0, 1, 0, 0, 0, 0, 0};
        d.verts.insert(d.verts.end(), row, row + 10);
    }
    return d;
}

// A bot walking from `from` to `to` as bots.cpp does it (botErrand, then
// steer), movers running. Returns seconds taken, or -1.
static float botWalk(MapArena& a, Vec3 from, Vec3 to, bool& errand, float maxT = 40.0f) {
    MapBody body;
    body.feet = from + Vec3(0, 0.3f, 0);
    NavAgent nav;
    const float dt = 1.0f / 60.0f;
    errand = false;
    for (float t = 0; t < maxT; t += dt) {
        a.updateMovers(dt, {{&body, false}});
        Vec3 g = to;
        if (body.placed && a.botErrand(nav, body.feet, g, dt)) errand = true;
        const float rx = to.x - body.feet.x, rz = to.z - body.feet.z;
        if (std::sqrt(rx * rx + rz * rz) < 0.6f) return t;
        const float gx = g.x - body.feet.x, gz = g.z - body.feet.z, gd = std::sqrt(gx * gx + gz * gz);
        const Vec3 st = a.nav().steer(a.collision(), nav, body.feet, g, gd > 0.3f, dt);
        const float sx = st.x - body.feet.x, sz = st.z - body.feet.z, sd = std::sqrt(sx * sx + sz * sz);
        float mx = 0, mz = 0;
        if (gd > 0.3f && sd > 1e-4f) { mx = sx / sd * 3.5f * dt; mz = sz / sd * 3.5f * dt; }
        a.collision().move(body, mx, mz, dt, false, JUMP_VELOCITY, PLAYER_GRAVITY);
    }
    return -1.0f;
}

// Roaming movers (Q3, z up), floor top at 0, walls at +-640:
// - bobbing *1: a platform x -64..64, y 200..328, z 64..80, swinging along
//   x by 64 every 4 s
// - train *2: a 64x64 slab around its origin, path A (-300,-200,100)
//   waiting 1 s -> B (-100,-200,100) -> A ..., speed 100
// - bobbing *3: a block x 560..600, y -400..-300, along x by 64 (into the
//   east wall's corner, where a body can be pinned)
static BspData makeRoamMap() {
    BspData d;
    d.modelOffsetsQ.assign(4, {0, 0, 0});
    addBox(d, -640, -640, -64, 640, 640, 0);
    addBox(d, -672, -672, 0, 672, -640, 256);
    addBox(d, -672, 640, 0, 672, 672, 256);
    addBox(d, -672, -640, 0, -640, 640, 256);
    addBox(d, 640, -640, 0, 672, 640, 256);
    addMover(d, "func_bobbing", 1, -64, 200, 64, 64, 328, 80, {{"spawnflags", "1"}, {"height", "64"}});
    addMover(d, "func_train", 2, -32, -32, 0, 32, 32, 16, {{"origin", "0 0 0"}, {"target", "A"}});
    addMover(d, "path_corner", -1, 0, 0, 0, 0, 0, 0,
             {{"origin", "-300 -200 100"}, {"targetname", "A"}, {"target", "B"}, {"wait", "1"}});
    addMover(d, "path_corner", -1, 0, 0, 0, 0, 0, 0,
             {{"origin", "-100 -200 100"}, {"targetname", "B"}, {"target", "A"}});
    addMover(d, "func_bobbing", 3, 560, -400, 0, 600, -300, 64, {{"spawnflags", "1"}, {"height", "64"}});
    d.spawnPointsQ.push_back({{-320, 320, 40}});
    d.spawnPointsQ.push_back({{320, 320, 40}});
    const float vq[2][3] = {{-672, -672, -64}, {672, 672, 256}};
    for (auto& v : vq) {
        float row[10] = {v[0], v[2], -v[1], 0, 1, 0, 0, 0, 0, 0};
        d.verts.insert(d.verts.end(), row, row + 10);
    }
    return d;
}

static float offX(const MapArena& a, int model) {
    float o[3];
    M(a, model).offsetQ(o);
    return o[0];
}

int main() {
    printf("=== Map mover tests ===\n");
    {
        BspData d = makeMap();
        MapArena a;
        T("init", a.initFromData(d));
        T("movers_built", a.movers().movers().size() == 8);
        const MapMover& door = M(a, 1);
        T("door_q3_travel", std::fabs(door.pos2Q[1] - 120.0f) < 0.01f && std::fabs(door.pos2Q[0]) < 0.01f);
        T("door_q3_speed_wait", std::fabs(door.duration - 120.0f / 400.0f) < 1e-4f && door.wait == 2.0f);
        T("door_opens_itself", door.autoOpen && !M(a, 4).autoOpen && !M(a, 6).autoOpen);
        const MapMover& plat = M(a, 2);
        T("plat_rests_down", std::fabs(plat.pos1Q[2] + 256.0f) < 0.01f && plat.state == MapMover::POS1);
        T("plat_speed", std::fabs(plat.duration - 256.0f / 200.0f) < 1e-4f);
        T("button_q3_travel", std::fabs(M(a, 3).pos2Q[0] - 12.0f) < 0.01f);  // 16 - lip 4

        // Collision: shut door and pillar block, traces hit the model.
        T("door_blocks_shut", a.collision().bodyBlocked(G(16, 0, 1)));
        T("static_blocks", a.collision().bodyBlocked(G(232, 232, 1)));
        int model = -1;
        float f = a.collision().trace(G(-100, 0, 40), G(100, 0, 40), &model);
        T("trace_hits_door", f < 1.0f && model == 1);
        f = a.collision().trace(G(-100, 100, 40), G(-100, -100, 40), &model);
        T("trace_clear_model_none", f >= 1.0f && model == -1);
        T("plat_is_floor_at_rest", !a.collision().bodyBlocked(G(-320, 448, 1)) &&
                                    a.collision().bodyOnModel(G(-320, 448, 0.5f), 2));

        // Nav: the self-opening door counts as open; the ledge is up the lift.
        const MapNav& nav = a.nav();
        int west = nav.nearestNode(G(-300, -300, 0)), east = nav.nearestNode(G(300, -200, 0));
        std::vector<Vec3> path;
        T("nav_through_door", west >= 0 && east >= 0 && nav.findPath(west, east, path));
        T("one_lift_portal", a.liftPortals().size() == 1);
        int ledge = nav.nearestNode(G(-500, 500, 256), 2.0f, 4);
        T("ledge_on_graph", ledge >= 0 && nav.node(ledge).feet.y > 7.5f);
        T("nav_up_the_lift", ledge >= 0 && nav.findPath(west, ledge, path));
    }
    {
        // Door: a body near it opens it; it stays open while the body is
        // there, shuts 2 s after it left.
        BspData d = makeMap();
        MapArena a;
        a.initFromData(d);
        MapBody b;
        b.feet = G(-80, 0, 0);
        b.placed = true;
        b.grounded = true;
        run(a, 0.5f, {{&b, false}});
        T("door_open_near", M(a, 1).state == MapMover::POS2);
        T("doorway_free_open", !a.collision().bodyBlocked(G(16, 0, 1)));
        run(a, 3.0f, {{&b, false}});
        T("door_stays_open_while_near", M(a, 1).state == MapMover::POS2);
        b.feet = G(-400, 0, 0);
        run(a, 2.0f + 0.5f, {{&b, false}});
        T("door_shuts_after_wait", M(a, 1).state == MapMover::POS1 &&
                                   a.collision().bodyBlocked(G(16, 0, 1)));
    }
    {
        // A door closing onto a body turns around (not a crusher) / waits
        // (crusher). "tdoor" drops from above: body in its way.
        for (int crusher = 0; crusher < 2; crusher++) {
            BspData d = makeMap();
            for (auto& e : d.moverEntities)
                if (e.model == 6 && crusher) e.keys.push_back({"spawnflags", "4"});
            MapArena a;
            a.initFromData(d);
            MapMovers& mv = const_cast<MapMovers&>(a.movers());
            mv.fireTargets("t");
            run(a, 1.0f, {});  // fully open (up 120)
            MapBody b;
            b.feet = G(-168, -392, 0);
            b.placed = true;
            b.grounded = true;
            bool reversed = false;
            for (int i = 0; i < 60 * 5; i++) {
                a.updateMovers(1.0f / 60.0f, {{&b, false}});
                if (M(a, 6).state == MapMover::MOVING_1TO2) reversed = true;
            }
            const bool bodyInDoor = a.collision().bodyInModel(b.feet, 6);
            if (crusher) T("crusher_waits_on_body", !reversed && !bodyInDoor && M(a, 6).state == MapMover::MOVING_2TO1);
            else T("door_reverses_on_body", reversed && !bodyInDoor);
        }
    }
    {
        // Lift: a body standing on it rides to the top, the lift waits 1 s
        // after it got off, then goes back down.
        BspData d = makeMap();
        MapArena a;
        a.initFromData(d);
        MapBody b;
        b.feet = G(-320, 448, 0);
        b.placed = true;
        b.grounded = true;
        run(a, 0.1f, {{&b, false}});
        T("lift_starts_on_step", M(a, 2).state == MapMover::MOVING_1TO2);
        Vec3 hold;
        T("lift_hold_while_rising", a.liftHold(b.feet, hold) && std::fabs(hold.x - (-320.0f / 32)) < 0.01f);
        run(a, 1.5f, {{&b, false}});
        T("lift_carries_body", M(a, 2).state == MapMover::POS2 && std::fabs(b.feet.y - 8.0f) < 0.05f && b.grounded);
        run(a, 3.0f, {{&b, false}});
        T("lift_stays_up_while_ridden", M(a, 2).state == MapMover::POS2);
        b.feet = G(-500, 448, 256);  // stepped off onto the ledge
        run(a, 1.0f + 1.5f, {{&b, false}});
        T("lift_returns_down", M(a, 2).state == MapMover::POS1);
    }
    {
        // A body under the raised lift keeps it up (it turns back at it):
        // liftClear leads it out of the shaft, and stops one about to
        // walk in, until the lift is down (oa_dm2).
        BspData d = makeMap();
        MapArena a;
        a.initFromData(d);
        MapBody rider, under;
        rider.feet = G(-320, 448, 0);
        rider.placed = rider.grounded = true;
        Vec3 to;
        T("lift_clear_not_at_rest", !a.liftClear(G(-320, 360, 0), G(-320, 448, 0), to));
        run(a, 1.6f, {{&rider, false}});
        T("lift_clear_not_for_the_rider", !a.liftClear(rider.feet, G(-320, 448, 256), to));
        rider.feet = G(-500, 448, 256);
        under.feet = G(-320, 410, 0);
        under.placed = under.grounded = true;
        run(a, 6.0f, {{&rider, false}, {&under, false}});
        T("lift_kept_up_by_body_below", M(a, 2).state != MapMover::POS1);
        const bool out = a.liftClear(under.feet, G(-320, 448, 0), to);
        T("lift_clear_out_of_the_shaft", out && std::fabs(to.x - (-10.0f)) < 0.01f && to.z > -384.0f / 32 + 15.0f / 32);
        const Vec3 outside = to;
        Vec3 outside2;
        T("lift_clear_waits_outside", a.liftClear(outside, G(-320, 448, 0), to) && (to - outside).length() < 1e-4f);
        T("lift_clear_lets_others_pass", !a.liftClear(outside, G(-100, 300, 0), to));
        under.feet = outside;
        run(a, 3.0f, {{&rider, false}, {&under, false}});
        T("lift_comes_down_once_clear", M(a, 2).state == MapMover::POS1);
        // At the top: who wants down waits off the lift, or it stays up.
        rider.feet = G(-320, 448, 0);
        run(a, 1.6f, {{&rider, false}});
        const bool off = a.liftClear(rider.feet, G(-320, 440, 0), to);
        T("lift_clear_off_the_top", off && to.x < -384.0f / 32 - 15.0f / 32 && !a.collision().bodyOnModel(to, M(a, 2).model));
        T("lift_clear_waits_at_the_top", a.liftClear(to, G(-320, 448, 0), outside2) && (to - outside2).length() < 1e-4f);
        T("lift_clear_lets_step_off", !a.liftClear(rider.feet, G(-500, 448, 256), outside2));
    }
    {
        // A bot walks from the floor to the ledge: steer + lift hold, as
        // bots.cpp does.
        BspData d = makeMap();
        MapArena a;
        a.initFromData(d);
        MapBody b;
        b.feet = G(-300, -300, 0);
        b.placed = true;
        b.grounded = true;
        NavAgent nav;
        const Vec3 goal = G(-520, 520, 256);
        bool reached = false;
        for (int i = 0; i < 60 * 20 && !reached; i++) {
            const float dt = 1.0f / 60.0f;
            a.updateMovers(dt, {{&b, false}});
            Vec3 st = a.nav().steer(a.collision(), nav, b.feet, goal, true, dt);
            Vec3 hold;
            const bool ride = a.liftHold(b.feet, hold);
            if (ride) st = hold;
            float sx = st.x - b.feet.x, sz = st.z - b.feet.z, sd = std::sqrt(sx * sx + sz * sz);
            if (ride && sd < 0.1f) sd = 0.0f;
            float mx = sd > 1e-4f ? sx / sd * 4.0f * dt : 0.0f, mz = sd > 1e-4f ? sz / sd * 4.0f * dt : 0.0f;
            a.collision().move(b, mx, mz, dt, false, JUMP_VELOCITY, PLAYER_GRAVITY);
            float gx = goal.x - b.feet.x, gz = goal.z - b.feet.z;
            reached = gx * gx + gz * gz < 0.5f * 0.5f && std::fabs(goal.y - b.feet.y) < 0.6f;
        }
        T("bot_rides_lift_to_ledge", reached);
    }
    {
        // A door that moves up with a trigger_multiple on its top (kaos's
        // lifts) is a lift: solid on the graph, a portal to the ledge, and
        // it carries a body standing on it.
        BspData d = makeMap();
        d.modelOffsetsQ.assign(12, {0, 0, 0});
        addMover(d, "func_door", 10, -384, 256, -16, -288, 352, 0,
                 {{"angle", "-1"}, {"lip", "-240"}, {"targetname", "up"}, {"wait", "2"}});
        addMover(d, "trigger_multiple", 11, -344, 296, 0, -328, 312, 8, {{"target", "up"}, {"wait", "5"}});
        MapArena a;
        a.initFromData(d);
        T("door_lift_is_lift", M(a, 10).lift && !M(a, 10).autoOpen && !M(a, 10).openOnTouch);
        T("door_lift_portal", a.liftPortals().size() == 2);
        MapBody b;
        b.feet = G(-336, 304, 0);
        b.placed = true;
        b.grounded = true;
        run(a, 0.1f, {{&b, false}});
        Vec3 hold;
        T("door_lift_hold", a.liftHold(b.feet, hold));
        run(a, 1.0f, {{&b, false}});
        T("door_lift_carries_body", M(a, 10).state == MapMover::POS2 && std::fabs(b.feet.y - 8.0f) < 0.05f);
    }
    {
        // Button: the player touching it presses it, its target door moves
        // once it is in; a bot does not press it.
        BspData d = makeMap();
        MapArena a;
        a.initFromData(d);
        MapBody bot;
        bot.feet = G(584, 0, 0);
        bot.placed = true;
        run(a, 0.5f, {{&bot, false}});
        T("bot_no_button", M(a, 3).state == MapMover::POS1);
        MapBody p;
        p.feet = G(584, 0, 0);  // body box reaches x 599: touching
        p.placed = true;
        run(a, 0.1f, {{&p, true}});
        T("player_presses_button", M(a, 3).state == MapMover::MOVING_1TO2 && M(a, 4).state == MapMover::POS1);
        run(a, 0.4f, {{&p, true}});
        T("button_fires_target", M(a, 3).state == MapMover::POS2 && M(a, 4).state != MapMover::POS1);
        p.feet = G(400, 0, 0);
        run(a, 1.5f, {{&p, true}});
        T("button_back_after_wait", M(a, 3).state != MapMover::POS2);
    }
    {
        // trigger_multiple -> trigger_relay -> door; bots set it off too.
        BspData d = makeMap();
        MapArena a;
        a.initFromData(d);
        MapBody b;
        b.feet = G(350, -350, 0);
        b.placed = true;
        run(a, 0.1f, {{&b, false}});
        T("trigger_relay_opens_door", M(a, 6).state == MapMover::MOVING_1TO2);
    }
    {
        // A trigger_multiple right at a door it opens (through the relay)
        // makes the door count as opening by itself; one far off does not.
        BspData d = makeMap();
        for (auto& e : d.moverEntities)
            if (e.model == 5) {  // move the trigger next to "tdoor"
                e.minsQ[0] = -220; e.minsQ[1] = -440; e.maxsQ[0] = -116; e.maxsQ[1] = -410;
            }
        MapArena a;
        a.initFromData(d);
        T("trigger_at_door_opens_itself", M(a, 6).autoOpen && M(a, 6).openOnTouch);
        MapBody b;  // the far side: walking into the door opens it
        b.feet = G(-168, -368, 0);  // box reaches y -383, the door ends at -384
        b.placed = true;
        run(a, 0.1f, {{&b, false}});
        T("walk_into_trigger_door_opens", M(a, 6).state == MapMover::MOVING_1TO2);
    }
    {
        // Team doors move together and share one trigger.
        BspData d = makeMap();
        MapArena a;
        a.initFromData(d);
        MapBody b;
        b.feet = G(440, -560, 0);
        b.placed = true;
        run(a, 0.1f, {{&b, false}});
        T("team_moves_together", M(a, 8).state == MapMover::MOVING_1TO2 &&
                                 M(a, 9).state == MapMover::MOVING_1TO2);
        int doorTriggers = 0;
        for (const auto& t : a.movers().triggers()) doorTriggers += t.kind == MapMoverTrigger::DOOR;
        T("team_one_trigger", doorTriggers == 2);  // door *1 and the pair
    }
    {
        // Shootable door: no trigger, a shot opens it; START_OPEN swaps ends.
        BspData d = makeMap({{"health", "5"}});
        MapArena a;
        a.initFromData(d);
        MapBody b;
        b.feet = G(-80, 0, 0);
        b.placed = true;
        run(a, 0.5f, {{&b, false}});
        T("shootable_ignores_bodies", M(a, 1).state == MapMover::POS1 && !M(a, 1).autoOpen);
        a.shootModel(1);
        run(a, 0.5f, {});
        T("shot_opens_door", M(a, 1).state == MapMover::POS2);

        BspData d2 = makeMap({{"spawnflags", "1"}});
        MapArena a2;
        a2.initFromData(d2);
        T("start_open_doorway_free", !a2.collision().bodyBlocked(G(16, 0, 1)) &&
                                     std::fabs(M(a2, 1).pos1Q[1] - 120.0f) < 0.01f);
    }

    {
        // Bots and button doors: the graph runs through the door, a bot
        // on the button's side goes and presses it, one on the far side
        // has the door give way.
        BspData d = makeButtonDoorMap();
        MapArena a;
        a.initFromData(d);
        Vec3 ap;
        T("button_door_found", a.buttonDoors().size() == 1 && a.buttonDoors()[0].buttons.size() == 1);
        T("button_approach", a.buttonApproach(a.movers().moverOfModel(2), ap) && ap.x < -15.0f);
        T("button_door_not_auto", !M(a, 1).autoOpen && !M(a, 1).openOnTouch);
        int na = a.nav().nearestNode(G(-320, 0, 0), 1.0f, 2), nb = a.nav().nearestNode(G(320, 0, 0), 1.0f, 2);
        std::vector<Vec3> path;
        T("graph_through_button_door", na >= 0 && nb >= 0 && a.nav().findPath(na, nb, path));
        T("door_shut_for_bodies", a.collision().bodyBlocked(G(16, 0, 1)));
        bool errand = false;
        const float t = botWalk(a, G(-320, 0, 0), G(320, 0, 0), errand);
        // The button is 20 units from the door, the door's wait 2 s: it
        // got through because the door was held for its walk back.
        T("bot_presses_button_and_passes", t > 0.0f && errand && M(a, 1).wait < 3.0f);

        MapArena b;
        b.initFromData(d);
        const float t2 = botWalk(b, G(320, 0, 0), G(-320, 0, 0), errand);
        T("bot_far_side_door_gives_way", t2 > 0.0f && !errand);

        // Walking past the button on other business does not press it.
        MapArena c;
        c.initFromData(d);
        botWalk(c, G(-560, -200, 0), G(-560, 200, 0), errand);
        T("bot_passing_button_no_press", M(c, 2).state == MapMover::POS1 && !errand);
    }

    {
        // func_bobbing: Q3's sine swing, carrying a rider, holding still
        // for a body in its way.
        BspData d = makeRoamMap();
        MapArena a;
        T("roam_init", a.initFromData(d));
        T("bobbing_kind", M(a, 1).kind == MapMover::BOBBING && M(a, 3).kind == MapMover::BOBBING);
        T("bobbing_starts_mid", std::fabs(offX(a, 1)) < 0.01f);
        MapBody r;
        r.feet = G(0, 264, 81);
        r.placed = true;
        a.collision().settle(r.feet, 1.0f);
        const Vec3 r0 = r.feet;
        run(a, 1.0f, {{&r, false}});
        T("bobbing_quarter_swing", std::fabs(offX(a, 1) - 64.0f) < 1.0f);
        T("bobbing_carries_rider", std::fabs((r.feet.x - r0.x) * MAP_Q_PER_UNIT - 64.0f) < 2.0f);
        run(a, 1.0f, {{&r, false}});
        T("bobbing_swings_back", std::fabs(offX(a, 1) - 64.0f * std::sin(M(a, 1).clockT * 1.5707963f)) < 0.5f &&
                                 std::fabs(M(a, 1).clockT - 2.0f) < 0.05f);
        MapMovers mm;
        mm.build(d);
        const int bi = mm.moverOfModel(1), ti = mm.moverOfModel(2);
        const MapMover::State bs = mm.movers()[(size_t)bi].state, ts = mm.movers()[(size_t)ti].state;
        mm.use(bi);
        mm.use(ti);
        T("roamers_ignore_use", mm.movers()[(size_t)bi].state == bs && mm.movers()[(size_t)ti].state == ts);
        T("roamers_out_of_nav", a.collision().modelNavOpen(1) && a.collision().modelNavOpen(2) &&
                                a.collision().modelNavOpen(3));

        MapArena b;
        b.initFromData(d);
        MapBody pinned;
        pinned.feet = G(620, -350, 0);  // between the block and the wall
        pinned.placed = true;
        run(b, 1.0f, {{&pinned, false}});
        // The body (pushed up to the wall) leaves the block 10 u to come.
        T("bobbing_holds_for_pinned_body", offX(b, 3) < 12.0f && offX(b, 3) > 0.0f &&
                                           M(b, 3).clockT < 0.5f);
        pinned.feet = G(400, 0, 0);
        run(b, 1.0f, {{&pinned, false}});
        T("bobbing_goes_on_when_free", offX(b, 3) > 30.0f);
    }
    {
        // func_train: corner to corner at its speed, waiting where a
        // corner says, looping.
        BspData d = makeRoamMap();
        MapArena a;
        a.initFromData(d);
        T("train_kind", M(a, 2).kind == MapMover::TRAIN && M(a, 2).path.size() == 2);
        T("train_at_first_corner", std::fabs(offX(a, 2) + 300.0f) < 0.01f);
        MapBody r;
        r.feet = G(-300, -200, 117);
        r.placed = true;
        a.collision().settle(r.feet, 1.0f);
        const Vec3 r0 = r.feet;
        run(a, 0.9f, {{&r, false}});
        T("train_waits_at_corner", std::fabs(offX(a, 2) + 300.0f) < 0.01f);
        run(a, 2.15f, {{&r, false}});  // 1 s wait + 200 u at 100 u/s
        T("train_reaches_next_corner", std::fabs(offX(a, 2) + 100.0f) < 8.0f);
        T("train_carries_rider", std::fabs((r.feet.x - r0.x) * MAP_Q_PER_UNIT - (offX(a, 2) + 300.0f)) < 2.0f);
        run(a, 2.4f, {{&r, false}});
        T("train_loops_back", std::fabs(offX(a, 2) + 300.0f) < 0.5f && M(a, 2).state == MapMover::POS1);
    }

    {
        // func_rotating: turns about its origin, drawing only; a body on
        // its hub turns along, yaw included; use() leaves it alone.
        BspData d = makeRoamMap();
        d.modelOffsetsQ.assign(6, {0, 0, 0});
        // Hub *4 compiled around its origin brush (Q3 does that), placed at
        // (200, 200, 0) by its "origin"; *5 turns about x at the default speed.
        addMover(d, "func_rotating", 4, 152, 152, 0, 248, 248, 32, {{"origin", "200 200 0"}, {"speed", "90"}});
        d.solidBrushes.pop_back();
        addBox(d, -48, -48, 0, 48, 48, 32, 4);
        d.moverEntities.back().minsQ[0] = -48; d.moverEntities.back().minsQ[1] = -48;
        d.moverEntities.back().maxsQ[0] = 48;  d.moverEntities.back().maxsQ[1] = 48;
        addMover(d, "func_rotating", 5, -400, -400, 100, -380, -380, 120, {{"spawnflags", "4"}});
        MapArena a;
        a.initFromData(d);
        const MapMover& hub = M(a, 4);
        T("rotating_kind", hub.kind == MapMover::ROTATING && hub.rotAxis == 2 && hub.rotSpeed == 90.0f);
        T("rotating_axis_default_speed", M(a, 5).rotAxis == 0 && M(a, 5).rotSpeed == 100.0f);
        T("rotating_in_nav", !a.collision().modelNavOpen(4));
        MapBody r;
        r.feet = G(232, 200, 33);
        r.placed = true;
        T("rotating_hub_solid", a.collision().settle(r.feet, 1.0f) && a.collision().bodyOnModel(r.feet, 4));
        float yaw = 0.0f;
        run(a, 1.0f, {{&r, true, &yaw}});
        float q[3];
        mapGameToQ(r.feet, q);
        T("rotating_quarter_turn", std::fabs(std::fmod(M(a, 4).angleDeg + 360.0f, 360.0f) - 90.0f) < 2.0f);
        T("rotating_carries_rider", std::fabs(q[0] - 200.0f) < 2.0f && std::fabs(q[1] - 232.0f) < 2.0f);
        T("rotating_turns_rider_yaw", std::fabs(yaw + 1.5707963f) < 0.04f);
        MapMovers mm;
        mm.build(d);
        const int ri = mm.moverOfModel(4);
        mm.use(ri);
        T("rotating_ignores_use", mm.movers()[(size_t)ri].state == MapMover::POS1);
        MapBody off;
        off.feet = G(400, 400, 0);
        off.placed = true;
        const Vec3 o0 = off.feet;
        run(a, 0.5f, {{&off, false}});
        T("rotating_leaves_others", (off.feet - o0).length() < 1e-4f);
    }

    printf("\n=== Map mover tests: %d passed, %d failed ===\n", passed, failed);
    return failed == 0 ? 0 : 1;
}
