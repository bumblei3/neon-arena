// map_nav.h - Walkable graph and A* for bots on a BSP map (map mode stage 2).
//
// The graph is a lattice of feet positions, one game unit apart in x/z
// (cell centers at (i + 0.5) units), with any number of floors per cell.
// It is flood-filled from the spawn points, and every edge is tested with
// MapCollision::move, the same walk the bots use: an edge exists exactly
// when a bot walking from one cell center ends up on the next one
// (stairs included). Walking off a ledge gives a one-way drop edge. Bots
// do not jump, so there are no jump edges.
//
// CPU-only, no GL: unit-tested on synthetic maps.
#pragma once
#include "game_math.h"
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

class MapCollision;
struct MapBody;

// A teleporter on the map, game units: the trigger box and where a body
// touching it comes out (feet on the floor, facing destYaw; forward =
// (sin yaw, -cos yaw) as everywhere in the game).
struct MapTeleporter {
    Vec3 lo, hi;
    Vec3 dest;
    float destYaw = 0.0f;
    float navCost = 0.5f;  // MapNav edge cost of the jump to dest
    // Feet lower than this do not enter it (a raised jump pad is not
    // walked onto from the floor beside it).
    float minFeetY = -1e9f;
};

// A jump pad (Q3 trigger_push), game units: the trigger box, the launch
// velocity and where an unsteered flight from its center comes down.
struct MapJumpPad {
    Vec3 lo, hi;
    Vec3 vel;     // launch velocity from the trigger's center
    Vec3 land;
    float flightTime = 0.0f;  // seconds from launch to landing
    float floorY = 0.0f;      // the pad's floor (feet height on it)
};

// Body box in game units (MapCollision: 15 u half width, 56 u tall).
constexpr float kTeleBodyHalf = 15.0f / 32.0f;
constexpr float kTeleBodyHeight = 56.0f / 32.0f;

// Index of the teleporter whose trigger the body standing at `feet`
// touches, or -1. margin widens the body sideways (the nav graph uses
// half a cell: triggers are often thin slabs in front of a wall that no
// cell center reaches).
// The body standing at `feet` (widened by margin) touches the box.
inline bool bodyTouches(const Vec3& lo, const Vec3& hi, const Vec3& feet, float margin = 0.0f) {
    const float h = kTeleBodyHalf + margin;
    if (feet.x + h < lo.x || feet.x - h > hi.x) return false;
    if (feet.z + h < lo.z || feet.z - h > hi.z) return false;
    return !(feet.y + kTeleBodyHeight < lo.y || feet.y > hi.y);
}

inline int teleporterAt(const std::vector<MapTeleporter>& tps, const Vec3& feet,
                        float margin = 0.0f) {
    for (size_t i = 0; i < tps.size(); i++)
        if (bodyTouches(tps[i].lo, tps[i].hi, feet, margin)) return (int)i;
    return -1;
}

inline int jumpPadAt(const std::vector<MapJumpPad>& pads, const Vec3& feet) {
    for (size_t i = 0; i < pads.size(); i++)
        if (bodyTouches(pads[i].lo, pads[i].hi, feet)) return (int)i;
    return -1;
}

// Per-bot routing state for MapNav::steer.
struct NavAgent {
    std::vector<Vec3> path;    // waypoints (feet positions)
    size_t idx = 0;            // next waypoint
    float repath = 0.0f;       // seconds until the next re-plan
    Vec3 goal;                 // goal the path was planned for
    float stuckT = 0.0f;       // stuck watchdog clock
    Vec3 stuckPos;             // position at the last watchdog tick
    float forcePath = 0.0f;    // >0: no straight-line shortcut (was stuck)
    float directT = 0.0f;      // seconds until the shortcut is re-checked
    bool direct = false;       // cached shortcut decision
    bool onGraph = false;      // the last plan started from a graph node
    bool partial = false;      // the last plan could not reach the goal
    float skipT = 0.0f;        // seconds until the next skip-ahead test walk
    float strandedT = 0.0f;    // seconds on a floor off the graph (MapNav::stranded)
};

class MapNav {
public:
    static constexpr float kCell = 1.0f;     // lattice spacing, game units
    static constexpr float kMaxDrop = 12.0f; // deepest ledge drop taken, units

    struct Edge { int to; float cost; };
    struct Node {
        Vec3 feet;
        int firstEdge = 0, edgeCount = 0;
        int nextInCell = -1;  // other floors of the same cell
        bool portal = false;  // at a teleporter: one edge, to its exit; feet x/z
                              // moved to the trigger's center so a bot walks in
    };

    // Flood fill from the seeds (feet positions). Returns the node count;
    // stops growing at maxNodes (huge maps), the graph stays usable.
    // Teleporters (and jump pads, passed as teleporters whose dest is the
    // landing spot): walking into a trigger is an edge to the exit (via
    // a portal node inside the trigger, so a path leads the bot into it),
    // and the fill goes on from the exit.
    int build(const MapCollision& col, const std::vector<Vec3>& seeds, float killY,
              int maxNodes = 80000, const std::vector<MapTeleporter>* teleporters = nullptr);
    void clear();

    int nodeCount() const { return (int)nodes_.size(); }
    int edgeCount() const { return (int)edges_.size(); }
    const Node& node(int i) const { return nodes_[(size_t)i]; }
    const Edge* edgesOf(int i) const { return edges_.data() + nodes_[(size_t)i].firstEdge; }

    // Node nearest to `pos` within `rings` cells and maxDy height: by
    // distance, height counting double, and floors more than a step above
    // (ledges) only as a last resort. -1: none.
    int nearestNode(const Vec3& pos, float maxDy = 2.0f, int rings = 3) const;

    // A* from node to node. `out` gets the feet positions after `from`
    // up to and including `to`. When `to` cannot be reached (it is up a
    // jump pad, say) it returns false and `out` leads to the reachable
    // node closest to `to` horizontally instead (empty if that is `from`).
    bool findPath(int from, int to, std::vector<Vec3>& out) const;

    // Where a bot at `feet` heads this frame to reach `goal` (feet height
    // of the goal's floor). Straight at the goal when it is near, on the
    // same level, and a body-wide corridor with floor all the way leads
    // there; otherwise along a path, re-planned every ~0.5 s, when the
    // goal moves, or when the watchdog finds the bot stuck. Waypoints are
    // skipped only when a test walk with the real body box gets there.
    Vec3 steer(const MapCollision& col, NavAgent& a, const Vec3& feet, const Vec3& goal,
               bool wantsToMove, float dt) const;

    // Straight walk from `from` to `to` with the body box (in short moves,
    // so a corner snags it like it would a bot). True when it arrives
    // without ever losing the floor.
    static bool walkable(const MapCollision& col, const Vec3& from, const Vec3& to);
    // Walks `b` straight toward (tx, tz) in moves of stepLen (no gravity).
    // True when it arrives within 0.15; `b` is where it got. stopOnAir:
    // losing the floor ends the walk (false); otherwise it carries on at
    // that height and b.grounded tells whether it ended on a floor.
    static bool walkTo(const MapCollision& col, MapBody& b, float tx, float tz, float stepLen,
                       bool stopOnAir);
    static constexpr float kWalkStep = 0.1f;   // ~ a bot's move per frame
    static constexpr float kBuildStep = 0.2f;  // graph build (cost vs. fidelity)
    // Straight-line shortcut test used by steer(): same level, at most
    // kDirectMax away, three body-wide sight lines, floor under every step.
    static bool directOk(const MapCollision& col, const Vec3& from, const Vec3& to);
    static constexpr float kDirectMax = 12.0f;

    // A body standing on a floor the graph does not cover (a pit deeper
    // than kMaxDrop, say) cannot route anywhere and, with no jump pads,
    // never gets out: am_galmevish's centre pit kept bots for good, so the
    // wave never ended. True once that lasted kStrandedTime; the caller
    // then puts the bot back in at a far spawn, as after falling out.
    static constexpr float kStrandedTime = 3.0f;
    bool stranded(NavAgent& a, const Vec3& feet, bool grounded, float dt) const {
        if (grounded && nearestNode(feet) < 0) a.strandedT += dt;
        else a.strandedT = 0.0f;
        return a.strandedT >= kStrandedTime;
    }

    static int cellOf(float v) { return (int)std::floor(v / kCell); }
    static float cellCenter(int i) { return ((float)i + 0.5f) * kCell; }

private:
    std::vector<Node> nodes_;
    std::vector<Edge> edges_;
    std::unordered_map<int64_t, int> cells_;  // cell key -> first node

    // A* scratch, reused between searches (generation-stamped).
    mutable std::vector<float> g_;
    mutable std::vector<int> parent_;
    mutable std::vector<uint32_t> stamp_;
    mutable uint32_t gen_ = 0;

    static int64_t key(int ix, int iz) {
        return ((int64_t)ix << 32) ^ (int64_t)(uint32_t)iz;
    }
    int findInCell(int ix, int iz, float y, float tol) const;
};
