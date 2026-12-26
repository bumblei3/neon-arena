// map_arena.h - Play the wave mode on an OpenArena BSP map.
//
// The game keeps its own units (y up, 10 u/s run speed); the BSP stays in
// Q3 units (z up, 320 u/s). One game unit is 32 Q3 units, so the speeds,
// the 56 u player box and the 45 u jump line up with the game's numbers.
// GL coordinates of the parsed map are (Qx, Qz, -Qy); game = GL / 32.
//
// MapCollision is CPU-only (unit-tested without GL): exact box-vs-brush
// overlap (brush planes pushed out by the box), AABB pre-reject per brush,
// stair step-up, wall sliding, gravity, and a segment trace for shots.
// Brush models (doors, lifts, func_static) are tested at a per-model
// offset that MapArena moves each frame (map_movers.h); a model collides
// only once it is switched on.
#pragma once
#include "core/game_math.h"
#include "world/world_bsp.h"
#include "world/map_nav.h"
#include "world/map_items.h"
#include "world/map_movers.h"
#include <cstdint>
#include <string>
#include <vector>

constexpr float MAP_Q_PER_UNIT = 32.0f;

inline Vec3 mapQToGame(float qx, float qy, float qz) {
    return Vec3(qx / MAP_Q_PER_UNIT, qz / MAP_Q_PER_UNIT, -qy / MAP_Q_PER_UNIT);
}
inline void mapGameToQ(const Vec3& g, float q[3]) {
    q[0] = g.x * MAP_Q_PER_UNIT;
    q[1] = -g.z * MAP_Q_PER_UNIT;
    q[2] = g.y * MAP_Q_PER_UNIT;
}

// A walking body on the map (player or bot), feet position in game units.
struct MapBody {
    Vec3 feet{0, 0, 0};
    float vy = 0.0f;        // vertical speed, game units/s
    bool grounded = false;
    bool placed = false;    // false: settle onto the floor before moving
    // Jump pad flight: horizontal speed (game units/s) carried until the
    // body lands; the caller's own move counts only kAirControl of it.
    bool launched = false;
    float vx = 0.0f, vz = 0.0f;
    // Liquids (MapCollision::move sets these): Q3's water level (0 dry,
    // 1 feet, 2 waist, 3 head under) and the liquid at the feet
    // (MapCollision::kLava / kSlime / kWater, 0 none).
    int waterLevel = 0;
    int liquid = 0;
    // In a liquid: swim up (the player's jump key; bots and the nav graph
    // always) or sink slowly. Swimming up ends floating at the surface
    // (kFloatDepthQ under it), which counts as grounded: a floor to walk
    // on, at kSwimScale of the speed (the callers scale their steps). A
    // body on the bottom walks there (underwater tunnels and stairs, as
    // the nav graph's walks); only one off the floor swims.
    bool swimUp = true;
    bool floating = false;
    // Marooned clock (MapArena::marooned). Kept here, not in NavAgent:
    // every pad flight and landing starts that one afresh.
    Vec3 campPos{0, 0, 0};
    float campT = 0.0f;
    // Clock of MapArena::unwedge.
    Vec3 wedgePos{0, 0, 0};
    float wedgeT = 0.0f;
};

class MapCollision {
public:
    // Solid + player clip brushes: the world (model 0) and, kept apart,
    // the brush models (all off until setModelActive).
    void build(const BspData& data);
    bool empty() const { return brushes_.empty(); }
    size_t brushCount() const { return brushes_.size(); }

    // Brush models ----------------------------------------------------
    // A model collides only when active (a door, lift or func_static the
    // map spawns). Its brushes are tested moved by its offset (Q3 units:
    // entity origin plus how far it has moved).
    void setModelActive(int model, bool active);
    void setModelOffset(int model, const float offQ[3]);
    void modelOffset(int model, float outQ[3]) const;
    // Nav view: models marked nav-open (doors that open by themselves)
    // do not collide while it is on; MapArena turns it on to build the
    // walk graph.
    void setModelNavOpen(int model, bool open);
    bool modelNavOpen(int model) const {
        return model > 0 && (size_t)model < models_.size() && models_[(size_t)model].navOpen;
    }
    void setNavView(bool on) { navView_ = on; }
    // A body standing at `feet` overlaps model `model` / stands on it
    // (feet within a little of its top, not inside it).
    bool bodyInModel(const Vec3& feet, int model) const;
    bool bodyOnModel(const Vec3& feet, int model) const;

    // Q3 space: box (center, half extents) overlaps a brush. Player clip
    // counts only when includeClip is set (movement, not shots).
    bool boxBlocked(const float centerQ[3], const float halfQ[3], bool includeClip = true) const;
    // Fraction along a->b (Q3 space) where the segment first enters a
    // CONTENTS_SOLID brush; 0 when it starts inside, 1 when clear.
    // modelHit (if given) gets the brush model hit first, 0 for the world,
    // -1 when clear.
    float traceQ(const float aQ[3], const float bQ[3], int* modelHit = nullptr) const;

    // Game units ------------------------------------------------------
    float trace(const Vec3& a, const Vec3& b, int* modelHit = nullptr) const;
    bool bodyBlocked(const Vec3& feet) const;
    // Horizontal move (dx, dz) with step-up and sliding, then jump and
    // gravity. Settles the body first if it was never placed.
    void move(MapBody& body, float dx, float dz, float dt, bool jump,
              float jumpVelocity, float gravity) const;
    // Put `feet` on the floor below (raising it out of solid first, up to
    // 2 units). False if no floor within maxDrop.
    // floatOnLiquid: a liquid on the way down deep enough to float in
    // stops it at the float height (a swimming body's floor).
    bool settle(Vec3& feet, float maxDrop = 16.0f, bool floatOnLiquid = false) const;

    // Liquids (world brushes) -----------------------------------------
    static constexpr int kLava = 8, kSlime = 16, kWater = 32;
    static constexpr float kFloatDepthQ = 36.0f;   // feet under the surface when floating
    static constexpr float kWaterClimbQ = 56.0f;   // climb out over a pool's edge (Q3 water jump)
    static constexpr float kSwimScale = 0.5f;      // Q3 pm_swimScale
    static constexpr float kSwimUpQ = 160.0f;      // Q3 units/s up (swim speed)
    static constexpr float kSinkQ = -60.0f;        // Q3 units/s, no input
    static constexpr float kWaterAccel = 4.0f;     // 1/s toward those speeds
    size_t liquidCount() const { return liquids_.size(); }
    // Liquid brush i's bounds (Q3 space) and contents.
    void liquidBoundsQ(size_t i, float lo[3], float hi[3], int& kind) const {
        for (int a = 0; a < 3; a++) { lo[a] = liquids_[i].mins[a]; hi[a] = liquids_[i].maxs[a]; }
        kind = liquidKind_[i];
    }
    // Liquid contents at a point (Q3 space), 0 when dry.
    int liquidAtQ(const float pQ[3]) const;
    // Q3's water level of a body with its feet at `feet` (points 1, 25
    // and 50 Q3 units above them); kind: the liquid at the feet.
    int waterLevel(const Vec3& feet, int* kind = nullptr) const;
    // Lava or slime at the feet (the nav graph keeps off).
    bool harmfulLiquid(const Vec3& feet) const;
    // Lethal trigger_hurt boxes (game units; MapArena sets them): the nav
    // graph keeps off them, like lava.
    void setDeathZones(std::vector<std::pair<Vec3, Vec3>> boxes) { deathZones_ = std::move(boxes); }
    bool inDeathZone(const Vec3& feet) const;

    static constexpr float kHalfWidthQ = 15.0f;
    static constexpr float kHeightQ = 56.0f;
    static constexpr float kStepQ = 18.0f;
    static constexpr float kAirControl = 0.25f;  // steering share in pad flights
    static constexpr float kPatchThicknessQ = 2.0f;  // curved surface brushes
    // Triangle brushes made from curved surfaces (world and brush models).
    size_t patchBrushCount() const { return patchBrushes_; }

private:
    struct Plane { float n[3]; float d; };
    struct Brush {
        int first = 0, count = 0;
        float mins[3], maxs[3];
        bool clip = false;
        // kids > 0: a group of curved surface triangles (no planes of its
        // own; mins/maxs bound them), patchKids_[first .. first + kids).
        int kids = 0;
    };
    std::vector<Plane> planes_;
    std::vector<Brush> brushes_;
    std::vector<Brush> patchKids_;
    // Brush models: their brushes (planes in planes_), local bounds,
    // offset and switches. Index = BSP model number.
    struct Model {
        std::vector<Brush> brushes;
        float mins[3] = {0, 0, 0}, maxs[3] = {0, 0, 0};
        float off[3] = {0, 0, 0};
        bool active = false, navOpen = false;
    };
    std::vector<Model> models_;
    std::vector<Brush> liquids_;   // planes in planes_
    std::vector<std::pair<Vec3, Vec3>> deathZones_;
    std::vector<int> liquidKind_;
    float liqLo_[3] = {0, 0, 0}, liqHi_[3] = {0, 0, 0};
    bool pointInBrush(const Brush& b, const float p[3]) const;
    // Highest liquid surface over (x, y) within [zLo, zHi] with at least
    // kFloatDepthQ of liquid under it; false if none.
    bool floatSurfaceQ(float x, float y, float zLo, float zHi, float& top) const;
    bool navView_ = false;
    bool modelUsable(const Model& m) const { return m.active && !(navView_ && m.navOpen); }
    // A thin convex brush around triangle p0 p1 p2 (curved surfaces),
    // appended to patchKids_. False if degenerate.
    bool addTriangleBrush(const float p0[3], const float p1[3], const float p2[3], bool clip);
    // Groups the patch kids from `first` on (kPatchGroup at a time) into
    // brushes of the world (model 0) or brush model `model`.
    void addPatchGroups(size_t first, bool clip, int model);
    static constexpr int kPatchGroup = 16;
    size_t patchBrushes_ = 0;
    // Box vs one brush (box center already in the brush's frame).
    bool boxInBrush(const Brush& b, const float c[3], const float h[3]) const;
    // Segment vs one brush: entry fraction (or -1 none); inside: starts in it.
    float segInBrush(const Brush& b, const float a[3], const float bq[3], bool& inside) const;

    // Uniform grid over the Q3 x/y plane (brush indices per cell), so a
    // query only tests the brushes near it. Brushes without finite bounds
    // go in wide_ and are always tested. stamp_ dedupes brushes spanning
    // several cells (single-threaded use only).
    static constexpr float kGridQ = 128.0f;
    float gridMin_[2] = {0, 0};
    int gridW_ = 0, gridH_ = 0;
    std::vector<int> cellStart_, cellBrushes_, wide_;
    mutable std::vector<uint32_t> stamp_;
    mutable uint32_t stampGen_ = 0;
    // Calls fn(brush) for each brush whose cells overlap [lo, hi] (x/y).
    // Returns false (and calls nothing) when the range is too big to be
    // worth it; the caller then scans all brushes.
    template <class Fn> bool forEachNear(const float lo[2], const float hi[2], Fn&& fn) const;

    // Same for the brushes whose cells segment a->b (Q3) passes over:
    // long traces walk the grid instead of scanning every brush.
    template <class Fn> bool forEachAlong(const float a[3], const float b[3], Fn&& fn) const;

    bool feetBlockedQ(const float feetQ[3]) const;
    // Move one axis in substeps; on contact, bisect to the touching
    // position and return true.
    bool slideAxisQ(float feetQ[3], int axis, float delta) const;
};

class MapArena {
public:
    // maps/<name>.bsp from the pk3s (textures too). Needs a GL context.
    bool load(const std::string& name, const std::vector<std::string>& pk3Paths);
    // Collision, spawns and extent from parsed data (no GL; tests).
    bool initFromData(const BspData& data);
    void shutdown();

    const std::string& name() const { return name_; }
    const MapCollision& collision() const { return col_; }
    const WorldBsp& world() const { return world_; }
    WorldBsp& world() { return world_; }
    // Walkable graph for bot routing, built from the spawns on load.
    const MapNav& nav() const { return nav_; }
    // Spawn feet positions (game units), settled on the floor.
    const std::vector<Vec3>& spawns() const { return spawns_; }
    // Teleporters with an exit that has a floor (game units).
    const std::vector<MapTeleporter>& teleporters() const { return teleporters_; }
    // A body touching a teleporter trigger comes out at its exit: feet
    // moved, falling stopped. True if it was teleported; yawOut (if not
    // null) gets the exit's facing. Callers reset bot routing then.
    bool teleport(MapBody& body, float* yawOut = nullptr) const;
    // Jump pads with a target above them and a landing spot (game units).
    const std::vector<MapJumpPad>& jumpPads() const { return jumpPads_; }
    // trigger_hurt volumes; hurtZoneAt: the zone a body at `feet` touches
    // (-1: none; a lethal one first). Falling into a pit's death floor
    // costs the player kFallPenalty and puts it back on safe ground.
    const std::vector<MapHurtZone>& hurtZones() const { return hurtZones_; }
    int hurtZoneAt(const Vec3& feet) const;
    bool inLethalZone(const Vec3& feet) const {
        const int i = hurtZoneAt(feet);
        return i >= 0 && hurtZones_[(size_t)i].lethal();
    }
    static constexpr float kFallPenalty = 25.0f;
    // A body with its feet here drops into a pit or out of the map: no
    // floor below, or a lethal zone at or above it. A lower floor is fine.
    bool overPit(const Vec3& feet) const;
    // Walking stops at the edge of a pit: shortens the step (dx, dz) of a
    // grounded body, sliding along the edge if one axis is safe. Callers
    // skip it for a jump, so jumping off stays possible. steppedOff: the
    // body walked down off a ledge and is still falling; it stays over
    // the lower floor.
    void guardEdge(const MapBody& body, float& dx, float& dz, bool steppedOff = false) const;
    // Safe to come back to after a fall: a floor with some room around it.
    bool safeGround(const MapBody& body) const;
    // Pickups (map_items.h) as the map places them, all available: a run
    // copies them and tracks its own respawn clocks.
    const std::vector<MapItems::Item>& items() const { return items_; }
    // A body touching a jump pad trigger is launched (vy, vx/vz,
    // launched) with the pad's Q3 climb, aimed at its landing spot; not
    // again while still rising from it. True if launched;
    // bots stop steering until they land and re-plan then.
    // bot: aimed at the pad's botLand (MapJumpPad) instead of its land.
    bool jumpPad(MapBody& body, bool bot = false) const;
    // Velocity a pad gives so the top of the arc is at `target`, from
    // `from` (Q3 AimAtTarget). False if the target is not above it.
    static bool padVelocity(const Vec3& from, const Vec3& target, float gravity, Vec3& vel);
    // Game yaw (forward = (sin, -cos)) of a Q3 "angle" (degrees, 0 = +x,
    // counter-clockwise toward +y).
    static float yawFromQ3Angle(float deg);
    // Doors, lifts and buttons (map_movers.h).
    const MapMovers& movers() const { return movers_; }
    // A body the movers act on: player or bot. Only the player presses
    // buttons.
    struct MoverBody {
        MapBody* body = nullptr;
        bool player = false;
        float* yaw = nullptr;  // turned along on a rotating part (may be null)
    };
    // One frame of the movers: triggers touched by the bodies use their
    // doors and lifts, buttons the player touches are pressed (bots press
    // theirs in botErrand), and every
    // moving mover moves by dt. A mover carries the bodies standing on it
    // and pushes those in its way; if one cannot be pushed (a wall behind
    // it) the mover turns around, a crusher waits. Returns true if any
    // body was moved.
    bool updateMovers(float dt, const std::vector<MoverBody>& bodies);
    // A shot (by the player) hit brush model `model` (MapCollision::trace
    // modelHit): a shootable door or button there is used.
    void shootModel(int model);
    // A bot on a rising lift keeps to its middle (walking on toward the
    // exit would put it over the edge, against the floor above): true and
    // the lift's middle (feet height) while `feet` stands on one.
    bool liftHold(const Vec3& feet, Vec3& middle) const;
    // Keeps a body at feet, heading for steer, out from under a lift that
    // is not down: under it, `to` is the nearest way out of the shaft;
    // about to walk in, `to` is feet (wait there). False: go on. A lift
    // turns back at a body below it, so whoever waited in the shaft kept
    // it up for good (oa_dm2). The same at the top: whoever wants to go
    // down waits off the lift, which stays up while somebody stands on it.
    bool liftClear(const Vec3& feet, const Vec3& steer, Vec3& to) const;
    // Lifts as nav portals: standing on one at the bottom leads to the
    // floor beside its top (game units). For tests and the walk check.
    const std::vector<MapTeleporter>& liftPortals() const { return liftPortals_; }

    // Doors worked by buttons. The nav graph routes through them; a bot
    // that finds one shut in its way (stuck at it, or its next leg runs
    // through it) goes and presses a button for it, or shoots it when it
    // is shootable and in sight; bots press buttons by touch as players
    // do. A door with no button in reach opens when a body walks into it.
    struct ButtonDoor {
        int door = -1;             // the door team's master (mover index)
        std::vector<int> buttons;  // movers whose target is the door
    };
    const std::vector<ButtonDoor>& buttonDoors() const { return buttonDoors_; }
    // Where a bot stands to press button b (feet; graph node beside it),
    // false if none in reach.
    bool buttonApproach(int b, Vec3& feet) const;
    // A bot at `feet` with nav state `a`, heading for `goal`: true and
    // the goal replaced while it is on a button errand (it may start one
    // here, or shoot a shootable button and carry on).
    bool botErrand(NavAgent& a, const Vec3& feet, Vec3& goal, float dt);
    static constexpr float kErrandMaxTime = 20.0f;
    // A mover roaming further than this (Q3 units) is not in the nav graph.
    static constexpr float kRoamNavQ = 16.0f;
    static constexpr float kErrandWalkSpeed = 2.0f;  // pace the door is held open for (u/s)

    // Half-size of an origin-centered square containing the map; used as
    // arenaSize so the flat-arena clamps never cut into the map.
    float extent() const { return extent_; }
    // Below this height a body has fallen out of the map.
    float killY() const { return minY_ - 8.0f; }

    // Map names ("oa_dm1") from pk3 entry names: maps/<name>.bsp at the top
    // of maps/, lower-cased, sorted, without duplicates.
    static std::vector<std::string> mapNamesFromEntries(const std::vector<std::string>& entries);
    // Same over the entries of the given pk3s.
    static std::vector<std::string> listMaps(const std::vector<std::string>& pk3Paths);

    // Player start: random spawn, facing the map's spawn centroid.
    Vec3 playerSpawn(float& yawOut) const;
    // Bot spawn `index` of a wave: cycles through the spawns farthest from
    // the player, fanning out around reused spawns. Spawns within
    // kExposedSpawnDist (x/z) in sight of the player are left out while
    // another is free; when none is, the nearest team spawns not in view.
    static constexpr float kExposedSpawnDist = 20.0f;  // shooters' reach
    Vec3 botSpawn(const Vec3& playerPos, int index) const;
    // A bot that has stayed within kMaroonedRadius (x/z) for
    // kMaroonedTime while its goal is elsewhere and out of sight: wedged
    // in a nook, tossed up and down by a pad, or on a floor with no way
    // to the goal. The caller puts it back in at a far spawn, as one that
    // fell out; the wave could not end otherwise.
    static constexpr float kMaroonedRadius = 3.0f;
    static constexpr float kMaroonedTime = 12.0f;
    bool marooned(MapBody& body, const Vec3& goal, float dt) const;
    // A body that has not got anywhere for kWedgedTime while it tries to,
    // in a hole too deep to jump out of and as wide as itself (the lamp
    // holes in oa_dm2's floor): lifted out onto the floor beside it, and
    // true. The way there has to be open, and no jump may get it out.
    static constexpr float kWedgedTime = 1.5f;
    bool unwedge(MapBody& body, bool trying, float dt) const;

    void draw(const Mat4& proj, const Mat4& view, const Vec3& eye);
    void setLook(float neon, float time) { world_.setLook(neon, time); }

private:
    WorldBsp world_;
    MapCollision col_;
    MapMovers movers_;
    std::vector<MapTeleporter> liftPortals_;
    std::vector<ButtonDoor> buttonDoors_;
    std::vector<Vec3> buttonApproach_;  // per mover: approach feet (buttons only)
    std::vector<char> buttonReach_;     // per mover: approach found
    void holdDoorsFor(int button);      // a bot pressed it: its doors stay open for the walk back
    // Lift exits: put the plat at the top, find a floor beside it a body
    // walks onto from the plat's middle. False if there is none.
    bool liftExit(int mover, Vec3& exit);
    // Collision and drawing follow the movers' current places.
    void applyMoverOffsets();
    MapNav nav_;
    std::string name_;
    std::vector<Vec3> spawns_;     // player starts (info_player_*)
    std::vector<Vec3> teamSpawns_; // CTF team spawns, bots' fallback
    std::vector<MapTeleporter> teleporters_;
    std::vector<MapJumpPad> jumpPads_;
    std::vector<MapHurtZone> hurtZones_;
    std::vector<MapItems::Item> items_;
    float extent_ = 40.0f;
    float minY_ = -100.0f;
};
