// neon-bsp-view - render an OpenArena BSP46 map (OA-compat stage 0b)
//
// Loads a map from a pk3 (or loose .bsp), builds the world-model surface
// geometry (drawverts/drawindexes/surfaces per oa-gamecode qcommon/
// qfiles.h), fetches diffuse textures from sibling pk3 archives, applies
// the baked lightmaps, and flies around from info_player_start.
// No collision, no entities beyond the start spawn — viewer only for now.
//
// Usage: neon-bsp-view <map.pk3> [map-name-substring]
//        neon-bsp-view <map.bsp>   (texture pk3s taken from same dir)
// Controls: WASD + mouse look (click to grab), F toggles walk/fly,
// E toggles entity markers, ESC quit.
// Walk mode uses brush collision + gravity/jump (stage 1a); fly is free.
#include <SDL3/SDL.h>
#include <GL/glew.h>
#include <zlib.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <array>
#include <set>
#include <map>
#include <algorithm>
#include <filesystem>
#include <system_error>

#define STB_IMAGE_IMPLEMENTATION
#include "vendor/stb_image.h"

namespace {

uint32_t rd32(const unsigned char* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
uint16_t rd16(const unsigned char* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
int32_t rdi32(const unsigned char* p) { return (int32_t)rd32(p); }
float rdf32(const unsigned char* p) { float f; memcpy(&f, p, 4); return f; }

std::vector<unsigned char> readFile(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return {};
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<unsigned char> buf((size_t)n);
    if (n > 0 && fread(buf.data(), 1, (size_t)n, f) != (size_t)n) { fclose(f); return {}; }
    fclose(f);
    return buf;
}

struct ZipEntry {
    std::string name;
    uint16_t method = 0;
    uint32_t compSize = 0, uncompSize = 0, localOffset = 0;
};

// Minimal PK3 (zip) reader — same approach as bsp_info.cpp.
bool listZip(const std::vector<unsigned char>& buf, std::vector<ZipEntry>& out) {
    if (buf.size() < 22) return false;
    size_t eocd = SIZE_MAX;
    size_t scan = buf.size() > 65557 ? buf.size() - 65557 : 0;
    for (size_t i = buf.size() - 22 + 1; i-- > scan;) {
        if (rd32(&buf[i]) == 0x06054b50) { eocd = i; break; }
    }
    if (eocd == SIZE_MAX) return false;
    uint32_t cdOffset = rd32(&buf[eocd + 16]);
    uint16_t count = rd16(&buf[eocd + 10]);
    size_t p = cdOffset;
    for (uint16_t i = 0; i < count; i++) {
        if (p + 46 > buf.size() || rd32(&buf[p]) != 0x02014b50) return false;
        ZipEntry e;
        e.method = rd16(&buf[p + 10]);
        e.compSize = rd32(&buf[p + 20]);
        e.uncompSize = rd32(&buf[p + 24]);
        uint16_t nameLen = rd16(&buf[p + 28]);
        uint16_t extraLen = rd16(&buf[p + 30]);
        uint16_t commentLen = rd16(&buf[p + 32]);
        e.localOffset = rd32(&buf[p + 42]);
        if (p + 46 + nameLen > buf.size()) return false;
        if (e.compSize == 0xFFFFFFFFu) return false; // zip64 not supported
        e.name.assign((const char*)&buf[p + 46], nameLen);
        out.push_back(e);
        p += 46 + nameLen + extraLen + commentLen;
    }
    return true;
}

bool extractZip(const std::vector<unsigned char>& buf, const ZipEntry& e,
                std::vector<unsigned char>& out) {
    size_t p = e.localOffset;
    if (p + 30 > buf.size() || rd32(&buf[p]) != 0x04034b50) return false;
    uint16_t nameLen = rd16(&buf[p + 26]);
    uint16_t extraLen = rd16(&buf[p + 28]);
    size_t dataOff = p + 30 + nameLen + extraLen;
    if (dataOff + e.compSize > buf.size()) return false;
    out.resize(e.uncompSize);
    if (e.method == 0) {
        memcpy(out.data(), &buf[dataOff], e.uncompSize);
        return true;
    }
    if (e.method == 8) {
        z_stream zs = {};
        zs.next_in = const_cast<Bytef*>(&buf[dataOff]);
        zs.avail_in = (uInt)e.compSize;
        zs.next_out = out.data();
        zs.avail_out = (uInt)e.uncompSize;
        if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return false;
        int rc = inflate(&zs, Z_FINISH);
        inflateEnd(&zs);
        return rc == Z_STREAM_END || rc == Z_OK;
    }
    return false;
}

struct Pk3 {
    std::string path;
    std::vector<unsigned char> bytes;
    std::vector<ZipEntry> entries;
    bool loaded = false;
};

std::map<std::string, Pk3> g_pk3cache;

Pk3* loadPk3(const std::string& path) {
    auto it = g_pk3cache.find(path);
    if (it != g_pk3cache.end()) return &it->second;
    Pk3 pk;
    pk.path = path;
    pk.bytes = readFile(path);
    pk.loaded = !pk.bytes.empty() && listZip(pk.bytes, pk.entries);
    auto res = g_pk3cache.emplace(path, std::move(pk));
    return &res.first->second;
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
    return s;
}

// Find an entry (case-insensitive) across the given pk3s, in order.
bool findEntry(const std::vector<std::string>& pk3paths, const std::string& want,
               std::vector<unsigned char>& out) {
    std::string wantL = lower(want);
    for (const auto& path : pk3paths) {
        Pk3* pk = loadPk3(path);
        if (!pk->loaded) continue;
        for (const auto& e : pk->entries) {
            if (lower(e.name) == wantL && extractZip(pk->bytes, e, out)) return true;
        }
    }
    return false;
}

std::vector<std::string> siblingPk3s(const std::string& inputPath) {
    std::string dir = ".";
    size_t slash = inputPath.find_last_of('/');
    if (slash != std::string::npos) dir = inputPath.substr(0, slash);
    std::vector<std::string> out;
    out.push_back(inputPath);

    std::string inputName = std::filesystem::path(inputPath).filename().string();
    std::vector<std::string> names;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::string n = entry.path().filename().string();
        if (n.size() > 4 && lower(n.substr(n.size() - 4)) == ".pk3" && n != inputName)
            names.push_back(n);
    }
    std::sort(names.begin(), names.end());
    for (const auto& n : names) {
        std::string full = (dir == ".") ? n : (std::filesystem::path(dir) / n).string();
        out.push_back(full);
    }
    return out;
}

// --- minimal math ---
struct BVec3 { float x, y, z; };
BVec3 vsub(BVec3 a, BVec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
BVec3 vcross(BVec3 a, BVec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float vdot(BVec3 a, BVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
BVec3 vnorm(BVec3 a) { float l = sqrtf(vdot(a, a)); return l > 0 ? BVec3{a.x / l, a.y / l, a.z / l} : BVec3{0, 1, 0}; }

struct BMat4 { float m[16]; };
BMat4 matIdentity() { BMat4 r = {}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f; return r; }
BMat4 matMul(const BMat4& a, const BMat4& b) {
    BMat4 r = {};
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++) {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a.m[k * 4 + row] * b.m[c * 4 + k];
            r.m[c * 4 + row] = s;
        }
    return r;
}
BMat4 matPerspective(float fovYRad, float aspect, float nearZ, float farZ) {
    BMat4 r = {};
    float t = 1.0f / tanf(fovYRad * 0.5f);
    r.m[0] = t / aspect;
    r.m[5] = t;
    r.m[10] = (farZ + nearZ) / (nearZ - farZ);
    r.m[11] = -1.0f;
    r.m[14] = 2.0f * farZ * nearZ / (nearZ - farZ);
    return r;
}
BMat4 matLookAt(BVec3 eye, BVec3 center, BVec3 up) {
    BVec3 f = vnorm(vsub(center, eye));
    BVec3 s = vnorm(vcross(f, up));
    BVec3 u = vcross(s, f);
    BMat4 r = matIdentity();
    r.m[0] = s.x;  r.m[4] = s.y;  r.m[8] = s.z;
    r.m[1] = u.x;  r.m[5] = u.y;  r.m[9] = u.z;
    r.m[2] = -f.x; r.m[6] = -f.y; r.m[10] = -f.z;
    r.m[12] = -vdot(s, eye);
    r.m[13] = -vdot(u, eye);
    r.m[14] = vdot(f, eye);
    return r;
}

const char* kVertSrc = R"(
    #version 330 core
    layout(location = 0) in vec3 aPos;
    layout(location = 1) in vec3 aNormal;
    layout(location = 2) in vec2 aST;
    layout(location = 3) in vec2 aLM;
    uniform mat4 uVP;
    uniform mat4 uModel;
    uniform vec3 uCamPos;
    out vec2 vST;
    out vec2 vLM;
    out vec3 vNormal;
    out float vDist;
    void main() {
        vST = aST;
        vLM = aLM; // v46 drawverts already store normalized lm uv
        vec3 wp = (uModel * vec4(aPos, 1.0)).xyz;
        vNormal = mat3(uModel) * aNormal;
        vDist = length(wp - uCamPos);
        gl_Position = uVP * vec4(wp, 1.0);
    }
)";
const char* kFragSrc = R"(
    #version 330 core
    in vec2 vST;
    in vec2 vLM;
    in vec3 vNormal;
    in float vDist;
    uniform sampler2D uDiffuse;
    uniform sampler2D uLightmap;
    uniform vec3 uFlatColor;
    uniform float uFlatMix;
    out vec4 frag;
    void main() {
        vec3 diff = texture(uDiffuse, vST).rgb;
        vec3 lm = texture(uLightmap, vLM).rgb;
        vec3 n = normalize(vNormal);
        vec3 lightDir = normalize(vec3(0.45, 0.8, 0.35));
        float ndl = max(dot(n, lightDir), 0.0);
        vec3 col;
        if (uFlatMix > 0.5) {
            col = uFlatColor * (0.40 + 0.60 * ndl); // entity markers
        } else {
            col = diff * lm * (0.40 + 0.60 * ndl);
        }
        // Q3 lightmaps/textures are gamma-encoded; lift like the engine does
        col = pow(col, vec3(1.0 / 2.2));
        vec3 fogColor = vec3(0.05, 0.02, 0.08);
        col = mix(col, fogColor, smoothstep(900.0, 3200.0, vDist));
        frag = vec4(col, 1.0);
    }
)";

GLuint compileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        fprintf(stderr, "shader compile failed: %s\n", log);
    }
    return s;
}

GLuint makeWhiteTexture() {
    unsigned char px[16] = {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255};
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return t;
}

struct SurfaceDraw {
    int shaderNum = 0;
    int lightmapNum = -1;
    int modelIdx = 0;
    uint32_t indexOffset = 0; // in indices
    uint32_t indexCount = 0;
};

bool endsWith(const std::string& s, const char* suf) {
    size_t n = strlen(suf);
    return s.size() >= n && s.compare(s.size() - n, n, suf) == 0;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        printf("Usage: %s <map.pk3|map.bsp> [map-name-substring]\n", argv[0]);
        return 1;
    }
    std::string input = argv[1];
    const char* filter = argc > 2 ? argv[2] : "";

    std::vector<unsigned char> bsp;
    std::string mapLabel = input;
    if (endsWith(input, ".pk3")) {
        std::vector<unsigned char> pk = readFile(input);
        std::vector<ZipEntry> entries;
        if (pk.empty() || !listZip(pk, entries)) {
            fprintf(stderr, "cannot read pk3: %s\n", input.c_str());
            return 1;
        }
        std::string chosen;
        for (const auto& e : entries) {
            if (!endsWith(e.name, ".bsp")) continue;
            if (filter[0] && e.name.find(filter) == std::string::npos) continue;
            chosen = e.name;
            if (extractZip(pk, e, bsp)) break;
        }
        if (bsp.empty()) {
            fprintf(stderr, "no matching .bsp in %s\n", input.c_str());
            return 1;
        }
        mapLabel = chosen;
    } else {
        bsp = readFile(input);
        if (bsp.empty()) { fprintf(stderr, "cannot read %s\n", input.c_str()); return 1; }
    }

    if (bsp.size() < 8 + 17 * 8 || memcmp(bsp.data(), "IBSP", 4) != 0) {
        fprintf(stderr, "not a BSP file\n");
        return 1;
    }
    int32_t version = rdi32(&bsp[4]);
    if (version != 46) {
        fprintf(stderr, "only BSP v46 (OpenArena) supported, got v%d\n", version);
        return 1;
    }
    uint32_t lumpOfs[17], lumpLen[17];
    for (int i = 0; i < 17; i++) {
        lumpOfs[i] = rd32(&bsp[8 + i * 8]);
        lumpLen[i] = rd32(&bsp[8 + i * 8 + 4]);
        if (lumpLen[i] > 0 && (size_t)lumpOfs[i] + lumpLen[i] > bsp.size()) {
            fprintf(stderr, "lump %d out of bounds\n", i);
            return 1;
        }
    }
    auto lumpPtr = [&](int i) -> const unsigned char* { return &bsp[lumpOfs[i]]; };

    // Shaders (72-byte records, 64-byte name)
    std::vector<std::string> shaderNames;
    for (uint32_t o = 0; o + 72 <= lumpLen[1]; o += 72) {
        const char* nm = (const char*)lumpPtr(1) + o;
        shaderNames.emplace_back(nm, strnlen(nm, 64));
    }

    // Entities: player start (origin + angle)
    BVec3 camPos{0, 0, 0};
    float camYaw = 0.0f; // radians, Q3 angle convention mapped below
    float spawnOrgQ[3] = {0, 0, 0}; // Q3 coords of chosen spawn (feet)
    struct EntMarker { std::string cn; float org[3]; float respawnTimer = 0.0f; };
    std::vector<EntMarker> entMarkers; // renderable entities (pickups/spawns/flags)
    struct Door {
        int modelIdx = -1;
        float originQ[3] = {0, 0, 0};
        float dirQ[3] = {0, 0, 1};
        float centerQ[3] = {0, 0, 0};
        float travel = 0.0f, speed = 100.0f, wait = 3.0f;
        float amount = 0.0f, waitTimer = 0.0f;
        int state = 0; // 0 closed, 1 opening, 2 open, 3 closing
        int kind = 0;  // 0 door, 1 plat, 2 bobbing, 3 train
        float lip = 0.0f, phase = 0.0f;
        // Train path (kind 3): corners in Q3 coords, ping-pong traversal
        std::vector<std::array<float, 3>> path;
        float pathLength = 0.0f, pathDist = 0.0f;
        int pathDir = 1;
    };
    std::vector<Door> doors;
    struct ModelOrg { int modelIdx; float org[3]; };
    std::vector<ModelOrg> modelOrgs; // entity origins by submodel index
    struct EntRec {
        std::string cn, targetname, target;
        float org[3] = {0, 0, 0};
        int modelIdx = -1;
        float speed = 100.0f;
    };
    std::vector<EntRec> allEnts; // every classname'd entity (train path building)
    std::vector<std::array<float, 3>> spawnPointsQ; // deathmatch/start spawns
    {
        std::string ents((const char*)lumpPtr(0), lumpLen[0]);
        // Pick a spawn entity by priority (DM maps have no info_player_start)
        const char* spawnClasses[] = {"info_player_start", "info_player_deathmatch",
                                      "team_player_start", "team_player_deathmatch"};
        std::string chosenBlock;
        int chosenRank = 99;
        size_t pos = 0;
        while (true) {
            size_t bs = ents.find('{', pos);
            if (bs == std::string::npos) break;
            size_t be = ents.find('}', bs);
            if (be == std::string::npos) break;
            std::string block = ents.substr(bs, be - bs);
            size_t ck = block.find("\"classname\"");
            if (ck != std::string::npos) {
                size_t q1 = block.find('"', ck + 11);
                size_t q2 = q1 == std::string::npos ? q1 : block.find('"', q1 + 1);
                if (q1 != std::string::npos && q2 != std::string::npos) {
                    std::string cn = block.substr(q1 + 1, q2 - q1 - 1);
                    {
                        EntRec rec;
                        rec.cn = cn;
                        auto getStr = [&](const char* key, std::string& out) {
                            std::string pat = "\"" + std::string(key) + "\"";
                            size_t k = block.find(pat);
                            if (k == std::string::npos) return;
                            size_t a1 = block.find('"', k + pat.size());
                            size_t a2 = a1 == std::string::npos ? a1 : block.find('"', a1 + 1);
                            if (a1 != std::string::npos && a2 != std::string::npos)
                                out = block.substr(a1 + 1, a2 - a1 - 1);
                        };
                        getStr("targetname", rec.targetname);
                        getStr("target", rec.target);
                        {
                            size_t k = block.find("\"origin\"");
                            if (k != std::string::npos) {
                                size_t a1 = block.find('"', k + 8);
                                size_t a2 = a1 == std::string::npos ? a1 : block.find('"', a1 + 1);
                                if (a1 != std::string::npos && a2 != std::string::npos)
                                    sscanf(block.c_str() + a1 + 1, "%f %f %f", &rec.org[0], &rec.org[1], &rec.org[2]);
                            }
                        }
                        {
                            size_t k = block.find("\"model\"");
                            if (k != std::string::npos) {
                                size_t a1 = block.find('"', k + 7);
                                if (a1 != std::string::npos) sscanf(block.c_str() + a1 + 1, "*%d", &rec.modelIdx);
                            }
                        }
                        {
                            size_t k = block.find("\"speed\"");
                            if (k != std::string::npos) {
                                size_t a1 = block.find('"', k + 7);
                                if (a1 != std::string::npos) rec.speed = (float)atof(block.c_str() + a1 + 1);
                            }
                        }
                        allEnts.push_back(rec);
                        if (cn.rfind("info_player", 0) == 0)
                            spawnPointsQ.push_back({{rec.org[0], rec.org[1], rec.org[2]}});
                    }
                    for (int r = 0; r < 4; r++) {
                        if (cn == spawnClasses[r] && r < chosenRank) {
                            chosenRank = r;
                            chosenBlock = block;
                        }
                    }
                    bool renderable = cn.rfind("weapon_", 0) == 0 || cn.rfind("item_", 0) == 0 ||
                                      cn.rfind("ammo_", 0) == 0 || cn.rfind("team_", 0) == 0 ||
                                      cn.rfind("info_player", 0) == 0;
                    if (renderable) {
                        float o3[3] = {0, 0, 0};
                        size_t ok2 = block.find("\"origin\"");
                        if (ok2 != std::string::npos) {
                            size_t q1 = block.find('"', ok2 + 8);
                            size_t q2 = q1 == std::string::npos ? q1 : block.find('"', q1 + 1);
                            if (q1 != std::string::npos && q2 != std::string::npos)
                                sscanf(block.c_str() + q1 + 1, "%f %f %f", &o3[0], &o3[1], &o3[2]);
                        }
                        entMarkers.push_back({cn, {o3[0], o3[1], o3[2]}});
                    }
                    // Submodel origin (any entity with a "model" key)
                    {
                        size_t mk = block.find("\"model\"");
                        if (mk != std::string::npos) {
                            size_t q1 = block.find('"', mk + 7);
                            if (q1 != std::string::npos) {
                                int mi = -1;
                                if (sscanf(block.c_str() + q1 + 1, "*%d", &mi) == 1 && mi > 0) {
                                    float o3[3] = {0, 0, 0};
                                    size_t ok2 = block.find("\"origin\"");
                                    if (ok2 != std::string::npos) {
                                        size_t a1 = block.find('"', ok2 + 8);
                                        size_t a2 = a1 == std::string::npos ? a1 : block.find('"', a1 + 1);
                                        if (a1 != std::string::npos && a2 != std::string::npos)
                                            sscanf(block.c_str() + a1 + 1, "%f %f %f", &o3[0], &o3[1], &o3[2]);
                                    }
                                    modelOrgs.push_back({mi, {o3[0], o3[1], o3[2]}});
                                    if (cn == "func_door" || cn == "func_plat" || cn == "func_bobbing") {
                                        auto keyF = [&](const char* key, float dflt) -> float {
                                            std::string pat = "\"" + std::string(key) + "\"";
                                            size_t k = block.find(pat);
                                            if (k == std::string::npos) return dflt;
                                            size_t v1 = block.find('"', k + pat.size());
                                            if (v1 == std::string::npos) return dflt;
                                            return (float)atof(block.c_str() + v1 + 1);
                                        };
                                        Door door;
                                        door.modelIdx = mi;
                                        for (int a = 0; a < 3; a++) door.originQ[a] = o3[a];
                                        door.lip = keyF("lip", 0.0f);
                                        if (cn == "func_plat") {
                                            door.kind = 1;
                                            door.speed = keyF("speed", 200.0f);
                                            door.wait = 1.0f; // g_mover.c PlatSpawn hardcodes wait=1000ms
                                            door.dirQ[0] = 0; door.dirQ[1] = 0; door.dirQ[2] = 1;
                                            door.travel = keyF("height", -1.0f); // finalize: extent-lip if absent
                                        } else if (cn == "func_bobbing") {
                                            door.kind = 2;
                                            door.speed = keyF("speed", 4.0f); // sine period seconds (trDuration)
                                            door.phase = keyF("phase", 0.0f);
                                            door.travel = keyF("height", 32.0f);
                                            int flags = (int)keyF("spawnflags", 0.0f);
                                            if (flags & 1) { door.dirQ[0] = 1; door.dirQ[1] = 0; door.dirQ[2] = 0; }
                                            else if (flags & 2) { door.dirQ[0] = 0; door.dirQ[1] = 1; door.dirQ[2] = 0; }
                                            else { door.dirQ[0] = 0; door.dirQ[1] = 0; door.dirQ[2] = 1; }
                                        } else {
                                            door.speed = keyF("speed", 100.0f);
                                            door.wait = keyF("wait", 2.0f);
                                            door.travel = door.lip; // finalize adds model extent
                                        }
                                        if (door.kind == 0) {
                                        float md[3] = {0, 0, 0};
                                        bool hasMd = false;
                                        {
                                            size_t k = block.find("\"movedir\"");
                                            if (k != std::string::npos) {
                                                size_t v1 = block.find('"', k + 9);
                                                size_t v2 = v1 == std::string::npos ? v1 : block.find('"', v1 + 1);
                                                if (v1 != std::string::npos && v2 != std::string::npos)
                                                    hasMd = sscanf(block.c_str() + v1 + 1, "%f %f %f", &md[0], &md[1], &md[2]) == 3;
                                            }
                                        }
                                        if (hasMd) {
                                            float l = sqrtf(md[0] * md[0] + md[1] * md[1] + md[2] * md[2]);
                                            if (l > 0.001f) { door.dirQ[0] = md[0] / l; door.dirQ[1] = md[1] / l; door.dirQ[2] = md[2] / l; }
                                        } else {
                                            float ang = keyF("angle", -1.0f);
                                            if (ang == -1.0f) { door.dirQ[0] = 0; door.dirQ[1] = 0; door.dirQ[2] = 1; }
                                            else if (ang == -2.0f) { door.dirQ[0] = 0; door.dirQ[1] = 0; door.dirQ[2] = -1; }
                                            else {
                                                float yr = ang * 3.14159265f / 180.0f;
                                                door.dirQ[0] = cosf(yr); door.dirQ[1] = sinf(yr); door.dirQ[2] = 0;
                                            }
                                        }
                                        }
                                        doors.push_back(door);
                                    }
                                }
                            }
                        }
                    }
                }
            }
            pos = be + 1;
        }
        if (!chosenBlock.empty()) {
            const std::string& block = chosenBlock;
            auto getVec = [&](const char* key, float* out3) -> bool {
                size_t k = block.find(key);
                if (k == std::string::npos) return false;
                size_t q1 = block.find('"', k + strlen(key));
                if (q1 == std::string::npos) return false;
                size_t q2 = block.find('"', q1 + 1);
                if (q2 == std::string::npos) return false;
                return sscanf(block.c_str() + q1 + 1, "%f %f %f", &out3[0], &out3[1], &out3[2]) == 3 ||
                       sscanf(block.c_str() + q1 + 1, "%f", &out3[0]) == 1;
            };
            float org[3] = {0, 0, 0};
            float ang[3] = {0, 0, 0};
            getVec("\"origin\"", org);
            for (int i = 0; i < 3; i++) spawnOrgQ[i] = org[i];
            if (getVec("\"angle\"", ang)) camYaw = ang[0] * 3.14159265f / 180.0f;
            // Q3 (x east, y north, z up) -> GL (x, z, -y); eye at origin+24 z
            camPos = {org[0], org[2] + 24.0f, -org[1]};
            printf("spawn (%s): origin (%.0f %.0f %.0f) angle %.0f\n",
                   spawnClasses[chosenRank], org[0], org[1], org[2], ang[0]);
        }
    }

    const uint32_t vertCount = lumpLen[10] / 44;
    const uint32_t* indices = (const uint32_t*)lumpPtr(11); // v46: 32-bit draw indexes
    const uint32_t indexCount = lumpLen[11] / 4;
    const uint32_t surfaceCount = lumpLen[13] / 104;
    const uint32_t lightmapCount = lumpLen[14] / (128 * 128 * 3);
    printf("%s: %u verts, %u indices, %u surfaces, %u lightmaps, %zu shaders\n",
           mapLabel.c_str(), vertCount, indexCount, surfaceCount, lightmapCount, shaderNames.size());

    // Build expanded index buffer (regular surfaces + tessellated patches)
    std::vector<uint32_t> allIndices(indices, indices + indexCount);
    std::vector<SurfaceDraw> draws;
    int skipped = 0, patches = 0;
    auto shaderSkipped = [&](const std::string& nm) {
        std::string l = lower(nm);
        return l.find("caulk") != std::string::npos || l.find("hint") != std::string::npos ||
               l.find("trigger") != std::string::npos || l.find("noshader") != std::string::npos ||
               l.find("/sky") != std::string::npos || l.find("fog") != std::string::npos;
    };
    // Trains: follow target chains from func_train entities (ping-pong)
    {
        std::map<std::string, const EntRec*> byName;
        for (const auto& e : allEnts)
            if (!e.targetname.empty() && !byName.count(e.targetname)) byName[e.targetname] = &e;
        for (const auto& e : allEnts) {
            if (e.cn != "func_train" || e.modelIdx <= 0) continue;
            Door tr;
            tr.kind = 3;
            tr.modelIdx = e.modelIdx;
            tr.speed = e.speed > 0 ? e.speed : 100.0f;
            for (int a = 0; a < 3; a++) tr.originQ[a] = e.org[a];
            tr.path.push_back({e.org[0], e.org[1], e.org[2]});
            std::string tgt = e.target;
            std::set<std::string> seen;
            while (!tgt.empty() && !seen.count(tgt)) {
                seen.insert(tgt);
                auto it = byName.find(tgt);
                if (it == byName.end()) break;
                const EntRec* c = it->second;
                tr.path.push_back({c->org[0], c->org[1], c->org[2]});
                tgt = c->target;
            }
            for (size_t i = 1; i < tr.path.size(); i++) {
                float dx = tr.path[i][0] - tr.path[i - 1][0];
                float dy = tr.path[i][1] - tr.path[i - 1][1];
                float dz = tr.path[i][2] - tr.path[i - 1][2];
                tr.pathLength += sqrtf(dx * dx + dy * dy + dz * dz);
            }
            if (tr.path.size() >= 2 && tr.pathLength > 1.0f) {
                for (int a = 0; a < 3; a++) tr.centerQ[a] = tr.originQ[a];
                doors.push_back(tr);
            }
        }
        int nTrains = 0;
        for (const auto& d : doors) if (d.kind == 3) nTrains++;
        if (nTrains > 0) printf("trains: %d\n", nTrains);
    }

    // Submodels (lump 7, 40-byte records): surface/brush ranges per model,
    // door finalize (travel = model extent along dir + lip).
    struct BspModel { float mins[3], maxs[3]; int firstSurface, numSurfaces, firstBrush, numBrushes; };
    std::vector<BspModel> bspModels;
    std::vector<int> surfModel(surfaceCount, 0);
    std::vector<int> brushModel;
    struct OrgQ { float v[3] = {0, 0, 0}; };
    std::vector<OrgQ> modelOffsetQ; // per-model Q3 translation (entity origin + door anim)
    {
        uint32_t nModels = lumpLen[7] / 40;
        brushModel.assign(lumpLen[8] / 12, 0);
        modelOffsetQ.assign(nModels, OrgQ{});
        for (uint32_t mi = 0; mi < nModels; mi++) {
            const unsigned char* m = lumpPtr(7) + mi * 40;
            BspModel bm;
            for (int a = 0; a < 3; a++) { bm.mins[a] = rdf32(m + a * 4); bm.maxs[a] = rdf32(m + (3 + a) * 4); }
            bm.firstSurface = rdi32(m + 24); bm.numSurfaces = rdi32(m + 28);
            bm.firstBrush = rdi32(m + 32); bm.numBrushes = rdi32(m + 36);
            bspModels.push_back(bm);
            for (int i = bm.firstSurface; i < bm.firstSurface + bm.numSurfaces && i >= 0 && (uint32_t)i < surfaceCount; i++)
                surfModel[i] = (int)mi;
            for (int i = bm.firstBrush; i < bm.firstBrush + bm.numBrushes && i >= 0 && (uint32_t)i < brushModel.size(); i++)
                brushModel[i] = (int)mi;
        }
        for (const auto& mo : modelOrgs) {
            if (mo.modelIdx >= 0 && (uint32_t)mo.modelIdx < modelOffsetQ.size())
                for (int a = 0; a < 3; a++) modelOffsetQ[mo.modelIdx].v[a] = mo.org[a];
        }
        for (auto& door : doors) {
            if (door.modelIdx < 0 || (uint32_t)door.modelIdx >= bspModels.size()) continue;
            const BspModel& bm = bspModels[door.modelIdx];
            if (door.kind == 1) { // plat: travel preset from height key, else extent-lip
                if (door.travel < 0.0f)
                    door.travel = fmaxf(0.0f, (bm.maxs[2] - bm.mins[2]) - door.lip);
            } else if (door.kind == 0) {
                float extent = fabsf(door.dirQ[0]) * (bm.maxs[0] - bm.mins[0]) +
                                 fabsf(door.dirQ[1]) * (bm.maxs[1] - bm.mins[1]) +
                                 fabsf(door.dirQ[2]) * (bm.maxs[2] - bm.mins[2]);
                door.travel = fmaxf(0.0f, extent + door.travel); // travel currently holds lip
            } else if (door.kind == 3) {
                door.travel = door.pathLength;
            }
            // kind 2 (bobbing): travel already = height key
            for (int a = 0; a < 3; a++)
                door.centerQ[a] = door.originQ[a] + (bm.mins[a] + bm.maxs[a]) * 0.5f;
        }
        printf("submodels: %zu, doors: %zu\n", bspModels.size(), doors.size());
    }

    for (uint32_t si = 0; si < surfaceCount; si++) {
        const unsigned char* s = lumpPtr(13) + si * 104;
        int shaderNum = rdi32(s + 0);
        int surfType = rdi32(s + 8);
        int firstIndex = rdi32(s + 20);
        int numIndexes = rdi32(s + 24);
        int lightmapNum = rdi32(s + 28);
        int patchW = rdi32(s + 96), patchH = rdi32(s + 100);
        if (shaderNum < 0 || shaderNum >= (int)shaderNames.size() || shaderSkipped(shaderNames[shaderNum])) {
            skipped++;
            continue;
        }
        SurfaceDraw d;
        d.shaderNum = shaderNum;
        d.lightmapNum = lightmapNum;
        d.modelIdx = surfModel[si];
        if (surfType == 3 && patchW > 0 && patchH > 0) { // MST_PATCH: grid tessellation
            patches++;
            int firstVert = rdi32(s + 12);
            d.indexOffset = (uint32_t)allIndices.size();
            for (int y = 0; y + 1 < patchH; y++) {
                for (int x = 0; x + 1 < patchW; x++) {
                    uint32_t a = (uint32_t)(firstVert + y * patchW + x);
                    uint32_t b = (uint32_t)(firstVert + y * patchW + x + 1);
                    uint32_t c = (uint32_t)(firstVert + (y + 1) * patchW + x);
                    uint32_t e = (uint32_t)(firstVert + (y + 1) * patchW + x + 1);
                    allIndices.push_back(a); allIndices.push_back(b); allIndices.push_back(c);
                    allIndices.push_back(b); allIndices.push_back(e); allIndices.push_back(c);
                }
            }
            d.indexCount = (uint32_t)allIndices.size() - d.indexOffset;
        } else if (surfType == 1 || surfType == 2) { // PLANAR / TRIANGLE_SOUP
            if (firstIndex < 0 || numIndexes <= 0 || (uint32_t)(firstIndex + numIndexes) > indexCount) {
                skipped++;
                continue;
            }
            // v46 drawindexes are surface-local: add firstVert (like the engine)
            int firstVert = rdi32(s + 12);
            d.indexOffset = (uint32_t)allIndices.size();
            for (int k = 0; k < numIndexes; k++) {
                allIndices.push_back(indices[firstIndex + k] + (uint32_t)firstVert);
            }
            d.indexCount = (uint32_t)numIndexes;
        } else {
            skipped++;
            continue;
        }
        draws.push_back(d);
    }
    printf("draw surfaces: %zu (patches %d), skipped: %d\n", draws.size(), patches, skipped);

    // --- Collision brushes (lumps 8/9/2, shader flags from lump 1) ---
    // Walk-mode collision only (stage 1a): point-in-convex-brush tests with
    // box-corner sampling. Plane convention per qfiles.h: brushside
    // planeNum sign flips the plane; point is inside when it lies on the
    // negative side of every side plane.
    struct BrushSolid { int firstSide, numSides, modelIdx; };
    std::vector<BrushSolid> solidBrushes;
    {
        uint32_t nBrush = lumpLen[8] / 12;
        for (uint32_t i = 0; i < nBrush; i++) {
            const unsigned char* b = lumpPtr(8) + i * 12;
            int firstSide = rdi32(b + 0), numSides = rdi32(b + 4), shaderNum = rdi32(b + 8);
            if (shaderNum < 0 || shaderNum >= (int)shaderNames.size()) continue;
            int cflags = rdi32(lumpPtr(1) + shaderNum * 72 + 68);
            if (cflags & 1) solidBrushes.push_back({firstSide, numSides, brushModel[i]}); // CONTENTS_SOLID
        }
        printf("collision brushes: %zu solid of %u\n", solidBrushes.size(), nBrush);
    }
    const uint32_t planeCount = lumpLen[2] / 16;
    auto pointInBrush = [&](float qx, float qy, float qz, const BrushSolid& br) -> bool {
        for (int s = br.firstSide; s < br.firstSide + br.numSides; s++) {
            const unsigned char* side = lumpPtr(9) + s * 8;
            int pn = rdi32(side + 0);
            uint32_t pi = pn >= 0 ? (uint32_t)pn : (uint32_t)(-pn);
            if (pi >= planeCount) continue;
            const unsigned char* pl = lumpPtr(2) + pi * 16;
            float nx = rdf32(pl + 0), ny = rdf32(pl + 4), nz = rdf32(pl + 8), d = rdf32(pl + 12);
            if (pn < 0) { nx = -nx; ny = -ny; nz = -nz; d = -d; }
            if (nx * qx + ny * qy + nz * qz - d > 0.01f) return false;
        }
        return true;
    };
    // Player box (half 15, height 56) at feet position, corner-sampled.
    auto boxCollides = [&](float fx, float fy, float fz, int skipModel = -1) -> bool {
        const float xs[2] = {fx - 15.0f, fx + 15.0f};
        const float ys[2] = {fy - 15.0f, fy + 15.0f};
        const float zs[2] = {fz + 1.0f, fz + 55.0f};
        for (const auto& b : solidBrushes) {
            if (b.modelIdx == skipModel) continue; // mover carry: don't collide with own platform
            // Submodel brushes live in model space: shift sample by -offset
            float ox = 0.0f, oy = 0.0f, oz = 0.0f;
            if (b.modelIdx > 0 && (size_t)b.modelIdx < modelOffsetQ.size()) {
                ox = modelOffsetQ[b.modelIdx].v[0];
                oy = modelOffsetQ[b.modelIdx].v[1];
                oz = modelOffsetQ[b.modelIdx].v[2];
            }
            for (float px : xs)
                for (float py : ys)
                    for (float pz : zs)
                        if (pointInBrush(px - ox, py - oy, pz - oz, b)) return true;
            if (pointInBrush(fx - ox, fy - oy, fz + 28.0f - oz, b)) return true;
        }
        return false;
    };

    // Ray vs solid brushes (slab clip per convex brush), Q3 coords.
    // Returns nearest positive t or -1. Submodel brushes tested in local space.
    auto rayVsBrushes = [&](float ox, float oy, float oz, float dx, float dy, float dz, float maxT) -> float {
        float best = maxT;
        for (const auto& b : solidBrushes) {
            float ox2 = ox, oy2 = oy, oz2 = oz;
            if (b.modelIdx > 0 && (size_t)b.modelIdx < modelOffsetQ.size()) {
                ox2 -= modelOffsetQ[b.modelIdx].v[0];
                oy2 -= modelOffsetQ[b.modelIdx].v[1];
                oz2 -= modelOffsetQ[b.modelIdx].v[2];
            }
            float t0 = 0.0f, t1 = best;
            bool ok = true;
            for (int s = b.firstSide; s < b.firstSide + b.numSides && ok; s++) {
                const unsigned char* side = lumpPtr(9) + s * 8;
                int pn = rdi32(side + 0);
                uint32_t pi = pn >= 0 ? (uint32_t)pn : (uint32_t)(-pn);
                if (pi >= planeCount) continue;
                const unsigned char* pl = lumpPtr(2) + pi * 16;
                float nx = rdf32(pl + 0), ny = rdf32(pl + 4), nz = rdf32(pl + 8), d = rdf32(pl + 12);
                if (pn < 0) { nx = -nx; ny = -ny; nz = -nz; d = -d; }
                float denom = nx * dx + ny * dy + nz * dz;
                float dist0 = nx * ox2 + ny * oy2 + nz * oz2 - d;
                if (fabsf(denom) < 1e-8f) { if (dist0 > 0) ok = false; continue; }
                float t = -dist0 / denom;
                if (denom < 0) { if (t > t0) t0 = t; } else { if (t < t1) t1 = t; }
                if (t0 > t1) ok = false;
            }
            if (ok && t0 >= 0.0f && t0 < best) best = t0;
        }
        return best == maxT ? -1.0f : best;
    };

    // --- Leaf graph for bot pathfinding (stage 1b-iv-c-ii) ---
    // Nodes are non-solid BSP leaves; edges connect leaves whose AABBs
    // (expanded by 48u) overlap and whose center segment is not blocked
    // by solid brushes. Bots follow leaf centers (feet at leaf mins.z).
    struct LeafNode { int mins[3]; int maxs[3]; float centerQ[3]; };
    std::vector<LeafNode> leafNodes;
    std::vector<std::vector<int>> leafAdj;
    {
        uint32_t nLeaf = lumpLen[4] / 48;
        for (uint32_t i = 0; i < nLeaf; i++) {
            const unsigned char* lf = lumpPtr(4) + i * 48;
            int cluster = rdi32(lf + 0);
            if (cluster < 0) continue; // solid leaf
            LeafNode ln;
            for (int a = 0; a < 3; a++) {
                ln.mins[a] = rdi32(lf + 8 + a * 4);
                ln.maxs[a] = rdi32(lf + 20 + a * 4);
                ln.centerQ[a] = (ln.mins[a] + ln.maxs[a]) * 0.5f;
            }
            leafNodes.push_back(ln);
        }
        leafAdj.assign(leafNodes.size(), {});
        for (size_t i = 0; i < leafNodes.size(); i++) {
            for (size_t j = i + 1; j < leafNodes.size(); j++) {
                bool overlap = true;
                for (int a = 0; a < 3; a++) {
                    if (leafNodes[i].mins[a] - 48 > leafNodes[j].maxs[a] ||
                        leafNodes[j].mins[a] - 48 > leafNodes[i].maxs[a]) { overlap = false; break; }
                }
                if (!overlap) continue;
                float dx = leafNodes[j].centerQ[0] - leafNodes[i].centerQ[0];
                float dy = leafNodes[j].centerQ[1] - leafNodes[i].centerQ[1];
                float dz = leafNodes[j].centerQ[2] - leafNodes[i].centerQ[2];
                float dist = sqrtf(dx * dx + dy * dy + dz * dz);
                if (dist < 0.001f || dist > 512.0f) continue;
                float tHit = rayVsBrushes(leafNodes[i].centerQ[0], leafNodes[i].centerQ[1], leafNodes[i].centerQ[2] + 28.0f,
                                          dx / dist, dy / dist, dz / dist, dist);
                if (tHit >= 0.0f && tHit < dist - 48.0f) continue; // blocked midway
                leafAdj[i].push_back((int)j);
                leafAdj[j].push_back((int)i);
            }
        }
        size_t edgeCount = 0;
        for (auto& v : leafAdj) edgeCount += v.size();
        printf("leaf graph: %zu nodes, %zu directed edges\n", leafNodes.size(), edgeCount);
    }
    auto findLeafAt = [&](float px, float py, float pz) -> int {
        for (int i = 0; i < (int)leafNodes.size(); i++) {
            const auto& ln = leafNodes[i];
            if (px >= ln.mins[0] && px <= ln.maxs[0] && py >= ln.mins[1] && py <= ln.maxs[1] &&
                pz >= ln.mins[2] && pz <= ln.maxs[2]) return i;
        }
        int best = -1;
        float bd = 256.0f * 256.0f;
        for (int i = 0; i < (int)leafNodes.size(); i++) {
            float dx = leafNodes[i].centerQ[0] - px, dy = leafNodes[i].centerQ[1] - py;
            float dd = dx * dx + dy * dy;
            if (dd < bd) { bd = dd; best = i; }
        }
        return best;
    };
    auto findPath = [&](int from, int to, std::vector<std::array<float, 3>>& outPath) -> bool {
        if (from < 0 || to < 0 || leafNodes.empty()) return false;
        int n = (int)leafNodes.size();
        std::vector<float> dist(n, 1e30f);
        std::vector<int> prev(n, -1);
        std::vector<char> done(n, 0);
        dist[from] = 0.0f;
        for (int iter = 0; iter < n; iter++) {
            int u = -1;
            float bu = 1e30f;
            for (int i = 0; i < n; i++) if (!done[i] && dist[i] < bu) { bu = dist[i]; u = i; }
            if (u < 0 || u == to) break;
            done[u] = 1;
            for (int v : leafAdj[u]) {
                if (done[v]) continue;
                float dx = leafNodes[v].centerQ[0] - leafNodes[u].centerQ[0];
                float dy = leafNodes[v].centerQ[1] - leafNodes[u].centerQ[1];
                float dz = leafNodes[v].centerQ[2] - leafNodes[u].centerQ[2];
                float w = sqrtf(dx * dx + dy * dy + dz * dz);
                if (dist[u] + w < dist[v]) { dist[v] = dist[u] + w; prev[v] = u; }
            }
        }
        if (dist[to] >= 1e29f) return false;
        outPath.clear();
        for (int cur = to; cur >= 0; cur = prev[cur]) {
            const auto& ln = leafNodes[cur];
            outPath.push_back({ln.centerQ[0], ln.centerQ[1], (float)ln.mins[2]});
            if (cur == from) break;
        }
        std::reverse(outPath.begin(), outPath.end());
        return outPath.size() >= 2;
    };

    // Model whose brush supports the box at feet height (sampled 2u below)
    auto findGroundModel = [&](float fx, float fy, float fz) -> int {
        const float xs[2] = {fx - 15.0f, fx + 15.0f};
        const float ys[2] = {fy - 15.0f, fy + 15.0f};
        float pz = fz - 2.0f;
        for (const auto& b : solidBrushes) {
            float ox = 0.0f, oy = 0.0f, oz = 0.0f;
            if (b.modelIdx > 0 && (size_t)b.modelIdx < modelOffsetQ.size()) {
                ox = modelOffsetQ[b.modelIdx].v[0];
                oy = modelOffsetQ[b.modelIdx].v[1];
                oz = modelOffsetQ[b.modelIdx].v[2];
            }
            for (float px : xs)
                for (float py : ys)
                    if (pointInBrush(px - ox, py - oy, pz - oz, b)) return b.modelIdx;
            if (pointInBrush(fx - ox, fy - oy, pz - oz, b)) return b.modelIdx;
        }
        return -1;
    };

    // Texture pk3 search path: input pk3 first, then siblings in its dir.
    std::vector<std::string> pk3paths;
    if (endsWith(input, ".pk3")) pk3paths = siblingPk3s(input);
    else {
        std::string dir = ".";
        size_t slash = input.find_last_of('/');
        if (slash != std::string::npos) dir = input.substr(0, slash);
        pk3paths = siblingPk3s(dir + "/x.pk3"); // hack: reuse sibling scan, drop placeholder below
        pk3paths.erase(std::remove(pk3paths.begin(), pk3paths.end(), dir + "/x.pk3"), pk3paths.end());
    }

    // --- SDL/GL setup ---
    if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "SDL init: %s\n", SDL_GetError()); return 1; }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_Window* win = SDL_CreateWindow("neon-bsp-view", 1280, 720, SDL_WINDOW_OPENGL);
    if (!win) { fprintf(stderr, "window: %s\n", SDL_GetError()); return 1; }
    SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) { fprintf(stderr, "gl context: %s\n", SDL_GetError()); return 1; }
    SDL_GL_MakeCurrent(win, ctx);
    glewExperimental = GL_TRUE;
    if (glewInit() != GLEW_OK) { fprintf(stderr, "glew init failed\n"); return 1; }
    glEnable(GL_DEPTH_TEST);

    // Geometry VBO (converted coords: Q3 (x,y,z) -> GL (x, z, -y))
    std::vector<float> vdata;
    vdata.reserve((size_t)vertCount * 10);
    const unsigned char* verts = lumpPtr(10);
    for (uint32_t i = 0; i < vertCount; i++) {
        const unsigned char* v = verts + i * 44;
        float x = rdf32(v + 0), y = rdf32(v + 4), z = rdf32(v + 8);
        float nx = rdf32(v + 28), ny = rdf32(v + 32), nz = rdf32(v + 36);
        vdata.push_back(x); vdata.push_back(z); vdata.push_back(-y);
        vdata.push_back(nx); vdata.push_back(nz); vdata.push_back(-ny);
        vdata.push_back(rdf32(v + 12)); vdata.push_back(rdf32(v + 16)); // st
        vdata.push_back(rdf32(v + 20)); vdata.push_back(rdf32(v + 24)); // lm
    }
    GLuint vao, vbo, ebo;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &ebo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vdata.size() * sizeof(float), vdata.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, allIndices.size() * sizeof(uint32_t), allIndices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(8 * sizeof(float)));

    // Unit cube for entity markers (pos+normal, 36 non-indexed verts)
    GLuint cubeVAO = 0, cubeVBO = 0;
    GLuint tracerVAO = 0, tracerVBO = 0;
    {
        struct CV { float p[3]; float n[3]; };
        const float kCorners[6][4][3] = {
            {{0.5f,-0.5f,0.5f},{0.5f,-0.5f,-0.5f},{0.5f,0.5f,-0.5f},{0.5f,0.5f,0.5f}},
            {{-0.5f,-0.5f,-0.5f},{-0.5f,-0.5f,0.5f},{-0.5f,0.5f,0.5f},{-0.5f,0.5f,-0.5f}},
            {{-0.5f,0.5f,0.5f},{0.5f,0.5f,0.5f},{0.5f,0.5f,-0.5f},{-0.5f,0.5f,-0.5f}},
            {{-0.5f,-0.5f,-0.5f},{0.5f,-0.5f,-0.5f},{0.5f,-0.5f,0.5f},{-0.5f,-0.5f,0.5f}},
            {{-0.5f,-0.5f,0.5f},{0.5f,-0.5f,0.5f},{0.5f,0.5f,0.5f},{-0.5f,0.5f,0.5f}},
            {{0.5f,-0.5f,-0.5f},{-0.5f,-0.5f,-0.5f},{-0.5f,0.5f,-0.5f},{0.5f,0.5f,-0.5f}},
        };
        const float kNormals[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
        std::vector<CV> cv;
        const int kIdx[6] = {0, 1, 2, 0, 2, 3};
        for (int f = 0; f < 6; f++)
            for (int k = 0; k < 6; k++) {
                CV v;
                memcpy(v.p, kCorners[f][kIdx[k]], sizeof(v.p));
                memcpy(v.n, kNormals[f], sizeof(v.n));
                cv.push_back(v);
            }
        glGenVertexArrays(1, &cubeVAO);
        glGenBuffers(1, &cubeVBO);
        glBindVertexArray(cubeVAO);
        glBindBuffer(GL_ARRAY_BUFFER, cubeVBO);
        glBufferData(GL_ARRAY_BUFFER, cv.size() * sizeof(CV), cv.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(CV), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(CV), (void*)(3 * sizeof(float)));
        glBindVertexArray(0);
        printf("entity markers: %zu renderable entities\n", entMarkers.size());
    }
    // Tracer line VAO (pos+normal, updated per shot via BufferSubData)
    {
        glGenVertexArrays(1, &tracerVAO);
        glGenBuffers(1, &tracerVBO);
        glBindVertexArray(tracerVAO);
        glBindBuffer(GL_ARRAY_BUFFER, tracerVBO);
        glBufferData(GL_ARRAY_BUFFER, 16 * 12 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
        glBindVertexArray(0);
    }

    // Shaders
    GLuint vs = compileShader(GL_VERTEX_SHADER, kVertSrc);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, kFragSrc);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    GLint linked = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) { char log[1024]; glGetProgramInfoLog(prog, sizeof(log), nullptr, log); fprintf(stderr, "link: %s\n", log); return 1; }
    glUseProgram(prog);
    glUniform1i(glGetUniformLocation(prog, "uDiffuse"), 0);
    glUniform1i(glGetUniformLocation(prog, "uLightmap"), 1);
    GLint uModelLoc = glGetUniformLocation(prog, "uModel");
    GLint uFlatColorLoc = glGetUniformLocation(prog, "uFlatColor");
    GLint uFlatMixLoc = glGetUniformLocation(prog, "uFlatMix");
    {
        BMat4 ident = matIdentity();
        glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, ident.m);
        glUniform1f(uFlatMixLoc, 0.0f);
    }

    // Lightmap textures
    GLuint whiteTex = makeWhiteTexture();
    std::vector<GLuint> lightmapTex;
    for (uint32_t i = 0; i < lightmapCount; i++) {
        GLuint t;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 128, 128, 0, GL_RGB, GL_UNSIGNED_BYTE,
                     lumpPtr(14) + i * 128 * 128 * 3);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        lightmapTex.push_back(t);
    }

    // Diffuse textures per shader (lazy, cached)
    stbi_set_flip_vertically_on_load(1);
    std::map<int, GLuint> diffuseCache;
    auto diffuseFor = [&](int shaderNum) -> GLuint {
        auto it = diffuseCache.find(shaderNum);
        if (it != diffuseCache.end()) return it->second;
        GLuint tex = whiteTex;
        const std::string& nm = shaderNames[shaderNum];
        const char* exts[] = {".jpg", ".png", ".tga"};
        std::vector<unsigned char> img;
        for (const char* ext : exts) {
            if (findEntry(pk3paths, nm + ext, img)) break;
        }
        if (!img.empty()) {
            int w = 0, h = 0, comp = 0;
            unsigned char* px = stbi_load_from_memory(img.data(), (int)img.size(), &w, &h, &comp, 4);
            if (px) {
                glGenTextures(1, &tex);
                glBindTexture(GL_TEXTURE_2D, tex);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glGenerateMipmap(GL_TEXTURE_2D);
                stbi_image_free(px);
            }
        }
        diffuseCache[shaderNum] = tex;
        return tex;
    };

    // --- MD3 bot models (stage 1b-iv-c-iii): first complete player model
    // (lower+upper+head) found in the sibling pk3s; all animation frames
    // uploaded once, drawn per part/surface with frame cycling.
    struct Md3Surf { uint32_t indexOffset = 0, indexCount = 0; int baseVert = 0; int numVerts = 0; GLuint tex = 0; };
    struct Md3Part {
        GLuint vao = 0, vbo = 0, ebo = 0;
        std::vector<Md3Surf> surfs;
        std::vector<int> walkFrames;
        float walkFps = 15.0f;
        bool loaded = false;
        struct TagX { float originQ[3] = {0, 0, 0}; float axisQ[3][3] = {}; };
        std::vector<TagX> weaponTags; // per-frame tag_weapon (upper part only)
    };
    struct DeathRange { int first = 0, num = 1; float fps = 20.0f; };
    DeathRange deathRanges[3] = {{0, 27, 27.0f}, {28, 22, 22.0f}, {51, 30, 30.0f}}; // BOTH_DEATH1/2/3 defaults
    std::vector<Md3Part> md3Parts;
    bool md3Loaded = false;
    {
        // Find a complete player model dir (lower+upper+head .md3)
        std::string modelDir;
        for (const auto& pp : pk3paths) {
            Pk3* pk = loadPk3(pp);
            if (!pk->loaded) continue;
            for (const auto& e : pk->entries) {
                if (e.name.rfind("models/players/", 0) == 0 && endsWith(e.name, "/lower.md3")) {
                    modelDir = e.name.substr(0, e.name.size() - strlen("/lower.md3"));
                    break;
                }
            }
            if (!modelDir.empty()) break;
        }
        // Animation ranges from animation.cfg (first num loop fps // NAME)
        struct AnimEntry { std::string name; int first, num; float fps; };
        std::vector<AnimEntry> anims;
        if (!modelDir.empty()) {
            std::vector<unsigned char> acfg;
            if (findEntry(pk3paths, modelDir + "/animation.cfg", acfg)) {
                std::string txt((const char*)acfg.data(), acfg.size());
                size_t pos = 0;
                while (pos < txt.size()) {
                    size_t eol = txt.find('\n', pos);
                    std::string line = txt.substr(pos, eol == std::string::npos ? std::string::npos : eol - pos);
                    pos = (eol == std::string::npos) ? txt.size() : eol + 1;
                    size_t cmt = line.find("//");
                    if (cmt == std::string::npos) continue;
                    std::string name = line.substr(cmt + 2);
                    int f0 = 0, nf = 0, lf = 0;
                    float fps = 0;
                    if (sscanf(line.c_str(), "%d %d %d %f", &f0, &nf, &lf, &fps) == 4) {
                        name.erase(0, name.find_first_not_of(" \t\r"));
                        size_t lastNz = name.find_last_not_of(" \t\r");
                        if (lastNz != std::string::npos) name.erase(lastNz + 1);
                        anims.push_back({name, f0, nf, fps});
                    }
                }
            }
        }
        for (const auto& a : anims) {
            if (a.name == "BOTH_DEATH1") deathRanges[0] = {a.first, a.num, a.fps};
            else if (a.name == "BOTH_DEATH2") deathRanges[1] = {a.first, a.num, a.fps};
            else if (a.name == "BOTH_DEATH3") deathRanges[2] = {a.first, a.num, a.fps};
        }
        auto animFramesFor = [&](const char* partName, const char* want1, const char* want2) {
            for (const auto& a : anims) {
                if (a.name == want1 || a.name == want2) {
                    std::vector<int> frames;
                    for (int i = 0; i < a.num; i++) frames.push_back(a.first + i);
                    return std::make_pair(frames, a.fps > 0 ? a.fps : 15.0f);
                }
            }
            // Standard Q3 animation layout fallback (models without animation.cfg)
            if (strcmp(partName, "lower") == 0) {
                std::vector<int> frames;
                for (int i = 0; i < 10; i++) frames.push_back(92 + i); // LEGS_WALK
                return std::make_pair(frames, 15.0f);
            }
            if (strcmp(partName, "upper") == 0) {
                std::vector<int> frames;
                for (int i = 0; i < 16; i++) frames.push_back(155 + i); // TORSO_STAND
                return std::make_pair(frames, 16.0f);
            }
            return std::make_pair(std::vector<int>(), 15.0f);
        };
        const char* partFiles[3] = {"lower", "upper", "head"};
        const char* wantA[3] = {"LEGS_WALK", "TORSO_WALK", "HEAD_IDLE"};
        const char* wantB[3] = {"LEGS_RUN", "TORSO_STAND", ""};
        bool okAll = !modelDir.empty();
        for (int pi = 0; pi < 3 && okAll; pi++) {
            std::vector<unsigned char> bytes;
            if (!findEntry(pk3paths, modelDir + "/" + partFiles[pi] + ".md3", bytes)) { okAll = false; break; }
            auto rdI = [&](size_t o) -> int32_t { return rdi32(&bytes[o]); };
            if (bytes.size() < 108 || memcmp(bytes.data(), "IDP3", 4) != 0 || rdI(4) != 15) { okAll = false; break; }
            int numFrames = rdI(76), numSurfaces = rdI(84);
            int ofsSurfaces = rdI(100);
            Md3Part part;
            auto [wframes, wfps] = animFramesFor(partFiles[pi], wantA[pi], wantB[pi]);
            part.walkFrames = wframes;
            part.walkFps = wfps;
            if (pi == 1) { // upper: parse tag_weapon per frame for weapon attachment
                int numTags = rdI(80);
                int ofsTags = rdI(96);
                part.weaponTags.assign(numFrames, Md3Part::TagX{});
                bool anyFound = false;
                for (int f = 0; f < numFrames; f++) {
                    bool found = false;
                    for (int t = 0; t < numTags; t++) {
                        size_t to = (size_t)ofsTags + ((size_t)f * numTags + t) * 112;
                        if (to + 112 > bytes.size()) break;
                        std::string tn((const char*)&bytes[to], strnlen((const char*)&bytes[to], 64));
                        if (tn == "tag_weapon") {
                            auto& tg = part.weaponTags[f];
                            for (int a = 0; a < 3; a++) tg.originQ[a] = rdf32(&bytes[to + 64 + a * 4]);
                            for (int a = 0; a < 3; a++)
                                for (int b = 0; b < 3; b++)
                                    tg.axisQ[a][b] = rdf32(&bytes[to + 76 + (a * 3 + b) * 4]);
                            found = true;
                            anyFound = true;
                            break;
                        }
                    }
                    if (!found && f > 0) part.weaponTags[f] = part.weaponTags[f - 1];
                }
                if (!anyFound) part.weaponTags.clear();
            }
            // Skin: surface name -> texture path (first existing *_default.skin)
            std::map<std::string, std::string> skinMap;
            {
                std::vector<unsigned char> sk;
                std::string skinPath = modelDir + "/" + partFiles[pi] + "_default.skin";
                if (findEntry(pk3paths, skinPath, sk)) {
                    std::string txt((const char*)sk.data(), sk.size());
                    size_t p2 = 0;
                    while (p2 < txt.size()) {
                        size_t eol = txt.find('\n', p2);
                        std::string line = txt.substr(p2, eol == std::string::npos ? std::string::npos : eol - p2);
                        p2 = (eol == std::string::npos) ? txt.size() : eol + 1;
                        size_t comma = line.find(',');
                        if (comma == std::string::npos) continue;
                        std::string k = line.substr(0, comma);
                        std::string v = line.substr(comma + 1);
                        auto trim = [](std::string s) {
                            size_t a = s.find_first_not_of(" \t\r");
                            size_t b = s.find_last_not_of(" \t\r");
                            return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
                        };
                        skinMap[trim(k)] = trim(v);
                    }
                }
            }
            std::vector<float> vdata;
            std::vector<uint32_t> idata;
            size_t surfOfs = (size_t)ofsSurfaces;
            for (int si = 0; si < numSurfaces; si++) {
                if (surfOfs + 108 > bytes.size()) { okAll = false; break; }
                std::string surfName((const char*)&bytes[surfOfs + 4],
                                     strnlen((const char*)&bytes[surfOfs + 4], 64));
                int sNumFrames = rdI(surfOfs + 72);
                int numVerts = rdI(surfOfs + 80);
                int numTris = rdI(surfOfs + 84);
                int ofsTris = rdI(surfOfs + 88);
                int ofsShaders = rdI(surfOfs + 92);
                int ofsSt = rdI(surfOfs + 96);
                int ofsXyz = rdI(surfOfs + 100);
                int ofsEnd = rdI(surfOfs + 104);
                Md3Surf ms;
                ms.numVerts = numVerts;
                ms.baseVert = (int)(vdata.size() / 10);
                ms.indexOffset = (uint32_t)idata.size();
                ms.indexCount = (uint32_t)numTris * 3;
                // Texture: skin mapping by surface name, else shader name
                std::string texPath;
                auto skinIt = skinMap.find(surfName);
                if (skinIt != skinMap.end()) texPath = skinIt->second;
                if (texPath.empty() && surfOfs + ofsShaders + 64 <= bytes.size()) {
                    std::string sh((const char*)&bytes[surfOfs + ofsShaders],
                                   strnlen((const char*)&bytes[surfOfs + ofsShaders], 64));
                    std::replace(sh.begin(), sh.end(), '\\', '/');
                    texPath = sh;
                }
                ms.tex = whiteTex;
                if (!texPath.empty()) {
                    std::vector<unsigned char> img;
                    std::vector<std::string> cands = {texPath, texPath + ".tga", texPath + ".jpg", texPath + ".png"};
                    for (const auto& c : cands) if (findEntry(pk3paths, c, img)) break;
                    if (!img.empty()) {
                        int w = 0, h = 0, comp = 0;
                        unsigned char* px = stbi_load_from_memory(img.data(), (int)img.size(), &w, &h, &comp, 4);
                        if (px) {
                            GLuint t;
                            glGenTextures(1, &t);
                            glBindTexture(GL_TEXTURE_2D, t);
                            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
                            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
                            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
                            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                            glGenerateMipmap(GL_TEXTURE_2D);
                            stbi_image_free(px);
                            ms.tex = t;
                        }
                    }
                }
                part.surfs.push_back(ms);
                // Vertices for all frames (surf-major layout)
                for (int f = 0; f < sNumFrames; f++) {
                    for (int v = 0; v < numVerts; v++) {
                        size_t vo = surfOfs + ofsXyz + ((size_t)f * numVerts + v) * 8;
                        size_t so2 = surfOfs + ofsSt + (size_t)v * 8;
                        if (vo + 8 > bytes.size() || so2 + 8 > bytes.size()) { okAll = false; break; }
                        float x = (float)(int16_t)rd16(&bytes[vo]) * (1.0f / 64.0f);
                        float y = (float)(int16_t)rd16(&bytes[vo + 2]) * (1.0f / 64.0f);
                        float z = (float)(int16_t)rd16(&bytes[vo + 4]) * (1.0f / 64.0f);
                        uint16_t packed = rd16(&bytes[vo + 6]);
                        float lat = (packed >> 8) * (2.0f * 3.14159265f) / 255.0f;
                        float lng = (packed & 0xff) * (2.0f * 3.14159265f) / 255.0f;
                        float nx = cosf(lat) * sinf(lng), ny = sinf(lat), nz = cosf(lat) * cosf(lng);
                        vdata.push_back(x); vdata.push_back(z); vdata.push_back(-y);
                        vdata.push_back(nx); vdata.push_back(nz); vdata.push_back(-ny);
                        vdata.push_back(rdf32(&bytes[so2])); vdata.push_back(rdf32(&bytes[so2 + 4]));
                        vdata.push_back(0); vdata.push_back(0);
                    }
                    if (!okAll) break;
                }
                for (int t = 0; t < numTris; t++) {
                    size_t to = surfOfs + ofsTris + (size_t)t * 12;
                    if (to + 12 > bytes.size()) { okAll = false; break; }
                    idata.push_back(rd32(&bytes[to]));
                    idata.push_back(rd32(&bytes[to + 4]));
                    idata.push_back(rd32(&bytes[to + 8]));
                }
                surfOfs += (size_t)ofsEnd;
            }
            if (!okAll) break;
            // Upload part geometry (all frames, surf-major)
            glGenVertexArrays(1, &part.vao);
            glGenBuffers(1, &part.vbo);
            glGenBuffers(1, &part.ebo);
            glBindVertexArray(part.vao);
            glBindBuffer(GL_ARRAY_BUFFER, part.vbo);
            glBufferData(GL_ARRAY_BUFFER, vdata.size() * sizeof(float), vdata.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, part.ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, idata.size() * sizeof(uint32_t), idata.data(), GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)0);
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(3 * sizeof(float)));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(6 * sizeof(float)));
            glEnableVertexAttribArray(3);
            glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(8 * sizeof(float)));
            glBindVertexArray(0);
            if (part.walkFrames.empty()) part.walkFrames = {0};
            part.loaded = true;
            md3Parts.push_back(part);
            (void)numFrames;
        }
        md3Loaded = okAll && md3Parts.size() == 3;
        if (md3Loaded)
            printf("md3 model: %s (lower/upper/head, walk frames %zu/%zu/%zu)\n",
                   modelDir.c_str(), md3Parts[0].walkFrames.size(), md3Parts[1].walkFrames.size(), md3Parts[2].walkFrames.size());
        else
            printf("md3 model: not found, using primitive bots\n");
    }

    // Weapon models per bot type (gauntlet/railgun/rocketl), frame 0 only,
    // attached via the upper part's tag_weapon transform at render time.
    std::vector<Md3Part> weaponParts(3);
    bool weaponLoaded[3] = {false, false, false};
    {
        const char* weaponPaths[3] = {
            "models/weapons2/gauntlet/gauntlet.md3",
            "models/weapons2/railgun/railgun.md3",
            "models/weapons2/rocketl/rocketl.md3",
        };
        for (int wi = 0; wi < 3; wi++) {
            std::vector<unsigned char> bytes;
            if (!findEntry(pk3paths, weaponPaths[wi], bytes)) continue;
            auto rdIW = [&](size_t o) -> int32_t { return rdi32(&bytes[o]); };
            if (bytes.size() < 108 || memcmp(bytes.data(), "IDP3", 4) != 0 || rdIW(4) != 15) continue;
            int numSurfaces = rdIW(84);
            int ofsSurfaces = rdIW(100);
            Md3Part part;
            std::vector<float> vdata;
            std::vector<uint32_t> idata;
            size_t surfOfs = (size_t)ofsSurfaces;
            bool okW = true;
            for (int si = 0; si < numSurfaces && okW; si++) {
                if (surfOfs + 108 > bytes.size()) { okW = false; break; }
                int numVerts = rdIW(surfOfs + 80);
                int numTris = rdIW(surfOfs + 84);
                int ofsTris = rdIW(surfOfs + 88);
                int ofsShaders = rdIW(surfOfs + 92);
                int ofsSt = rdIW(surfOfs + 96);
                int ofsXyz = rdIW(surfOfs + 100);
                int ofsEnd = rdIW(surfOfs + 104);
                Md3Surf ms;
                ms.numVerts = numVerts;
                ms.baseVert = (int)(vdata.size() / 10);
                ms.indexOffset = (uint32_t)idata.size();
                ms.indexCount = (uint32_t)numTris * 3;
                ms.tex = whiteTex;
                if (surfOfs + ofsShaders + 64 <= bytes.size()) {
                    std::string sh((const char*)&bytes[surfOfs + ofsShaders],
                                   strnlen((const char*)&bytes[surfOfs + ofsShaders], 64));
                    std::replace(sh.begin(), sh.end(), '\\', '/');
                    std::vector<unsigned char> img;
                    std::vector<std::string> cands = {sh, sh + ".tga", sh + ".jpg", sh + ".png"};
                    for (const auto& c : cands) if (findEntry(pk3paths, c, img)) break;
                    if (!img.empty()) {
                        int w = 0, h = 0, comp = 0;
                        unsigned char* px = stbi_load_from_memory(img.data(), (int)img.size(), &w, &h, &comp, 4);
                        if (px) {
                            GLuint t;
                            glGenTextures(1, &t);
                            glBindTexture(GL_TEXTURE_2D, t);
                            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
                            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
                            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
                            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
                            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                            glGenerateMipmap(GL_TEXTURE_2D);
                            stbi_image_free(px);
                            ms.tex = t;
                        }
                    }
                }
                part.surfs.push_back(ms);
                for (int v = 0; v < numVerts; v++) {
                    size_t vo = surfOfs + ofsXyz + (size_t)v * 8;
                    size_t so2 = surfOfs + ofsSt + (size_t)v * 8;
                    if (vo + 8 > bytes.size() || so2 + 8 > bytes.size()) { okW = false; break; }
                    float x = (float)(int16_t)rd16(&bytes[vo]) * (1.0f / 64.0f);
                    float y = (float)(int16_t)rd16(&bytes[vo + 2]) * (1.0f / 64.0f);
                    float z = (float)(int16_t)rd16(&bytes[vo + 4]) * (1.0f / 64.0f);
                    uint16_t packed = rd16(&bytes[vo + 6]);
                    float lat = (packed >> 8) * (2.0f * 3.14159265f) / 255.0f;
                    float lng = (packed & 0xff) * (2.0f * 3.14159265f) / 255.0f;
                    float nx = cosf(lat) * sinf(lng), ny = sinf(lat), nz = cosf(lat) * cosf(lng);
                    vdata.push_back(x); vdata.push_back(z); vdata.push_back(-y);
                    vdata.push_back(nx); vdata.push_back(nz); vdata.push_back(-ny);
                    vdata.push_back(rdf32(&bytes[so2])); vdata.push_back(rdf32(&bytes[so2 + 4]));
                    vdata.push_back(0); vdata.push_back(0);
                }
                for (int t = 0; t < numTris; t++) {
                    size_t to = surfOfs + ofsTris + (size_t)t * 12;
                    if (to + 12 > bytes.size()) { okW = false; break; }
                    idata.push_back(rd32(&bytes[to]));
                    idata.push_back(rd32(&bytes[to + 4]));
                    idata.push_back(rd32(&bytes[to + 8]));
                }
                surfOfs += (size_t)ofsEnd;
            }
            if (!okW) continue;
            glGenVertexArrays(1, &part.vao);
            glGenBuffers(1, &part.vbo);
            glGenBuffers(1, &part.ebo);
            glBindVertexArray(part.vao);
            glBindBuffer(GL_ARRAY_BUFFER, part.vbo);
            glBufferData(GL_ARRAY_BUFFER, vdata.size() * sizeof(float), vdata.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, part.ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, idata.size() * sizeof(uint32_t), idata.data(), GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)0);
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(3 * sizeof(float)));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(6 * sizeof(float)));
            glEnableVertexAttribArray(3);
            glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(8 * sizeof(float)));
            glBindVertexArray(0);
            {
                int wNumTags = rdIW(80);
                int wOfsTags = rdIW(96);
                part.weaponTags.assign(1, Md3Part::TagX{});
                bool wFound = false;
                for (int t = 0; t < wNumTags; t++) {
                    size_t to = (size_t)wOfsTags + (size_t)t * 112;
                    if (to + 112 > bytes.size()) break;
                    std::string tn((const char*)&bytes[to], strnlen((const char*)&bytes[to], 64));
                    if (tn == "tag_flash") {
                        auto& tg = part.weaponTags[0];
                        for (int a = 0; a < 3; a++) tg.originQ[a] = rdf32(&bytes[to + 64 + a * 4]);
                        for (int a = 0; a < 3; a++)
                            for (int b = 0; b < 3; b++)
                                tg.axisQ[a][b] = rdf32(&bytes[to + 76 + (a * 3 + b) * 4]);
                        wFound = true;
                        break;
                    }
                }
                if (!wFound) part.weaponTags.clear();
            }
            part.loaded = true;
            weaponParts[wi] = part;
            weaponLoaded[wi] = true;
            printf("weapon model %d: %s\n", wi, weaponPaths[wi]);
        }
    }

    // Muzzle flash models per type (railgun/rocketl have flash md3s; gauntlet none)
    std::vector<Md3Part> flashParts(3);
    bool flashLoaded[3] = {false, false, false};
    {
        const char* flashPaths[3] = {nullptr, "models/weapons2/railgun/railgun_flash.md3",
                                     "models/weapons2/rocketl/rocketl_flash.md3"};
        for (int wi = 1; wi < 3; wi++) {
            std::vector<unsigned char> bytes;
            if (!findEntry(pk3paths, flashPaths[wi], bytes)) continue;
            auto rdIF = [&](size_t o) -> int32_t { return rdi32(&bytes[o]); };
            if (bytes.size() < 108 || memcmp(bytes.data(), "IDP3", 4) != 0 || rdIF(4) != 15) continue;
            Md3Part part;
            std::vector<float> vdata;
            std::vector<uint32_t> idata;
            size_t surfOfs = (size_t)rdIF(100);
            int numSurfaces = rdIF(84);
            bool okF = true;
            for (int si = 0; si < numSurfaces && okF; si++) {
                if (surfOfs + 108 > bytes.size()) { okF = false; break; }
                int numVerts = rdIF(surfOfs + 80);
                int numTris = rdIF(surfOfs + 84);
                int ofsTris = rdIF(surfOfs + 88);
                int ofsSt = rdIF(surfOfs + 96);
                int ofsXyz = rdIF(surfOfs + 100);
                int ofsEnd = rdIF(surfOfs + 104);
                Md3Surf ms;
                ms.numVerts = numVerts;
                ms.baseVert = (int)(vdata.size() / 10);
                ms.indexOffset = (uint32_t)idata.size();
                ms.indexCount = (uint32_t)numTris * 3;
                part.surfs.push_back(ms);
                for (int v = 0; v < numVerts; v++) {
                    size_t vo = surfOfs + ofsXyz + (size_t)v * 8;
                    size_t so2 = surfOfs + ofsSt + (size_t)v * 8;
                    if (vo + 8 > bytes.size() || so2 + 8 > bytes.size()) { okF = false; break; }
                    float x = (float)(int16_t)rd16(&bytes[vo]) * (1.0f / 64.0f);
                    float y = (float)(int16_t)rd16(&bytes[vo + 2]) * (1.0f / 64.0f);
                    float z = (float)(int16_t)rd16(&bytes[vo + 4]) * (1.0f / 64.0f);
                    uint16_t packed = rd16(&bytes[vo + 6]);
                    float lat = (packed >> 8) * (2.0f * 3.14159265f) / 255.0f;
                    float lng = (packed & 0xff) * (2.0f * 3.14159265f) / 255.0f;
                    float nx = cosf(lat) * sinf(lng), ny = sinf(lat), nz = cosf(lat) * cosf(lng);
                    vdata.push_back(x); vdata.push_back(z); vdata.push_back(-y);
                    vdata.push_back(nx); vdata.push_back(nz); vdata.push_back(-ny);
                    vdata.push_back(rdf32(&bytes[so2])); vdata.push_back(rdf32(&bytes[so2 + 4]));
                    vdata.push_back(0); vdata.push_back(0);
                }
                for (int t = 0; t < numTris; t++) {
                    size_t to = surfOfs + ofsTris + (size_t)t * 12;
                    if (to + 12 > bytes.size()) { okF = false; break; }
                    idata.push_back(rd32(&bytes[to]));
                    idata.push_back(rd32(&bytes[to + 4]));
                    idata.push_back(rd32(&bytes[to + 8]));
                }
                surfOfs += (size_t)ofsEnd;
            }
            if (!okF) continue;
            glGenVertexArrays(1, &part.vao);
            glGenBuffers(1, &part.vbo);
            glGenBuffers(1, &part.ebo);
            glBindVertexArray(part.vao);
            glBindBuffer(GL_ARRAY_BUFFER, part.vbo);
            glBufferData(GL_ARRAY_BUFFER, vdata.size() * sizeof(float), vdata.data(), GL_STATIC_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, part.ebo);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, idata.size() * sizeof(uint32_t), idata.data(), GL_STATIC_DRAW);
            glEnableVertexAttribArray(0);
            glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)0);
            glEnableVertexAttribArray(1);
            glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(3 * sizeof(float)));
            glEnableVertexAttribArray(2);
            glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(6 * sizeof(float)));
            glEnableVertexAttribArray(3);
            glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(8 * sizeof(float)));
            glBindVertexArray(0);
            part.loaded = true;
            flashParts[wi] = part;
            flashLoaded[wi] = true;
            printf("flash model %d: %s\n", wi, flashPaths[wi]);
        }
    }

    // Camera: Q3 yaw (0=+x, 90=+y) -> GL forward (cos, 0, -sin)
    float yaw = camYaw, pitch = 0.0f;
    if (getenv("BSPVIEW_OVERVIEW") && !bspModels.empty()) {
        // Debug: hover over the world-model bounds looking down-ish
        const BspModel& bm0 = bspModels[0];
        float cx = (bm0.mins[0] + bm0.maxs[0]) * 0.5f;
        float cy = (bm0.mins[1] + bm0.maxs[1]) * 0.5f;
        camPos = {cx, bm0.maxs[2] + 1400.0f, -cy};
        pitch = -1.1f;
        printf("overview camera at (%.0f %.0f %.0f)\n", camPos.x, camPos.y, camPos.z);
    }
    {
        BVec3 fwdD{cosf(yaw) * cosf(pitch), sinf(pitch), -sinf(yaw) * cosf(pitch)};
        printf("camera pos (%.0f %.0f %.0f) yaw %.1fdeg pitch %.1fdeg fwd (%.2f %.2f %.2f)\n",
               camPos.x, camPos.y, camPos.z, yaw * 180.0f / 3.14159265f, pitch * 180.0f / 3.14159265f,
               fwdD.x, fwdD.y, fwdD.z);
    }
    bool flyMode = getenv("BSPVIEW_OVERVIEW") || getenv("BSPVIEW_FLY");
    bool showEntities = !getenv("BSPVIEW_NOENT");
    float playerHealth = 100.0f, playerArmor = 0.0f;
    std::string currentWeapon = "none";
    std::map<std::string, int> ammoCounts;
    struct BotSim {
        float posQ[3] = {0, 0, 0};
        float hp = 40.0f, speed = 170.0f, attackCd = 0.0f, flash = 0.0f;
        bool alive = true;
        int type = 1; // 0 melee rusher, 1 shooter, 2 tank
        float scaleMul = 1.0f;
        float stuckTimer = 0.0f;
        float stuckPos[3] = {0, 0, 0};
        bool dead = false;
        float deadTimer = 0.0f;
        int deathKind = 0;
        float muzzleTimer = 0.0f;
        float detourTimer = 0.0f;
        float detourDir[2] = {0, 0};
        int detourCount = 0;
        std::vector<std::array<float, 3>> pathQ; // leaf-center waypoints (feet targets)
        size_t pathIdx = 0;
        float replanTimer = 0.0f;
    };
    std::vector<BotSim> bots;
    int waveNum = 1;
    float fireCooldown = 0.0f;
    float playerFlashTimer = 0.0f;
    float viewKick = 0.0f; // viewmodel recoil (decays in bot update)
    struct Tracer { float from[3]; float to[3]; float timer; };
    std::vector<Tracer> tracers;
    int moverDbgFrames = 0;
    float feetQ[3] = {spawnOrgQ[0], spawnOrgQ[1], spawnOrgQ[2]};
    float velY = 0.0f;
    bool grounded = boxCollides(feetQ[0], feetQ[1], feetQ[2] - 2.0f);
    std::vector<OrgQ> prevModelOffsetQ = modelOffsetQ; // snapshot for mover carry delta
    int groundModelIdx = -1;
    if (getenv("BSPVIEW_DOORTEST") && !doors.empty()) {
        int best = -1;
        float bd = 1e30f;
        for (int i = 0; i < (int)doors.size(); i++) {
            if (doors[i].kind != 0) continue;
            float dx = doors[i].centerQ[0] - spawnOrgQ[0];
            float dy = doors[i].centerQ[1] - spawnOrgQ[1];
            float dz = doors[i].centerQ[2] - spawnOrgQ[2];
            float d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < bd) { bd = d2; best = i; }
        }
        if (best >= 0) {
            flyMode = false;
            // Stand opposite the slide direction, facing the door
            yaw = atan2f(doors[best].dirQ[1], doors[best].dirQ[0]);
            pitch = -0.35f;
            feetQ[0] = doors[best].centerQ[0] - doors[best].dirQ[0] * 140.0f;
            feetQ[1] = doors[best].centerQ[1] - doors[best].dirQ[1] * 140.0f;
            feetQ[2] = doors[best].centerQ[2] + 40.0f;
            velY = 0.0f;
            printf("doortest: standing near door *%d\n", doors[best].modelIdx);
        }
    }
    if (getenv("BSPVIEW_PLATTEST")) {
        int best = -1;
        float bd = 1e30f;
        for (int i = 0; i < (int)doors.size(); i++) {
            if (doors[i].kind != 1) continue;
            float dx = doors[i].centerQ[0] - spawnOrgQ[0];
            float dy = doors[i].centerQ[1] - spawnOrgQ[1];
            float dz = doors[i].centerQ[2] - spawnOrgQ[2];
            float d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < bd) { bd = d2; best = i; }
        }
        if (best >= 0 && doors[best].modelIdx < (int)bspModels.size()) {
            flyMode = false;
            const BspModel& bm = bspModels[doors[best].modelIdx];
            // Start the plat at the bottom (amount=0) with the player
            // standing on it, so the auto-rise carries them up.
            doors[best].state = 0;
            doors[best].amount = 0.0f;
            feetQ[0] = doors[best].centerQ[0] + (bm.maxs[0] - bm.mins[0]) * 0.3f; // offset: ring plats have open centers
            feetQ[1] = doors[best].centerQ[1];
            feetQ[2] = doors[best].centerQ[2] + (bm.maxs[2] - bm.mins[2]) * 0.5f + 1.0f;
            velY = 0.0f;
            printf("plattest: standing on plat *%d\n", doors[best].modelIdx);
        }
    }
    // Wave bots (stage 1b-iv-b): spawn at the farthest deathmatch points,
    // chase with brush collision, hitscan/melee the player. Player weapon
    // is a hitscan railgun (50 dmg, 0.8s) raycast against brushes + bots.
    auto spawnWave = [&]() {
        bots.clear();
        if (spawnPointsQ.empty()) return;
        std::vector<std::array<float, 3>> pts = spawnPointsQ;
        std::sort(pts.begin(), pts.end(), [&](const std::array<float, 3>& a, const std::array<float, 3>& b) {
            float da = (a[0] - feetQ[0]) * (a[0] - feetQ[0]) + (a[1] - feetQ[1]) * (a[1] - feetQ[1]);
            float db = (b[0] - feetQ[0]) * (b[0] - feetQ[0]) + (b[1] - feetQ[1]) * (b[1] - feetQ[1]);
            return da > db;
        });
        int count = 2 + waveNum;
        float hp = 40.0f + (waveNum - 1) * 15.0f;
        float spd = fminf(260.0f, 170.0f + waveNum * 5.0f);
        for (int i = 0; i < count; i++) {
            const auto& p = pts[i % (int)pts.size()];
            float dx = p[0] - feetQ[0], dy = p[1] - feetQ[1];
            if (dx * dx + dy * dy < 256.0f * 256.0f && pts.size() > 1) continue;
            BotSim b;
            b.posQ[0] = p[0]; b.posQ[1] = p[1]; b.posQ[2] = p[2];
            for (int a = 0; a < 3; a++) b.stuckPos[a] = b.posQ[a];
            b.type = (i + waveNum) % 3;
            b.hp = hp;
            b.speed = spd;
            if (b.type == 0) { b.hp *= 0.7f; b.speed *= 1.25f; }       // melee rusher
            else if (b.type == 2) { b.hp *= 2.2f; b.speed *= 0.65f; b.scaleMul = 1.45f; } // tank
            bots.push_back(b);
        }
        printf("wave %d: %zu bots spawned\n", waveNum, bots.size());
    };
    spawnWave();

    // Player hitscan shot (railgun-like): nearest of brush raycast / bot spheres.
    auto tryFire = [&]() {
        if (fireCooldown > 0.0f) return;
        fireCooldown = 0.8f;
        viewKick = 1.0f;
        playerFlashTimer = 0.06f;
        BVec3 fwd{cosf(yaw) * cosf(pitch), sinf(pitch), -sinf(yaw) * cosf(pitch)};
        float eyeQ[3] = {camPos.x, -camPos.z, camPos.y};
        float dirQ[3] = {fwd.x, -fwd.z, fwd.y};
        float len = sqrtf(dirQ[0] * dirQ[0] + dirQ[1] * dirQ[1] + dirQ[2] * dirQ[2]);
        if (len < 0.001f) return;
        dirQ[0] /= len; dirQ[1] /= len; dirQ[2] /= len;
        float tBrush = rayVsBrushes(eyeQ[0], eyeQ[1], eyeQ[2], dirQ[0], dirQ[1], dirQ[2], 3000.0f);
        float bestT = tBrush > 0 ? tBrush : 3000.0f;
        int hitBot = -1;
        for (int i = 0; i < (int)bots.size(); i++) {
            if (!bots[i].alive) continue;
            float cx = bots[i].posQ[0] - eyeQ[0], cy = bots[i].posQ[1] - eyeQ[1];
            float cz = (bots[i].posQ[2] + 28.0f) - eyeQ[2];
            float t = cx * dirQ[0] + cy * dirQ[1] + cz * dirQ[2];
            if (t < 0 || t >= bestT) continue;
            float px = eyeQ[0] + dirQ[0] * t - bots[i].posQ[0];
            float py = eyeQ[1] + dirQ[1] * t - bots[i].posQ[1];
            float pz = eyeQ[2] + dirQ[2] * t - (bots[i].posQ[2] + 28.0f);
            if (px * px + py * py + pz * pz < 28.0f * 28.0f) { bestT = t; hitBot = i; }
        }
        BVec3 endPt{eyeQ[0] + dirQ[0] * bestT, eyeQ[2] + dirQ[2] * bestT, -(eyeQ[1] + dirQ[1] * bestT)};
        tracers.push_back({{camPos.x, camPos.y, camPos.z}, {endPt.x, endPt.y, endPt.z}, 0.08f});
        if (tracers.size() > 16) tracers.erase(tracers.begin());
        if (hitBot >= 0) {
            bots[hitBot].hp -= 50.0f;
            bots[hitBot].flash = 0.15f;
            printf("hit bot %d type%d (hp %.0f)\n", hitBot, bots[hitBot].type, bots[hitBot].hp);
            if (bots[hitBot].hp <= 0) {
                bots[hitBot].dead = true;
                bots[hitBot].deathKind = hitBot % 3;
                const DeathRange& dr = deathRanges[bots[hitBot].deathKind];
                bots[hitBot].deadTimer = dr.fps > 0 ? dr.num / dr.fps : 1.0f;
                printf("bot %d down\n", hitBot);
            }
        }
    };

    bool running = true;
    Uint64 last = SDL_GetTicks();
    printf("viewer running (%s): WASD + mouse (click to grab), F fly/walk, ESC quit\n",
           flyMode ? "fly" : "walk");
    while (running) {
        Uint64 now = SDL_GetTicks();
        float dt = (now - last) / 1000.0f;
        last = now;
        if (dt > 0.1f) dt = 0.1f;
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_EVENT_QUIT) running = false;
            if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE) running = false;
            if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_F) {
                flyMode = !flyMode;
                if (!flyMode) {
                    feetQ[0] = camPos.x; feetQ[1] = -camPos.z; feetQ[2] = camPos.y - 44.0f;
                    velY = 0.0f;
                }
                printf("mode: %s\n", flyMode ? "fly" : "walk");
            }
            if (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_E) {
                showEntities = !showEntities;
                printf("entities: %s\n", showEntities ? "on" : "off");
            }
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                SDL_SetWindowRelativeMouseMode(win, true);
                if (ev.button.button == SDL_BUTTON_LEFT) tryFire();
            }
            if (ev.type == SDL_EVENT_MOUSE_MOTION && (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK)) {
                yaw -= ev.motion.xrel * 0.0025f;
                pitch -= ev.motion.yrel * 0.0025f;
                if (pitch > 1.4f) pitch = 1.4f;
                if (pitch < -1.4f) pitch = -1.4f;
            }
        }
        BVec3 fwd{cosf(yaw) * cosf(pitch), sinf(pitch), -sinf(yaw) * cosf(pitch)};
        const bool* keys = SDL_GetKeyboardState(nullptr);
        if (flyMode) {
            BVec3 right = vnorm(vcross(fwd, BVec3{0, 1, 0}));
            float speed = (keys[SDL_SCANCODE_LSHIFT] ? 600.0f : 200.0f) * dt;
            if (keys[SDL_SCANCODE_W]) { camPos.x += fwd.x * speed; camPos.y += fwd.y * speed; camPos.z += fwd.z * speed; }
            if (keys[SDL_SCANCODE_S]) { camPos.x -= fwd.x * speed; camPos.y -= fwd.y * speed; camPos.z -= fwd.z * speed; }
            if (keys[SDL_SCANCODE_A]) { camPos.x -= right.x * speed; camPos.z -= right.z * speed; }
            if (keys[SDL_SCANCODE_D]) { camPos.x += right.x * speed; camPos.z += right.z * speed; }
            if (keys[SDL_SCANCODE_SPACE]) camPos.y += speed;
            if (keys[SDL_SCANCODE_C]) camPos.y -= speed;
        } else {
            // Walk mode: Q3-space feet physics, axis-separated vs brushes.
            // Q3 forward/right for yaw (0=+x, CCW toward +y; right = fwd x up):
            float fwdH[2] = {cosf(yaw), sinf(yaw)};
            float rightH[2] = {sinf(yaw), -cosf(yaw)};
            float mvx = 0.0f, mvy = 0.0f;
            if (keys[SDL_SCANCODE_W]) { mvx += fwdH[0]; mvy += fwdH[1]; }
            if (keys[SDL_SCANCODE_S]) { mvx -= fwdH[0]; mvy -= fwdH[1]; }
            if (keys[SDL_SCANCODE_D]) { mvx += rightH[0]; mvy += rightH[1]; }
            if (keys[SDL_SCANCODE_A]) { mvx -= rightH[0]; mvy -= rightH[1]; }
            float ml = sqrtf(mvx * mvx + mvy * mvy);
            if (ml > 0.001f) { mvx /= ml; mvy /= ml; }
            float wSpeed = (keys[SDL_SCANCODE_LSHIFT] ? 600.0f : 320.0f) * dt;
            auto moveAxis = [&](float& pos, float delta, int skipModel = -1) -> bool {
                int steps = (int)ceilf(fabsf(delta) / 4.0f);
                if (steps < 1) steps = 1;
                float step = delta / steps;
                for (int i = 0; i < steps; i++) {
                    pos += step;
                    if (boxCollides(feetQ[0], feetQ[1], feetQ[2], skipModel)) { pos -= step; return true; }
                }
                return false;
            };
            if (grounded && groundModelIdx > 0 && (size_t)groundModelIdx < modelOffsetQ.size() &&
                (size_t)groundModelIdx < prevModelOffsetQ.size()) {
                float cdx = modelOffsetQ[groundModelIdx].v[0] - prevModelOffsetQ[groundModelIdx].v[0];
                float cdy = modelOffsetQ[groundModelIdx].v[1] - prevModelOffsetQ[groundModelIdx].v[1];
                float cdz = modelOffsetQ[groundModelIdx].v[2] - prevModelOffsetQ[groundModelIdx].v[2];
                if (cdx != 0.0f || cdy != 0.0f || cdz != 0.0f) {
                    moveAxis(feetQ[0], cdx, groundModelIdx);
                    moveAxis(feetQ[1], cdy, groundModelIdx);
                    moveAxis(feetQ[2], cdz, groundModelIdx);
                    if (getenv("BSPVIEW_DEBUGMOVERS"))
                        printf("carried by model*%d delta (%.1f %.1f %.1f)\n", groundModelIdx, cdx, cdy, cdz);
                }
            }
            moveAxis(feetQ[0], mvx * wSpeed);
            moveAxis(feetQ[1], mvy * wSpeed);
            if (grounded && keys[SDL_SCANCODE_SPACE]) { velY = 270.0f; grounded = false; }
            velY -= 800.0f * dt;
            float dz = velY * dt;
            bool hitZ = moveAxis(feetQ[2], dz);
            grounded = hitZ && dz < 0;
            if (!grounded && boxCollides(feetQ[0], feetQ[1], feetQ[2] - 2.0f)) grounded = true;
            if (grounded && velY < 0.0f) velY = 0.0f;
            groundModelIdx = grounded ? findGroundModel(feetQ[0], feetQ[1], feetQ[2]) : -1;
            if (getenv("BSPVIEW_DEBUGMOVERS") && moverDbgFrames % 60 == 0)
                printf("walk state grounded=%d gm=%d feetQ=(%.0f %.0f %.0f) velY=%.0f\n",
                       grounded, groundModelIdx, feetQ[0], feetQ[1], feetQ[2], velY);
            camPos = {feetQ[0], feetQ[2] + 44.0f, -feetQ[1]};
        }

        // Doors: proximity state machine; offsets feed render + collision.
        {
            prevModelOffsetQ = modelOffsetQ; // snapshot for carry delta next frame
            float pq[3];
            if (flyMode) { pq[0] = camPos.x; pq[1] = -camPos.z; pq[2] = camPos.y; }
            else { pq[0] = feetQ[0]; pq[1] = feetQ[1]; pq[2] = feetQ[2] + 28.0f; }
            for (auto& door : doors) {
                if (door.modelIdx < 0 || (size_t)door.modelIdx >= modelOffsetQ.size()) continue;
                float dx = pq[0] - door.centerQ[0], dy = pq[1] - door.centerQ[1], dz = pq[2] - door.centerQ[2];
                bool triggered = (dx * dx + dy * dy + dz * dz) < 384.0f * 384.0f;
                if (door.kind == 3) {
                    if (door.pathLength > 1.0f && door.path.size() >= 2) {
                        door.pathDist += (float)door.pathDir * door.speed * dt;
                        if (door.pathDist >= door.pathLength) { door.pathDist = door.pathLength; door.pathDir = -1; }
                        if (door.pathDist <= 0.0f) { door.pathDist = 0.0f; door.pathDir = 1; }
                        float rem = door.pathDist;
                        size_t seg = 0;
                        while (seg + 1 < door.path.size()) {
                            float dx = door.path[seg + 1][0] - door.path[seg][0];
                            float dy = door.path[seg + 1][1] - door.path[seg][1];
                            float dz = door.path[seg + 1][2] - door.path[seg][2];
                            float segLen = sqrtf(dx * dx + dy * dy + dz * dz);
                            if (rem <= segLen || seg + 2 == door.path.size()) break;
                            rem -= segLen;
                            seg++;
                        }
                        float dx = door.path[seg + 1][0] - door.path[seg][0];
                        float dy = door.path[seg + 1][1] - door.path[seg][1];
                        float dz = door.path[seg + 1][2] - door.path[seg][2];
                        float segLen = sqrtf(dx * dx + dy * dy + dz * dz);
                        float f = segLen > 0.001f ? rem / segLen : 0.0f;
                        modelOffsetQ[door.modelIdx].v[0] = door.path[seg][0] + dx * f;
                        modelOffsetQ[door.modelIdx].v[1] = door.path[seg][1] + dy * f;
                        modelOffsetQ[door.modelIdx].v[2] = door.path[seg][2] + dz * f;
                        door.amount = door.pathLength > 0.0f ? door.pathDist / door.pathLength : 0.0f;
                    }
                } else if (door.kind == 2) {
                    float tt = SDL_GetTicks() / 1000.0f;
                    float ph = door.speed > 0.001f ? (tt / door.speed + door.phase) : 0.0f;
                    door.amount = 0.5f - 0.5f * cosf(6.2831853f * ph);
                } else {
                int prev = door.state;
                float rate = door.travel > 1.0f ? door.speed / door.travel : 1.0f;
                switch (door.state) {
                    case 0: if (triggered || door.kind == 1) door.state = 1; break;
                    case 1:
                        door.amount += rate * dt;
                        if (door.amount >= 1.0f) { door.amount = 1.0f; door.state = 2; door.waitTimer = door.wait; }
                        break;
                    case 2:
                        door.waitTimer -= dt;
                        if (door.waitTimer <= 0.0f && !triggered) door.state = 3;
                        break;
                    case 3:
                        door.amount -= rate * dt;
                        if (door.amount <= 0.0f) { door.amount = 0.0f; door.state = 0; }
                        break;
                }
                if (door.state != prev) {
                    const char* names[4] = {"closed", "opening", "open", "closing"};
                    printf("%s *%d %s (amount %.2f)\n", door.kind == 1 ? "plat" : "door",
                           door.modelIdx, names[door.state], door.amount);
                }
                } // kind != bobbing
                float off = door.amount * door.travel;
                if ((door.kind == 2 || door.kind == 3) && moverDbgFrames % 60 == 0 && getenv("BSPVIEW_DEBUGMOVERS"))
                    printf("%s *%d amount %.3f (travel %.0f)\n", door.kind == 2 ? "bob" : "train",
                           door.modelIdx, door.amount, door.travel);
                if (door.kind != 3) {
                    modelOffsetQ[door.modelIdx].v[0] = door.originQ[0] + door.dirQ[0] * off;
                    modelOffsetQ[door.modelIdx].v[1] = door.originQ[1] + door.dirQ[1] * off;
                    modelOffsetQ[door.modelIdx].v[2] = door.originQ[2] + door.dirQ[2] * off;
                }
            }
            // Pickups (stage 1b-iv-a): walk/fly over a marker to collect it.
            // Health/armor pickups are refused at cap (stay in the world),
            // everything consumed respawns after 30s (marker hidden until then).
            for (auto& e : entMarkers) {
                if (e.respawnTimer > 0.0f) { e.respawnTimer -= dt; continue; }
                float dx = pq[0] - e.org[0], dy = pq[1] - e.org[1], dz = pq[2] - (e.org[2] + 28.0f);
                if (dx * dx + dy * dy + dz * dz > 56.0f * 56.0f) continue;
                const std::string& cn = e.cn;
                char msg[128] = "";
                bool consumed = true;
                if (cn.find("item_health_mega") != std::string::npos) {
                    if (playerHealth >= 200.0f) consumed = false;
                    else { playerHealth = fminf(200.0f, playerHealth + 100.0f); snprintf(msg, sizeof(msg), "+100hp -> %d", (int)playerHealth); }
                } else if (cn.find("item_health_small") != std::string::npos) {
                    if (playerHealth >= 100.0f) consumed = false;
                    else { playerHealth = fminf(100.0f, playerHealth + 5.0f); snprintf(msg, sizeof(msg), "+5hp -> %d", (int)playerHealth); }
                } else if (cn.find("item_health") != std::string::npos) {
                    if (playerHealth >= 100.0f) consumed = false;
                    else { playerHealth = fminf(100.0f, playerHealth + 25.0f); snprintf(msg, sizeof(msg), "+25hp -> %d", (int)playerHealth); }
                } else if (cn.find("item_armor_shard") != std::string::npos) {
                    if (playerArmor >= 100.0f) consumed = false;
                    else { playerArmor = fminf(100.0f, playerArmor + 5.0f); snprintf(msg, sizeof(msg), "+5armor -> %d", (int)playerArmor); }
                } else if (cn.find("item_armor_combat") != std::string::npos) {
                    if (playerArmor >= 100.0f) consumed = false;
                    else { playerArmor = fminf(100.0f, playerArmor + 50.0f); snprintf(msg, sizeof(msg), "+50armor -> %d", (int)playerArmor); }
                } else if (cn.find("item_armor_body") != std::string::npos) {
                    if (playerArmor >= 200.0f) consumed = false;
                    else { playerArmor = fminf(200.0f, playerArmor + 100.0f); snprintf(msg, sizeof(msg), "+100armor -> %d", (int)playerArmor); }
                } else if (cn.rfind("weapon_", 0) == 0) {
                    currentWeapon = cn.substr(7);
                    snprintf(msg, sizeof(msg), "weapon %s", currentWeapon.c_str());
                } else if (cn.rfind("ammo_", 0) == 0) {
                    ammoCounts[cn] += 30;
                    snprintf(msg, sizeof(msg), "+30 %s (total %d)", cn.c_str(), ammoCounts[cn]);
                } else {
                    consumed = false; // spawns/flags are not pickups
                }
                if (consumed) {
                    e.respawnTimer = 30.0f;
                    printf("pickup %s %s\n", cn.c_str(), msg);
                }
            }
            // Bots: chase with brush collision, melee/ranged damage.
            fireCooldown = fmaxf(0.0f, fireCooldown - dt);
            playerFlashTimer = fmaxf(0.0f, playerFlashTimer - dt);
            viewKick = fmaxf(0.0f, viewKick - dt * 6.0f);
            for (size_t ti = tracers.size(); ti-- > 0;) {
                tracers[ti].timer -= dt;
                if (tracers[ti].timer <= 0.0f) tracers.erase(tracers.begin() + (long)ti);
            }
            for (auto& bot : bots) {
                if (!bot.alive) continue;
                if (bot.dead) {
                    bot.deadTimer -= dt;
                    if (bot.deadTimer <= 0.0f) {
                        bot.alive = false;
                        printf("bot %d body gone\n", (int)(&bot - &bots[0]));
                    }
                    continue;
                }
                if (bot.flash > 0.0f) bot.flash -= dt;
                if (bot.muzzleTimer > 0.0f) bot.muzzleTimer -= dt;
                float dx = pq[0] - bot.posQ[0], dy = pq[1] - bot.posQ[1];
                float dist2d = sqrtf(dx * dx + dy * dy);
                float wishX = dist2d > 0.001f ? dx / dist2d : 0.0f;
                float wishY = dist2d > 0.001f ? dy / dist2d : 0.0f;
                // Leaf pathfinding: replan periodically, follow centers.
                bot.replanTimer -= dt;
                if (bot.pathQ.empty() || bot.replanTimer <= 0.0f) {
                    bool wasEmpty = bot.pathQ.empty();
                    float bp[3] = {bot.posQ[0], bot.posQ[1], bot.posQ[2] + 28.0f};
                    int bl = findLeafAt(bp[0], bp[1], bp[2]);
                    int pl = findLeafAt(pq[0], pq[1], pq[2]);
                    std::vector<std::array<float, 3>> np;
                    if (bl >= 0 && pl >= 0 && findPath(bl, pl, np)) {
                        bot.pathQ = np;
                        bot.pathIdx = bot.pathQ.size() > 1 ? 1 : 0; // skip own leaf center
                        if (wasEmpty) printf("bot %d path: %zu leaves\n", (int)(&bot - &bots[0]), bot.pathQ.size());
                    } else {
                        bot.pathQ.clear();
                    }
                    bot.replanTimer = 2.0f;
                }
                // Detour steering: when stuck, sidestep perpendicular for a
                // moment (rotates around corners) before giving up/respawning.
                if (bot.detourTimer > 0.0f) bot.detourTimer -= dt;
                if (dist2d < 64.0f) bot.detourTimer = 0.0f;
                float ux = wishX, uy = wishY, uz = 0.0f;
                bool following = false;
                if (bot.detourTimer > 0.0f) {
                    ux = bot.detourDir[0]; uy = bot.detourDir[1];
                } else if (!bot.pathQ.empty() && bot.pathIdx < bot.pathQ.size()) {
                    float tx = bot.pathQ[bot.pathIdx][0] - bot.posQ[0];
                    float ty = bot.pathQ[bot.pathIdx][1] - bot.posQ[1];
                    float tz = bot.pathQ[bot.pathIdx][2] - bot.posQ[2];
                    float tl = sqrtf(tx * tx + ty * ty + tz * tz);
                    if (tl < 32.0f && bot.pathIdx + 1 < bot.pathQ.size()) {
                        bot.pathIdx++;
                        tx = bot.pathQ[bot.pathIdx][0] - bot.posQ[0];
                        ty = bot.pathQ[bot.pathIdx][1] - bot.posQ[1];
                        tz = bot.pathQ[bot.pathIdx][2] - bot.posQ[2];
                        tl = sqrtf(tx * tx + ty * ty + tz * tz);
                    }
                    if (tl > 0.001f) { ux = tx / tl; uy = ty / tl; uz = tz / tl; following = true; }
                }
                if (dist2d > 0.001f || bot.detourTimer > 0.0f || following) {
                    float mx = ux * bot.speed * dt;
                    float my = uy * bot.speed * dt;
                    float mz = uz * bot.speed * dt;
                    int steps = (int)ceilf(fmaxf(fabsf(mx), fmaxf(fabsf(my), fabsf(mz))) / 4.0f);
                    if (steps < 1) steps = 1;
                    for (int a = 0; a < 3; a++) {
                        if (a == 2 && !following) break;
                        float delta = (a == 0 ? mx : (a == 1 ? my : mz)) / steps;
                        float& posRef = bot.posQ[a];
                        for (int st = 0; st < steps; st++) {
                            posRef += delta;
                            if (boxCollides(bot.posQ[0], bot.posQ[1], bot.posQ[2])) { posRef -= delta; break; }
                        }
                    }
                }
                // Stuck detection (no navmesh in the viewer): if a bot
                // barely moved for a second, respawn it at the nearest
                // spawn point to the player that is still >256u away.
                bot.stuckTimer += dt;
                if (bot.stuckTimer >= 1.0f) {
                    float mdx = bot.posQ[0] - bot.stuckPos[0];
                    float mdy = bot.posQ[1] - bot.stuckPos[1];
                    if (mdx * mdx + mdy * mdy < 16.0f && dist2d > 64.0f) {
                        if (bot.detourCount < 3) {
                            float sgn = (bot.detourCount % 2 == 0) ? 1.0f : -1.0f;
                            bot.detourDir[0] = -wishY * sgn;
                            bot.detourDir[1] = wishX * sgn;
                            bot.detourTimer = 0.7f;
                            bot.detourCount++;
                            printf("bot detour %d (%d)\n", (int)(&bot - &bots[0]), bot.detourCount);
                        } else if (!spawnPointsQ.empty()) {
                            const std::array<float, 3>* bestPt = nullptr;
                            float bestD = 1e30f;
                            for (const auto& sp : spawnPointsQ) {
                                float ddx = sp[0] - pq[0], ddy = sp[1] - pq[1];
                                float dd = ddx * ddx + ddy * ddy;
                                if (dd > 256.0f * 256.0f && dd < bestD) { bestD = dd; bestPt = &sp; }
                            }
                            if (bestPt) {
                                for (int a = 0; a < 3; a++) bot.posQ[a] = (*bestPt)[a];
                                bot.detourCount = 0;
                                printf("bot stuck - respawning closer\n");
                            }
                        }
                    }
                    for (int a = 0; a < 3; a++) bot.stuckPos[a] = bot.posQ[a];
                    bot.stuckTimer = 0.0f;
                }
                bot.attackCd -= dt;
                float dzBot = pq[2] - (bot.posQ[2] + 28.0f);
                float dist3 = sqrtf(dx * dx + dy * dy + dzBot * dzBot);
                if (dist2d < 48.0f && bot.attackCd <= 0.0f) {
                    bot.attackCd = 1.0f;
                    float mdmg = bot.type == 2 ? 20.0f : 10.0f;
                    playerHealth -= mdmg;
                    printf("bot melee hit you -%.0fhp (hp %.0f)\n", mdmg, playerHealth);
                } else if (bot.type != 0 && dist3 < 700.0f && bot.attackCd <= 0.0f && dist3 > 0.001f) {
                    float dirv[3] = {dx / dist3, dy / dist3, dzBot / dist3};
                    float tHit = rayVsBrushes(bot.posQ[0], bot.posQ[1], bot.posQ[2] + 40.0f,
                                              dirv[0], dirv[1], dirv[2], dist3);
                    if (tHit < 0) {
                        bot.attackCd = 1.5f;
                        bot.muzzleTimer = 0.06f;
                        float rdmg = bot.type == 2 ? 14.0f : 8.0f;
                        playerHealth -= rdmg;
                        tracers.push_back({{bot.posQ[0], bot.posQ[2] + 40.0f, -bot.posQ[1]},
                                           {pq[0], pq[2], -pq[1]}, 0.08f});
                        if (tracers.size() > 16) tracers.erase(tracers.begin());
                        printf("bot shot you -%.0fhp (hp %.0f)\n", rdmg, playerHealth);
                    } else {
                        bot.attackCd = 0.3f;
                    }
                }
            }
            if (playerHealth <= 0.0f) {
                printf("you died on wave %d - back to wave 1\n", waveNum);
                playerHealth = 100.0f;
                playerArmor = 0.0f;
                waveNum = 1;
                feetQ[0] = spawnOrgQ[0]; feetQ[1] = spawnOrgQ[1]; feetQ[2] = spawnOrgQ[2];
                velY = 0.0f;
                camPos = {feetQ[0], feetQ[2] + 44.0f, -feetQ[1]};
                spawnWave();
            } else if (!bots.empty()) {
                bool anyAlive = false;
                for (auto& b : bots) if (b.alive && !b.dead) { anyAlive = true; break; }
                if (!anyAlive) {
                    waveNum++;
                    playerHealth = fminf(100.0f, playerHealth + 25.0f);
                    printf("wave cleared -> wave %d (+25hp -> %d)\n", waveNum, (int)playerHealth);
                    spawnWave();
                }
            }
            moverDbgFrames++;
        }

        BMat4 proj = matPerspective(1.2f, 1280.0f / 720.0f, 1.0f, 3000.0f);
        BVec3 center{camPos.x + fwd.x, camPos.y + fwd.y, camPos.z + fwd.z};
        BMat4 vp = matMul(proj, matLookAt(camPos, center, BVec3{0, 1, 0}));
        glUniformMatrix4fv(glGetUniformLocation(prog, "uVP"), 1, GL_FALSE, vp.m);
        glUniform3f(glGetUniformLocation(prog, "uCamPos"), camPos.x, camPos.y, camPos.z);

        glViewport(0, 0, 1280, 720);
        if (getenv("BSPVIEW_WIREFRAME")) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        glClearColor(0.05f, 0.02f, 0.08f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glBindVertexArray(vao);
        int curModel = -1;
        for (const auto& d : draws) {
            if (d.modelIdx != curModel) {
                curModel = d.modelIdx;
                BMat4 mm = matIdentity();
                if (curModel > 0 && (size_t)curModel < modelOffsetQ.size()) {
                    const OrgQ& o = modelOffsetQ[curModel];
                    mm.m[12] = o.v[0]; mm.m[13] = o.v[2]; mm.m[14] = -o.v[1];
                }
                glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, mm.m);
            }
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, diffuseFor(d.shaderNum));
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D,
                          (d.lightmapNum >= 0 && (uint32_t)d.lightmapNum < lightmapTex.size())
                              ? lightmapTex[d.lightmapNum] : whiteTex);
            glDrawElements(GL_TRIANGLES, (GLsizei)d.indexCount, GL_UNSIGNED_INT,
                           (void*)(d.indexOffset * sizeof(uint32_t)));
        }
        if (showEntities) {
            float tNow = SDL_GetTicks() / 1000.0f;
            glBindVertexArray(cubeVAO);
            glUniform1f(uFlatMixLoc, 1.0f);
            for (const auto& e : entMarkers) {
                // Skip the marker for our own spawn (eye sits inside it)
                if (e.org[0] == spawnOrgQ[0] && e.org[1] == spawnOrgQ[1] && e.org[2] == spawnOrgQ[2])
                    continue;
                if (e.respawnTimer > 0.0f) continue; // consumed, awaiting respawn
                const std::string& cn = e.cn;
                BVec3 col{1, 1, 1};
                float sx = 28, sy = 22, sz = 28, floatH = 28;
                bool spin = true;
                if (cn.rfind("weapon_", 0) == 0) {
                    col = {1.0f, 0.8f, 0.2f};
                    sx = 36; sy = 24; sz = 36; floatH = 30;
                    if (cn.find("railgun") != std::string::npos) col = {0, 0.9f, 1};
                    else if (cn.find("rocket") != std::string::npos) col = {1, 0.5f, 0};
                    else if (cn.find("lightning") != std::string::npos) col = {0.5f, 0.7f, 1};
                    else if (cn.find("plasma") != std::string::npos) col = {1, 0.3f, 0.9f};
                    else if (cn.find("shotgun") != std::string::npos) col = {0.9f, 0.8f, 0.3f};
                    else if (cn.find("gauntlet") != std::string::npos) col = {0.7f, 0.7f, 0.7f};
                } else if (cn.find("item_health") != std::string::npos) {
                    col = {0.2f, 0.95f, 0.35f};
                } else if (cn.find("item_armor") != std::string::npos) {
                    col = {0.3f, 0.6f, 1.0f};
                    if (cn.find("shard") != std::string::npos) { sx = 18; sy = 18; sz = 18; }
                    else if (cn.find("combat") != std::string::npos) col = {1, 0.85f, 0.2f};
                    else if (cn.find("body") != std::string::npos) col = {1, 0.25f, 0.2f};
                } else if (cn.rfind("ammo_", 0) == 0) {
                    col = {1, 0.6f, 0.25f};
                    sx = 18; sy = 14; sz = 18; floatH = 20;
                } else if (cn.find("redflag") != std::string::npos) {
                    col = {1, 0.15f, 0.15f};
                    sx = 24; sy = 40; sz = 24; floatH = 40;
                } else if (cn.find("blueflag") != std::string::npos) {
                    col = {0.2f, 0.4f, 1};
                    sx = 24; sy = 40; sz = 24; floatH = 40;
                } else if (cn.rfind("info_player", 0) == 0 || cn.rfind("team_player", 0) == 0) {
                    col = {0.2f, 0.9f, 0.9f};
                    sx = 20; sy = 56; sz = 20; floatH = 28; spin = false;
                }
                float ang = spin ? tNow * 1.5f + e.org[0] * 0.01f : 0.0f;
                float ca = cosf(ang), sa = sinf(ang);
                BMat4 mm = matIdentity();
                mm.m[0] = ca * sx; mm.m[2] = -sa * sx;
                mm.m[5] = sy;
                mm.m[8] = sa * sz; mm.m[10] = ca * sz;
                mm.m[12] = e.org[0]; mm.m[13] = e.org[2] + floatH; mm.m[14] = -e.org[1];
                glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, mm.m);
                glUniform3f(uFlatColorLoc, col.x, col.y, col.z);
                glDrawArrays(GL_TRIANGLES, 0, 36);
            }
            glUniform1f(uFlatMixLoc, 0.0f);
            BMat4 ident = matIdentity();
            glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, ident.m);
        }
        if (!bots.empty()) {
            float plyQ[3];
            if (flyMode) { plyQ[0] = camPos.x; plyQ[1] = -camPos.z; plyQ[2] = camPos.y; }
            else { plyQ[0] = feetQ[0]; plyQ[1] = feetQ[1]; plyQ[2] = feetQ[2] + 28.0f; }
            float tNowR = SDL_GetTicks() / 1000.0f;
            if (md3Loaded) {
                // MD3 player models: per-part walk-frame cycling, textured.
                glUniform1f(uFlatMixLoc, 0.0f);
                for (size_t bi = 0; bi < bots.size(); bi++) {
                    const auto& bot = bots[bi];
                    if (!bot.alive) continue;
                    float yawB = atan2f(plyQ[1] - bot.posQ[1], plyQ[0] - bot.posQ[0]);
                    float ca = cosf(yawB), sa = sinf(yawB);
                    float sm = bot.scaleMul;
                    BMat4 mm = matIdentity();
                    mm.m[0] = ca * sm; mm.m[2] = -sa * sm;
                    mm.m[5] = sm;
                    mm.m[8] = sa * sm; mm.m[10] = ca * sm;
                    mm.m[12] = bot.posQ[0]; mm.m[13] = bot.posQ[2]; mm.m[14] = -bot.posQ[1];
                    glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, mm.m);
                    int upperFrame = 0;
                    for (size_t pi = 0; pi < md3Parts.size(); pi++) {
                        const auto& part = md3Parts[pi];
                        glBindVertexArray(part.vao);
                        int frame;
                        if (bot.dead) {
                            const DeathRange& dr = deathRanges[bot.deathKind];
                            float dur = dr.fps > 0 ? dr.num / dr.fps : 1.0f;
                            int di = (int)((dur - bot.deadTimer) * dr.fps);
                            if (di < 0) di = 0;
                            if (di >= dr.num) di = dr.num - 1;
                            frame = dr.first + di;
                        } else {
                            frame = part.walkFrames[(size_t)(tNowR * part.walkFps + bi * 2) % part.walkFrames.size()];
                        }
                        if (pi == 1) upperFrame = frame;
                        glActiveTexture(GL_TEXTURE1);
                        glBindTexture(GL_TEXTURE_2D, whiteTex);
                        for (const auto& sf : part.surfs) {
                            glActiveTexture(GL_TEXTURE0);
                            glBindTexture(GL_TEXTURE_2D, sf.tex ? sf.tex : whiteTex);
                            glDrawElementsBaseVertex(GL_TRIANGLES, (GLsizei)sf.indexCount, GL_UNSIGNED_INT,
                                                     (void*)(sf.indexOffset * sizeof(uint32_t)),
                                                     sf.baseVert + frame * sf.numVerts);
                        }
                    }
                    // Weapon attached via upper part's tag_weapon (frame-matched)
                    if (!bot.dead && weaponLoaded[bot.type] && upperFrame >= 0 &&
                        upperFrame < (int)md3Parts[1].weaponTags.size()) {
                        const auto& tg = md3Parts[1].weaponTags[upperFrame];
                        auto conv = [](const float a[3], float o[3]) { o[0] = a[0]; o[1] = a[2]; o[2] = -a[1]; };
                        float c0[3], c1[3], c2[3];
                        conv(tg.axisQ[0], c0); conv(tg.axisQ[1], c1); conv(tg.axisQ[2], c2);
                        BMat4 tm = matIdentity();
                        tm.m[0] = c0[0]; tm.m[1] = c0[1]; tm.m[2] = c0[2];
                        tm.m[4] = c1[0]; tm.m[5] = c1[1]; tm.m[6] = c1[2];
                        tm.m[8] = c2[0]; tm.m[9] = c2[1]; tm.m[10] = c2[2];
                        tm.m[12] = tg.originQ[0]; tm.m[13] = tg.originQ[2]; tm.m[14] = -tg.originQ[1];
                        BMat4 wm = matMul(mm, tm);
                        const Md3Part& wp = weaponParts[bot.type];
                        glBindVertexArray(wp.vao);
                        glActiveTexture(GL_TEXTURE1);
                        glBindTexture(GL_TEXTURE_2D, whiteTex);
                        for (const auto& sf : wp.surfs) {
                            glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, wm.m);
                            glActiveTexture(GL_TEXTURE0);
                            glBindTexture(GL_TEXTURE_2D, sf.tex ? sf.tex : whiteTex);
                            glDrawElementsBaseVertex(GL_TRIANGLES, (GLsizei)sf.indexCount, GL_UNSIGNED_INT,
                                                     (void*)(sf.indexOffset * sizeof(uint32_t)), sf.baseVert);
                        }

                    if (bot.muzzleTimer > 0.0f && flashLoaded[bot.type] && !wp.weaponTags.empty()) {
                        const auto& ftg = wp.weaponTags[0];
                        auto convF = [](const float a[3], float o[3]) { o[0] = a[0]; o[1] = a[2]; o[2] = -a[1]; };
                        float fc0[3], fc1[3], fc2[3];
                        convF(ftg.axisQ[0], fc0); convF(ftg.axisQ[1], fc1); convF(ftg.axisQ[2], fc2);
                        BMat4 ftm = matIdentity();
                        ftm.m[0] = fc0[0]; ftm.m[1] = fc0[1]; ftm.m[2] = fc0[2];
                        ftm.m[4] = fc1[0]; ftm.m[5] = fc1[1]; ftm.m[6] = fc1[2];
                        ftm.m[8] = fc2[0]; ftm.m[9] = fc2[1]; ftm.m[10] = fc2[2];
                        ftm.m[12] = ftg.originQ[0]; ftm.m[13] = ftg.originQ[2]; ftm.m[14] = -ftg.originQ[1];
                        BMat4 fm = matMul(wm, ftm);
                        const Md3Part& fp = flashParts[bot.type];
                        glBindVertexArray(fp.vao);
                        glUniform1f(uFlatMixLoc, 1.0f);
                        glUniform3f(uFlatColorLoc, 1.0f, 0.85f, 0.4f);
                        glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, fm.m);
                        for (const auto& sf : fp.surfs) {
                            glDrawElementsBaseVertex(GL_TRIANGLES, (GLsizei)sf.indexCount, GL_UNSIGNED_INT,
                                                     (void*)(sf.indexOffset * sizeof(uint32_t)), sf.baseVert);
                        }
                        glUniform1f(uFlatMixLoc, 0.0f);
                    }
                    }
                }
            } else {
                // Primitive humanoid bots (fallback when no MD3 found):
                // legs swing while moving, torso color by type, flash on hit.
                glBindVertexArray(cubeVAO);
                glUniform1f(uFlatMixLoc, 1.0f);
                for (size_t bi = 0; bi < bots.size(); bi++) {
                    const auto& bot = bots[bi];
                    if (!bot.alive) continue;
                    float yawB = atan2f(plyQ[1] - bot.posQ[1], plyQ[0] - bot.posQ[0]);
                    float ca = cosf(yawB), sa = sinf(yawB);
                    float sm = bot.scaleMul;
                    float swing = sinf(tNowR * 10.0f + (float)bi * 1.7f) * 6.0f;
                    bool flash = bot.flash > 0.0f;
                    BVec3 torsoCol = bot.type == 0 ? BVec3{0.85f, 0.45f, 0.1f}
                                   : bot.type == 2 ? BVec3{0.45f, 0.2f, 0.55f}
                                                   : BVec3{0.7f, 0.15f, 0.1f};
                    if (flash) torsoCol = {1.0f, 0.35f, 0.25f};
                    struct Part { float ox, oy, oz, sx, sy, sz; BVec3 col; };
                    const Part parts[5] = {
                        { swing, 13,  8, 10, 26, 12, {0.25f, 0.12f, 0.12f}},
                        {-swing, 13, -8, 10, 26, 12, {0.25f, 0.12f, 0.12f}},
                        {0, 39, 0, 22, 26, 18, torsoCol},
                        {0, 56, 0, 16, 16, 16, {0.8f, 0.65f, 0.5f}},
                        {18, 42, 12, 26, 9, 9, {0.15f, 0.15f, 0.15f}},
                    };
                    for (const auto& pt : parts) {
                        float ox = pt.ox * sm, oy = pt.oy * sm, oz = pt.oz * sm;
                        BMat4 mm = matIdentity();
                        mm.m[0] = ca * pt.sx * sm; mm.m[2] = -sa * pt.sx * sm;
                        mm.m[5] = pt.sy * sm;
                        mm.m[8] = sa * pt.sz * sm; mm.m[10] = ca * pt.sz * sm;
                        mm.m[12] = bot.posQ[0] + ca * ox + sa * oz;
                        mm.m[13] = bot.posQ[2] + oy;
                        mm.m[14] = -bot.posQ[1] - sa * ox + ca * oz;
                        glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, mm.m);
                        glUniform3f(uFlatColorLoc, pt.col.x, pt.col.y, pt.col.z);
                        glDrawArrays(GL_TRIANGLES, 0, 36);
                    }
                }
            }
            glUniform1f(uFlatMixLoc, 0.0f);
            BMat4 ident = matIdentity();
            glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, ident.m);
        }
        if (!tracers.empty()) {
            std::vector<float> tv;
            tv.reserve(tracers.size() * 12);
            for (const auto& tr : tracers) {
                tv.push_back(tr.from[0]); tv.push_back(tr.from[1]); tv.push_back(tr.from[2]);
                tv.push_back(0); tv.push_back(1); tv.push_back(0);
                tv.push_back(tr.to[0]); tv.push_back(tr.to[1]); tv.push_back(tr.to[2]);
                tv.push_back(0); tv.push_back(1); tv.push_back(0);
            }
            glBindBuffer(GL_ARRAY_BUFFER, tracerVBO);
            glBufferSubData(GL_ARRAY_BUFFER, 0, tv.size() * sizeof(float), tv.data());
            glBindVertexArray(tracerVAO);
            glUniform1f(uFlatMixLoc, 1.0f);
            glUniform3f(uFlatColorLoc, 1.0f, 0.9f, 0.3f);
            BMat4 ident = matIdentity();
            glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, ident.m);
            glDrawArrays(GL_LINES, 0, (GLsizei)(tv.size() / 6));
            glUniform1f(uFlatMixLoc, 0.0f);
        }
        if (!getenv("BSPVIEW_OVERVIEW")) {
            // Player weapon viewmodel: camera-attached MD3 (by pickup weapon)
            int widx = 1; // railgun default
            if (currentWeapon.find("rocket") != std::string::npos) widx = 2;
            else if (currentWeapon.find("gauntlet") != std::string::npos) widx = 0;
            if (weaponLoaded[widx]) {
                BVec3 rightV = vnorm(vcross(fwd, BVec3{0, 1, 0}));
                BVec3 upV = vcross(rightV, fwd);
                float tNowV = SDL_GetTicks() / 1000.0f;
                float bobUp = sinf(tNowV * 7.0f) * 0.15f;
                float fwdDist = 38.0f - viewKick * 5.0f;
                float rightDist = 20.0f;
                float upDist = -15.0f + bobUp + viewKick * 1.5f;
                BVec3 vpos{camPos.x + fwd.x * fwdDist + rightV.x * rightDist + upV.x * upDist,
                           camPos.y + fwd.y * fwdDist + rightV.y * rightDist + upV.y * upDist,
                           camPos.z + fwd.z * fwdDist + rightV.z * rightDist + upV.z * upDist};
                BMat4 vm = matIdentity();
                vm.m[0] = rightV.x; vm.m[1] = rightV.y; vm.m[2] = rightV.z;
                vm.m[4] = upV.x; vm.m[5] = upV.y; vm.m[6] = upV.z;
                vm.m[8] = -fwd.x; vm.m[9] = -fwd.y; vm.m[10] = -fwd.z;
                vm.m[12] = vpos.x; vm.m[13] = vpos.y; vm.m[14] = vpos.z;
                const Md3Part& wp = weaponParts[widx];
                glBindVertexArray(wp.vao);
                glUniform1f(uFlatMixLoc, 0.0f);
                glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, vm.m);
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, whiteTex);
                for (const auto& sf : wp.surfs) {
                    glActiveTexture(GL_TEXTURE0);
                    glBindTexture(GL_TEXTURE_2D, sf.tex ? sf.tex : whiteTex);
                    glDrawElementsBaseVertex(GL_TRIANGLES, (GLsizei)sf.indexCount, GL_UNSIGNED_INT,
                                             (void*)(sf.indexOffset * sizeof(uint32_t)), sf.baseVert);
                }
                if (playerFlashTimer > 0.0f && flashLoaded[widx] && !wp.weaponTags.empty()) {
                    const auto& ftg = wp.weaponTags[0];
                    auto convV = [](const float a[3], float o[3]) { o[0] = a[0]; o[1] = a[2]; o[2] = -a[1]; };
                    float fc0[3], fc1[3], fc2[3];
                    convV(ftg.axisQ[0], fc0); convV(ftg.axisQ[1], fc1); convV(ftg.axisQ[2], fc2);
                    BMat4 ftm = matIdentity();
                    ftm.m[0] = fc0[0]; ftm.m[1] = fc0[1]; ftm.m[2] = fc0[2];
                    ftm.m[4] = fc1[0]; ftm.m[5] = fc1[1]; ftm.m[6] = fc1[2];
                    ftm.m[8] = fc2[0]; ftm.m[9] = fc2[1]; ftm.m[10] = fc2[2];
                    ftm.m[12] = ftg.originQ[0]; ftm.m[13] = ftg.originQ[2]; ftm.m[14] = -ftg.originQ[1];
                    BMat4 fm = matMul(vm, ftm);
                    const Md3Part& fp = flashParts[widx];
                    glBindVertexArray(fp.vao);
                    glUniform1f(uFlatMixLoc, 1.0f);
                    glUniform3f(uFlatColorLoc, 1.0f, 0.85f, 0.4f);
                    glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, fm.m);
                    for (const auto& sf : fp.surfs) {
                        glDrawElementsBaseVertex(GL_TRIANGLES, (GLsizei)sf.indexCount, GL_UNSIGNED_INT,
                                                 (void*)(sf.indexOffset * sizeof(uint32_t)), sf.baseVert);
                    }
                    glUniform1f(uFlatMixLoc, 0.0f);
                }
                BMat4 ident = matIdentity();
                glUniformMatrix4fv(uModelLoc, 1, GL_FALSE, ident.m);
            }
        }
        SDL_GL_SwapWindow(win);
    }
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    int foundTex = 0;
    for (auto& kv : diffuseCache) if (kv.second != whiteTex) foundTex++;
    printf("textures resolved: %d/%zu shaders used\n", foundTex, diffuseCache.size());
    return 0;
}
