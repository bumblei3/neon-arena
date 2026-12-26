// map_arena.cpp - see map_arena.h
#include "world/map_arena.h"
#include "core/config.h"
#include "render/md3.h"
#include <algorithm>
#include <array>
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
    models_.clear();
    models_.resize(std::max<size_t>(1, data.modelOffsetsQ.size()));
    navView_ = false;
    for (const auto& b : data.solidBrushes) {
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
        if (br.count <= 0) continue;
        if (b.modelIdx == 0) {
            brushes_.push_back(br);
        } else if (b.modelIdx > 0 && (size_t)b.modelIdx < models_.size()) {
            Model& m = models_[(size_t)b.modelIdx];
            for (int a = 0; a < 3; a++) {
                m.mins[a] = m.brushes.empty() ? br.mins[a] : std::min(m.mins[a], br.mins[a]);
                m.maxs[a] = m.brushes.empty() ? br.maxs[a] : std::max(m.maxs[a], br.maxs[a]);
            }
            m.brushes.push_back(br);
        }
    }

    // Curved surfaces: each collision triangle becomes a thin convex brush
    // (front and back face kPatchThicknessQ apart, one side per edge), so
    // bodies stand on and shots stop at curves no brush backs. Q3 builds
    // its patch facets the same way (CM_GeneratePatchCollide).
    // Neighbouring triangles go in groups of kPatchGroup under one bound,
    // so the grid and a query see a few groups, not every triangle.
    patchKids_.clear();
    for (const auto& ps : data.patchSolids) {
        if (ps.modelIdx < 0 || (size_t)ps.modelIdx >= models_.size()) continue;
        const size_t first = patchKids_.size();
        for (uint32_t t = ps.firstTri; t < ps.firstTri + ps.numTris; t++) {
            if ((size_t)(t + 1) * 9 > data.patchTrisQ.size()) break;
            const float* v = &data.patchTrisQ[(size_t)t * 9];
            addTriangleBrush(v, v + 3, v + 6, ps.playerClip);
        }
        addPatchGroups(first, ps.playerClip, ps.modelIdx);
    }
    patchBrushes_ = patchKids_.size();

    // Liquids: world brushes only (none of the 85 OA maps moves one).
    liquids_.clear();
    liquidKind_.clear();
    for (const auto& lb : data.liquidBrushes) {
        if (lb.modelIdx != 0) continue;
        Brush br;
        br.first = (int)planes_.size();
        for (int a = 0; a < 3; a++) { br.mins[a] = -kBig; br.maxs[a] = kBig; }
        for (int s = lb.firstSide; s < lb.firstSide + lb.numSides; s++) {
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
            for (int a = 0; a < 3; a++) {
                if (std::fabs(std::fabs(p.n[a]) - 1.0f) >= 1e-4f) continue;
                if (p.n[a] > 0) br.maxs[a] = std::min(br.maxs[a], p.d);
                else br.mins[a] = std::max(br.mins[a], -p.d);
            }
        }
        br.count = (int)planes_.size() - br.first;
        if (br.count <= 0 || br.mins[2] < -kBig * 0.5f || br.maxs[2] > kBig * 0.5f) continue;
        for (int a = 0; a < 3; a++) {
            liqLo_[a] = liquids_.empty() ? br.mins[a] : std::min(liqLo_[a], br.mins[a]);
            liqHi_[a] = liquids_.empty() ? br.maxs[a] : std::max(liqHi_[a], br.maxs[a]);
        }
        liquids_.push_back(br);
        liquidKind_.push_back(lb.contents);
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

template <class Fn>
bool MapCollision::forEachAlong(const float a[3], const float b[3], Fn&& fn) const {
    if (gridW_ == 0) return false;
    const float lo[2] = {std::min(a[0], b[0]), std::min(a[1], b[1])};
    const float hi[2] = {std::max(a[0], b[0]), std::max(a[1], b[1])};
    auto cellX = [&](float x) { return std::clamp((int)std::floor((x - gridMin_[0]) / kGridQ), 0, gridW_ - 1); };
    auto cellY = [&](float y) { return std::clamp((int)std::floor((y - gridMin_[1]) / kGridQ), 0, gridH_ - 1); };
    const int x0 = cellX(lo[0]), x1 = cellX(hi[0]);
    if ((long)(x1 - x0 + 1) * (cellY(hi[1]) - cellY(lo[1]) + 1) <= 64) return forEachNear(lo, hi, fn);
    if (++stampGen_ == 0) { std::fill(stamp_.begin(), stamp_.end(), 0u); stampGen_ = 1; }
    for (int i : wide_) { stamp_[(size_t)i] = stampGen_; if (fn(brushes_[(size_t)i])) return true; }
    // Column by column: the y range the segment's x/y shadow covers in
    // each column of cells (a little wider, for brushes it only touches).
    const float dx = b[0] - a[0], dy = b[1] - a[1];
    constexpr float kMargin = 1.0f;
    for (int x = x0; x <= x1; x++) {
        float cx0 = gridMin_[0] + (float)x * kGridQ - kMargin, cx1 = cx0 + kGridQ + 2.0f * kMargin;
        cx0 = std::max(cx0, lo[0]);
        cx1 = std::min(cx1, hi[0]);
        float ya, yb;
        if (std::fabs(dx) < 1e-6f) { ya = lo[1]; yb = hi[1]; }
        else {
            ya = a[1] + dy * (cx0 - a[0]) / dx;
            yb = a[1] + dy * (cx1 - a[0]) / dx;
        }
        const int y0 = cellY(std::min(ya, yb) - kMargin), y1 = cellY(std::max(ya, yb) + kMargin);
        for (int y = y0; y <= y1; y++) {
            const int c = y * gridW_ + x;
            for (int k = cellStart_[(size_t)c]; k < cellStart_[(size_t)c + 1]; k++) {
                const int bi = cellBrushes_[(size_t)k];
                if (stamp_[(size_t)bi] == stampGen_) continue;
                stamp_[(size_t)bi] = stampGen_;
                if (fn(brushes_[(size_t)bi])) return true;
            }
        }
    }
    return true;
}

bool MapCollision::addTriangleBrush(const float p0[3], const float p1[3], const float p2[3],
                                    bool clip) {
    const float* p[3] = {p0, p1, p2};
    float e1[3], e2[3], n[3];
    for (int a = 0; a < 3; a++) { e1[a] = p1[a] - p0[a]; e2[a] = p2[a] - p0[a]; }
    n[0] = e1[1] * e2[2] - e1[2] * e2[1];
    n[1] = e1[2] * e2[0] - e1[0] * e2[2];
    n[2] = e1[0] * e2[1] - e1[1] * e2[0];
    const float nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (nl < 1e-3f) return false;
    for (float& c : n) c /= nl;
    const float d = n[0] * p0[0] + n[1] * p0[1] + n[2] * p0[2];
    const float half = kPatchThicknessQ * 0.5f;
    Brush br;
    br.first = (int)planes_.size();
    br.clip = clip;
    planes_.push_back({{n[0], n[1], n[2]}, d + half});
    planes_.push_back({{-n[0], -n[1], -n[2]}, -(d - half)});
    for (int k = 0; k < 3; k++) {
        const float* a = p[k];
        const float* b = p[(k + 1) % 3];
        const float* o = p[(k + 2) % 3];
        const float e[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
        float m[3] = {e[1] * n[2] - e[2] * n[1], e[2] * n[0] - e[0] * n[2], e[0] * n[1] - e[1] * n[0]};
        const float ml = std::sqrt(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
        if (ml < 1e-6f) { planes_.resize((size_t)br.first); return false; }
        for (float& c : m) c /= ml;
        float md = m[0] * a[0] + m[1] * a[1] + m[2] * a[2];
        if (m[0] * o[0] + m[1] * o[1] + m[2] * o[2] > md) {  // point away from the third corner
            for (float& c : m) c = -c;
            md = -md;
        }
        planes_.push_back({{m[0], m[1], m[2]}, md});
    }
    br.count = (int)planes_.size() - br.first;
    // The bounds double as Q3's axial bevels for the box test.
    for (int a = 0; a < 3; a++) {
        br.mins[a] = std::min({p0[a], p1[a], p2[a]}) - half;
        br.maxs[a] = std::max({p0[a], p1[a], p2[a]}) + half;
    }
    patchKids_.push_back(br);
    return true;
}

void MapCollision::addPatchGroups(size_t first, bool clip, int model) {
    for (size_t g = first; g < patchKids_.size(); g += kPatchGroup) {
        Brush grp;
        grp.first = (int)g;
        grp.kids = (int)std::min<size_t>(kPatchGroup, patchKids_.size() - g);
        grp.clip = clip;
        for (int a = 0; a < 3; a++) { grp.mins[a] = kBig; grp.maxs[a] = -kBig; }
        for (int k = 0; k < grp.kids; k++)
            for (int a = 0; a < 3; a++) {
                grp.mins[a] = std::min(grp.mins[a], patchKids_[g + (size_t)k].mins[a]);
                grp.maxs[a] = std::max(grp.maxs[a], patchKids_[g + (size_t)k].maxs[a]);
            }
        if (model == 0) {
            brushes_.push_back(grp);
            continue;
        }
        Model& m = models_[(size_t)model];
        for (int a = 0; a < 3; a++) {
            m.mins[a] = m.brushes.empty() ? grp.mins[a] : std::min(m.mins[a], grp.mins[a]);
            m.maxs[a] = m.brushes.empty() ? grp.maxs[a] : std::max(m.maxs[a], grp.maxs[a]);
        }
        m.brushes.push_back(grp);
    }
}

bool MapCollision::boxInBrush(const Brush& b, const float c[3], const float h[3]) const {
    if (c[0] + h[0] <= b.mins[0] || c[0] - h[0] >= b.maxs[0] ||
        c[1] + h[1] <= b.mins[1] || c[1] - h[1] >= b.maxs[1] ||
        c[2] + h[2] <= b.mins[2] || c[2] - h[2] >= b.maxs[2])
        return false;
    for (int k = 0; k < b.kids; k++)
        if (boxInBrush(patchKids_[(size_t)(b.first + k)], c, h)) return true;
    if (b.kids > 0) return false;
    for (int i = b.first; i < b.first + b.count; i++) {
        const Plane& p = planes_[i];
        // Plane pushed out by the box's extent along the normal.
        float r = std::fabs(p.n[0]) * h[0] + std::fabs(p.n[1]) * h[1] + std::fabs(p.n[2]) * h[2];
        float dist = p.n[0] * c[0] + p.n[1] * c[1] + p.n[2] * c[2] - p.d - r;
        if (dist >= kContactEps) return false;  // separated
    }
    return true;
}

bool MapCollision::boxBlocked(const float c[3], const float h[3], bool includeClip) const {
    bool hit = false;
    auto test = [&](const Brush& b) {  // true: blocked (stops the scan)
        if (b.clip && !includeClip) return false;
        hit = boxInBrush(b, c, h);
        return hit;
    };
    const float lo[2] = {c[0] - h[0], c[1] - h[1]}, hi[2] = {c[0] + h[0], c[1] + h[1]};
    if (!forEachNear(lo, hi, test))
        for (const auto& b : brushes_) if (test(b)) break;
    if (hit) return true;
    for (const Model& m : models_) {
        if (m.brushes.empty() || !modelUsable(m)) continue;
        const float lc[3] = {c[0] - m.off[0], c[1] - m.off[1], c[2] - m.off[2]};
        if (lc[0] + h[0] <= m.mins[0] || lc[0] - h[0] >= m.maxs[0] ||
            lc[1] + h[1] <= m.mins[1] || lc[1] - h[1] >= m.maxs[1] ||
            lc[2] + h[2] <= m.mins[2] || lc[2] - h[2] >= m.maxs[2])
            continue;
        for (const Brush& b : m.brushes) {
            if (b.clip && !includeClip) continue;
            if (boxInBrush(b, lc, h)) return true;
        }
    }
    return false;
}

float MapCollision::segInBrush(const Brush& b, const float a[3], const float bq[3],
                               bool& inside) const {
    inside = false;
    if (b.kids > 0) {  // a patch group: the first entry among its triangles
        float best = -1.0f;
        for (int k = 0; k < b.kids; k++) {
            bool in = false;
            const float f = segInBrush(patchKids_[(size_t)(b.first + k)], a, bq, in);
            if (in) { inside = true; return 0.0f; }
            if (f >= 0.0f && (best < 0.0f || f < best)) best = f;
        }
        return best;
    }
    float enter = -1.0f, exit = 1.0f;
    bool startsOutside = false;
    for (int i = b.first; i < b.first + b.count; i++) {
        const Plane& p = planes_[i];
        float da = p.n[0] * a[0] + p.n[1] * a[1] + p.n[2] * a[2] - p.d;
        float db = p.n[0] * bq[0] + p.n[1] * bq[1] + p.n[2] * bq[2] - p.d;
        if (da > 0.0f && db > 0.0f) return -1.0f;  // fully outside this side
        if (da <= 0.0f && db <= 0.0f) continue;    // fully behind it
        float f = da / (da - db);
        if (da > 0.0f) { startsOutside = true; enter = std::max(enter, f); }
        else exit = std::min(exit, f);
    }
    if (!startsOutside) { inside = true; return 0.0f; }  // starts inside solid
    if (enter <= exit && enter >= 0.0f) return enter;
    return -1.0f;
}

float MapCollision::traceQ(const float a[3], const float bq[3], int* modelHit) const {
    float best = 1.0f;
    int bestModel = -1;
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
        bool in = false;
        float f = segInBrush(b, a, bq, in);
        if (in) { inside = true; return true; }
        if (f >= 0.0f && f < best) { best = f; bestModel = 0; }
        return false;
    };
    if (!forEachAlong(a, bq, test))
        for (const auto& b : brushes_) if (test(b)) break;
    if (inside) {
        if (modelHit) *modelHit = 0;
        return 0.0f;
    }
    for (size_t mi = 1; mi < models_.size(); mi++) {
        const Model& m = models_[mi];
        if (m.brushes.empty() || !modelUsable(m)) continue;
        const float la[3] = {a[0] - m.off[0], a[1] - m.off[1], a[2] - m.off[2]};
        const float lb[3] = {bq[0] - m.off[0], bq[1] - m.off[1], bq[2] - m.off[2]};
        bool reject = false;
        for (int k = 0; k < 3 && !reject; k++)
            reject = std::max(la[k], lb[k]) < m.mins[k] || std::min(la[k], lb[k]) > m.maxs[k];
        if (reject) continue;
        for (const Brush& b : m.brushes) {
            if (b.clip) continue;
            bool in = false;
            float f = segInBrush(b, la, lb, in);
            if (in) {
                if (modelHit) *modelHit = (int)mi;
                return 0.0f;
            }
            if (f >= 0.0f && f < best) { best = f; bestModel = (int)mi; }
        }
    }
    if (modelHit) *modelHit = best < 1.0f ? bestModel : -1;
    return best;
}

void MapCollision::setModelActive(int model, bool active) {
    if (model > 0 && (size_t)model < models_.size()) models_[(size_t)model].active = active;
}

void MapCollision::setModelOffset(int model, const float offQ[3]) {
    if (model <= 0 || (size_t)model >= models_.size()) return;
    for (int a = 0; a < 3; a++) models_[(size_t)model].off[a] = offQ[a];
}

void MapCollision::modelOffset(int model, float outQ[3]) const {
    for (int a = 0; a < 3; a++)
        outQ[a] = (model > 0 && (size_t)model < models_.size()) ? models_[(size_t)model].off[a] : 0.0f;
}

void MapCollision::setModelNavOpen(int model, bool open) {
    if (model > 0 && (size_t)model < models_.size()) models_[(size_t)model].navOpen = open;
}

bool MapCollision::bodyInModel(const Vec3& feet, int model) const {
    if (model <= 0 || (size_t)model >= models_.size()) return false;
    const Model& m = models_[(size_t)model];
    if (m.brushes.empty()) return false;
    float f[3];
    mapGameToQ(feet, f);
    const float h[3] = {kHalfWidthQ, kHalfWidthQ, kHeightQ * 0.5f};
    const float c[3] = {f[0] - m.off[0], f[1] - m.off[1], f[2] + kHeightQ * 0.5f - m.off[2]};
    for (const Brush& b : m.brushes)
        if (boxInBrush(b, c, h)) return true;
    return false;
}

bool MapCollision::bodyOnModel(const Vec3& feet, int model) const {
    if (bodyInModel(feet, model)) return false;
    // 2 Q3 units lower the body would be in it: it stands on it.
    return bodyInModel(feet - Vec3(0, 2.0f / MAP_Q_PER_UNIT, 0), model);
}

float MapCollision::trace(const Vec3& a, const Vec3& b, int* modelHit) const {
    float qa[3], qb[3];
    mapGameToQ(a, qa);
    mapGameToQ(b, qb);
    return traceQ(qa, qb, modelHit);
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

bool MapCollision::settle(Vec3& feet, float maxDrop, bool floatOnLiquid) const {
    float f[3];
    mapGameToQ(feet, f);
    for (int i = 0; i < 16 && feetBlockedQ(f); i++) f[2] += 4.0f;  // out of solid
    if (feetBlockedQ(f)) return false;
    float probe[3] = {f[0], f[1], f[2]};
    const bool floor = slideAxisQ(probe, 2, -maxDrop * MAP_Q_PER_UNIT);
    float top = 0.0f;
    const float lowest = floor ? probe[2] : f[2] - maxDrop * MAP_Q_PER_UNIT;
    if (floatOnLiquid &&
        floatSurfaceQ(f[0], f[1], lowest + kFloatDepthQ + 0.01f, f[2] + kFloatDepthQ + 0.5f, top)) {
        feet = mapQToGame(f[0], f[1], std::min(f[2], top - kFloatDepthQ));
        return true;
    }
    if (!floor) return false;  // no floor
    feet = mapQToGame(probe[0], probe[1], probe[2]);
    return true;
}

bool MapCollision::pointInBrush(const Brush& b, const float p[3]) const {
    for (int a = 0; a < 3; a++)
        if (p[a] < b.mins[a] || p[a] > b.maxs[a]) return false;
    for (int i = b.first; i < b.first + b.count; i++) {
        const Plane& pl = planes_[(size_t)i];
        if (pl.n[0] * p[0] + pl.n[1] * p[1] + pl.n[2] * p[2] - pl.d > 0.0f) return false;
    }
    return true;
}

int MapCollision::liquidAtQ(const float p[3]) const {
    if (liquids_.empty()) return 0;
    for (int a = 0; a < 3; a++)
        if (p[a] < liqLo_[a] || p[a] > liqHi_[a]) return 0;
    int kind = 0;
    for (size_t i = 0; i < liquids_.size(); i++)
        if (pointInBrush(liquids_[i], p)) {
            const int k = liquidKind_[i];
            if (k == kLava || (k == kSlime && kind != kLava) || kind == 0) kind = k;
        }
    return kind;
}

bool MapCollision::floatSurfaceQ(float x, float y, float zLo, float zHi, float& top) const {
    if (liquids_.empty() || x < liqLo_[0] || x > liqHi_[0] || y < liqLo_[1] || y > liqHi_[1] ||
        zHi < liqLo_[2] || zLo > liqHi_[2] + 1.0f)
        return false;
    bool found = false;
    for (const Brush& b : liquids_) {
        const float t = b.maxs[2];
        if (t < zLo || t > zHi || (found && t <= top)) continue;
        const float under[3] = {x, y, t - 1.0f};
        if (!pointInBrush(b, under)) continue;
        const float above[3] = {x, y, t + 1.0f};
        if (liquidAtQ(above)) continue;  // not the surface: more liquid on top
        const float deep[3] = {x, y, t - kFloatDepthQ + 1.0f};
        if (!liquidAtQ(deep)) continue;  // too shallow to float in
        top = t;
        found = true;
    }
    return found;
}

int MapCollision::waterLevel(const Vec3& feet, int* kind) const {
    if (kind) *kind = 0;
    if (liquids_.empty()) return 0;
    float f[3];
    mapGameToQ(feet, f);
    const float p1[3] = {f[0], f[1], f[2] + 1.0f};
    const int k = liquidAtQ(p1);
    if (!k) return 0;
    if (kind) *kind = k;
    const float p2[3] = {f[0], f[1], f[2] + 25.0f};
    if (!liquidAtQ(p2)) return 1;
    const float p3[3] = {f[0], f[1], f[2] + 50.0f};
    return liquidAtQ(p3) ? 3 : 2;
}

bool MapCollision::inDeathZone(const Vec3& feet) const {
    for (const auto& z : deathZones_)
        if (bodyTouches(z.first, z.second, feet)) return true;
    return false;
}

bool MapArena::overPit(const Vec3& feet) const {
    if (col_.bodyBlocked(feet + Vec3(0, 0.05f, 0))) return false;  // a wall or a step up, not a hole
    Vec3 f = feet;
    if (col_.settle(f, 0.6f)) return inLethalZone(f);  // the usual case: floor within a step
    f = feet;
    if (!col_.settle(f, std::max(1.0f, feet.y - killY()))) return true;
    for (float y = feet.y; y > f.y; y -= 0.5f)
        if (inLethalZone(Vec3(feet.x, y, feet.z))) return true;
    return inLethalZone(f);
}

void MapArena::guardEdge(const MapBody& body, float& dx, float& dz, bool steppedOff) const {
    if (!body.placed || !(body.grounded || steppedOff) || body.launched || body.floating) return;
    if ((dx == 0.0f && dz == 0.0f) || !overPit(body.feet + Vec3(dx, 0, dz))) return;
    if (dx != 0.0f && !overPit(body.feet + Vec3(dx, 0, 0))) { dz = 0.0f; return; }
    if (dz != 0.0f && !overPit(body.feet + Vec3(0, 0, dz))) { dx = 0.0f; return; }
    dx = dz = 0.0f;
}

bool MapArena::safeGround(const MapBody& body) const {
    if (!body.grounded || body.launched || body.floating || body.waterLevel > 0) return false;
    if (hurtZoneAt(body.feet) >= 0) return false;
    for (const Vec3& o : {Vec3(1, 0, 0), Vec3(-1, 0, 0), Vec3(0, 0, 1), Vec3(0, 0, -1)})
        if (overPit(body.feet + o)) return false;
    return true;
}

int MapArena::hurtZoneAt(const Vec3& feet) const {
    int found = -1;
    for (size_t i = 0; i < hurtZones_.size(); i++) {
        if (!bodyTouches(hurtZones_[i].lo, hurtZones_[i].hi, feet)) continue;
        if (hurtZones_[i].lethal()) return (int)i;
        if (found < 0) found = (int)i;
    }
    return found;
}

bool MapCollision::harmfulLiquid(const Vec3& feet) const {
    int k = 0;
    waterLevel(feet, &k);
    return k == kLava || k == kSlime;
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
        // Lifted as far as the ceiling lets it, up to a step (Q3's
        // PM_StepSlideMove traces up the same way): under a low ceiling a
        // full step's lift was refused, so small moves stuck where a ramp
        // runs under one (oa_dm3) while the graph's coarser test walk got
        // through.
        // Floating, the edge of a pool is climbed out over (Q3's water
        // jump, here as a step).
        // (A body set down at a float height, as the nav graph's test
        // walks do, floats too.)
        float ft = 0.0f;
        const bool floats = b.floating ||
                            (b.swimUp && !liquids_.empty() &&
                             floatSurfaceQ(f[0], f[1], f[2] + kFloatDepthQ - 0.5f, f[2] + kFloatDepthQ + 0.5f, ft));
        float s[3] = {f[0], f[1], f[2]};
        slideAxisQ(s, 2, floats ? kWaterClimbQ : kStepQ);
        const float lift = s[2] - f[2];
        if (lift > 0.5f) {
            slideAxisQ(s, 0, dxQ);
            slideAxisQ(s, 1, dyQ);
            slideAxisQ(s, 2, -lift - 1.0f);  // back down onto the step
            float gainA = std::hypot(a[0] - f[0], a[1] - f[1]);
            float gainS = std::hypot(s[0] - f[0], s[1] - f[1]);
            if (gainS > gainA + 0.25f) { a[0] = s[0]; a[1] = s[1]; a[2] = s[2]; }
        }
    }
    f[0] = a[0]; f[1] = a[1]; f[2] = a[2];

    // Vertical
    if (jump && b.grounded && !b.floating) {
        b.vy = jumpVelocity;
        b.grounded = false;
    }
    if (b.grounded) {
        // Stay on the floor walking down stairs/slopes; walked off a
        // ledge when there is no floor within one step. Swimming up, a
        // liquid's float height is a floor too (above a deeper one).
        float probe[3] = {f[0], f[1], f[2]};
        const bool floor = slideAxisQ(probe, 2, -kStepQ);
        float top = 0.0f;
        const bool flo = b.swimUp && !b.launched && !liquids_.empty() &&
                         floatSurfaceQ(f[0], f[1], (floor ? probe[2] : f[2] - kStepQ) + kFloatDepthQ + 0.01f,
                                       f[2] + kFloatDepthQ + 0.5f, top);
        if (flo) {
            f[2] = top - kFloatDepthQ;
            b.vy = 0.0f;
            b.floating = true;
        } else if (floor) {
            f[2] = probe[2];
            b.vy = 0.0f;
            b.floating = false;
        } else {
            b.grounded = false;
            b.floating = false;
        }
    }
    if (!b.grounded) {
        b.floating = false;
        const float z0 = f[2];
        int level = 0;
        if (!liquids_.empty()) {
            level = waterLevel(mapQToGame(f[0], f[1], f[2]));
            if (level >= 2 && b.launched && b.vy < 0.0f) {  // a flight ends in the water
                b.launched = false;
                b.vx = b.vz = 0.0f;
            }
        }
        if (level >= 2 && !b.launched) {
            // Swimming (Q3 PM_WaterMove): no gravity, toward swim-up or
            // sinking speed.
            // Above the float height already (waist deep starts 11 units
            // over it): down onto it. Pushed up from there a body bobbed at
            // the surface for good and never floated, so it could not climb
            // out over the edge while the jump key was held (ps37ctf).
            float above = 0.0f;
            const bool high = b.swimUp && floatSurfaceQ(f[0], f[1], f[2], f[2] + kFloatDepthQ - 0.01f, above);
            const float target = (b.swimUp && !high ? kSwimUpQ : kSinkQ) / MAP_Q_PER_UNIT;
            b.vy += (target - b.vy) * std::min(1.0f, kWaterAccel * dt);
        } else {
            b.vy -= gravity * dt;
        }
        if (slideAxisQ(f, 2, b.vy * dt * MAP_Q_PER_UNIT)) {
            if (b.vy < 0.0f) b.grounded = true;
            b.vy = 0.0f;  // landed or bumped the ceiling
        }
        // Swimming up: passing the float height (rising to it or falling
        // onto it) stops there.
        float top = 0.0f;
        if (b.swimUp && !b.launched && !b.grounded && !liquids_.empty() &&
            floatSurfaceQ(f[0], f[1], std::min(z0, f[2]) + kFloatDepthQ - 0.5f,
                          std::max(z0, f[2]) + kFloatDepthQ + 0.5f, top)) {
            f[2] = top - kFloatDepthQ;
            b.vy = 0.0f;
            b.grounded = true;
            b.floating = true;
        }
    }
    if (b.grounded) {  // on the floor: a pad flight is over
        b.launched = false;
        b.vx = b.vz = 0.0f;
    }
    b.feet = mapQToGame(f[0], f[1], f[2]);
    b.waterLevel = liquids_.empty() ? 0 : waterLevel(b.feet, &b.liquid);
    if (!b.waterLevel) b.liquid = 0;
}

// ---------------------------------------------------------------------------
// MapArena
// ---------------------------------------------------------------------------

bool MapArena::initFromData(const BspData& data) {
    col_.build(data);
    // Doors, lifts, buttons and func_static collide, at rest (doors shut,
    // lifts down) until the first update.
    movers_.build(data);
    for (const auto& m : movers_.movers()) {
        col_.setModelActive(m.model, true);
        // Bobbing parts and trains that get far from where the graph would
        // see them are left out of it: bots do not plan over or around
        // them (they get carried or pushed like anyone).
        col_.setModelNavOpen(m.model, m.autoOpen || m.roamQ() > kRoamNavQ);
    }
    // Doors worked by buttons: open in the graph's view, as bots go and
    // press a button for them (botErrand).
    buttonDoors_.clear();
    {
        const auto& ms = movers_.movers();
        for (size_t b = 0; b < ms.size(); b++) {
            if (ms[b].kind != MapMover::BUTTON || ms[b].target.empty()) continue;
            for (size_t d = 0; d < ms.size(); d++) {
                const MapMover& m = ms[d];
                if (m.kind != MapMover::DOOR || m.targetname != ms[b].target || m.autoOpen || m.lift) continue;
                const int master = m.teamMaster >= 0 ? m.teamMaster : (int)d;
                ButtonDoor* bd = nullptr;
                for (auto& e : buttonDoors_) if (e.door == master) bd = &e;
                if (!bd) {
                    buttonDoors_.push_back(ButtonDoor());
                    bd = &buttonDoors_.back();
                    bd->door = master;
                }
                if (std::find(bd->buttons.begin(), bd->buttons.end(), (int)b) == bd->buttons.end())
                    bd->buttons.push_back((int)b);
            }
        }
        for (const auto& bd : buttonDoors_)
            for (size_t i = 0; i < ms.size(); i++)
                if ((int)i == bd.door || ms[i].teamMaster == bd.door) col_.setModelNavOpen(ms[i].model, true);
    }
    applyMoverOffsets();
    spawns_.clear();
    for (const auto& p : data.spawnPointsQ) {
        // Spawn origins sit a little above the floor; settle drops them.
        // Points with no floor below (intermission cameras) are dropped.
        Vec3 feet = mapQToGame(p[0], p[1], p[2] - 16.0f);
        if (col_.settle(feet)) spawns_.push_back(feet);
    }
    // A CTF map's team spawns: bots fall back on them when every
    // deathmatch spawn is in view nearby (botSpawn).
    teamSpawns_.clear();
    for (const auto& p : data.teamSpawnPointsQ) {
        Vec3 feet = mapQToGame(p[0], p[1], p[2] - 16.0f);
        if (col_.settle(feet)) teamSpawns_.push_back(feet);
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
    hurtZones_.clear();
    std::vector<std::pair<Vec3, Vec3>> deathBoxes;
    for (const auto& h : data.hurtZones) {
        MapHurtZone z;
        Vec3 a = mapQToGame(h.minsQ[0], h.minsQ[1], h.minsQ[2]);
        Vec3 b = mapQToGame(h.maxsQ[0], h.maxsQ[1], h.maxsQ[2]);
        z.lo = Vec3(std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z));
        z.hi = Vec3(std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z));
        z.dmg = h.dmg;
        z.slow = h.slow;
        hurtZones_.push_back(z);
        if (z.lethal()) deathBoxes.push_back({z.lo, z.hi});
    }
    col_.setDeathZones(std::move(deathBoxes));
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
        // The pad's floor is the world's: a pad buried under a lift or door
        // (kaos hides one under each lift) must not reach up onto it.
        for (const auto& m : movers_.movers()) col_.setModelActive(m.model, false);
        const bool padFloor = col_.settle(body.feet, 4.0f);
        for (const auto& m : movers_.movers()) col_.setModelActive(m.model, true);
        if (!padFloor) continue;  // no pad floor under the trigger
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
        jp.botLand = jp.land;
        jp.botFlightTime = t;
        // jumpPad() aims a bot from wherever it touches the trigger: a
        // drift landing counts only if that lands there from all over the
        // trigger (oa_minia: from its corner, straight up under the ledge
        // and back onto the pad, for good).
        auto padLandsFromAnywhere = [&](const MapJumpPad& pad, const Vec3& to, float flight) {
            // Out to where the body box first touches the trigger.
            const float ex = (pad.hi.x - pad.lo.x) * 0.5f + kTeleBodyHalf - 0.05f;
            const float ez = (pad.hi.z - pad.lo.z) * 0.5f + kTeleBodyHalf - 0.05f;
            for (int k = 0; k < 5; k++) {
                const float sx = k == 1 ? ex : k == 2 ? -ex : 0.0f;
                const float sz = k == 3 ? ez : k == 4 ? -ez : 0.0f;
                MapBody v;
                v.feet = Vec3(center.x + sx, pad.floorY, center.z + sz);
                if (col_.bodyBlocked(v.feet + Vec3(0.0f, 0.05f, 0.0f))) continue;
                v.placed = true;
                v.launched = true;
                v.vy = pad.vel.y;
                v.vx = (to.x - v.feet.x) / flight;
                v.vz = (to.z - v.feet.z) / flight;
                for (float vt = 0.0f; vt < 8.0f && v.launched && v.feet.y > kill; vt += dt)
                    col_.move(v, 0.0f, 0.0f, dt, false, JUMP_VELOCITY, PLAYER_GRAVITY);
                if (v.launched || std::fabs(v.feet.y - to.y) > 0.3f ||
                    std::fabs(v.feet.x - to.x) > 0.5f || std::fabs(v.feet.z - to.z) > 0.5f)
                    return false;
            }
            return true;
        };
        // Straight up and back onto the pad, or down beside it on its own
        // floor: a player steers onto a ledge at the top. Fly it again with
        // a sideways drift (16 headings, up to the player's air control)
        // and give bots the highest ledge. (oacmpdm2's corner pads land
        // 4.6 off on the same floor: bots there had no way out.)
        const float hx = jp.land.x - center.x, hz = jp.land.z - center.z;
        if (hx * hx + hz * hz < 1.5f * 1.5f || jp.land.y < jp.floorY + 0.6f) {
            const float maxDrift = DEFAULT_PLAYER_SPEED * MapCollision::kAirControl;
            for (float drift : {maxDrift * 0.5f, maxDrift}) {
                for (int k = 0; k < 16; k++) {
                    const float ang = (float)k * 6.2831853f / 16.0f;
                    MapBody f;
                    f.feet = Vec3(center.x, jp.floorY, center.z);
                    f.placed = true;
                    f.launched = true;
                    f.vx = jp.vel.x + std::cos(ang) * drift;
                    f.vy = jp.vel.y;
                    f.vz = jp.vel.z + std::sin(ang) * drift;
                    float ft = 0.0f;
                    for (; ft < 8.0f && f.launched && f.feet.y > kill; ft += dt)
                        col_.move(f, 0.0f, 0.0f, dt, false, JUMP_VELOCITY, PLAYER_GRAVITY);
                    if (f.launched || f.feet.y <= kill || f.feet.y < jp.floorY + 0.6f) continue;
                    if (f.feet.y > jp.botLand.y + 0.05f && padLandsFromAnywhere(jp, f.feet, ft)) {
                        jp.botLand = f.feet;
                        jp.botFlightTime = ft;
                    }
                }
            }
        }
        jp.botWalksOver = bodyTouches(jp.lo, jp.hi, jp.botLand);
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
        if (jp.botWalksOver) continue;
        MapTeleporter mt;
        mt.lo = jp.lo;
        mt.hi = jp.hi;
        mt.dest = jp.botLand;
        mt.navCost = 0.5f + jp.botFlightTime * 4.0f;
        mt.minFeetY = jp.floorY - MapCollision::kStepQ / MAP_Q_PER_UNIT - 0.05f;  // a stair step below
        portals.push_back(mt);
    }
    // Lifts: standing on one at the bottom leads to the floor beside its
    // top, costed by the ride (about bot walking speed, as for pads).
    liftPortals_.clear();
    for (size_t mi = 0; mi < movers_.movers().size(); mi++) {
        const MapMover& m = movers_.movers()[mi];
        if (!m.lift || m.liftTrigger < 0) continue;
        const MapMoverTrigger& t = movers_.triggers()[(size_t)m.liftTrigger];
        MapTeleporter mt;
        Vec3 a = mapQToGame(t.loQ[0], t.loQ[1], t.loQ[2]);
        Vec3 b = mapQToGame(t.hiQ[0], t.hiQ[1], t.hiQ[2]);
        mt.lo = Vec3(std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z));
        mt.hi = Vec3(std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z));
        if (!liftExit((int)mi, mt.dest)) continue;
        mt.navCost = 0.5f + (m.duration + 0.5f) * 4.0f;
        float rest[3];
        m.offsetAtQ(0.0f, rest);
        const float topY = (rest[2] + m.maxsQ[2]) / MAP_Q_PER_UNIT;
        mt.minFeetY = topY - MapCollision::kStepQ / MAP_Q_PER_UNIT - 0.05f;
        liftPortals_.push_back(mt);
        portals.push_back(mt);
    }
    // Doors that open for bots (by themselves, or by a button a bot goes
    // to press) stand open in the graph's view, at their open place: a
    // sliding door's open panel is beside the way, and leaving the door
    // out of the view altogether laid lanes into it (oa_dm2: bots stuck
    // on a half-open double door).
    std::vector<std::pair<int, std::array<float, 3>>> shut;
    for (const auto& m : movers_.movers()) {
        if (m.kind != MapMover::DOOR || m.lift || !col_.modelNavOpen(m.model)) continue;
        std::array<float, 3> rest;
        col_.modelOffset(m.model, rest.data());
        shut.push_back({m.model, rest});
        float open[3];
        m.offsetAtQ(1.0f, open);
        col_.setModelOffset(m.model, open);
        col_.setModelNavOpen(m.model, false);
    }
    col_.setNavView(true);
    nav_.build(col_, spawns_, killY(), 80000, &portals);
    col_.setNavView(false);
    for (const auto& s : shut) {
        col_.setModelOffset(s.first, s.second.data());
        col_.setModelNavOpen(s.first, true);
    }
    // Where bots stand to press each button: the graph node nearest its
    // face, close enough to reach it. A door none of whose buttons is in
    // reach opens when a body walks into it instead.
    {
        auto& ms = movers_.movers();
        buttonApproach_.assign(ms.size(), Vec3());
        buttonReach_.assign(ms.size(), 0);
        for (size_t b = 0; b < ms.size(); b++) {
            if (ms[b].kind != MapMover::BUTTON) continue;
            float lo[3], hi[3];
            ms[b].boundsQ(lo, hi);
            const Vec3 c = mapQToGame((lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, lo[2]);
            const int n = nav_.nearestNode(c, 3.0f, 3);
            if (n < 0) continue;
            const Vec3 f = nav_.node(n).feet;
            float fq[3];
            mapGameToQ(f, fq);
            const float dx = std::max({lo[0] - fq[0], 0.0f, fq[0] - hi[0]});
            const float dy = std::max({lo[1] - fq[1], 0.0f, fq[1] - hi[1]});
            if (std::sqrt(dx * dx + dy * dy) > 64.0f || fq[2] > hi[2] || fq[2] + MapCollision::kHeightQ < lo[2])
                continue;  // over two units off, or above or below it
            buttonApproach_[b] = f;
            buttonReach_[b] = 1;
        }
        for (const auto& bd : buttonDoors_) {
            bool any = false;
            for (int b : bd.buttons) any = any || buttonReach_[(size_t)b];
            if (any) continue;
            for (size_t i = 0; i < ms.size(); i++)
                if ((int)i == bd.door || ms[i].teamMaster == bd.door) ms[i].openOnTouch = true;
        }
    }
    return !spawns_.empty();
}

namespace {
// Q3 body box at `feet` (game units) overlaps the Q3 box lo..hi, grown by margin.
bool bodyTouchesQ(const Vec3& feet, const float lo[3], const float hi[3], float marginQ = 0.0f) {
    float f[3];
    mapGameToQ(feet, f);
    const float h = MapCollision::kHalfWidthQ + marginQ;
    return f[0] + h >= lo[0] && f[0] - h <= hi[0] && f[1] + h >= lo[1] && f[1] - h <= hi[1] &&
           f[2] + MapCollision::kHeightQ + marginQ >= lo[2] && f[2] - marginQ <= hi[2];
}
}  // namespace

void MapArena::holdDoorsFor(int button) {
    // Open long enough for a bot to walk from the button to the door at
    // a slow bot's pace (tanks, 1.5 u/s ... plus a margin).
    auto& ms = movers_.movers();
    if (button < 0 || (size_t)button >= ms.size()) return;
    float blo[3], bhi[3];
    ms[(size_t)button].boundsQ(blo, bhi);
    for (const auto& bd : buttonDoors_) {
        if (std::find(bd.buttons.begin(), bd.buttons.end(), button) == bd.buttons.end()) continue;
        float dlo[3], dhi[3];
        ms[(size_t)bd.door].boundsQ(dlo, dhi);
        const float dx = (blo[0] + bhi[0] - dlo[0] - dhi[0]) * 0.5f, dy = (blo[1] + bhi[1] - dlo[1] - dhi[1]) * 0.5f;
        const float hold = std::sqrt(dx * dx + dy * dy) / MAP_Q_PER_UNIT / kErrandWalkSpeed + 3.0f;
        for (size_t i = 0; i < ms.size(); i++)
            if ((int)i == bd.door || ms[i].teamMaster == bd.door) ms[i].holdT = std::max(ms[i].holdT, hold);
    }
}

bool MapArena::buttonApproach(int b, Vec3& feet) const {
    if (b < 0 || (size_t)b >= buttonReach_.size() || !buttonReach_[(size_t)b]) return false;
    feet = buttonApproach_[(size_t)b];
    return true;
}

bool MapArena::marooned(MapBody& body, const Vec3& goal, float dt) const {
    if (!body.placed) return false;
    const float cx = body.feet.x - body.campPos.x, cz = body.feet.z - body.campPos.z;
    if (cx * cx + cz * cz > kMaroonedRadius * kMaroonedRadius) {
        body.campPos = body.feet;
        body.campT = 0.0f;
        return false;
    }
    body.campT += dt;
    if (body.campT < kMaroonedTime) return false;
    // The sight line only once the time is up: it is the costly part.
    const Vec3 eye(0.0f, 1.2f, 0.0f);
    if (col_.trace(body.feet + eye, goal + eye) >= 1.0f) {
        body.campT = 0.0f;
        return false;
    }
    return true;
}

bool MapArena::unwedge(MapBody& body, bool trying, float dt) const {
    const float mx = body.feet.x - body.wedgePos.x, mz = body.feet.z - body.wedgePos.z;
    if (!body.placed || !trying || body.launched || body.waterLevel >= 2 || mx * mx + mz * mz > 0.25f * 0.25f) {
        body.wedgePos = body.feet;
        body.wedgeT = 0.0f;
        return false;
    }
    body.wedgeT += dt;
    if (body.wedgeT < kWedgedTime || !body.grounded) return false;
    body.wedgeT = 0.0f;
    // Does walking or jumping any way get it out?
    constexpr float kStep = 1.0f / 60.0f;
    for (int d = 0; d < 8; d++) {
        const float a = (float)d * 0.7853982f, sx = std::cos(a) * 0.15f, sz = std::sin(a) * 0.15f;
        MapBody b = body;
        for (int i = 0; i < 60; i++) {
            col_.move(b, sx, sz, kStep, i == 0, JUMP_VELOCITY, PLAYER_GRAVITY);
            const float x = b.feet.x - body.feet.x, z = b.feet.z - body.feet.z;
            if (x * x + z * z > 0.5f * 0.5f) return false;
        }
    }
    int best = -1;
    float bestD = 1e9f;
    for (int i = 0; i < nav_.nodeCount(); i++) {
        const MapNav::Node& n = nav_.node(i);
        const float x = n.feet.x - body.feet.x, y = n.feet.y - body.feet.y, z = n.feet.z - body.feet.z;
        const float d = x * x + z * z;
        if (n.edgeCount == 0 || n.portal || d > 2.5f * 2.5f || d >= bestD || y < 0.5f || y > 3.0f) continue;
        const Vec3 over(body.feet.x, n.feet.y + 1.0f, body.feet.z);
        if (col_.trace(body.feet + Vec3(0, 0.5f, 0), over) < 1.0f || col_.trace(over, n.feet + Vec3(0, 1.0f, 0)) < 1.0f ||
            col_.bodyBlocked(n.feet)) continue;
        best = i;
        bestD = d;
    }
    if (best < 0) return false;
    const Vec3 out = nav_.node(best).feet;
    body = MapBody();
    body.feet = body.wedgePos = out;
    return true;
}

bool MapArena::botErrand(NavAgent& a, const Vec3& feet, Vec3& goal, float dt) {
    if (buttonDoors_.empty()) return false;
    const auto& ms = movers_.movers();
    auto shut = [&](int door) {
        const MapMover::State s = ms[(size_t)door].state;
        return s == MapMover::POS1 || s == MapMover::MOVING_2TO1;
    };
    // The point to walk to for button b: its approach node, then into
    // its face.
    auto target = [&](int b) {
        const Vec3 ap = buttonApproach_[(size_t)b];
        float lo[3], hi[3];
        ms[(size_t)b].boundsQ(lo, hi);
        const Vec3 c = mapQToGame((lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, lo[2]);
        const float dx = ap.x - feet.x, dz = ap.z - feet.z;
        return dx * dx + dz * dz < 0.6f * 0.6f ? Vec3(c.x, feet.y, c.z) : ap;
    };
    if (a.errand >= 0) {
        a.errandT += dt;
        bool needed = false;
        for (const auto& bd : buttonDoors_)
            if (shut(bd.door) && std::find(bd.buttons.begin(), bd.buttons.end(), a.errand) != bd.buttons.end())
                needed = true;
        if (needed && a.errandT <= kErrandMaxTime && (size_t)a.errand < ms.size() &&
            ms[(size_t)a.errand].state == MapMover::POS1) {
            float lo[3], hi[3];
            ms[(size_t)a.errand].boundsQ(lo, hi);
            if (bodyTouchesQ(feet, lo, hi, 2.0f)) {
                movers_.use(a.errand);  // there: press it
                holdDoorsFor(a.errand);
                a.errand = -1;
                a.errandT = 0.0f;
                return false;
            }
            goal = target(a.errand);
            return true;
        }
        if (a.errandT <= kErrandMaxTime) holdDoorsFor(a.errand);  // pressed: hold it for the walk back
        a.errand = -1;  // the door opened (or the button was pressed), or given up
        a.errandT = 0.0f;
        return false;
    }
    float f[3];
    mapGameToQ(feet, f);
    for (const auto& bd : buttonDoors_) {
        if (!shut(bd.door)) continue;
        // The door (its whole team) near the bot, in its way: stuck at it,
        // or the next leg of its path runs through it.
        bool near = false, inWay = false;
        for (size_t i = 0; i < ms.size(); i++) {
            if ((int)i != bd.door && ms[i].teamMaster != bd.door) continue;
            float lo[3], hi[3];
            ms[i].boundsQ(lo, hi);
            const float dx = std::max({lo[0] - f[0], 0.0f, f[0] - hi[0]});
            const float dy = std::max({lo[1] - f[1], 0.0f, f[1] - hi[1]});
            if (dx * dx + dy * dy > 64.0f * 64.0f || f[2] > hi[2] || f[2] + MapCollision::kHeightQ < lo[2]) continue;
            near = true;
            if (a.stuckCount > 0) inWay = true;
            if (a.idx < a.path.size()) {
                const Vec3& w = a.path[a.idx];
                for (int k = 1; k <= 10 && !inWay; k++) {
                    const float t = (float)k / 10.0f;
                    float p[3];
                    mapGameToQ(feet + (w - feet) * t, p);
                    const float h = MapCollision::kHalfWidthQ;
                    inWay = p[0] + h >= lo[0] && p[0] - h <= hi[0] && p[1] + h >= lo[1] && p[1] - h <= hi[1];
                }
            }
        }
        if (!near || !inWay) continue;
        // A shootable button in sight: shoot it and walk on.
        for (int b : bd.buttons) {
            if (!ms[(size_t)b].shootable || ms[(size_t)b].state != MapMover::POS1) continue;
            float lo[3], hi[3];
            ms[(size_t)b].boundsQ(lo, hi);
            const Vec3 c = mapQToGame((lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, (lo[2] + hi[2]) * 0.5f);
            const Vec3 eye = feet + Vec3(0.0f, 1.5f, 0.0f);
            int model = -1;
            const float d = (c - eye).length();
            if (d < 25.0f && (col_.trace(eye, c, &model) >= 1.0f || model == ms[(size_t)b].model)) {
                movers_.shoot(b);
                holdDoorsFor(b);
                return false;
            }
        }
        // Buttons on the bot's side of the door: the door's thinnest
        // horizontal axis splits the two sides.
        float dlo[3], dhi[3];
        ms[(size_t)bd.door].boundsQ(dlo, dhi);
        const int thin = (dhi[0] - dlo[0] < dhi[1] - dlo[1]) ? 0 : 1;
        const float mid = (dlo[thin] + dhi[thin]) * 0.5f;
        int best = -1;
        float bestD = 1e9f;
        for (int b : bd.buttons) {
            if (!buttonReach_[(size_t)b] || ms[(size_t)b].state != MapMover::POS1) continue;
            const Vec3 ap = buttonApproach_[(size_t)b];
            float aq[3];
            mapGameToQ(ap, aq);
            if ((aq[thin] - mid) * (f[thin] - mid) < 0.0f) continue;  // across the door
            const float d = (ap - feet).length();
            if (d < bestD) { bestD = d; best = b; }
        }
        if (best < 0) {
            // No button on this side (it is on the far one, as a door
            // opened from inside): the door gives way to the bot, as doors
            // worked by a trigger on one side do (openOnTouch).
            if (a.stuckCount > 0) movers_.use(bd.door);
            continue;
        }
        a.errand = best;
        a.errandT = 0.0f;
        goal = target(best);
        return true;
    }
    return false;
}

void MapArena::applyMoverOffsets() {
    for (const auto& m : movers_.movers()) {
        float o[3];
        m.offsetQ(o);
        col_.setModelOffset(m.model, o);
        world_.setModelOffset(m.model, o);
        if (m.kind == MapMover::ROTATING) world_.setModelRotation(m.model, m.rotAxis, m.angleDeg);
    }
}

bool MapArena::liftExit(int mi, Vec3& exit) {
    const MapMover& m = movers_.movers()[(size_t)mi];
    float rest[3], top[3];
    col_.modelOffset(m.model, rest);
    m.offsetAtQ(1.0f, top);
    col_.setModelOffset(m.model, top);
    const float cx = top[0] + (m.minsQ[0] + m.maxsQ[0]) * 0.5f;
    const float cy = top[1] + (m.minsQ[1] + m.maxsQ[1]) * 0.5f;
    Vec3 c = mapQToGame(cx, cy, top[2] + m.maxsQ[2] + 8.0f);
    bool found = false;
    if (col_.settle(c, 1.0f) && col_.bodyOnModel(c, m.model)) {
        const float half = 0.5f * std::max(m.maxsQ[0] - m.minsQ[0], m.maxsQ[1] - m.minsQ[1]) /
                           MAP_Q_PER_UNIT;
        // Nearest floor first: rings outward, 16 directions each.
        for (float d = half + 0.6f; d <= half + 2.6f && !found; d += 0.5f) {
            for (int k = 0; k < 16 && !found; k++) {
                const float ang = (float)k * 0.39269908f;
                MapBody b;
                b.feet = c;
                b.grounded = true;
                b.placed = true;
                if (!MapNav::walkTo(col_, b, c.x + std::cos(ang) * d, c.z + std::sin(ang) * d,
                                    MapNav::kWalkStep, true))
                    continue;
                if (!b.grounded || std::fabs(b.feet.y - c.y) > 0.6f) continue;
                if (col_.bodyOnModel(b.feet, m.model) || col_.bodyInModel(b.feet, m.model)) continue;
                exit = b.feet;
                found = true;
            }
        }
    }
    col_.setModelOffset(m.model, rest);
    return found;
}


// Game point p turned by the angle with cos c, sin s about the vertical
// line through Q3 point centerQ (Q3's counter-clockwise from above).
static bool rotateAboutZ(const Vec3& p, const float centerQ[3], float c, float s, Vec3& out) {
    const Vec3 ctr = mapQToGame(centerQ[0], centerQ[1], centerQ[2]);
    // Game (x, z) is Q3 (x, -y): Q3 dx = dx, dy = -dz.
    const float qx = p.x - ctr.x, qy = -(p.z - ctr.z);
    const float rx = qx * c - qy * s, ry = qx * s + qy * c;
    out = Vec3(ctr.x + rx, p.y, ctr.z - ry);
    return true;
}

bool MapArena::updateMovers(float dt, const std::vector<MoverBody>& bodies) {
    if (movers_.movers().empty()) return false;
    movers_.tickClocks(dt);
    auto& ms = movers_.movers();

    // Triggers, buttons, standing on a raised lift.
    for (auto& t : movers_.triggers()) {
        for (const auto& mb : bodies) {
            if (!mb.body || !mb.body->placed || !bodyTouchesQ(mb.body->feet, t.loQ, t.hiQ)) continue;
            if (t.kind == MapMoverTrigger::DOOR) {
                if (ms[(size_t)t.mover].state != MapMover::MOVING_1TO2) movers_.use(t.mover);
                break;
            }
            if (t.kind == MapMoverTrigger::PLAT) {
                if (ms[(size_t)t.mover].state == MapMover::POS1) movers_.use(t.mover);
                break;
            }
            if (!t.spent && t.coolT <= 0.0f) {
                if (t.wait > 0.0f) t.coolT = t.wait;
                else t.spent = true;
                movers_.fireTargets(t.target);
            }
            break;
        }
    }
    for (size_t i = 0; i < ms.size(); i++) {
        MapMover& m = ms[i];
        if (m.kind == MapMover::BUTTON && !m.shootable && m.state == MapMover::POS1) {
            float lo[3], hi[3];
            m.boundsQ(lo, hi);
            for (const auto& mb : bodies)
                // The player presses it by touch; bots only the one they set
                // out for (botErrand): brushing past buttons, they toggled
                // doors on themselves in the doorway (oa_dm2).
                if (mb.player && mb.body && mb.body->placed && bodyTouchesQ(mb.body->feet, lo, hi, 2.0f)) {
                    movers_.use((int)i);
                    break;
                }
        } else if (m.openOnTouch && (m.state == MapMover::POS1 || m.state == MapMover::MOVING_2TO1)) {
            float lo[3], hi[3];
            m.boundsQ(lo, hi);
            for (const auto& mb : bodies)
                if (mb.body && mb.body->placed && bodyTouchesQ(mb.body->feet, lo, hi, 2.0f)) {
                    movers_.use((int)i);
                    break;
                }
        } else if (m.kind == MapMover::PLAT && m.state == MapMover::POS2) {
            for (const auto& mb : bodies)  // Q3 Touch_Plat: stays up while ridden
                if (mb.body && mb.body->placed && col_.bodyOnModel(mb.body->feet, m.model))
                    m.waitT = std::max(m.waitT, MapMovers::kPlatWait);
        }
    }

    // Rotating parts (their angle moved on in tickClocks): drawn turned;
    // a body standing on one turns along about its z axis, if it has room.
    bool movedAny = false;
    for (size_t i = 0; i < ms.size(); i++) {
        MapMover& m = ms[i];
        if (m.kind != MapMover::ROTATING) continue;
        world_.setModelRotation(m.model, m.rotAxis, m.angleDeg);
        if (m.rotAxis != 2) continue;
        const float turn = m.rotSpeed * dt * 0.017453293f;  // Q3 radians, counter-clockwise from above
        const float c = std::cos(turn), sn = std::sin(turn);
        for (const auto& mb : bodies) {
            MapBody* body = mb.body;
            if (!body || !body->placed || !col_.bodyOnModel(body->feet, m.model)) continue;
            Vec3 to;
            if (!rotateAboutZ(body->feet, m.baseQ, c, sn, to) || col_.bodyBlocked(to)) continue;
            body->feet = to;
            if (mb.yaw) *mb.yaw -= turn;  // game yaw runs the other way round
            movedAny = true;
        }
    }

    // Motion: carry riders, push bodies in the way, or turn around.
    std::vector<char> rider(bodies.size());
    std::vector<Vec3> to(bodies.size());
    std::vector<char> push(bodies.size());
    for (size_t i = 0; i < ms.size(); i++) {
        MapMover& m = ms[i];
        if (m.state != MapMover::MOVING_1TO2 && m.state != MapMover::MOVING_2TO1) continue;
        bool arrives = false;
        const float nf = movers_.nextFrac((int)i, dt, &arrives);
        float oldOff[3], newOff[3];
        m.offsetQ(oldOff);
        m.offsetAtQ(nf, newOff);
        const float dq[3] = {newOff[0] - oldOff[0], newOff[1] - oldOff[1], newOff[2] - oldOff[2]};
        // Game-unit move; a body carried up gets a hair extra so it rests
        // on the plat rather than touching into it.
        Vec3 d(dq[0] / MAP_Q_PER_UNIT, (dq[2] + (dq[2] > 0.0f ? 0.01f : 0.0f)) / MAP_Q_PER_UNIT,
               -dq[1] / MAP_Q_PER_UNIT);
        for (size_t b = 0; b < bodies.size(); b++) {
            const MapBody* body = bodies[b].body;
            rider[b] = body && body->placed && col_.bodyOnModel(body->feet, m.model);
        }
        col_.setModelOffset(m.model, newOff);
        bool block = false;
        for (size_t b = 0; b < bodies.size() && !block; b++) {
            push[b] = 0;
            const MapBody* body = bodies[b].body;
            if (!body || !body->placed) continue;
            const bool inside = col_.bodyInModel(body->feet, m.model);
            if (!rider[b] && !inside) continue;
            const Vec3 cand = body->feet + d;
            if (!col_.bodyBlocked(cand)) { to[b] = cand; push[b] = 1; continue; }
            if (inside) block = true;  // nowhere to go: the mover gives way
        }
        if (block) {
            col_.setModelOffset(m.model, oldOff);
            movers_.blocked((int)i);
            continue;
        }
        m.frac = nf;
        m.clockT += dt;  // a bobbing one's swing goes on (held, it waits)
        world_.setModelOffset(m.model, newOff);
        for (size_t b = 0; b < bodies.size(); b++) {
            if (!push[b]) continue;
            MapBody* body = bodies[b].body;
            body->feet = to[b];
            if (rider[b]) {
                body->grounded = true;
                if (body->vy < 0.0f || d.y > 0.0f) body->vy = 0.0f;
            }
            movedAny = true;
        }
        if (arrives) movers_.arrive((int)i);
    }
    return movedAny;
}

bool MapArena::liftHold(const Vec3& feet, Vec3& middle) const {
    for (const auto& m : movers_.movers()) {
        if (!m.lift || m.state != MapMover::MOVING_1TO2) continue;
        if (!col_.bodyOnModel(feet, m.model)) continue;
        float o[3];
        m.offsetQ(o);
        const Vec3 c = mapQToGame(o[0] + (m.minsQ[0] + m.maxsQ[0]) * 0.5f,
                                  o[1] + (m.minsQ[1] + m.maxsQ[1]) * 0.5f, 0.0f);
        middle = Vec3(c.x, feet.y, c.z);
        return true;
    }
    return false;
}

bool MapArena::liftClear(const Vec3& feet, const Vec3& steer, Vec3& to) const {
    constexpr float kHalf = kTeleBodyHalf * MAP_Q_PER_UNIT;
    float f[3], s[3];
    mapGameToQ(feet, f);
    mapGameToQ(steer, s);
    for (const auto& m : movers_.movers()) {
        if (!m.lift || m.state == MapMover::POS1) continue;
        float lo[3], hi[3], rest[3];
        m.boundsQ(lo, hi);
        m.offsetAtQ(0.0f, rest);
        // On the floor it goes down to, with its top out of a step's reach.
        const float restTop = rest[2] + m.maxsQ[2];
        const bool below = std::fabs(f[2] - restTop) <= 2.0f * MapCollision::kStepQ && hi[2] - f[2] > MapCollision::kStepQ;
        // On the floor at its top end, about to go down where it stands.
        float up[3];
        m.offsetAtQ(1.0f, up);
        const bool above = !below && std::fabs(f[2] - (up[2] + m.maxsQ[2])) <= MapCollision::kStepQ;
        if (!below && !above) continue;
        auto within = [&](const float p[3], float grow) {
            return p[0] > lo[0] - grow && p[0] < hi[0] + grow && p[1] > lo[1] - grow && p[1] < hi[1] + grow;
        };
        if (!within(f, kHalf)) {
            if (!within(s, 0.0f) || !within(f, kHalf + MAP_Q_PER_UNIT)) continue;
            to = feet;
            return true;
        }
        if (above && (!within(s, 0.0f) || s[2] > f[2] - MapCollision::kStepQ)) continue;  // stays or steps off at the top
        float best = 1e9f;
        for (int k = 0; k < 4; k++) {
            const int a = k / 2;
            float p[3] = {f[0], f[1], f[2]};
            p[a] = k % 2 ? hi[a] + kHalf + 6.0f : lo[a] - kHalf - 6.0f;
            const float d = std::fabs(p[a] - f[a]);
            const Vec3 out = mapQToGame(p[0], p[1], p[2]);
            if (d >= best || !MapNav::walkable(col_, feet, out)) continue;
            best = d;
            to = out;
        }
        if (best < 1e9f) return true;
    }
    return false;
}

void MapArena::shootModel(int model) {
    if (model <= 0) return;
    movers_.shoot(movers_.moverOfModel(model));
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

bool MapArena::jumpPad(MapBody& body, bool bot) const {
    if (!body.placed) return false;
    const int i = jumpPadAt(jumpPads_, body.feet);
    if (i < 0) return false;
    if (body.launched && body.vy > 0.0f) return false;  // still rising from it
    // A bot in a pad's flight comes down where the nav graph's edge was
    // proven, which flew past other triggers: falling through one would
    // throw it on (czest1tourney: the two tower-top pads, each flight
    // dropping through the other's trigger, tossed bots to and fro).
    if (bot && body.launched) return false;
    const MapJumpPad& p = jumpPads_[(size_t)i];
    if (bot && p.botWalksOver) return false;
    if (bot) {
        // A bot that touched the trigger at an edge under an overhang
        // rises into it and drops back onto the pad, again and again
        // (kaos: the pad at the foot of the ledge it throws you onto). Launch it from the trigger's center, as the nav graph's
        // edge was proven, when its own column is blocked and the
        // center's is clear and in reach.
        const Vec3 c((p.lo.x + p.hi.x) * 0.5f, body.feet.y, (p.lo.z + p.hi.z) * 0.5f);
        // Up to a little over the landing: the climb the flight needs.
        const Vec3 head(0.0f, 1.7f, 0.0f), up(0.0f, std::max(1.0f, p.botLand.y - body.feet.y + 0.5f), 0.0f);
        const float ox = c.x - body.feet.x, oz = c.z - body.feet.z;
        if (ox * ox + oz * oz > 0.25f * 0.25f && col_.trace(body.feet + head, body.feet + head + up) < 1.0f &&
            col_.trace(c + head, c + head + up) >= 1.0f &&
            col_.trace(body.feet + Vec3(0.0f, 1.0f, 0.0f), c + Vec3(0.0f, 1.0f, 0.0f)) >= 1.0f) {
            body.feet.x = c.x;
            body.feet.z = c.z;
        }
    }
    // Q3 uses the velocity aimed from the trigger's center wherever the
    // body touches it, so a body at the edge comes down off to the side
    // of the ledge. Here the climb is Q3's, but the sideways speed is
    // aimed from the body to where the flight from the center lands (the
    // nav graph's edge): every launch comes down there, never back on
    // the pad.
    body.vy = p.vel.y;
    const Vec3& land = bot ? p.botLand : p.land;
    const float flight = bot ? p.botFlightTime : p.flightTime;
    if (flight > 0.1f) {
        body.vx = (land.x - body.feet.x) / flight;
        body.vz = (land.z - body.feet.z) / flight;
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
    for (int m : world_.data().unspawnedModels) world_.setModelHidden(m, true);
    name_ = name;
    printf("map_arena: %s: %zu brushes, %zu spawns (%zu team), extent %.1f, nav %d nodes / %d edges "
           "(%d leaps), %zu movers, %zu lifts on the graph\n",
           name.c_str(), col_.brushCount(), spawns_.size(), teamSpawns_.size(), extent_, nav_.nodeCount(),
           nav_.edgeCount(), nav_.leapEdgeCount(), movers_.movers().size(), liftPortals_.size());
    if (!hurtZones_.empty()) {
        int lethal = 0, spawnsIn = 0;
        for (const auto& z : hurtZones_) lethal += z.lethal() ? 1 : 0;
        for (const auto& sp : spawns_) spawnsIn += inLethalZone(sp) ? 1 : 0;
        printf("map_arena: %s: %zu hurt zones (%d lethal), %d spawns in a lethal one\n", name.c_str(),
               hurtZones_.size(), lethal, spawnsIn);
    }
    return true;
}

void MapArena::shutdown() {
    world_.shutdown();
    spawns_.clear();
    teamSpawns_.clear();
    teleporters_.clear();
    jumpPads_.clear();
    hurtZones_.clear();
    col_.setDeathZones({});
    items_.clear();
    movers_.clear();
    liftPortals_.clear();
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
    auto d2 = [&](const Vec3& p) {
        float dx = p.x - playerPos.x, dz = p.z - playerPos.z;
        return dx * dx + dz * dz;
    };
    // A spawn within the shooters' reach in plain sight of the player
    // (kExposedSpawnDist). playerPos is the eye in the game and the feet
    // in the sim, so either sight line counts.
    auto exposed = [&](const Vec3& p) {
        if (d2(p) >= kExposedSpawnDist * kExposedSpawnDist) return false;
        const Vec3 at = p + Vec3(0, 1.0f, 0);
        return col_.trace(playerPos + Vec3(0, 0.5f, 0), at) >= 1.0f ||
               col_.trace(playerPos + Vec3(0, 1.5f, 0), at) >= 1.0f;
    };
    // The deathmatch spawns farthest from the player, exposed ones last
    // and left out while any other is free.
    std::vector<Vec3> pool;
    {
        std::vector<size_t> order(spawns_.size());
        std::iota(order.begin(), order.end(), 0);
        std::vector<char> ex(spawns_.size());
        size_t open = 0;
        for (size_t i = 0; i < spawns_.size(); i++) open += (ex[i] = exposed(spawns_[i])) ? 0 : 1;
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
            if (ex[a] != ex[b]) return ex[a] < ex[b];
            return d2(spawns_[a]) > d2(spawns_[b]);
        });
        size_t far = std::max<size_t>(1, (order.size() + 1) / 2);
        if (open > 0 && open < far) far = open;
        if (open > 0)
            for (size_t k = 0; k < far; k++) pool.push_back(spawns_[order[k]]);
    }
    // All of them in view nearby (am_lavactf: its 8 sit in the middle, 44 %
    // of player places got three or more bots in view, some under 10 u):
    // the nearest CTF team spawns that are not, so the wave still comes
    // soon. Farthest-first from the 28 team spawns made waves there 3-6
    // times as long and stuck on delta.
    if (pool.empty()) {
        std::vector<Vec3> team;
        for (const Vec3& p : teamSpawns_)
            if (!exposed(p)) team.push_back(p);
        std::sort(team.begin(), team.end(), [&](const Vec3& a, const Vec3& b) { return d2(a) < d2(b); });
        if (team.size() > 4) team.resize(4);
        pool = team;
    }
    if (pool.empty()) {  // nothing better: the old pick
        std::vector<size_t> order(spawns_.size());
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return d2(spawns_[a]) > d2(spawns_[b]); });
        size_t far = std::max<size_t>(1, (order.size() + 1) / 2);
        for (size_t k = 0; k < far; k++) pool.push_back(spawns_[order[k]]);
    }
    const size_t far = pool.size();
    const Vec3 base = pool[(size_t)index % far];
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
