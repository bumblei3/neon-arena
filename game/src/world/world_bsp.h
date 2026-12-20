// world_bsp.h - OpenArena BSP46 world: parse, render, brush collision.
//
// Extracted from tools/src/bsp_view.cpp (which keeps its own richer
// viewer with movers/pickups/wave bots on top of the same formats).
// Coordinates stay in Q3 units internally (x, y-north, z-up) exactly
// like the viewer; rendering converts verts to GL (x, z, -y), with
// submodel entity-origin offsets applied per surface model index.
// Submodels are drawn at a per-model offset (setModelOffset) that the map
// mode moves for doors and lifts (map_movers.h).
#pragma once
#include "core/game_math.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

struct BspDraw {
    int shaderNum = -1;
    int lightmapNum = -1;
    int modelIdx = 0;
    uint32_t indexOffset = 0, indexCount = 0;
};

struct BspData {
    std::vector<std::string> shaderNames;
    std::vector<int> shaderContents;  // per shader: Q3 content flags
    std::vector<BspDraw> draws;
    std::vector<float> verts;      // 10 floats/vert, GL-converted
    std::vector<uint32_t> indices; // expanded (patches tessellated)
    std::vector<std::array<float, 3>> spawnPointsQ;
    // CTF team spawns (team_CTF_red/blue spawn/player): bots only.
    std::vector<std::array<float, 3>> teamSpawnPointsQ;
    float spawnOrgQ[3] = {0, 0, 0}; // chosen spawn (feet), Q3 coords
    float spawnYawDeg = 0.0f;       // chosen spawn "angle" key
    bool hasSpawn = false;
    struct Plane { float n[3]; float d; };
    std::vector<Plane> planes;
    struct BrushSide { int planeNum; };
    std::vector<BrushSide> brushSides;
    // playerClip: CONTENTS_PLAYERCLIP only (invisible walls that keep
    // players off ledges); blocks movement but not shots.
    struct BrushSolid { int firstSide = 0, numSides = 0, modelIdx = 0; bool playerClip = false; };
    std::vector<BrushSolid> solidBrushes;
    // Liquid brushes: contents CONTENTS_LAVA 8, CONTENTS_SLIME 16 or
    // CONTENTS_WATER 32 (the shader's content flags; the first one set,
    // in that order, is kept).
    struct BrushLiquid { int firstSide = 0, numSides = 0, modelIdx = 0; int contents = 0; };
    std::vector<BrushLiquid> liquidBrushes;
    // Curved surfaces (MST_PATCH) whose shader is solid or player clip,
    // for collision: triangles in Q3 units (9 floats each, in patchTrisQ),
    // tessellated by curvature (flat ones coarser than drawn). Kept
    // even when the shader is not drawn (caulk), like Q3's clip model.
    struct PatchSolid { uint32_t firstTri = 0, numTris = 0; int modelIdx = 0; bool playerClip = false; };
    std::vector<PatchSolid> patchSolids;
    std::vector<float> patchTrisQ;
    std::vector<std::array<float, 3>> modelOffsetsQ; // per submodel, entity origin
    // trigger_teleport volumes (their brush model's bounds, plus the
    // entity origin) and where each sends you: the origin and "angle" of
    // the entity whose targetname matches the trigger's target
    // (misc_teleporter_dest, target_position, ...). Q3 coords.
    struct Teleporter {
        float minsQ[3], maxsQ[3];
        float destQ[3];
        float destYawDeg = 0.0f;
    };
    std::vector<Teleporter> teleporters;
    // trigger_push volumes (jump pads) and the point they aim at: Q3
    // launches the player so the top of its arc is at the target
    // (target_position / info_notnull). Q3 coords.
    struct JumpPad {
        float minsQ[3], maxsQ[3];
        float targetQ[3];
    };
    std::vector<JumpPad> jumpPads;
    // trigger_hurt volumes (Q3 coords): pits' death floors (dmg 9999),
    // crushers, small traps. slow: Q3 spawnflag 16, a hurt once a second
    // instead of every 100 ms. Triggers that start off are left out.
    struct HurtZone {
        float minsQ[3], maxsQ[3];
        int dmg = 5;
        bool slow = false;
    };
    std::vector<HurtZone> hurtZones;
    // item_* / weapon_* entities (pickups), origin in Q3 coords. Items
    // marked "notfree" (team modes only) are left out. suspended: Q3
    // spawnflag 1, the item floats instead of dropping to the floor.
    struct ItemSpawn {
        std::string classname;
        float originQ[3];
        bool suspended;
    };
    std::vector<ItemSpawn> itemSpawns;
    // Brush entities the map mode moves or makes solid (func_door,
    // func_plat, func_button, func_static) and the triggers that work
    // them (trigger_multiple, trigger_relay), with all their keys. model:
    // the "*N" brush model (-1: none); minsQ/maxsQ its bounds as compiled,
    // before the "origin" key. Entities the OA game does not spawn in FFA
    // ("notfree" 1, a "gametype" list without ffa, a "!gametype" list
    // with it) are left out.
    struct MoverEntity {
        std::string classname;
        std::vector<std::pair<std::string, std::string>> keys;
        int model = -1;
        float minsQ[3] = {0, 0, 0}, maxsQ[3] = {0, 0, 0};
        std::string value(const std::string& key) const {
            for (const auto& kv : keys) if (kv.first == key) return kv.second;
            return std::string();
        }
        bool has(const std::string& key) const {
            for (const auto& kv : keys) if (kv.first == key) return true;
            return false;
        }
    };
    std::vector<MoverEntity> moverEntities;
    // Brush models of entities the OA game does not spawn in FFA (team
    // mode doors, flag bases): not drawn, not solid.
    std::vector<int> unspawnedModels;
    std::vector<unsigned char> lightmapData;        // 128x128x3 pages concatenated
    int lightmapCount = 0;

    // Visibility (PVS): BSP tree down to leafs, each leaf in a cluster;
    // visBits row c says which clusters cluster c can see. Leaf bounds
    // are Q3 units. surfToDraw maps a BSP surface to its entry in draws
    // (-1: not drawn, e.g. caulk/sky).
    struct Node { int plane = 0; int child[2] = {0, 0}; };  // child < 0: leaf -(child+1)
    struct Leaf { int cluster = -1; int firstSurf = 0, numSurfs = 0; float mins[3], maxs[3]; };
    std::vector<Node> nodes;
    std::vector<Leaf> leafs;
    std::vector<int> leafSurfaces;
    std::vector<int> surfToDraw;
    int visClusters = 0, visRowBytes = 0;
    std::vector<unsigned char> visBits;
};

// *.pk3 files sitting next to the given .bsp file, sorted.
std::vector<std::string> siblingPk3Paths(const std::string& bspFile);

class WorldBsp {
public:
    // CPU-only parse of BSP46 bytes (unit-testable, no GL).
    // Returns false on any structural problem; `out` is untouched then.
    static bool parse(const std::vector<unsigned char>& bsp, BspData& out,
                      std::string& error);

    // Parse + GL upload (requires a current GL context).
    // pk3Paths are searched (in order) for diffuse textures.
    bool load(const std::string& bspPath, const std::vector<std::string>& pk3Paths);
    // Same from BSP bytes already in memory (e.g. maps/<name>.bsp read
    // out of a pk3); label is only used in log lines.
    bool loadBytes(const std::vector<unsigned char>& bytes, const std::string& label,
                   const std::vector<std::string>& pk3Paths);
    // Brush entities with a "model2" MD3 (func_rotating's fan on fan.bsp,
    // decorated doors): its frame-0 surfaces become draws of the entity's
    // brush model, so they move and turn with it. Returns the draws added.
    static int appendModel2Meshes(BspData& data, const std::vector<std::string>& pk3Paths);
    // First pk3 (in order) holding `entry`, e.g. "maps/oa_dm1.bsp".
    static bool readPk3Entry(const std::vector<std::string>& pk3Paths,
                             const std::string& entry, std::vector<unsigned char>& out);
    // Game pipeline (HDR scene buffer + tonemap/gamma composite): skip
    // the viewer's own gamma so the map is not gamma-corrected twice.
    void setLinearOutput(bool linear) { linearOutput_ = linear; }
    // Neon look amount (0 = shipped textures, 1 = neon) and its clock.
    void setLook(float neon, float time) { neon_ = neon; time_ = time; }
    void shutdown();
    bool loaded() const { return loaded_; }
    const BspData& data() const { return data_; }

    // Q3-space player box (half 15, height 56) vs solid brushes, on
    // parsed data (no GL needed; used by tests and boxCollides()).
    static bool boxCollidesData(const BspData& data, float fx, float fy, float fz);

    // PVS on parsed data (no GL; tests). Leaf holding a Q3 point (-1: no
    // tree). Whether cluster `to` is potentially visible from `from`
    // (true when the map has no vis data or either cluster is invalid).
    static int pointLeaf(const BspData& data, const float q[3]);
    static bool clusterVisible(const BspData& data, int from, int to);
    // mask[d] = 1 for every draw that can be seen from camQ (Q3 units):
    // surfaces of leafs in the camera cluster's PVS, inside the frustum
    // when clipGL (column-major proj*view for GL-converted Q3 verts) is
    // given. Submodel draws and draws no leaf lists are always marked; a
    // camera outside the tree (cluster -1, e.g. in a wall) marks all.
    // Returns the number of marked draws.
    static int markVisibleDraws(const BspData& data, const float camQ[3], const float* clipGL,
                                std::vector<unsigned char>& mask);
    // Draw statistics of the last draw() call.
    int lastDrawn() const { return lastDrawn_; }

    // Moving brush models (doors, lifts): Q3 translation of submodel
    // `model` (entity origin plus how far it has moved), and models that
    // are not drawn at all.
    void setModelOffset(int model, const float q[3]) {
        if (model > 0 && (size_t)model < data_.modelOffsetsQ.size())
            data_.modelOffsetsQ[(size_t)model] = {q[0], q[1], q[2]};
    }
    // Turns submodel `model` by deg degrees about Q3 axis 0 (x), 1 (y) or
    // 2 (z), about its origin (func_rotating; drawing only).
    void setModelRotation(int model, int axis, float deg);
    void setModelHidden(int model, bool hidden) {
        if (model <= 0) return;
        if (hiddenModels_.size() <= (size_t)model) hiddenModels_.resize((size_t)model + 1, 0);
        hiddenModels_[(size_t)model] = hidden ? 1 : 0;
    }

    // Draw all surfaces (diffuse * lightmap, viewer-style fog).
    void draw(const float* proj, const float* view, const Vec3& camPosGL);

    // Q3-space player box (half 15, height 56) vs solid brushes.
    bool boxCollides(float fx, float fy, float fz) const;
    // Axis-separated substepped move (steps <= 4u); reverts the final
    // colliding step. Returns true when a step was blocked.
    bool moveAxis(float feetQ[3], int axis, float delta) const;

    // Interactive walk/fly exploration loop (own window/GL context):
    // WASD + mouse look, SPACE jump, SHIFT sprint, F fly, ESC quit.
    bool runExplore(const std::string& bspPath, const std::vector<std::string>& pk3Paths);

private:
    static bool pointInBrushData(const BspData& data, float qx, float qy, float qz,
                                 const BspData::BrushSolid& br);
    unsigned int textureForShader(int shaderNum);
    void deleteGL();

    BspData data_;
    bool loaded_ = false;
    unsigned int vao_ = 0, vbo_ = 0, ebo_ = 0, program_ = 0, whiteTex_ = 0;
    std::vector<unsigned int> lightmapTex_;
    std::vector<unsigned int> diffuseCache_; // per shaderNum, 0 = not yet
    std::vector<std::string> pk3Paths_;
    int locProj_ = -1, locView_ = -1, locModel_ = -1, locCam_ = -1, locLinear_ = -1;
    int locNeon_ = -1, locTime_ = -1, locLiquid_ = -1;
    float neon_ = 0.0f, time_ = 0.0f;
    bool linearOutput_ = false;
    std::vector<unsigned char> visMask_;
    std::vector<unsigned char> hiddenModels_;  // per submodel, 1 = not drawn
    // Per submodel: [0] 1 when turned, [1..16] its GL rotation
    // (column-major; translation filled in at draw).
    std::vector<std::array<float, 17>> modelRotGL_;
    int lastDrawn_ = 0;
public:
    // Lazy diffuse loads since the last call (count, ns): frame-spike log.
    void takeTexLoads(int& n, unsigned long long& ns) { n = texLoads_; ns = texLoadNs_; texLoads_ = 0; texLoadNs_ = 0; }
private:
    int texLoads_ = 0;
    unsigned long long texLoadNs_ = 0;
};
