// map_nav.cpp - see map_nav.h
#include "world/map_nav.h"
#include "world/map_arena.h"
#include "core/config.h"
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <deque>
#include <initializer_list>
#include <queue>

namespace {
// Two floors of one cell closer than this are the same node (units).
constexpr float kSameFloor = 0.35f;
// Arrival tolerance of a test walk at the neighbor's center (units).
constexpr float kArrive = 0.05f;

// Fly a launched body (no steering) until it lands; t = flight time.
// False: still in the air after kLeapMaxTime.
bool flyLeap(const MapCollision& col, MapBody& b, float& t) {
    const float dt = 1.0f / 60.0f;  // the game's and the sim's frame
    const int frames = (int)(MapNav::kLeapMaxTime / dt);
    for (int i = 1; i <= frames; i++) {
        col.move(b, 0.0f, 0.0f, dt, false, JUMP_VELOCITY, PLAYER_GRAVITY);
        if (b.grounded) {
            t = (float)i * dt;
            return true;
        }
    }
    return false;
}
}  // namespace

void MapNav::startLeap(MapBody& b, const NavLeap& l) {
    b.launched = true;
    b.vx = l.vx;
    b.vz = l.vz;
    b.vy = JUMP_VELOCITY;
    b.grounded = false;
}

void MapNav::clear() {
    nodes_.clear();
    edges_.clear();
    cells_.clear();
    g_.clear();
    parent_.clear();
    parentLeap_.clear();
    stamp_.clear();
    gen_ = 0;
    leapEdges_ = 0;
}

int MapNav::findInCell(int ix, int iz, float y, float tol) const {
    auto it = cells_.find(key(ix, iz));
    if (it == cells_.end()) return -1;
    int best = -1;
    float bestDy = tol;
    for (int n = it->second; n >= 0; n = nodes_[(size_t)n].nextInCell) {
        float dy = std::fabs(nodes_[(size_t)n].feet.y - y);
        if (dy <= bestDy) { bestDy = dy; best = n; }
    }
    return best;
}

int MapNav::build(const MapCollision& col, const std::vector<Vec3>& seeds, float killY,
                  int maxNodes, const std::vector<MapTeleporter>* teleporters) {
    clear();
    std::vector<std::vector<Edge>> adj;
    std::deque<int> open;

    auto addNode = [&](const Vec3& feet) -> int {
        int ix = cellOf(feet.x), iz = cellOf(feet.z);
        int found = findInCell(ix, iz, feet.y, kSameFloor);
        if (found >= 0) return found;
        if ((int)nodes_.size() >= maxNodes) return -1;
        Node nd;
        nd.feet = feet;
        auto it = cells_.find(key(ix, iz));
        nd.nextInCell = it == cells_.end() ? -1 : it->second;
        int idx = (int)nodes_.size();
        cells_[key(ix, iz)] = idx;
        nodes_.push_back(nd);
        adj.emplace_back();
        open.push_back(idx);
        return idx;
    };

    // The free cell center nearest to `s`, in sight of it (-1: none).
    auto addNear = [&](const Vec3& s) -> int {
        int sx = cellOf(s.x), sz = cellOf(s.z);
        bool found = false;
        float bestD = 1e9f;
        Vec3 best;
        for (int ox = -1; ox <= 1; ox++) {
            for (int oz = -1; oz <= 1; oz++) {
                Vec3 f(cellCenter(sx + ox), s.y + 0.5f, cellCenter(sz + oz));
                if (!col.settle(f, 2.0f) || col.bodyBlocked(f)) continue;
                if (col.trace(s + Vec3(0, 1.0f, 0), f + Vec3(0, 1.0f, 0)) < 1.0f) continue;
                if (teleporters) {
                    const int t = teleporterAt(*teleporters, f, kCell * 0.5f);
                    if (t >= 0 && f.y >= (*teleporters)[(size_t)t].minFeetY) continue;
                }
                float d = (f.x - s.x) * (f.x - s.x) + (f.z - s.z) * (f.z - s.z);
                if (d < bestD) { bestD = d; best = f; found = true; }
            }
        }
        return found ? addNode(best) : -1;
    };

    // Leaps from node a (feet `from`) in direction (ux, uz): see map_nav.h.
    // A landing counts when walking does not get there: up more than a
    // stair step, or 2+ cells off at about the same height (a gap, a
    // railing). The leap is then re-flown aimed at the landing cell's
    // center, as steer() aims it, and kept only if that lands there too.
    auto tryLeaps = [&](int a, const Vec3& from, float ux, float uz) {
        if (col.waterLevel(from) > 0) return;  // no jumping out of a liquid
        for (float speed : kLeapSpeeds) {
            MapBody b;
            b.feet = from;
            b.placed = true;
            startLeap(b, NavLeap{true, ux * speed, uz * speed});
            float t = 0.0f;
            if (!flyLeap(col, b, t)) continue;
            MapBody w;
            w.feet = b.feet;
            w.grounded = true;
            w.placed = true;
            if (!walkTo(col, w, cellCenter(cellOf(b.feet.x)), cellCenter(cellOf(b.feet.z)), kBuildStep, true) ||
                !w.grounded)
                continue;  // landed where no cell center is in reach
            const Vec3 c = w.feet;
            if (c.y < killY) continue;
            // Floor under the middle, not just under the box's rim: a
            // landing perched on a rail or a ledge's lip is missed by a
            // bot a little off the start and drops it.
            if (col.trace(c + Vec3(0.0f, 0.3f, 0.0f), c - Vec3(0.0f, 0.3f, 0.0f)) >= 1.0f) continue;
            const float hx = c.x - from.x, hz = c.z - from.z;
            const float hd = std::sqrt(hx * hx + hz * hz);
            const float rise = c.y - from.y;
            // Down across a gap counts too, when walking there does not get
            // there (oa_dm7: from the ledge a pad lifts to, 1.5 down over the
            // channel onto the main floor; without it the channel had no
            // way out on the graph, for bots and the automatic player).
            const bool across = hd >= 1.9f && (rise > -0.6f || (rise > -kLeapMaxDrop && !walkable(col, from, c)));
            if (!(rise > 0.6f || across)) continue;
            if (teleporters && teleporterAt(*teleporters, c, kCell * 0.5f) >= 0) continue;
            if (col.waterLevel(c) > 0) continue;  // swims are walked, not leapt into
            // Aim at c: speed = distance / aim time. A body rising against a
            // ledge's face loses ground, so the first aim (the flight time)
            // can fall short: re-aim a few times, scaled by how far it got.
            float aimT = t;
            bool hit = false;
            for (int tries = 0; tries < 4 && !hit; tries++) {
                MapBody v;
                v.feet = from;
                v.placed = true;
                startLeap(v, NavLeap{true, hx / aimT, hz / aimT});
                float t2 = 0.0f;
                if (!flyLeap(col, v, t2)) break;
                hit = std::fabs(v.feet.x - c.x) <= 0.35f && std::fabs(v.feet.z - c.z) <= 0.35f &&
                      std::fabs(v.feet.y - c.y) <= 0.3f;
                if (hit) break;
                const float got = ((v.feet.x - from.x) * hx + (v.feet.z - from.z) * hz) / hd;
                if (got < 0.1f) break;
                aimT *= std::max(0.5f, std::min(2.0f, got / hd));
            }
            if (!hit) continue;
            // steer() launches from wherever the bot stands, up to 0.15 off
            // the start: the leap must land from such starts too (narrow
            // catwalks over a void otherwise drop bots out of the map).
            bool robust = true;
            for (int k = 0; k < 4 && robust; k++) {
                const float ox = (k == 0 ? 0.12f : k == 1 ? -0.12f : 0.0f);
                const float oz = (k == 2 ? 0.12f : k == 3 ? -0.12f : 0.0f);
                MapBody v;
                v.feet = from + Vec3(ox, 0.0f, oz);
                v.placed = true;
                if (col.bodyBlocked(v.feet + Vec3(0.0f, 0.05f, 0.0f))) continue;  // a wall there: no start
                startLeap(v, NavLeap{true, (c.x - v.feet.x) / aimT, (c.z - v.feet.z) / aimT});
                float t3 = 0.0f;
                robust = flyLeap(col, v, t3) && std::fabs(v.feet.y - c.y) <= 0.3f &&
                         std::fabs(v.feet.x - c.x) <= 0.5f && std::fabs(v.feet.z - c.z) <= 0.5f;
            }
            if (!robust || col.inDeathZone(c)) continue;
            const int to = addNode(c);
            if (to < 0 || to == a) continue;
            bool dup = false;
            for (const Edge& e : adj[(size_t)a]) dup |= e.to == to;
            if (dup) continue;
            adj[(size_t)a].push_back({to, hd + kLeapCost, aimT});
            leapEdges_++;
        }
    };

    // Seeds: one node next to each spawn.
    for (const Vec3& s : seeds) addNear(s);

    static const int kDirs[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1},
                                    {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    while (!open.empty()) {
        int a = open.front();
        open.pop_front();
        if (nodes_[(size_t)a].portal) continue;  // its only edge leads to the exit
        const Vec3 from = nodes_[(size_t)a].feet;
        for (const auto& d : kDirs) {
            float dx = (float)d[0] * kCell, dz = (float)d[1] * kCell;
            float tx = from.x + dx, tz = from.z + dz;
            MapBody b;
            b.feet = from;
            b.grounded = true;
            b.placed = true;
            // Walk the straight line in bot-sized steps (a diagonal is not
            // an x-then-z L). Off a ledge it carries on level, like a bot
            // running off with its momentum; ending airborne = drop edge.
            walkTo(col, b, tx, tz, kBuildStep, false);
            const bool arrived = std::fabs(b.feet.x - tx) <= kArrive && std::fabs(b.feet.z - tz) <= kArrive;
            float len = std::sqrt(dx * dx + dz * dz);
            if (!arrived || !b.grounded) tryLeaps(a, from, dx / len, dz / len);  // blocked or a ledge
            if (!arrived) continue;  // wall or corner in the way
            Vec3 land = b.feet;
            float cost = len;
            if (!b.grounded) {
                // Walked off a ledge: a one-way drop if there is a floor.
                // A pool deep enough to swim in floats the body.
                if (!col.settle(land, kMaxDrop, true) || land.y < killY) continue;
                cost += 0.5f;
            } else if (land.y > from.y + 0.05f) {
                cost += (land.y - from.y) * 0.5f;  // climbing is a bit slower
            }
            // Lava and slime hurt: off the graph (a bot that ends up in
            // them is put back at a spawn). Swimming is at half speed.
            if (col.harmfulLiquid(land) || col.inDeathZone(land)) continue;
            if (col.waterLevel(land) >= 2 || col.waterLevel(from) >= 2) cost += len / MapCollision::kSwimScale - len;
            int tp = teleporters ? teleporterAt(*teleporters, land, kCell * 0.5f) : -1;
            if (tp >= 0 && land.y < (*teleporters)[(size_t)tp].minFeetY) tp = -1;  // below a raised pad
            const size_t before = nodes_.size();
            int to = addNode(land);
            if (to < 0 || to == a) continue;
            if (tp >= 0 && nodes_.size() > before) {
                // New node inside a trigger: a portal whose one edge is
                // the jump to the exit; the fill carries on from there.
                // The node stays at the cell center the walk proved;
                // steer() leads a bot from there on into the trigger
                // (straight at the trigger's center from elsewhere ran
                // bots into a teleporter's frame on oa_dm2).
                nodes_[(size_t)to].portal = true;
                const MapTeleporter& t = (*teleporters)[(size_t)tp];
                nodes_[(size_t)to].into = Vec3((t.lo.x + t.hi.x) * 0.5f, land.y, (t.lo.z + t.hi.z) * 0.5f);
                int exitNode = addNear((*teleporters)[(size_t)tp].dest);
                if (exitNode >= 0 && exitNode != to) adj[(size_t)to].push_back({exitNode, t.navCost});
            }
            adj[(size_t)a].push_back({to, cost});
        }
    }

    // Flatten the adjacency lists.
    for (size_t i = 0; i < nodes_.size(); i++) {
        nodes_[i].firstEdge = (int)edges_.size();
        nodes_[i].edgeCount = (int)adj[i].size();
        edges_.insert(edges_.end(), adj[i].begin(), adj[i].end());
    }
    return (int)nodes_.size();
}

int MapNav::nearestNode(const Vec3& pos, float maxDy, int rings) const {
    if (nodes_.empty()) return -1;
    int cx = cellOf(pos.x), cz = cellOf(pos.z);
    int best = -1;
    float bestScore = 1e9f;
    for (int r = 0; r <= rings; r++) {
        for (int ox = -r; ox <= r; ox++) {
            for (int oz = -r; oz <= r; oz++) {
                if (std::max(std::abs(ox), std::abs(oz)) != r) continue;  // ring only
                auto it = cells_.find(key(cx + ox, cz + oz));
                if (it == cells_.end()) continue;
                for (int n = it->second; n >= 0; n = nodes_[(size_t)n].nextInCell) {
                    if (nodes_[(size_t)n].portal) continue;  // only reached by walking into it
                    const Vec3& f = nodes_[(size_t)n].feet;
                    float dy = f.y - pos.y;
                    if (std::fabs(dy) > maxDy) continue;
                    float hx = f.x - pos.x, hz = f.z - pos.z;
                    // Height counts double; a floor more than a stair step
                    // above is likely a ledge we cannot walk up to, so the
                    // same level a cell over wins.
                    float score = std::sqrt(hx * hx + hz * hz) + std::fabs(dy) * 2.0f;
                    if (dy > 0.6f) score += 10.0f;
                    if (score < bestScore) { bestScore = score; best = n; }
                }
            }
        }
        // Cells of ring r+1 are at least r + 0.5 cells away horizontally.
        if (best >= 0 && bestScore <= ((float)r + 0.5f) * kCell) break;
    }
    return best;
}

bool MapNav::findPath(int from, int to, std::vector<Vec3>& out, std::vector<float>* leaps,
                      std::vector<int>* portals) const {
    out.clear();
    if (leaps) leaps->clear();
    if (portals) portals->clear();
    int n = (int)nodes_.size();
    if (from < 0 || to < 0 || from >= n || to >= n) return false;
    if (from == to) {
        out.push_back(nodes_[(size_t)to].feet);
        if (leaps) leaps->push_back(0.0f);
        if (portals) portals->push_back(nodes_[(size_t)to].portal ? to : -1);
        return true;
    }
    if ((int)g_.size() != n) {
        g_.assign((size_t)n, 0.0f);
        parent_.assign((size_t)n, -1);
        parentLeap_.assign((size_t)n, 0.0f);
        stamp_.assign((size_t)n, 0);
        gen_ = 0;
    }
    if (++gen_ == 0) {  // wrapped: reset the stamps
        std::fill(stamp_.begin(), stamp_.end(), 0u);
        gen_ = 1;
    }
    const Vec3 goal = nodes_[(size_t)to].feet;
    auto h = [&](int i) {
        const Vec3& f = nodes_[(size_t)i].feet;
        float dx = f.x - goal.x, dz = f.z - goal.z;
        return std::sqrt(dx * dx + dz * dz);  // edge costs >= horizontal length
    };
    using QE = std::pair<float, int>;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE>> pq;
    g_[(size_t)from] = 0.0f;
    parent_[(size_t)from] = -1;
    stamp_[(size_t)from] = gen_;
    pq.push({h(from), from});
    bool found = false;
    int closest = from;
    float closestH = h(from);
    while (!pq.empty()) {
        auto [f, cur] = pq.top();
        pq.pop();
        if (cur == to) { found = true; break; }
        float hc = h(cur);
        if (hc < closestH) { closestH = hc; closest = cur; }
        if (f > g_[(size_t)cur] + h(cur) + 1e-4f) continue;  // stale entry
        const Edge* e = edgesOf(cur);
        for (int k = 0; k < nodes_[(size_t)cur].edgeCount; k++) {
            int nb = e[k].to;
            float ng = g_[(size_t)cur] + e[k].cost;
            if (stamp_[(size_t)nb] == gen_ && ng >= g_[(size_t)nb]) continue;
            stamp_[(size_t)nb] = gen_;
            g_[(size_t)nb] = ng;
            parent_[(size_t)nb] = cur;
            parentLeap_[(size_t)nb] = e[k].leapT;
            pq.push({ng + h(nb), nb});
        }
    }
    int end = found ? to : closest;
    for (int c = end; c != from; c = parent_[(size_t)c]) {
        out.push_back(nodes_[(size_t)c].feet);
        if (leaps) leaps->push_back(parentLeap_[(size_t)c]);
        if (portals) portals->push_back(nodes_[(size_t)c].portal ? c : -1);
    }
    std::reverse(out.begin(), out.end());
    if (leaps) std::reverse(leaps->begin(), leaps->end());
    if (portals) std::reverse(portals->begin(), portals->end());
    return found;
}

bool MapNav::walkable(const MapCollision& col, const Vec3& from, const Vec3& to) {
    MapBody b;
    b.feet = from;
    b.grounded = true;
    b.placed = true;
    return walkTo(col, b, to.x, to.z, kWalkStep, true) && b.grounded &&
           std::fabs(b.feet.y - to.y) < 0.6f;
}

bool MapNav::walkTo(const MapCollision& col, MapBody& b, float tx, float tz, float stepLen,
                    bool stopOnAir) {
    float dx = tx - b.feet.x, dz = tz - b.feet.z;
    float len = std::sqrt(dx * dx + dz * dz);
    int steps = std::max(1, (int)std::ceil(len / stepLen));
    for (int i = 0; i < steps; i++) {
        // No gravity and a tiny dt: only the walk (slide, step up, stay on
        // the floor going down) decides; losing the floor ends the walk.
        col.move(b, dx / (float)steps, dz / (float)steps, 1e-3f, false, 0.0f, 0.0f);
        if (!b.grounded && stopOnAir) return false;
    }
    float ex = b.feet.x - tx, ez = b.feet.z - tz;
    return ex * ex + ez * ez < 0.15f * 0.15f;
}

bool MapNav::directOk(const MapCollision& col, const Vec3& from, const Vec3& to) {
    if (std::fabs(to.y - from.y) > 0.8f) return false;
    float dx = to.x - from.x, dz = to.z - from.z;
    float len = std::sqrt(dx * dx + dz * dz);
    if (len > kDirectMax) return false;
    if (len < 1e-3f) return true;
    // Body-wide corridor: center at chest height, both flanks at knee
    // height (above a stair step, below most railings).
    float px = -dz / len * 0.47f, pz = dx / len * 0.47f;
    if (col.trace(from + Vec3(0, 1.0f, 0), to + Vec3(0, 1.0f, 0)) < 1.0f) return false;
    for (float side : {-1.0f, 1.0f}) {
        Vec3 o(px * side, 0.6f, pz * side);
        if (col.trace(from + o, to + o) < 1.0f) return false;
    }
    // Floor under the whole way: no walking off into a pit.
    int samples = (int)std::ceil(len / 0.75f);
    for (int i = 1; i < samples; i++) {
        float t = (float)i / (float)samples;
        Vec3 p(from.x + dx * t, from.y + (to.y - from.y) * t, from.z + dz * t);
        if (col.trace(p + Vec3(0, 0.3f, 0), p - Vec3(0, 0.7f, 0)) >= 1.0f) return false;
    }
    return true;
}

Vec3 MapNav::steer(const MapCollision& col, NavAgent& a, const Vec3& feet, const Vec3& goal,
                   bool wantsToMove, float dt, NavLeap* leap) const {
    if (leap) *leap = NavLeap();
    // Stuck watchdog: barely moved for a second while trying to.
    a.stuckT += dt;
    if (a.forcePath > 0.0f) a.forcePath -= dt;
    if (a.hopT > 0.0f) a.hopT -= dt;
    if (a.stuckT >= 1.0f) {
        float mx = feet.x - a.stuckPos.x, mz = feet.z - a.stuckPos.z;
        if (wantsToMove && mx * mx + mz * mz < 0.3f * 0.3f) {
            a.repath = 0.0f;
            a.forcePath = 2.0f;
            a.directT = 0.0f;
            a.stuckCount++;
        } else {
            a.stuckCount = 0;
        }
        a.stuckT = 0.0f;
        a.stuckPos = feet;
    }

    a.directT -= dt;
    if (a.directT <= 0.0f) {
        a.direct = a.forcePath <= 0.0f && directOk(col, feet, goal);
        a.directT = 0.2f;
    }
    if (a.direct && a.forcePath <= 0.0f) {
        a.path.clear();
        a.leap.clear();
        a.portal.clear();
        a.idx = 0;
        return goal;
    }

    a.repath -= dt;
    float gx = goal.x - a.goal.x, gz = goal.z - a.goal.z;
    // Re-plan on the timer or when the goal moved; not merely because the
    // path ran out (that would search every frame while holding).
    if (a.repath <= 0.0f || gx * gx + gz * gz > 9.0f) {
        a.path.clear();
        a.leap.clear();
        a.portal.clear();
        a.idx = 0;
        int from = nearestNode(feet);
        a.onGraph = from >= 0;
        int to = nearestNode(goal, 3.0f, 4);
        // Standing in a portal's cell (nearestNode skips those: they are
        // only walked into) without having touched the trigger yet, and
        // the nearest other node is not in a walk: the way on is into it.
        // Planning from that node regardless routed a bot beside oa_dm2's
        // teleporter through the wall. When it is in a walk the bot plans
        // from there: just put out by a teleporter whose exit is beside
        // the way back, it went straight back in, to and fro
        // (am_galmevish).
        const int own = findInCell(cellOf(feet.x), cellOf(feet.z), feet.y, 0.6f);
        const bool inPortal = own >= 0 && nodes_[(size_t)own].portal &&
                              (from < 0 || !walkable(col, feet, nodes_[(size_t)from].feet));
        if (inPortal) {
            from = own;
            a.onGraph = true;
        }
        bool reached = false;
        a.intoPortal = false;
        if (inPortal && to >= 0) {
            reached = findPath(from, to, a.path, &a.leap, &a.portal);
            a.intoPortal = true;  // in its cell already: straight on in
            a.path.insert(a.path.begin(), nodes_[(size_t)own].feet);
            a.leap.insert(a.leap.begin(), 0.0f);
            a.portal.insert(a.portal.begin(), own);
        } else if (from >= 0 && to >= 0) {
            reached = findPath(from, to, a.path, &a.leap, &a.portal);  // partial if unreachable
            // Start at our own cell center unless it is already passed:
            // edges are only proven from centers.
            // A bot already on the way along the first edge (on the line
            // from the center to path[0]) has passed it: sending it back
            // on every re-plan kept slow bots from ever getting off a
            // ledge (a drop edge takes longer than the 0.4 s re-plan).
            const Vec3& c = nodes_[(size_t)from].feet;
            float cx = c.x - feet.x, cz = c.z - feet.z;
            bool onFirstEdge = false;
            const bool leapFirst = !a.leap.empty() && a.leap[0] > 0.0f;
            if (!a.path.empty() && !leapFirst) {
                const float ex = a.path[0].x - c.x, ez = a.path[0].z - c.z;
                const float len2 = ex * ex + ez * ez;
                if (len2 > 1e-6f) {
                    const float t = (-cx * ex - cz * ez) / len2;
                    const float side = std::fabs(-cx * ez + cz * ex) / std::sqrt(len2);
                    onFirstEdge = t > 0.0f && t <= 1.0f && side < 0.2f;
                }
            }
            // A leap starts exactly at its cell center, as it was flown.
            // Stuck on the way (a bot put back in at a spawn point on a
            // stair, sleekgrinder): back to the center first, where the
            // first edge was proven.
            if ((cx * cx + cz * cz > 0.2f * 0.2f && !onFirstEdge &&
                 !walkable(col, feet, a.path.empty() ? c : a.path[0])) ||
                ((leapFirst || a.stuckCount > 0) && cx * cx + cz * cz > 0.08f * 0.08f)) {
                a.path.insert(a.path.begin(), c);
                a.leap.insert(a.leap.begin(), 0.0f);
                a.portal.insert(a.portal.begin(), -1);
            }
        }
        a.partial = !reached;
        a.goal = goal;
        // Stagger the bots. An unreachable goal costs a search of the whole
        // reachable area each time: re-plan those less often (a goal that
        // moves by 3+ units still re-plans at once).
        a.repath = (reached ? 0.4f : 2.0f) + (float)(rand() % 100) / 500.0f;
    }

    // Advance past reached waypoints. Near one (0.35) is enough when the
    // next is safely walkable from here; otherwise (narrow ledge, corner)
    // first walk onto it, so the next leg starts where its edge was proven.
    while (a.idx < a.path.size()) {
        const Vec3& w = a.path[a.idx];
        float wx = w.x - feet.x, wz = w.z - feet.z;
        float d2 = wx * wx + wz * wz;
        if (d2 > 0.35f * 0.35f) break;
        if (a.portal[a.idx] >= 0) {
            // At a portal: on into its trigger (below), which re-plans the
            // bot from the exit; carried well above it (a lift at the top,
            // a ledge over it): on to the exit waypoint.
            if (feet.y > w.y + 0.8f) {
                a.idx++;
                continue;
            }
            break;
        }
        // Over a drop edge's end, still on the ledge above it, is not there:
        // counting it reached sent bots on to the next waypoint, back under
        // the ledge, and they walked to and fro on top.
        if (std::fabs(w.y - feet.y) > 0.8f) break;
        bool last = a.idx + 1 >= a.path.size();
        if (d2 > 0.08f * 0.08f && !last && !walkable(col, feet, a.path[a.idx + 1])) break;
        a.idx++;
    }
    a.skipT -= dt;
    if (a.skipT <= 0.0f && a.idx + 1 < a.path.size()) {
        a.skipT = 0.1f;  // the test walk is the costly part of steering
        const Vec3& n = a.path[a.idx + 1];
        if (std::fabs(n.y - feet.y) < 0.3f && walkable(col, feet, n)) {
            a.idx++;
            a.leap[a.idx] = 0.0f;  // walking gets there after all
        }
    }
    if (a.idx < a.path.size() && a.leap[a.idx] > 0.0f) {
        // Leap: from its start (the previous waypoint; at idx 0 the bot
        // stood on the start when it planned), aimed at the waypoint over
        // the aim time it was proven with (Edge::leapT).
        if (a.idx > 0) {
            const Vec3& st = a.path[a.idx - 1];
            const float sx = st.x - feet.x, sz = st.z - feet.z;
            if (sx * sx + sz * sz > 0.15f * 0.15f) return st;
        }
        const Vec3& w = a.path[a.idx];
        if (leap) {
            leap->go = true;
            leap->vx = (w.x - feet.x) / a.leap[a.idx];
            leap->vz = (w.z - feet.z) / a.leap[a.idx];
        }
        return w;
    }
    if (a.idx < a.path.size() && a.portal[a.idx] >= 0) {
        // Once at the portal's node, on into the trigger for good: leaving
        // the 0.35 circle on the way in must not turn the bot back to it.
        const Vec3& w = a.path[a.idx];
        const float wx = w.x - feet.x, wz = w.z - feet.z;
        if (wx * wx + wz * wz <= 0.35f * 0.35f && std::fabs(w.y - feet.y) <= 0.8f) a.intoPortal = true;
        if (a.intoPortal) return nodes_[(size_t)a.portal[a.idx]].into;
    }
    if (a.idx < a.path.size()) {
        // Stuck below a waypoint a little higher up (a stair step proven
        // from its cell center, the bot a few units lower beside it:
        // dm4ish, am_lavaarena): hop toward it, as Q3 bots jump when
        // stuck. At most one hop a second and a half.
        const Vec3& w = a.path[a.idx];
        const float hx = w.x - feet.x, hz = w.z - feet.z;
        const float hd = std::sqrt(hx * hx + hz * hz), dy = w.y - feet.y;
        if (leap && a.stuckCount > 0 && a.hopT <= 0.0f && dy > 0.25f && dy < 1.3f && hd > 0.05f &&
            hd < 1.6f) {
            leap->go = true;
            leap->vx = hx / kHopTime;
            leap->vz = hz / kHopTime;
            a.hopT = 1.5f;
        }
        return w;
    }
    // Path used up. A partial plan ends at the reachable point closest to
    // the goal (it is up a jump pad, say): hold there rather than walk off
    // an edge. A full plan ends at the goal's node: the last bit straight.
    // Off the graph there is nothing better than straight either.
    return (a.onGraph && a.partial) ? feet : goal;
}
