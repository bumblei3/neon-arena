// map_nav.cpp - see map_nav.h
#include "map_nav.h"
#include "map_arena.h"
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
}  // namespace

void MapNav::clear() {
    nodes_.clear();
    edges_.clear();
    cells_.clear();
    g_.clear();
    parent_.clear();
    stamp_.clear();
    gen_ = 0;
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
            if (std::fabs(b.feet.x - tx) > kArrive || std::fabs(b.feet.z - tz) > kArrive)
                continue;  // wall or corner in the way
            float len = std::sqrt(dx * dx + dz * dz);
            Vec3 land = b.feet;
            float cost = len;
            if (!b.grounded) {
                // Walked off a ledge: a one-way drop if there is a floor.
                if (!col.settle(land, kMaxDrop) || land.y < killY) continue;
                cost += 0.5f;
            } else if (land.y > from.y + 0.05f) {
                cost += (land.y - from.y) * 0.5f;  // climbing is a bit slower
            }
            int tp = teleporters ? teleporterAt(*teleporters, land, kCell * 0.5f) : -1;
            if (tp >= 0 && land.y < (*teleporters)[(size_t)tp].minFeetY) tp = -1;  // below a raised pad
            const size_t before = nodes_.size();
            int to = addNode(land);
            if (to < 0 || to == a) continue;
            if (tp >= 0 && nodes_.size() > before) {
                // New node inside a trigger: a portal whose one edge is
                // the jump to the exit; the fill carries on from there.
                nodes_[(size_t)to].portal = true;
                const MapTeleporter& t = (*teleporters)[(size_t)tp];
                nodes_[(size_t)to].feet.x = (t.lo.x + t.hi.x) * 0.5f;  // walk into it
                nodes_[(size_t)to].feet.z = (t.lo.z + t.hi.z) * 0.5f;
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

bool MapNav::findPath(int from, int to, std::vector<Vec3>& out) const {
    out.clear();
    int n = (int)nodes_.size();
    if (from < 0 || to < 0 || from >= n || to >= n) return false;
    if (from == to) {
        out.push_back(nodes_[(size_t)to].feet);
        return true;
    }
    if ((int)g_.size() != n) {
        g_.assign((size_t)n, 0.0f);
        parent_.assign((size_t)n, -1);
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
            pq.push({ng + h(nb), nb});
        }
    }
    int end = found ? to : closest;
    for (int c = end; c != from; c = parent_[(size_t)c]) out.push_back(nodes_[(size_t)c].feet);
    std::reverse(out.begin(), out.end());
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
                   bool wantsToMove, float dt) const {
    // Stuck watchdog: barely moved for a second while trying to.
    a.stuckT += dt;
    if (a.forcePath > 0.0f) a.forcePath -= dt;
    if (a.stuckT >= 1.0f) {
        float mx = feet.x - a.stuckPos.x, mz = feet.z - a.stuckPos.z;
        if (wantsToMove && mx * mx + mz * mz < 0.3f * 0.3f) {
            a.repath = 0.0f;
            a.forcePath = 2.0f;
            a.directT = 0.0f;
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
        a.idx = 0;
        return goal;
    }

    a.repath -= dt;
    float gx = goal.x - a.goal.x, gz = goal.z - a.goal.z;
    // Re-plan on the timer or when the goal moved; not merely because the
    // path ran out (that would search every frame while holding).
    if (a.repath <= 0.0f || gx * gx + gz * gz > 9.0f) {
        a.path.clear();
        a.idx = 0;
        int from = nearestNode(feet);
        a.onGraph = from >= 0;
        int to = nearestNode(goal, 3.0f, 4);
        bool reached = false;
        if (from >= 0 && to >= 0) {
            reached = findPath(from, to, a.path);  // partial if unreachable
            // Start at our own cell center unless it is already passed:
            // edges are only proven from centers.
            const Vec3& c = nodes_[(size_t)from].feet;
            float cx = c.x - feet.x, cz = c.z - feet.z;
            if (cx * cx + cz * cz > 0.2f * 0.2f && !walkable(col, feet, a.path.empty() ? c : a.path[0]))
                a.path.insert(a.path.begin(), c);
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
        bool last = a.idx + 1 >= a.path.size();
        if (d2 > 0.08f * 0.08f && !last && !walkable(col, feet, a.path[a.idx + 1])) break;
        a.idx++;
    }
    a.skipT -= dt;
    if (a.skipT <= 0.0f && a.idx + 1 < a.path.size()) {
        a.skipT = 0.1f;  // the test walk is the costly part of steering
        const Vec3& n = a.path[a.idx + 1];
        if (std::fabs(n.y - feet.y) < 0.3f && walkable(col, feet, n)) a.idx++;
    }
    if (a.idx < a.path.size()) return a.path[a.idx];
    // Path used up. A partial plan ends at the reachable point closest to
    // the goal (it is up a jump pad, say): hold there rather than walk off
    // an edge. A full plan ends at the goal's node: the last bit straight.
    // Off the graph there is nothing better than straight either.
    return (a.onGraph && a.partial) ? feet : goal;
}
