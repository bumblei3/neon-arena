// md3.h - MD3 player-model loading/rendering for the bots.
//
// Adapted from the bsp-view tool's MD3 loader (tools/src/bsp_view.cpp,
// stages 1b-iv-c-iii/iv): first complete player model (lower+upper+head)
// found in OpenArena pk3s, skin textures via the *_default.skin maps,
// walk-cycle frames from animation.cfg (Q3-standard fallback ranges).
// When no OA pk3s/models are found, loaded() stays false and the game
// keeps rendering primitive bots.
#pragma once
#include "core/game_math.h"
#include <GL/glew.h>
#include <cstdint>
#include <string>
#include <vector>

struct Md3SurfaceData {
    std::string name;
    std::string shaderName; // first shader entry (texture fallback when no skin)
    uint32_t indexOffset = 0, indexCount = 0;
    int baseVert = 0, numVerts = 0;
    GLuint tex = 0;
};

struct Md3PartData {
    // CPU parse results (also kept after upload for tests/inspection):
    // verts are surf-major, all frames appended per surface, 10 floats
    // per vertex (pos3, normal3, uv2, pad2) in GL coords (x, z, -y).
    std::vector<float> verts;
    std::vector<uint32_t> indices;
    std::vector<Md3SurfaceData> surfs;
    std::vector<int> walkFrames;
    float walkFps = 15.0f;
    int numFrames = 0;
    struct TagX { float originQ[3] = {0, 0, 0}; float axisQ[3][3] = {}; };
    std::vector<TagX> weaponTags; // upper part only, per frame
    // Where the next part up sits, per frame: tag_torso on the lower
    // part, tag_head on the upper part.
    std::vector<TagX> bodyTags;
    TagX flashTag;                // tag_flash (weapons, frame 0)
    bool hasFlashTag = false;
    // GL handles (0 until uploadPart)
    GLuint vao = 0, vbo = 0, ebo = 0;
};

// Candidate OA pk3 search: $NEON_OA_BASE (file or directory; exclusive
// when set), then the usual install locations. Returns sorted *.pk3
// paths (may be empty).
std::vector<std::string> findOaPk3s();
// Every entry name in the given pk3s (archive order, duplicates kept).
std::vector<std::string> listPk3Entries(const std::vector<std::string>& pk3Paths);

class Md3Library {
public:
    // Find and load the first complete player model in the pk3s
    // (prefers models/players/sarge). GL calls require a current
    // context. Returns true when a model was loaded and uploaded.
    bool load(const std::vector<std::string>& pk3Paths);
    void shutdown();

    bool loaded() const { return loaded_; }
    const std::string& modelDir() const { return modelDir_; }
    const Md3PartData& part(int i) const { return models_[0].parts[i]; }

    // Draw all three parts with walk-cycle animation.
    // animTime is game time in seconds; seed phases the cycle per bot.
    // weaponIdx: -1 none, 0 gauntlet, 1 railgun, 2 rocket launcher,
    // 3 lightning, 4 plasma (attached via the upper part's tag_weapon,
    // frame-matched). alpha < 1: see-through, only the nearest surface
    // shows (depth first, then colour).
    void draw(const float* proj, const float* view, const Vec3& viewPos,
              const float model[16], float animTime, float seed, const Vec3& tint,
              int weaponIdx = -1, int deathKind = -1, float deathElapsed = 0.0f,
              float flashTimer = 0.0f, int modelIdx = 0, float alpha = 1.0f);

    // Seconds the death animation for kind 0..2 plays (0 if not loaded)
    float deathDuration(int kind) const {
        if (!loaded_ || kind < 0 || kind > 2 || modelCount_ == 0) return 0.0f;
        const DeathRange& dr = models_[0].deathRanges[kind];
        return dr.fps > 0 ? dr.num / dr.fps : 0.0f;
    }

    bool weaponAvailable(int weaponIdx) const {
        return weaponIdx >= 0 && weaponIdx < 5 && weaponLoaded_[weaponIdx];
    }

    // First-person viewmodel: weapon MD3 attached to the camera
    // (yaw/pitch in radians, kick 0..1 recoil). Returns false when
    // that weapon model is unavailable (caller falls back).
    bool drawViewmodel(const float* proj, const float* view, const Vec3& camPos,
                       float yaw, float pitch, int weaponIdx, float kick, float time);

    // Parse one MD3 part from raw bytes (no GL, no textures).
    // Returns false on any structural problem; `out` is untouched then.
    static bool parsePart(const std::vector<unsigned char>& bytes, Md3PartData& out);

    // One named tag of every frame; a frame without it repeats the one
    // before. Empty when no frame has it.
    static std::vector<Md3PartData::TagX> readTags(const std::vector<unsigned char>& bytes, const char* name);
    // animation.cfg counts the torso-only frames into the LEGS_ ranges,
    // lower.md3 does not have them: what to take off a LEGS_ first frame
    // (as Quake 3 does it). 0 when either range is missing (-1).
    static int legsFrameOffset(int torsoGestureFirst, int legsWalkcrFirst);
    // parent * tag (column-major, GL axes): the matrix of what hangs on it.
    static void attachToTag(const float parent[16], const Md3PartData::TagX& tag, float out[16]);

private:
    bool uploadPart(Md3PartData& part, const std::string& texDir,
                    const std::vector<std::string>& pk3Paths);
    bool ensureShader();
    void drawFlash(const Md3PartData& fp, const float m[16], const Vec3& tint);
    void deletePartGL(Md3PartData& part);

    struct DeathRange { int first = 0, num = 1; float fps = 20.0f; };
    struct Md3Model {
        Md3PartData parts[3];
        DeathRange deathRanges[3] = {{0, 27, 27.0f}, {28, 22, 22.0f}, {51, 30, 30.0f}}; // BOTH_DEATH1/2/3 defaults
        bool loaded = false;
        std::string dir;
    };
    Md3Model models_[3];
    int modelCount_ = 0;
    Md3PartData weaponParts_[5];
    bool weaponLoaded_[5] = {false, false, false, false, false};
    Md3PartData flashParts_[5];
    bool flashLoaded_[5] = {false, false, false, false, false};
    bool loaded_ = false;
    std::string modelDir_;
    GLuint shaderProgram_ = 0;
    bool shaderTried_ = false;
    GLuint whiteTex_ = 0;
    GLuint glowTex_ = 0;  // muzzle flash surfaces without an image
    // Cached uniform locations
    int locProj_ = -1, locView_ = -1, locModel_ = -1, locTint_ = -1, locCamPos_ = -1, locAlpha_ = -1;
};
