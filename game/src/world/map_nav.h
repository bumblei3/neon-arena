// map_nav.h - Walkable graph and A* for bots on a BSP map (map mode stage 2).
//
// The graph is a lattice of feet positions, one game unit apart in x/z
// (cell centers at (i + 0.5) units), with any number of floors per cell.
// It is flood-filled from the spawn points, and every edge is tested with
// MapCollision::move, the same walk the bots use: an edge exists exactly
// when a bot walking from one cell center ends up on the next one
// (stairs included). Walking off a ledge gives a one-way drop edge.
// Where a walk is blocked or runs off a ledge, a leap is tried too: a
// jump with a fixed horizontal speed and no steering (MapBody::launched,
// as a jump pad flight), aimed at a cell center. It becomes a leap edge
// when it lands on a floor that walking does not give (up a ledge, over
// a gap or a railing); steer() tells the bot when to leap.
//
// CPU-only, no GL: unit-tested on synthetic maps.
#pragma once
#include "core/game_math.h"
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
// A trigger_hurt volume (game units). lethal: Q3 kills on touch (a pit's
// floor); the game puts the player back at a spawn instead (see
// MapArena::kFallPenalty) and bots back at a bot spawn.
struct MapHurtZone {
    Vec3 lo, hi;
    int dmg = 5;
    bool slow = false;
    bool lethal() const { return dmg >= 100; }
};

struct MapJumpPad {
    Vec3 lo, hi;
    Vec3 vel;     // launch velocity from the trigger's center
    Vec3 land;
    float flightTime = 0.0f;  // seconds from launch to landing
    float floorY = 0.0f;      // the pad's floor (feet height on it)
    // Where a bot's flight lands (the nav graph's edge): `land`, except on
    // a pad that throws straight up, where a player steers onto a ledge in
    // the air; a bot is given that drift (at most the player's air
    // control) toward the highest ledge it reaches.
    Vec3 botLand;
    float botFlightTime = 0.0f;
    // botLand is in the trigger itself (no ledge found in reach): a bot
    // would bounce on it for good, so bots walk over this pad and the
    // nav graph does not use it.
    bool botWalksOver = false;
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
    int stuckCount = 0;        // watchdog ticks in a row that found it stuck
    float hopT = 0.0f;         // seconds until the next unstick hop may start
    int errand = -1;           // MapArena::botErrand: the button (mover index) it is on its way to
    float errandT = 0.0f;      // seconds on that errand
    float directT = 0.0f;      // seconds until the shortcut is re-checked
    bool direct = false;       // cached shortcut decision
    bool onGraph = false;      // the last plan started from a graph node
    bool partial = false;      // the last plan could not reach the goal
    float skipT = 0.0f;        // seconds until the next skip-ahead test walk
    float strandedT = 0.0f;    // seconds on a floor off the graph (MapNav::stranded)
    std::vector<float> leap;   // per waypoint: aim time of the leap into it (Edge::leapT), 0 = walk
    std::vector<int> portal;   // per waypoint: its node if a portal (teleporter, pad, lift), else -1
    bool intoPortal = false;   // at the portal waypoint: heading on into its trigger
};

// A leap steer() asks for this frame: launch the body (MapNav::startLeap).
struct NavLeap {
    bool go = false;
    float vx = 0.0f, vz = 0.0f;  // horizontal launch velocity, units/s
};

class MapNav {
public:
    static constexpr float kCell = 1.0f;     // lattice spacing, game units
    static constexpr float kMaxDrop = 12.0f; // deepest ledge drop taken, units

    // leapT > 0: a leap, launched at (to - from) / leapT horizontally (its
    // aim time: the flight time, or less where rising against a ledge's
    // face costs ground).
    struct Edge { int to; float cost; float leapT = 0.0f; };
    struct Node {
        Vec3 feet;
        int firstEdge = 0, edgeCount = 0;
        int nextInCell = -1;  // other floors of the same cell
        bool portal = false;  // in a teleporter's trigger: one edge, to its exit
        Vec3 into;            // portal: the trigger's center (at feet height), where
                              // steer() leads a bot on from the node to touch it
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
    // leaps (optional) gets, per waypoint, the leapT of the edge into it
    // (0 = walked).
    // portals (optional): per waypoint, its node if a portal node, else -1.
    bool findPath(int from, int to, std::vector<Vec3>& out, std::vector<float>* leaps = nullptr,
                  std::vector<int>* portals = nullptr) const;

    // Where a bot at `feet` heads this frame to reach `goal` (feet height
    // of the goal's floor). Straight at the goal when it is near, on the
    // same level, and a body-wide corridor with floor all the way leads
    // there; otherwise along a path, re-planned every ~0.5 s, when the
    // goal moves, or when the watchdog finds the bot stuck. Waypoints are
    // skipped only when a test walk with the real body box gets there.
    // When the next waypoint is a leap and the bot stands at its start,
    // `leap` (if given) is set: the caller launches a grounded body with
    // startLeap and stops steering it until it lands.
    Vec3 steer(const MapCollision& col, NavAgent& a, const Vec3& feet, const Vec3& goal,
               bool wantsToMove, float dt, NavLeap* leap = nullptr) const;

    // Leaps: a jump (JUMP_VELOCITY up, PLAYER_GRAVITY) at a fixed
    // horizontal speed, tried at these speeds (units/s; the player runs
    // at 10). Flights longer than kLeapMaxTime are not leaps.
    static constexpr float kLeapSpeeds[2] = {3.5f, 7.0f};
    static constexpr float kLeapMaxTime = 1.5f;
    static constexpr float kLeapCost = 1.5f;
    // A leap across a gap may land this much lower than it starts.
    static constexpr float kLeapMaxDrop = 3.0f;
    // Unstick hop: across in about this long (a jump comes back down to a
    // step's height after ~0.6 s).
    static constexpr float kHopTime = 0.6f;  // on top of the distance: walking wins when it can
    static void startLeap(MapBody& b, const NavLeap& l);
    int leapEdgeCount() const { return leapEdges_; }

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
    int leapEdges_ = 0;

    // A* scratch, reused between searches (generation-stamped).
    mutable std::vector<float> g_;
    mutable std::vector<int> parent_;
    mutable std::vector<float> parentLeap_;  // leapT of the edge from the parent
    mutable std::vector<uint32_t> stamp_;
    mutable uint32_t gen_ = 0;

    static int64_t key(int ix, int iz) {
        return (int64_t)(((uint64_t)(uint32_t)ix << 32) | (uint32_t)iz);
    }
    int findInCell(int ix, int iz, float y, float tol) const;
};
