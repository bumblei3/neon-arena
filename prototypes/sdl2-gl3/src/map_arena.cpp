// map_arena.cpp - see map_arena.h
#include "map_arena.h"
#include "config.h"
#include "md3.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numeric>

namespace {
constexpr float kBig = 1e9f;
// Positive distance at which a box counts as clear of a plane. Touching
// (distance 0) is clear, so a body resting on a floor is not "inside" it.
constexpr float kContactEps = -0.01f;
constexpr float kSubstepQ = 8.0f;
}  // namespace

// ---------------------------------------------------------------------------
// MapCollision
// ---------------------------------------------------------------------------

void MapCollision::build(const BspData& data) {
    planes_.clear();
    brushes_.clear();
    for (const auto& b : data.solidBrushes) {
        if (b.modelIdx != 0) continue;  // movers: not this slice
        Brush br;
        br.first = (int)planes_.size();
        br.clip = b.playerClip;
        for (int a = 0; a < 3; a++) { br.mins[a] = -kBig; br.maxs[a] = kBig; }
        for (int s = b.firstSide; s < b.firstSide + b.numSides; s++) {
            if (s < 0 || (size_t)s >= data.brushSides.size()) continue;
            int pn = data.brushSides[s].planeNum;
            uint32_t pi = pn >= 0 ? (uint32_t)pn : (uint32_t)(-pn);
            if (pi >= data.planes.size()) continue;
            Plane p;
            const auto& src = data.planes[pi];
            float sign = pn < 0 ? -1.0f : 1.0f;
            for (int a = 0; a < 3; a++) p.n[a] = src.n[a] * sign;
            p.d = src.d * sign;
            planes_.push_back(p);
            // Axial sides bound the brush (q3map emits all six for every
            // brush); they give the AABB used for the cheap pre-reject.
            for (int a = 0; a < 3; a++) {
                bool axial = std::fabs(std::fabs(p.n[a]) - 1.0f) < 1e-4f;
                if (!axial) continue;
                if (p.n[a] > 0) br.maxs[a] = std::min(br.maxs[a], p.d);
                else br.mins[a] = std::max(br.mins[a], -p.d);
            }
        }
        br.count = (int)planes_.size() - br.first;
        if (br.count > 0) brushes_.push_back(br);
    }

    // Spatial grid (x/y in Q3 space).
    cellStart_.clear(); cellBrushes_.clear(); wide_.clear();
    gridW_ = gridH_ = 0;
    auto finite = [](const Brush& b) {
        return b.mins[0] > -kBig * 0.5f && b.maxs[0] < kBig * 0.5f &&
               b.mins[1] > -kBig * 0.5f && b.maxs[1] < kBig * 0.5f;
    };
    float lo[2] = {kBig, kBig}, hi[2] = {-kBig, -kBig};
    for (const auto& b : brushes_) {
        if (!finite(b)) continue;
        for (int a = 0; a < 2; a++) { lo[a] = std::min(lo[a], b.mins[a]); hi[a] = std::max(hi[a], b.maxs[a]); }
    }
    if (lo[0] <= hi[0]) {
        gridMin_[0] = lo[0]; gridMin_[1] = lo[1];
        gridW_ = std::max(1, (int)std::ceil((hi[0] - lo[0]) / kGridQ));
        gridH_ = std::max(1, (int)std::ceil((hi[1] - lo[1]) / kGridQ));
        std::vector<std::vector<int>> cells((size_t)gridW_ * gridH_);
        for (size_t i = 0; i < brushes_.size(); i++) {
            const Brush& b = brushes_[i];
            if (!finite(b)) { wide_.push_back((int)i); continue; }
            int x0 = std::clamp((int)std::floor((b.mins[0] - gridMin_[0]) / kGridQ), 0, gridW_ - 1);
            int x1 = std::clamp((int)std::floor((b.maxs[0] - gridMin_[0]) / kGridQ), 0, gridW_ - 1);
            int y0 = std::clamp((int)std::floor((b.mins[1] - gridMin_[1]) / kGridQ), 0, gridH_ - 1);
            int y1 = std::clamp((int)std::floor((b.maxs[1] - gridMin_[1]) / kGridQ), 0, gridH_ - 1);
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++) cells[(size_t)y * gridW_ + x].push_back((int)i);
        }
        cellStart_.reserve(cells.size() + 1);
        for (auto& c : cells) {
            cellStart_.push_back((int)cellBrushes_.size());
            cellBrushes_.insert(cellBrushes_.end(), c.begin(), c.end());
        }
        cellStart_.push_back((int)cellBrushes_.size());
    } else {
        for (size_t i = 0; i < brushes_.size(); i++) wide_.push_back((int)i);
    }
    stamp_.assign(brushes_.size(), 0u);
    stampGen_ = 0;
}

template <class Fn>
bool MapCollision::forEachNear(const float lo[2], const float hi[2], Fn&& fn) const {
    if (gridW_ == 0) return false;
    int x0 = std::clamp((int)std::floor((lo[0] - gridMin_[0]) / kGridQ), 0, gridW_ - 1);
    int x1 = std::clamp((int)std::floor((hi[0] - gridMin_[0]) / kGridQ), 0, gridW_ - 1);
    int y0 = std::clamp((int)std::floor((lo[1] - gridMin_[1]) / kGridQ), 0, gridH_ - 1);
    int y1 = std::clamp((int)std::floor((hi[1] - gridMin_[1]) / kGridQ), 0, gridH_ - 1);
    if ((long)(x1 - x0 + 1) * (y1 - y0 + 1) > 64) return false;  // long trace: scan all
    if (++stampGen_ == 0) { std::fill(stamp_.begin(), stamp_.end(), 0u); stampGen_ = 1; }
    for (int i : wide_) { stamp_[(size_t)i] = stampGen_; if (fn(brushes_[(size_t)i])) return true; }
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            int c = y * gridW_ + x;
            for (int k = cellStart_[(size_t)c]; k < cellStart_[(size_t)c + 1]; k++) {
                int bi = cellBrushes_[(size_t)k];
                if (stamp_[(size_t)bi] == stampGen_) continue;
                stamp_[(size_t)bi] = stampGen_;
                if (fn(brushes_[(size_t)bi])) return true;
            }
        }
    }
    return true;
}

bool MapCollision::boxBlocked(const float c[3], const float h[3], bool includeClip) const {
    bool hit = false;
    auto test = [&](const Brush& b) {  // true: blocked (stops the scan)
        if (b.clip && !includeClip) return false;
        if (c[0] + h[0] <= b.mins[0] || c[0] - h[0] >= b.maxs[0] ||
            c[1] + h[1] <= b.mins[1] || c[1] - h[1] >= b.maxs[1] ||
            c[2] + h[2] <= b.mins[2] || c[2] - h[2] >= b.maxs[2])
            return false;
        bool separated = false;
        for (int i = b.first; i < b.first + b.count && !separated; i++) {
            const Plane& p = planes_[i];
            // Plane pushed out by the box's extent along the normal.
            float r = std::fabs(p.n[0]) * h[0] + std::fabs(p.n[1]) * h[1] + std::fabs(p.n[2]) * h[2];
            float dist = p.n[0] * c[0] + p.n[1] * c[1] + p.n[2] * c[2] - p.d - r;
            if (dist >= kContactEps) separated = true;
        }
        if (!separated) hit = true;
        return hit;
    };
    const float lo[2] = {c[0] - h[0], c[1] - h[1]}, hi[2] = {c[0] + h[0], c[1] + h[1]};
    if (!forEachNear(lo, hi, test))
        for (const auto& b : brushes_) if (test(b)) break;
    return hit;
}

float MapCollision::traceQ(const float a[3], const float bq[3]) const {
    float best = 1.0f;
    float smin[3], smax[3];
    for (int i = 0; i < 3; i++) {
        smin[i] = std::min(a[i], bq[i]);
        smax[i] = std::max(a[i], bq[i]);
    }
    bool inside = false;
    auto test = [&](const Brush& b) {  // true: starts inside (stops the scan)
        if (b.clip) return false;  // player clip lets shots through
        if (smax[0] < b.mins[0] || smin[0] > b.maxs[0] ||
            smax[1] < b.mins[1] || smin[1] > b.maxs[1] ||
            smax[2] < b.mins[2] || smin[2] > b.maxs[2])
            return false;
        float enter = -1.0f, exit = 1.0f;
        bool startsOutside = false, miss = false;
        for (int i = b.first; i < b.first + b.count; i++) {
            const Plane& p = planes_[i];
            float da = p.n[0] * a[0] + p.n[1] * a[1] + p.n[2] * a[2] - p.d;
            float db = p.n[0] * bq[0] + p.n[1] * bq[1] + p.n[2] * bq[2] - p.d;
            if (da > 0.0f && db > 0.0f) { miss = true; break; }  // fully outside this side
            if (da <= 0.0f && db <= 0.0f) continue;              // fully behind it
            float f = da / (da - db);
            if (da > 0.0f) { startsOutside = true; enter = std::max(enter, f); }
            else exit = std::min(exit, f);
        }
        if (miss) return false;
        if (!startsOutside) { inside = true; return true; }  // starts inside solid
        if (enter <= exit && enter >= 0.0f) best = std::min(best, enter);
        return false;
    };
    if (!forEachNear(smin, smax, test))
        for (const auto& b : brushes_) if (test(b)) break;
    return inside ? 0.0f : best;
}

float MapCollision::trace(const Vec3& a, const Vec3& b) const {
    float qa[3], qb[3];
    mapGameToQ(a, qa);
    mapGameToQ(b, qb);
    return traceQ(qa, qb);
}

bool MapCollision::feetBlockedQ(const float f[3]) const {
    const float c[3] = {f[0], f[1], f[2] + kHeightQ * 0.5f};
    const float h[3] = {kHalfWidthQ, kHalfWidthQ, kHeightQ * 0.5f};
    return boxBlocked(c, h, true);
}

bool MapCollision::bodyBlocked(const Vec3& feet) const {
    float f[3];
    mapGameToQ(feet, f);
    return feetBlockedQ(f);
}

bool MapCollision::slideAxisQ(float f[3], int axis, float delta) const {
    if (delta == 0.0f) return false;
    int steps = (int)std::ceil(std::fabs(delta) / kSubstepQ);
    float step = delta / (float)steps;
    for (int i = 0; i < steps; i++) {
        float from = f[axis];
        f[axis] = from + step;
        if (feetBlockedQ(f)) {
            // Bisect between the last free and the blocked position so the
            // body ends up touching (floors: no hovering, no false airtime).
            float lo = from, hi = f[axis];
            for (int k = 0; k < 8; k++) {
                float mid = 0.5f * (lo + hi);
                f[axis] = mid;
                if (feetBlockedQ(f)) hi = mid; else lo = mid;
            }
            f[axis] = lo;
            return true;
        }
    }
    return false;
}

bool MapCollision::settle(Vec3& feet, float maxDrop) const {
    float f[3];
    mapGameToQ(feet, f);
    for (int i = 0; i < 16 && feetBlockedQ(f); i++) f[2] += 4.0f;  // out of solid
    if (feetBlockedQ(f)) return false;
    float probe[3] = {f[0], f[1], f[2]};
    if (!slideAxisQ(probe, 2, -maxDrop * MAP_Q_PER_UNIT)) return false;  // no floor
    feet = mapQToGame(probe[0], probe[1], probe[2]);
    return true;
}

void MapCollision::move(MapBody& b, float dx, float dz, float dt, bool jump,
                        float jumpVelocity, float gravity) const {
    if (!b.placed) {
        b.grounded = settle(b.feet);
        b.vy = 0.0f;
        b.placed = true;
    }
    if (b.launched) {  // jump pad flight: momentum plus a little steering
        dx = b.vx * dt + dx * kAirControl;
        dz = b.vz * dt + dz * kAirControl;
    }
    float f[3];
    mapGameToQ(b.feet, f);
    const float dxQ = dx * MAP_Q_PER_UNIT, dyQ = -dz * MAP_Q_PER_UNIT;

    // Horizontal: slide per axis; if a grounded body is blocked, also try
    // the same move lifted by a stair step and keep whichever got farther.
    float a[3] = {f[0], f[1], f[2]};
    const bool blockedX = slideAxisQ(a, 0, dxQ);
    const bool blockedZ = slideAxisQ(a, 1, dyQ);
    const bool blocked = blockedX || blockedZ;
    if (b.launched && b.vy <= 0.0f) {  // falling into a wall stops the flight on that axis;
        if (blockedX) b.vx = 0.0f;       // rising, the pad's rim may block only the first frames
        if (blockedZ) b.vz = 0.0f;
    }
    if (blocked && b.grounded) {
        float s[3] = {f[0], f[1], f[2] + kStepQ};
        if (!feetBlockedQ(s)) {
            slideAxisQ(s, 0, dxQ);
            slideAxisQ(s, 1, dyQ);
            slideAxisQ(s, 2, -kStepQ - 1.0f);  // back down onto the step
            float gainA = std::hypot(a[0] - f[0], a[1] - f[1]);
            float gainS = std::hypot(s[0] - f[0], s[1] - f[1]);
            if (gainS > gainA + 0.25f) { a[0] = s[0]; a[1] = s[1]; a[2] = s[2]; }
        }
    }
    f[0] = a[0]; f[1] = a[1]; f[2] = a[2];

    // Vertical
    if (jump && b.grounded) {
        b.vy = jumpVelocity;
        b.grounded = false;
    }
    if (b.grounded) {
        // Stay on the floor walking down stairs/slopes; walked off a
        // ledge when there is no floor within one step.
        float probe[3] = {f[0], f[1], f[2]};
        if (slideAxisQ(probe, 2, -kStepQ)) {
            f[2] = probe[2];
            b.vy = 0.0f;
        } else {
            b.grounded = false;
        }
    }
    if (!b.grounded) {
        b.vy -= gravity * dt;
        if (slideAxisQ(f, 2, b.vy * dt * MAP_Q_PER_UNIT)) {
            if (b.vy < 0.0f) b.grounded = true;
            b.vy = 0.0f;  // landed or bumped the ceiling
        }
    }
    if (b.grounded) {  // on the floor: a pad flight is over
        b.launched = false;
        b.vx = b.vz = 0.0f;
    }
    b.feet = mapQToGame(f[0], f[1], f[2]);
}

// ---------------------------------------------------------------------------
// MapArena
// ---------------------------------------------------------------------------

bool MapArena::initFromData(const BspData& data) {
    col_.build(data);
    spawns_.clear();
    for (const auto& p : data.spawnPointsQ) {
        // Spawn origins sit a little above the floor; settle drops them.
        // Points with no floor below (intermission cameras) are dropped.
        Vec3 feet = mapQToGame(p[0], p[1], p[2] - 16.0f);
        if (col_.settle(feet)) spawns_.push_back(feet);
    }
    teleporters_.clear();
    for (const auto& t : data.teleporters) {
        MapTeleporter mt;
        Vec3 a = mapQToGame(t.minsQ[0], t.minsQ[1], t.minsQ[2]);
        Vec3 b = mapQToGame(t.maxsQ[0], t.maxsQ[1], t.maxsQ[2]);
        mt.lo = Vec3(std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z));
        mt.hi = Vec3(std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z));
        // Q3 puts the player's origin (24 u above the feet) at the
        // destination; settle finds the floor under it.
        mt.dest = mapQToGame(t.destQ[0], t.destQ[1], t.destQ[2] - 24.0f);
        if (!col_.settle(mt.dest)) continue;  // exit with no floor: skip
        mt.destYaw = yawFromQ3Angle(t.destYawDeg);
        teleporters_.push_back(mt);
    }
    float ext = 0.0f, minY = kBig;
    for (size_t i = 0; i + 2 < data.verts.size(); i += 10) {
        ext = std::max(ext, std::fabs(data.verts[i]) / MAP_Q_PER_UNIT);
        ext = std::max(ext, std::fabs(data.verts[i + 2]) / MAP_Q_PER_UNIT);
        minY = std::min(minY, data.verts[i + 1] / MAP_Q_PER_UNIT);
    }
    extent_ = ext > 0.0f ? ext + 4.0f : 40.0f;
    minY_ = minY < kBig ? minY : -100.0f;
    // Jump pads: launch velocity toward the target, then fly the arc once
    // (no steering) to find where it comes down. Pads that aim down, never
    // land or drop out of the map are skipped.
    jumpPads_.clear();
    const float kill = killY();
    for (const auto& p : data.jumpPads) {
        MapJumpPad jp;
        Vec3 a = mapQToGame(p.minsQ[0], p.minsQ[1], p.minsQ[2]);
        Vec3 b = mapQToGame(p.maxsQ[0], p.maxsQ[1], p.maxsQ[2]);
        jp.lo = Vec3(std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z));
        jp.hi = Vec3(std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z));
        const Vec3 center = (jp.lo + jp.hi) * 0.5f;
        // Q3 aims the player's origin from the trigger's center; the feet
        // follow the same arc.
        const Vec3 target = mapQToGame(p.targetQ[0], p.targetQ[1], p.targetQ[2]);
        if (!padVelocity(center, target, PLAYER_GRAVITY, jp.vel)) continue;
        MapBody body;
        body.feet = Vec3(center.x, jp.lo.y + 0.5f, center.z);
        if (!col_.settle(body.feet, 4.0f)) continue;  // no pad floor under the trigger
        // Some triggers are thin slabs just under the pad's surface: let
        // them reach the floor a body stands on there.
        jp.hi.y = std::max(jp.hi.y, body.feet.y + 0.1f);
        jp.floorY = body.feet.y;
        body.placed = true;
        body.grounded = false;
        body.launched = true;
        body.vx = jp.vel.x;
        body.vy = jp.vel.y;
        body.vz = jp.vel.z;
        const float dt = 1.0f / 60.0f;
        float t = 0.0f;
        for (; t < 8.0f && body.launched && body.feet.y > kill; t += dt)
            col_.move(body, 0.0f, 0.0f, dt, false, JUMP_VELOCITY, PLAYER_GRAVITY);
        if (body.launched || body.feet.y <= kill) continue;
        jp.land = body.feet;
        jp.flightTime = t;
        jumpPads_.push_back(jp);
    }
    // Pickups: Q3 drops an item onto the floor below its origin (the
    // origin is the middle of a 30 u box) unless it is suspended.
    items_.clear();
    for (const auto& is : data.itemSpawns) {
        MapItems::Item it;
        if (!MapItems::kindFromClass(is.classname, it.kind)) continue;
        it.pos = mapQToGame(is.originQ[0], is.originQ[1], is.originQ[2] - 15.0f);
        if (!is.suspended && !col_.settle(it.pos, 8.0f)) continue;  // no floor: out of reach
        items_.push_back(it);
    }
    // The nav graph treats a pad like a teleporter to its landing spot,
    // costed by the flight time at about bot walking speed.
    std::vector<MapTeleporter> portals = teleporters_;
    for (const auto& jp : jumpPads_) {
        MapTeleporter mt;
        mt.lo = jp.lo;
        mt.hi = jp.hi;
        mt.dest = jp.land;
        mt.navCost = 0.5f + jp.flightTime * 4.0f;
        mt.minFeetY = jp.floorY - MapCollision::kStepQ / MAP_Q_PER_UNIT - 0.05f;  // a stair step below
        portals.push_back(mt);
    }
    nav_.build(col_, spawns_, killY(), 80000, &portals);
    return !spawns_.empty();
}

float MapArena::yawFromQ3Angle(float deg) {
    const float a = deg * 0.017453293f;
    // Q3 direction (cos a, sin a) in x/y is game (cos a, -sin a) in x/z;
    // forward (sin yaw, -cos yaw) matches it at yaw = atan2(cos a, sin a).
    return std::atan2(std::cos(a), std::sin(a));
}

bool MapArena::teleport(MapBody& body, float* yawOut) const {
    if (!body.placed) return false;
    const int i = teleporterAt(teleporters_, body.feet);
    if (i < 0) return false;
    const MapTeleporter& t = teleporters_[(size_t)i];
    body.feet = t.dest;
    body.vy = 0.0f;
    body.grounded = true;
    if (yawOut) *yawOut = t.destYaw;
    return true;
}

bool MapArena::padVelocity(const Vec3& from, const Vec3& target, float gravity, Vec3& vel) {
    const float height = target.y - from.y;
    if (height <= 0.0f || gravity <= 0.0f) return false;  // Q3 drops these pads too
    const float time = std::sqrt(2.0f * height / gravity);  // to the top of the arc
    vel = Vec3((target.x - from.x) / time, gravity * time, (target.z - from.z) / time);
    return true;
}

bool MapArena::jumpPad(MapBody& body) const {
    if (!body.placed) return false;
    const int i = jumpPadAt(jumpPads_, body.feet);
    if (i < 0) return false;
    if (body.launched && body.vy > 0.0f) return false;  // still rising from it
    const MapJumpPad& p = jumpPads_[(size_t)i];
    // Q3 uses the velocity aimed from the trigger's center wherever the
    // body touches it, so a body at the edge comes down off to the side
    // of the ledge. Here the climb is Q3's, but the sideways speed is
    // aimed from the body to where the flight from the center lands (the
    // nav graph's edge): every launch comes down there, never back on
    // the pad.
    body.vy = p.vel.y;
    if (p.flightTime > 0.1f) {
        body.vx = (p.land.x - body.feet.x) / p.flightTime;
        body.vz = (p.land.z - body.feet.z) / p.flightTime;
    } else {
        body.vx = p.vel.x;
        body.vz = p.vel.z;
    }
    body.grounded = false;
    body.launched = true;
    return true;
}

bool MapArena::load(const std::string& name, const std::vector<std::string>& pk3Paths) {
    shutdown();
    std::vector<unsigned char> bytes;
    const std::string entry = "maps/" + name + ".bsp";
    if (!WorldBsp::readPk3Entry(pk3Paths, entry, bytes)) {
        fprintf(stderr, "map_arena: %s not found in %zu pk3(s)\n", entry.c_str(), pk3Paths.size());
        return false;
    }
    if (!world_.loadBytes(bytes, entry, pk3Paths)) return false;
    world_.setLinearOutput(true);
    if (!initFromData(world_.data())) {
        fprintf(stderr, "map_arena: %s has no usable spawn points\n", name.c_str());
        world_.shutdown();
        return false;
    }
    name_ = name;
    printf("map_arena: %s: %zu brushes, %zu spawns, extent %.1f, nav %d nodes / %d edges\n",
           name.c_str(), col_.brushCount(), spawns_.size(), extent_, nav_.nodeCount(),
           nav_.edgeCount());
    return true;
}

void MapArena::shutdown() {
    world_.shutdown();
    spawns_.clear();
    teleporters_.clear();
    jumpPads_.clear();
    items_.clear();
    nav_.clear();
    name_.clear();
}

std::vector<std::string> MapArena::mapNamesFromEntries(const std::vector<std::string>& entries) {
    std::vector<std::string> names;
    for (std::string e : entries) {
        for (auto& c : e) c = (char)tolower((unsigned char)c);
        if (e.size() <= 9 || e.compare(0, 5, "maps/") != 0 || e.compare(e.size() - 4, 4, ".bsp") != 0)
            continue;
        std::string n = e.substr(5, e.size() - 9);
        if (n.empty() || n.find('/') != std::string::npos) continue;
        names.push_back(n);
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

std::vector<std::string> MapArena::listMaps(const std::vector<std::string>& pk3Paths) {
    return mapNamesFromEntries(listPk3Entries(pk3Paths));
}

Vec3 MapArena::playerSpawn(float& yawOut) const {
    yawOut = 0.0f;
    if (spawns_.empty()) return Vec3(0, 0, 0);
    const Vec3& s = spawns_[(size_t)rand() % spawns_.size()];
    Vec3 c(0, 0, 0);
    for (const auto& p : spawns_) c = c + p;
    c = c * (1.0f / (float)spawns_.size());
    float dx = c.x - s.x, dz = c.z - s.z;
    if (dx * dx + dz * dz > 1e-4f) yawOut = std::atan2(dx, -dz);  // forward = (sin, -cos)
    return s;
}

Vec3 MapArena::botSpawn(const Vec3& playerPos, int index) const {
    if (spawns_.empty()) return Vec3(0, 0, 0);
    std::vector<size_t> order(spawns_.size());
    std::iota(order.begin(), order.end(), 0);
    auto d2 = [&](size_t i) {
        float dx = spawns_[i].x - playerPos.x, dz = spawns_[i].z - playerPos.z;
        return dx * dx + dz * dz;
    };
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return d2(a) > d2(b); });
    size_t far = std::max<size_t>(1, (order.size() + 1) / 2);
    const Vec3 base = spawns_[order[(size_t)index % far]];
    int round = index / (int)far;
    if (round == 0) return base;
    // Reused spawn: fan out so bots do not stack inside each other.
    for (int attempt = 0; attempt < 6; attempt++) {
        float ang = (float)(index + attempt) * 2.39996f;  // golden angle
        float r = 1.2f * (float)round;
        Vec3 cand(base.x + std::cos(ang) * r, base.y + 0.5f, base.z + std::sin(ang) * r);
        Vec3 eyeA = base + Vec3(0, 1.0f, 0), eyeB = cand + Vec3(0, 0.5f, 0);
        if (col_.trace(eyeA, eyeB) < 1.0f) continue;  // would be behind a wall
        if (col_.settle(cand, 2.0f) && !col_.bodyBlocked(cand)) return cand;
    }
    return base;
}

void MapArena::draw(const Mat4& proj, const Mat4& view, const Vec3& eye) {
    // Map vertices are in Q3 units: view * scale(1/32) puts them in game
    // units. Scaling the view's first three columns is that product.
    Mat4 v = view;
    for (int c = 0; c < 3; c++)
        for (int r = 0; r < 4; r++) v(r, c) /= MAP_Q_PER_UNIT;
    world_.draw(proj.ptr(), v.ptr(), eye * MAP_Q_PER_UNIT);
}
