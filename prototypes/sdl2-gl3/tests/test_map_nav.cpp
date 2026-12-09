// test_map_nav.cpp - MapNav (walk graph + A*) on a synthetic BspData.
// CPU-only: no GL, no pk3s.
#define STB_IMAGE_IMPLEMENTATION
#include "vendor/stb_image.h"
#include <cmath>
#include <cstdio>
#include "../src/map_arena.h"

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

    printf("\n=== Results: %d passed, %d failed ===\n", passed, failed);
    return failed > 0 ? 1 : 0;
}
