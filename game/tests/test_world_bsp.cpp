// test_world_bsp.cpp - BSP46 parser/collision tests (synthetic fixture,
// no GL context needed: parse() + boxCollidesData() are pure CPU).
#define STB_IMAGE_IMPLEMENTATION
#include "vendor/stb_image.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "../src/world/world_bsp.h"

static int passed = 0, failed = 0;

#define T(name, expr) do { \
    printf("  Running %s... ", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); passed++; } \
    else { printf("FAILED\n"); failed++; } \
} while (0)

static void put32(std::vector<unsigned char>& b, size_t o, uint32_t v) {
    b[o] = (unsigned char)(v & 0xff);
    b[o + 1] = (unsigned char)((v >> 8) & 0xff);
    b[o + 2] = (unsigned char)((v >> 16) & 0xff);
    b[o + 3] = (unsigned char)((v >> 24) & 0xff);
}
static void putF(std::vector<unsigned char>& b, size_t o, float f) {
    uint32_t v;
    memcpy(&v, &f, 4);
    put32(b, o, v);
}

// Minimal BSP46: 1 shader, 1 solid brush (box 0..100 x 0..100 x 0..50),
// 1 surface triangle, 1 lightmap page, 1 deathmatch spawn. withCurves adds
// a 3x3 patch (verts 3..11: x/y 0..100, the middle control point at z 100)
// and a triangle soup over verts 0..2, as surfaces 1 and 2.
static std::vector<unsigned char> makeBsp(bool withTeleporter = false, bool withCurves = false) {
    std::vector<unsigned char> b(144, 0); // header placeholder
    uint32_t ofs[17] = {}, len[17] = {};
    auto addLump = [&](int id, const std::vector<unsigned char>& data) {
        ofs[id] = (uint32_t)b.size();
        len[id] = (uint32_t)data.size();
        b.insert(b.end(), data.begin(), data.end());
    };
    {
        std::string ents =
            "{\n\"classname\" \"worldspawn\"\n}\n"
            "{\n\"classname\" \"info_player_deathmatch\"\n\"origin\" \"100 200 64\"\n\"angle\" \"90\"\n}\n";
        if (withTeleporter) {
            // Brush model *1 is the trigger (bounds below, entity origin
            // offsets it); a second trigger has no matching target.
            ents += "{\n\"classname\" \"trigger_teleport\"\n\"model\" \"*1\"\n\"origin\" \"5 0 0\"\n\"target\" \"t1\"\n}\n"
                    "{\n\"classname\" \"trigger_teleport\"\n\"model\" \"*1\"\n\"origin\" \"5 0 0\"\n\"target\" \"nowhere\"\n}\n"
                    "{\n\"classname\" \"misc_teleporter_dest\"\n\"targetname\" \"t1\"\n\"origin\" \"300 400 40\"\n\"angle\" \"180\"\n}\n"
                    // A jump pad on the same brush model, aimed at a target_position.
                    "{\n\"classname\" \"trigger_push\"\n\"model\" \"*1\"\n\"origin\" \"5 0 0\"\n\"target\" \"p1\"\n}\n"
                    "{\n\"classname\" \"target_position\"\n\"targetname\" \"p1\"\n\"origin\" \"50 60 300\"\n}\n"
                    // Pickups: kept, team-only (left out), floating weapon.
                    "{\n\"classname\" \"item_health_large\"\n\"origin\" \"64 32 24\"\n}\n"
                    "{\n\"classname\" \"item_armor_body\"\n\"origin\" \"0 0 24\"\n\"notfree\" \"1\"\n}\n"
                    "{\n\"classname\" \"weapon_railgun\"\n\"origin\" \"-64 0 100\"\n\"spawnflags\" \"1\"\n}\n"
                    "{\n\"classname\" \"ammo_slugs\"\n\"origin\" \"8 8 24\"\n}\n";
        }
        addLump(0, std::vector<unsigned char>(ents.begin(), ents.end()));
    }
    {
        std::vector<unsigned char> sh(72, 0);
        memcpy(sh.data(), "testwall", 8);
        put32(sh, 68, 1); // CONTENTS_SOLID
        addLump(1, sh);
    }
    {
        std::vector<unsigned char> pl(6 * 16, 0);
        const float planes[6][4] = {
            {-1, 0, 0, 0}, {1, 0, 0, 100}, {0, -1, 0, 0},
            {0, 1, 0, 100}, {0, 0, -1, 0}, {0, 0, 1, 50}};
        for (int i = 0; i < 6; i++)
            for (int a = 0; a < 4; a++) putF(pl, (size_t)i * 16 + a * 4, planes[i][a]);
        addLump(2, pl);
    }
    {
        std::vector<unsigned char> m(withTeleporter ? 80 : 40, 0);
        put32(m, 24, 0); put32(m, 28, 1); // firstSurface, numSurfaces
        put32(m, 32, 0); put32(m, 36, 1); // firstBrush, numBrushes
        if (withTeleporter) {  // model 1: trigger bounds, no surfaces/brushes
            const float mins[3] = {10, 20, 0}, maxs[3] = {30, 40, 64};
            for (int a = 0; a < 3; a++) { putF(m, 40 + a * 4, mins[a]); putF(m, 52 + a * 4, maxs[a]); }
        }
        addLump(7, m);
    }
    {
        std::vector<unsigned char> br(12, 0);
        put32(br, 0, 0); put32(br, 4, 6); put32(br, 8, 0);
        addLump(8, br);
        std::vector<unsigned char> bs(6 * 8, 0);
        for (int i = 0; i < 6; i++) put32(bs, (size_t)i * 8, (uint32_t)i);
        addLump(9, bs);
    }
    {
        std::vector<unsigned char> v(3 * 44, 0);
        // v0 (0,0,0) st(0,0) lm(0,0) n(0,0,1)
        putF(v, 28 + 8, 1.0f);
        // v1 (100,0,0) st(1,0) lm(.5,.5) n(0,0,1)
        size_t o1 = 44;
        putF(v, o1 + 0, 100.0f);
        putF(v, o1 + 12, 1.0f);
        putF(v, o1 + 20, 0.5f); putF(v, o1 + 24, 0.5f);
        putF(v, o1 + 36, 1.0f);
        // v2 (0,100,0) st(0,1) lm(1,1) n(0,0,1)
        size_t o2 = 88;
        putF(v, o2 + 4, 100.0f);
        putF(v, o2 + 16, 1.0f);
        putF(v, o2 + 20, 1.0f); putF(v, o2 + 24, 1.0f);
        putF(v, o2 + 36, 1.0f);
        if (withCurves) {
            for (int k = 0; k < 9; k++) {
                std::vector<unsigned char> pv(44, 0);
                putF(pv, 0, 50.0f * (float)(k % 3));
                putF(pv, 4, 50.0f * (float)(k / 3));
                putF(pv, 8, k == 4 ? 100.0f : 0.0f);
                putF(pv, 36, 1.0f);
                v.insert(v.end(), pv.begin(), pv.end());
            }
        }
        addLump(10, v);
        std::vector<unsigned char> ix(12, 0);
        put32(ix, 0, 0); put32(ix, 4, 1); put32(ix, 8, 2);
        addLump(11, ix);
    }
    {
        std::vector<unsigned char> s(104, 0);
        put32(s, 0, 0);  // shaderNum
        put32(s, 8, 1);  // surfaceType PLANAR
        put32(s, 12, 0); // firstVert
        put32(s, 16, 3); // numVerts
        put32(s, 20, 0); // firstIndex
        put32(s, 24, 3); // numIndexes
        put32(s, 28, 0); // lightmapNum
        if (withCurves) {
            std::vector<unsigned char> p(104, 0), t(104, 0);
            put32(p, 8, 2);   // MST_PATCH
            put32(p, 12, 3);  // firstVert
            put32(p, 16, 9);
            put32(p, 28, 0);
            put32(p, 96, 3); put32(p, 100, 3);  // patch width, height
            put32(t, 8, 3);   // MST_TRIANGLE_SOUP (a misc_model)
            put32(t, 16, 3);
            put32(t, 24, 3);
            s.insert(s.end(), p.begin(), p.end());
            s.insert(s.end(), t.begin(), t.end());
        }
        addLump(13, s);
    }
    addLump(14, std::vector<unsigned char>(128 * 128 * 3, 0));
    memcpy(&b[0], "IBSP", 4);
    put32(b, 4, 46);
    for (int i = 0; i < 17; i++) {
        put32(b, 8 + (size_t)i * 8, ofs[i]);
        put32(b, 8 + (size_t)i * 8 + 4, len[i]);
    }
    return b;
}

int main() {
    printf("\n[BSP Parse]\n");
    BspData data;
    std::string err;
    auto bytes = makeBsp();
    T("parses_minimal_bsp46", WorldBsp::parse(bytes, data, err));
    if (!err.empty()) printf("  error: %s\n", err.c_str());
    T("shader_names", data.shaderNames.size() == 1 && data.shaderNames[0] == "testwall");
    T("spawn_point", data.hasSpawn && data.spawnPointsQ.size() == 1 &&
                     std::abs(data.spawnOrgQ[0] - 100.0f) < 0.001f &&
                     std::abs(data.spawnOrgQ[1] - 200.0f) < 0.001f &&
                     std::abs(data.spawnOrgQ[2] - 64.0f) < 0.001f);
    T("spawn_yaw", std::abs(data.spawnYawDeg - 90.0f) < 0.001f);
    T("one_draw", data.draws.size() == 1 && data.draws[0].indexCount == 3 &&
                  data.draws[0].shaderNum == 0 && data.draws[0].lightmapNum == 0);
    T("vert_count", data.verts.size() == 3 * 10);
    // v2 Q3 (0,100,0) -> GL (0,0,-100) at float offset 20
    T("vert_conversion", data.verts.size() > 22 &&
                         std::abs(data.verts[20] - 0.0f) < 0.001f &&
                         std::abs(data.verts[21] - 0.0f) < 0.001f &&
                         std::abs(data.verts[22] + 100.0f) < 0.001f);
    T("lightmap_page", data.lightmapCount == 1);
    T("one_solid_brush", data.solidBrushes.size() == 1);
    T("no_teleporters_by_default", data.teleporters.empty());
    T("no_jump_pads_by_default", data.jumpPads.empty());
    T("no_items_by_default", data.itemSpawns.empty());

    printf("\n[BSP Teleporters]\n");
    BspData tdata;
    std::string terr;
    T("parses_with_teleporter", WorldBsp::parse(makeBsp(true), tdata, terr));
    // The trigger without a known target is dropped.
    T("one_teleporter_with_known_target", tdata.teleporters.size() == 1);
    if (tdata.teleporters.size() == 1) {
        const auto& tp = tdata.teleporters[0];
        // Model bounds + the trigger entity's origin (5 0 0).
        T("trigger_bounds_offset_by_origin",
          std::abs(tp.minsQ[0] - 15.0f) < 0.001f && std::abs(tp.maxsQ[0] - 35.0f) < 0.001f &&
          std::abs(tp.minsQ[1] - 20.0f) < 0.001f && std::abs(tp.maxsQ[1] - 40.0f) < 0.001f &&
          std::abs(tp.minsQ[2] - 0.0f) < 0.001f && std::abs(tp.maxsQ[2] - 64.0f) < 0.001f);
        T("destination_origin", std::abs(tp.destQ[0] - 300.0f) < 0.001f &&
                                std::abs(tp.destQ[1] - 400.0f) < 0.001f &&
                                std::abs(tp.destQ[2] - 40.0f) < 0.001f);
        T("destination_angle", std::abs(tp.destYawDeg - 180.0f) < 0.001f);
    }
    // item_* / weapon_*: notfree and ammo left out, spawnflag 1 = suspended.
    T("two_item_spawns", tdata.itemSpawns.size() == 2);
    if (tdata.itemSpawns.size() == 2) {
        const auto& h = tdata.itemSpawns[0];
        const auto& w = tdata.itemSpawns[1];
        T("item_health_origin", h.classname == "item_health_large" && std::abs(h.originQ[0] - 64.0f) < 0.001f &&
                                std::abs(h.originQ[2] - 24.0f) < 0.001f && !h.suspended);
        T("weapon_suspended", w.classname == "weapon_railgun" && w.suspended);
    }
    // trigger_push: a jump pad, not a teleporter.
    T("one_jump_pad", tdata.jumpPads.size() == 1);
    if (tdata.jumpPads.size() == 1) {
        const auto& jp = tdata.jumpPads[0];
        T("jump_pad_bounds", std::abs(jp.minsQ[0] - 15.0f) < 0.001f && std::abs(jp.maxsQ[2] - 64.0f) < 0.001f);
        T("jump_pad_target", std::abs(jp.targetQ[0] - 50.0f) < 0.001f &&
                             std::abs(jp.targetQ[1] - 60.0f) < 0.001f &&
                             std::abs(jp.targetQ[2] - 300.0f) < 0.001f);
    }

    printf("\n[BSP Collision]\n");
    T("box_inside_brush_collides", WorldBsp::boxCollidesData(data, 50, 50, 0));
    T("box_far_away_free", !WorldBsp::boxCollidesData(data, 500, 500, 0));
    T("box_above_brush_free", !WorldBsp::boxCollidesData(data, 50, 50, 60));

    printf("\n[BSP Reject]\n");
    BspData bad;
    std::string e2;
    T("reject_empty", !WorldBsp::parse({}, bad, e2));
    auto badMagic = bytes;
    memcpy(&badMagic[0], "XXXX", 4);
    T("reject_bad_magic", !WorldBsp::parse(badMagic, bad, e2));
    auto badVer = bytes;
    put32(badVer, 4, 38);
    T("reject_version_38", !WorldBsp::parse(badVer, bad, e2));

    // Curved patches (Q3 type 2) are tessellated; triangle soups (type 3,
    // misc_models such as pxlfan's fan blades) are drawn like planar faces.
    {
        BspData c;
        std::string ce;
        T("parses_with_curves", WorldBsp::parse(makeBsp(false, true), c, ce));
        T("curves_three_draws", c.draws.size() == 3);
        // The patch's shader is solid: collision triangles in Q3 units. Its
        // middle row bends 50 units off the chord, so each direction gets
        // ceil(sqrt(50 / 2)) = 5 parts: 5 x 5 quads. Every point is on the
        // curve z = 100 B1(u) B1(v) (B1(t) = 2t(1-t)).
        T("patch_collision_tris", c.patchSolids.size() == 1 && c.patchSolids[0].numTris == 50 &&
                                      c.patchTrisQ.size() == 50 * 9 && !c.patchSolids[0].playerClip);
        bool onCurve = !c.patchTrisQ.empty();
        float top = 0.0f;
        for (size_t v = 0; v + 3 <= c.patchTrisQ.size(); v += 3) {
            const float u = c.patchTrisQ[v] / 100.0f, w = c.patchTrisQ[v + 1] / 100.0f;
            const float z = 100.0f * (2 * u * (1 - u)) * (2 * w * (1 - w));
            onCurve &= std::abs(c.patchTrisQ[v + 2] - z) < 1e-3f;
            top = std::max(top, c.patchTrisQ[v + 2]);
        }
        T("patch_collision_on_curve", onCurve && std::abs(top - 23.04f) < 1e-3f);
        if (c.draws.size() == 3) {
            T("patch_tessellated", c.draws[1].indexCount == 8 * 8 * 6);
            T("soup_drawn", c.draws[2].indexCount == 3);
            // 12 lump verts, then the patch's 9 x 9: its middle point is a
            // quarter of the middle control point's height (B1(0.5)^2 = 1/4).
            T("patch_verts_appended", c.verts.size() == (12 + 81) * 10);
            if (c.verts.size() == (12 + 81) * 10) {
                const float* mid = &c.verts[(12 + 4 * 9 + 4) * 10];
                T("patch_middle_on_curve", std::abs(mid[0] - 50.0f) < 1e-3f && std::abs(mid[1] - 25.0f) < 1e-3f &&
                                           std::abs(mid[2] + 50.0f) < 1e-3f);
            }
        }
    }
    auto truncated = bytes;
    truncated.resize(200);
    T("reject_truncated", !WorldBsp::parse(truncated, bad, e2));
    T("out_untouched_on_failure", bad.draws.empty() && bad.verts.empty());

    // Hand-built tree: plane x = 0 splits leaf 0 (x >= 0, cluster 0)
    // from leaf 1 (x < 0, cluster 1). Cluster 0 does not see cluster 1;
    // cluster 1 sees both. Draw 0 lives in leaf 0, draw 1 in leaf 1,
    // draw 2 is listed by no leaf, draw 3 belongs to a submodel.
    printf("\n[BSP Visibility]\n");
    BspData v;
    v.planes.push_back({{1, 0, 0}, 0});
    v.nodes.push_back({0, {-1, -2}});
    BspData::Leaf l0, l1;
    l0.cluster = 0; l0.firstSurf = 0; l0.numSurfs = 1;
    l0.mins[0] = 0;    l0.mins[1] = -100; l0.mins[2] = -100;
    l0.maxs[0] = 100;  l0.maxs[1] = 100;  l0.maxs[2] = 100;
    l1.cluster = 1; l1.firstSurf = 1; l1.numSurfs = 1;
    l1.mins[0] = -100; l1.mins[1] = -100; l1.mins[2] = -100;
    l1.maxs[0] = 0;    l1.maxs[1] = 100;  l1.maxs[2] = 100;
    v.leafs = {l0, l1};
    v.leafSurfaces = {0, 1};
    v.surfToDraw = {0, 1, 2, 3};
    v.draws.resize(4);
    v.draws[3].modelIdx = 1;
    v.visClusters = 2;
    v.visRowBytes = 1;
    v.visBits = {0x01, 0x03};
    const float inA[3] = {50, 0, 0}, inB[3] = {-50, 0, 0};
    T("point_leaf_front", WorldBsp::pointLeaf(v, inA) == 0);
    T("point_leaf_back", WorldBsp::pointLeaf(v, inB) == 1);
    T("cluster_sees_itself", WorldBsp::clusterVisible(v, 0, 0));
    T("cluster_0_not_1", !WorldBsp::clusterVisible(v, 0, 1));
    T("cluster_1_sees_0", WorldBsp::clusterVisible(v, 1, 0));
    T("invalid_cluster_visible", WorldBsp::clusterVisible(v, -1, 1) && WorldBsp::clusterVisible(v, 0, 7));
    std::vector<unsigned char> mask;
    int n = WorldBsp::markVisibleDraws(v, inA, nullptr, mask);
    T("pvs_hides_unseen_leaf", n == 3 && mask[0] && !mask[1] && mask[2] && mask[3]);
    n = WorldBsp::markVisibleDraws(v, inB, nullptr, mask);
    T("pvs_both_from_back", n == 4);
    BspData noVis = v;
    noVis.visBits.clear();
    T("no_vis_data_draws_all", WorldBsp::markVisibleDraws(noVis, inA, nullptr, mask) == 4);
    BspData noTree = v;
    noTree.nodes.clear();
    T("no_tree_draws_all", WorldBsp::pointLeaf(noTree, inA) == -1 &&
                           WorldBsp::markVisibleDraws(noTree, inA, nullptr, mask) == 4);
    // Frustum: clip = translate GL x by -150, identity otherwise, so the
    // view volume is GL x in [149, 151]. Neither leaf reaches it; the
    // unlisted and submodel draws stay.
    float clip[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -150, 0, 0, 1};
    n = WorldBsp::markVisibleDraws(v, inB, clip, mask);
    T("frustum_culls_leafs", n == 2 && !mask[0] && !mask[1] && mask[2] && mask[3]);
    float ident[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    n = WorldBsp::markVisibleDraws(v, inB, ident, mask);
    T("frustum_keeps_overlapping_leafs", n == 4);

    printf("\n=== World BSP tests: %d passed, %d failed ===\n", passed, failed);
    return failed ? 1 : 0;
}
