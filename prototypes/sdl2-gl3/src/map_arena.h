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
// Brush models (doors, lifts) are left out this slice: they neither block
// nor carry, so a closed door is passable and a lift is a hole.
#pragma once
#include "game_math.h"
#include "world_bsp.h"
#include "map_nav.h"
#include "map_items.h"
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
};

class MapCollision {
public:
    // World brushes only (model 0); solid + player clip.
    void build(const BspData& data);
    bool empty() const { return brushes_.empty(); }
    size_t brushCount() const { return brushes_.size(); }

    // Q3 space: box (center, half extents) overlaps a brush. Player clip
    // counts only when includeClip is set (movement, not shots).
    bool boxBlocked(const float centerQ[3], const float halfQ[3], bool includeClip = true) const;
    // Fraction along a->b (Q3 space) where the segment first enters a
    // CONTENTS_SOLID brush; 0 when it starts inside, 1 when clear.
    float traceQ(const float aQ[3], const float bQ[3]) const;

    // Game units ------------------------------------------------------
    float trace(const Vec3& a, const Vec3& b) const;
    bool bodyBlocked(const Vec3& feet) const;
    // Horizontal move (dx, dz) with step-up and sliding, then jump and
    // gravity. Settles the body first if it was never placed.
    void move(MapBody& body, float dx, float dz, float dt, bool jump,
              float jumpVelocity, float gravity) const;
    // Put `feet` on the floor below (raising it out of solid first, up to
    // 2 units). False if no floor within maxDrop.
    bool settle(Vec3& feet, float maxDrop = 16.0f) const;

    static constexpr float kHalfWidthQ = 15.0f;
    static constexpr float kHeightQ = 56.0f;
    static constexpr float kStepQ = 18.0f;
    static constexpr float kAirControl = 0.25f;  // steering share in pad flights

private:
    struct Plane { float n[3]; float d; };
    struct Brush {
        int first = 0, count = 0;
        float mins[3], maxs[3];
        bool clip = false;
    };
    std::vector<Plane> planes_;
    std::vector<Brush> brushes_;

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
    // Pickups (map_items.h) as the map places them, all available: a run
    // copies them and tracks its own respawn clocks.
    const std::vector<MapItems::Item>& items() const { return items_; }
    // A body touching a jump pad trigger is launched (vy, vx/vz,
    // launched) with the pad's Q3 climb, aimed at its landing spot; not
    // again while still rising from it. True if launched;
    // bots stop steering until they land and re-plan then.
    bool jumpPad(MapBody& body) const;
    // Velocity a pad gives so the top of the arc is at `target`, from
    // `from` (Q3 AimAtTarget). False if the target is not above it.
    static bool padVelocity(const Vec3& from, const Vec3& target, float gravity, Vec3& vel);
    // Game yaw (forward = (sin, -cos)) of a Q3 "angle" (degrees, 0 = +x,
    // counter-clockwise toward +y).
    static float yawFromQ3Angle(float deg);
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
    // the player, fanning out around reused spawns.
    Vec3 botSpawn(const Vec3& playerPos, int index) const;

    void draw(const Mat4& proj, const Mat4& view, const Vec3& eye);
    void setLook(float neon, float time) { world_.setLook(neon, time); }

private:
    WorldBsp world_;
    MapCollision col_;
    MapNav nav_;
    std::string name_;
    std::vector<Vec3> spawns_;
    std::vector<MapTeleporter> teleporters_;
    std::vector<MapJumpPad> jumpPads_;
    std::vector<MapItems::Item> items_;
    float extent_ = 40.0f;
    float minY_ = -100.0f;
};
