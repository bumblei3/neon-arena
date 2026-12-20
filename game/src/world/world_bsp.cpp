// world_bsp.cpp - BSP46 world parse/render/collision + explore mode.
// Adapted from tools/src/bsp_view.cpp (stages 0b/1a): surface build
// (planar + patch tessellation, diffuse + lightmap), CONTENTS_SOLID
// brush collision with box-corner sampling, axis-separated walking.
#include "world/world_bsp.h"
#include "render/md3.h"
#include <cstdlib>
#include "vendor/stb_image.h" // declarations only; stb_image_impl.cpp provides the implementation
#include <GL/glew.h>
#include "render/gl_loader.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <unordered_map>
#include <zlib.h>

namespace {

uint32_t rd32(const unsigned char* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
uint16_t rd16(const unsigned char* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
int32_t rdi32(const unsigned char* p) { return (int32_t)rd32(p); }
float rdf32(const unsigned char* p) { float f; memcpy(&f, p, 4); return f; }

std::vector<unsigned char> readFileBytes(const std::string& path) {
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

std::string lowerStr(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
    return s;
}
bool endsWithStr(const std::string& s, const char* suf) {
    size_t n = strlen(suf);
    return s.size() >= n && s.compare(s.size() - n, n, suf) == 0;
}

// Minimal PK3 (zip) reader (same approach as md3.cpp / bsp_view.cpp).
struct ZipEntry {
    std::string name;
    uint16_t method = 0;
    uint32_t compSize = 0, uncompSize = 0, localOffset = 0;
};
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
        if (e.compSize == 0xFFFFFFFFu) return false;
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
    std::vector<unsigned char> bytes;
    std::vector<ZipEntry> entries;
    bool loaded = false;
};
std::map<std::string, Pk3>& pk3cache() {
    static std::map<std::string, Pk3> cache;
    return cache;
}
Pk3* loadPk3(const std::string& path) {
    auto& cache = pk3cache();
    auto it = cache.find(path);
    if (it != cache.end()) return &it->second;
    Pk3 pk;
    pk.bytes = readFileBytes(path);
    pk.loaded = !pk.bytes.empty() && listZip(pk.bytes, pk.entries);
    auto res = cache.emplace(path, std::move(pk));
    return &res.first->second;
}
bool findEntry(const std::vector<std::string>& pk3paths, const std::string& want,
               std::vector<unsigned char>& out) {
    // Index per pk3 list: lower-case entry name -> the first pk3 (in list
    // order) that has it. Scanning every entry of every pk3 per lookup
    // took ~25 ms a map texture (three extensions tried), loaded the
    // first time it came into view: a hitch in play.
    struct Hit { Pk3* pk; size_t entry; };
    static std::map<std::vector<std::string>, std::unordered_map<std::string, Hit>> indexes;
    auto it = indexes.find(pk3paths);
    if (it == indexes.end()) {
        std::unordered_map<std::string, Hit> idx;
        for (const auto& path : pk3paths) {
            Pk3* pk = loadPk3(path);
            if (!pk->loaded) continue;
            for (size_t i = 0; i < pk->entries.size(); i++) idx.emplace(lowerStr(pk->entries[i].name), Hit{pk, i});
        }
        it = indexes.emplace(pk3paths, std::move(idx)).first;
    }
    auto h = it->second.find(lowerStr(want));
    if (h == it->second.end()) return false;
    return extractZip(h->second.pk->bytes, h->second.pk->entries[h->second.entry], out);
}

// Subdivisions per side of each 3x3 patch piece (Q3's r_subdivisions
// picks them by curvature; a fixed level looks the same at game range).
constexpr int kPatchLevel = 8;

// Collision tessellation of patches: like Q3's clip model, each
// direction of a patch gets as many subdivisions per piece as its most
// curved row or column needs to stay within kPatchCollisionTolQ of the
// curve (a flat patch is two triangles per piece), at most
// kPatchCollisionMax. One count for the whole patch, so neighbouring
// pieces share their edge points and leave no gaps.
constexpr float kPatchCollisionTolQ = 2.0f;
constexpr int kPatchCollisionMax = 8;

// Collision triangles (9 floats each, Q3 units) of a w x h patch whose
// control points are raw 44-byte vertex records; degenerate ones (pieces
// where control points meet) are left out.
void tessellatePatchQ(const unsigned char* verts, uint32_t first, int w, int h,
                      std::vector<float>& tris) {
    auto cp = [&](int x, int y, float out[3]) {
        const unsigned char* v = verts + ((size_t)first + (size_t)y * w + x) * 44;
        for (int a = 0; a < 3; a++) out[a] = rdf32(v + a * 4);
    };
    // A quadratic Bezier's midpoint is |p0 - 2 p1 + p2| / 4 off its
    // chord; n chords per piece cut that by n^2.
    auto levelFor = [&](bool alongX) {
        float dev = 0.0f;
        const int outer = alongX ? h : w, inner = alongX ? w : h;
        for (int o = 0; o < outer; o++)
            for (int i = 0; i + 2 < inner; i += 2) {
                float p[3][3];
                for (int k = 0; k < 3; k++) alongX ? cp(i + k, o, p[k]) : cp(o, i + k, p[k]);
                float d2 = 0.0f;
                for (int a = 0; a < 3; a++) {
                    const float m = (p[0][a] - 2.0f * p[1][a] + p[2][a]) * 0.25f;
                    d2 += m * m;
                }
                dev = std::max(dev, std::sqrt(d2));
            }
        return std::clamp((int)std::ceil(std::sqrt(dev / kPatchCollisionTolQ)), 1, kPatchCollisionMax);
    };
    const int lu = levelFor(true), lv = levelFor(false);
    auto basis = [](float t, float b[3]) {
        b[0] = (1.0f - t) * (1.0f - t);
        b[1] = 2.0f * t * (1.0f - t);
        b[2] = t * t;
    };
    std::vector<float> pts((size_t)(lu + 1) * (lv + 1) * 3);
    for (int py = 0; py + 2 < h; py += 2) {
        for (int px = 0; px + 2 < w; px += 2) {
            float ctl[3][3][3];
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < 3; c++) cp(px + c, py + r, ctl[r][c]);
            for (int j = 0; j <= lv; j++) {
                float bv[3];
                basis((float)j / lv, bv);
                for (int i = 0; i <= lu; i++) {
                    float bu[3];
                    basis((float)i / lu, bu);
                    float* out = &pts[((size_t)j * (lu + 1) + i) * 3];
                    out[0] = out[1] = out[2] = 0.0f;
                    for (int r = 0; r < 3; r++)
                        for (int c = 0; c < 3; c++)
                            for (int a = 0; a < 3; a++) out[a] += ctl[r][c][a] * bv[r] * bu[c];
                }
            }
            auto tri = [&](int a, int b, int c) {
                const float* p[3] = {&pts[(size_t)a * 3], &pts[(size_t)b * 3], &pts[(size_t)c * 3]};
                const float e1[3] = {p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2]};
                const float e2[3] = {p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2]};
                const float cx = e1[1] * e2[2] - e1[2] * e2[1], cy = e1[2] * e2[0] - e1[0] * e2[2],
                            cz = e1[0] * e2[1] - e1[1] * e2[0];
                if (cx * cx + cy * cy + cz * cz < 1e-4f) return;  // area under 0.005
                for (int k = 0; k < 3; k++) tris.insert(tris.end(), p[k], p[k] + 3);
            };
            const int row = lu + 1;
            for (int j = 0; j < lv; j++)
                for (int i = 0; i < lu; i++) {
                    const int a = j * row + i, b = a + 1, c = a + row, e = c + 1;
                    tri(a, b, c);
                    tri(b, e, c);
                }
        }
    }
}

// MST_PATCH: a grid of w x h control points (both odd) is
// ((w-1)/2) x ((h-1)/2) biquadratic Bezier pieces. Each piece's
// (level+1)^2 points are appended to verts (10 floats each, every
// attribute interpolated, normal renormalised) and its triangles to idx.
void tessellatePatch(std::vector<float>& verts, uint32_t first, int w, int h, int level,
                     std::vector<uint32_t>& idx) {
    auto basis = [](float t, float b[3]) {
        b[0] = (1.0f - t) * (1.0f - t);
        b[1] = 2.0f * t * (1.0f - t);
        b[2] = t * t;
    };
    for (int py = 0; py + 2 < h; py += 2) {
        for (int px = 0; px + 2 < w; px += 2) {
            const uint32_t base = (uint32_t)(verts.size() / 10);
            for (int j = 0; j <= level; j++) {
                float bv[3];
                basis((float)j / level, bv);
                for (int i = 0; i <= level; i++) {
                    float bu[3];
                    basis((float)i / level, bu);
                    float out[10] = {0};
                    for (int r = 0; r < 3; r++)
                        for (int c = 0; c < 3; c++) {
                            const size_t cp = ((size_t)first + (size_t)(py + r) * w + (px + c)) * 10;
                            const float k = bv[r] * bu[c];
                            for (int a = 0; a < 10; a++) out[a] += verts[cp + a] * k;
                        }
                    const float nl = std::sqrt(out[3] * out[3] + out[4] * out[4] + out[5] * out[5]);
                    if (nl > 1e-6f)
                        for (int a = 3; a < 6; a++) out[a] /= nl;
                    verts.insert(verts.end(), out, out + 10);
                }
            }
            const uint32_t row = (uint32_t)level + 1;
            for (int j = 0; j < level; j++)
                for (int i = 0; i < level; i++) {
                    const uint32_t a = base + (uint32_t)j * row + (uint32_t)i;
                    const uint32_t b = a + 1, c = a + row, e = c + 1;
                    idx.push_back(a); idx.push_back(b); idx.push_back(c);
                    idx.push_back(b); idx.push_back(e); idx.push_back(c);
                }
        }
    }
}

// Quoted entity value for "key" inside a {} block ("" when absent).
std::string entValue(const std::string& block, const char* key) {
    std::string pat = std::string("\"") + key + "\"";
    size_t k = block.find(pat);
    if (k == std::string::npos) return "";
    size_t a1 = block.find('"', k + pat.size());
    if (a1 == std::string::npos) return "";
    size_t a2 = block.find('"', a1 + 1);
    if (a2 == std::string::npos) return "";
    return block.substr(a1 + 1, a2 - a1 - 1);
}

// All "key" "value" pairs of an entity block, in order.
std::vector<std::pair<std::string, std::string>> entKeys(const std::string& block) {
    std::vector<std::pair<std::string, std::string>> out;
    std::vector<std::string> strs;
    size_t pos = 0;
    while (true) {
        size_t a = block.find('"', pos);
        if (a == std::string::npos) break;
        size_t b = block.find('"', a + 1);
        if (b == std::string::npos) break;
        strs.push_back(block.substr(a + 1, b - a - 1));
        pos = b + 1;
    }
    for (size_t i = 0; i + 1 < strs.size(); i += 2) out.push_back({strs[i], strs[i + 1]});
    return out;
}

// Whether the OA game spawns this entity in free-for-all (g_spawn.c:
// "notfree", "gametype" / "!gametype" lists matched by substring).
bool spawnsInFfa(const std::string& block) {
    if (atoi(entValue(block, "notfree").c_str()) != 0) return false;
    const std::string only = entValue(block, "gametype");
    if (!only.empty() && only.find("ffa") == std::string::npos) return false;
    const std::string not_ = entValue(block, "!gametype");
    if (!not_.empty() && not_.find("ffa") != std::string::npos) return false;
    return true;
}

const char* kVertSrc = R"(
    #version 430 core
    layout(location = 0) in vec3 aPos;
    layout(location = 1) in vec3 aNormal;
    layout(location = 2) in vec2 aST;
    layout(location = 3) in vec2 aLM;
    uniform mat4 uProj;
    uniform mat4 uView;
    uniform mat4 uModel;
    uniform vec3 uCamPos;
    out vec2 vST;
    out vec2 vLM;
    out vec3 vNormal;
    out float vDist;
    out vec3 vWorld;
    void main() {
        vST = aST;
        vLM = aLM; // v46 drawverts already store normalized lm uv
        vec3 wp = (uModel * vec4(aPos, 1.0)).xyz;
        vNormal = mat3(uModel) * aNormal;
        vDist = length(wp - uCamPos);
        vWorld = wp;
        gl_Position = uProj * uView * vec4(wp, 1.0);
    }
)";
const char* kFragSrc = R"(
    #version 430 core
    in vec2 vST;
    in vec2 vLM;
    in vec3 vNormal;
    in float vDist;
    in vec3 vWorld;
    uniform sampler2D uDiffuse;
    uniform sampler2D uLightmap;
    uniform int uLinearOut; // 1: game pipeline applies tonemap + gamma
    uniform float uNeon;    // 0: textures as shipped, 1: neon look
    uniform float uTime;
    uniform int uLiquid;    // 0 solid, 1 water, 2 slime, 3 lava
    out vec4 frag;
    void main() {
        vec3 diff = texture(uDiffuse, vST).rgb;
        vec3 lm = texture(uLightmap, vLM).rgb;
        vec3 n = normalize(vNormal);
        vec3 lightDir = normalize(vec3(0.45, 0.8, 0.35));
        float ndl = max(dot(n, lightDir), 0.0);
        vec3 col = diff * lm * (0.40 + 0.60 * ndl);
        if (uNeon > 0.0) {
            // Neon look: Q3-style lightmap overbright (x2), textures pulled
            // toward a cool blue-violet, and an emissive 64-unit grid (cyan
            // on floors, magenta on walls) bright enough to bloom.
            float l = dot(diff, vec3(0.299, 0.587, 0.114));
            vec3 cool = mix(vec3(0.10, 0.11, 0.22), vec3(0.62, 0.66, 0.95), l);
            // Lift dark lightmaps a lot, bright ones little (sqrt), then a
            // soft shoulder keeps the base under ~1 so only the grid blooms
            // (a flat x3 overbright blew bright outdoor maps out to white).
            vec3 surf = mix(diff, cool, 0.7) * sqrt(lm) * (0.5 + 0.5 * ndl);
            surf = surf / (1.0 + surf) * 1.05 + cool * 0.02;
            vec3 an = abs(n);
            bool floorLike = an.y > 0.7;
            vec2 uv = (floorLike ? vWorld.xz : (an.x > an.z ? vWorld.zy : vWorld.xy)) / 64.0;
            vec2 fw = max(fwidth(uv), vec2(1e-4));
            vec2 g = abs(fract(uv - 0.5) - 0.5) / fw;
            float line = 1.0 - min(min(g.x, g.y), 1.0);
            // fade the grid out where a cell shrinks below ~8 px: dense
            // far grids turned into a blooming shimmer
            line *= clamp(1.0 - max(fw.x, fw.y) * 8.0, 0.0, 1.0);
            vec3 lineCol = floorLike ? vec3(0.0, 0.85, 1.0) : vec3(1.0, 0.15, 0.75);
            float fade = 1.0 - smoothstep(400.0, 1600.0, vDist);
            float pulse = 0.85 + 0.15 * sin(uTime * 2.0 + vWorld.y * 0.01);
            surf += lineCol * line * fade * pulse * 1.8;
            col = mix(col, surf, uNeon);
        }
        float alpha = 1.0;
        if (uLiquid > 0) {
            // Liquids: a see-through tint (lava nearly opaque and glowing)
            // with drifting bright ripple bands, so a pool never reads as
            // floor.
            vec3 base = uLiquid == 3 ? vec3(1.5, 0.40, 0.06)
                      : uLiquid == 2 ? vec3(0.30, 0.95, 0.10) : vec3(0.04, 0.35, 0.65);
            vec3 band = uLiquid == 3 ? vec3(2.2, 1.1, 0.25)
                      : uLiquid == 2 ? vec3(0.7, 2.0, 0.3) : vec3(0.25, 1.4, 2.0);
            vec2 p = vWorld.xz / 48.0;
            float w = sin(p.x * 2.1 + uTime * 0.9) + sin(p.y * 1.7 - uTime * 0.7) +
                      0.5 * sin((p.x - p.y) * 3.3 + uTime * 1.6);
            float r = abs(fract(w * 0.75) - 0.5) * 2.0;
            float rw = max(fwidth(w * 0.75) * 2.0, 0.02);
            float ripple = smoothstep(1.0 - rw * 2.0, 1.0, r);
            float fade = 1.0 - smoothstep(400.0, 1600.0, vDist);
            col = mix(diff * lm, base, 0.8) + band * ripple * 0.7 * fade;
            alpha = uLiquid == 3 ? 0.95 : uLiquid == 2 ? 0.8 : 0.55;
        }
        if (uLinearOut == 0) col = pow(col, vec3(1.0 / 2.2));
        vec3 fogColor = vec3(0.05, 0.02, 0.08);
        col = mix(col, fogColor, smoothstep(900.0, 3200.0, vDist));
        frag = vec4(col, alpha);
    }
)";

GLuint compileShaderW(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        fprintf(stderr, "world_bsp shader compile failed: %s\n", log);
    }
    return s;
}

} // namespace

std::vector<std::string> siblingPk3Paths(const std::string& bspFile) {
    std::vector<std::string> out;
    std::string dir = ".";
    size_t slash = bspFile.find_last_of('/');
    if (slash != std::string::npos) dir = bspFile.substr(0, slash);
    std::vector<std::string> names;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        std::string p = entry.path().string();
        if (endsWithStr(p, ".pk3")) names.push_back(p);
    }
    std::sort(names.begin(), names.end());
    out.insert(out.end(), names.begin(), names.end());
    return out;
}

bool WorldBsp::parse(const std::vector<unsigned char>& bsp, BspData& out, std::string& error) {
    if (bsp.size() < 8 + 17 * 8 || memcmp(bsp.data(), "IBSP", 4) != 0) {
        error = "not a BSP file";
        return false;
    }
    if (rdi32(&bsp[4]) != 46) {
        error = "only BSP v46 (OpenArena) supported";
        return false;
    }
    uint32_t lumpOfs[17], lumpLen[17];
    for (int i = 0; i < 17; i++) {
        lumpOfs[i] = rd32(&bsp[8 + i * 8]);
        lumpLen[i] = rd32(&bsp[8 + i * 8 + 4]);
        if (lumpLen[i] > 0 && (size_t)lumpOfs[i] + lumpLen[i] > bsp.size()) {
            error = "lump out of bounds";
            return false;
        }
    }
    auto lumpPtr = [&](int i) -> const unsigned char* { return &bsp[lumpOfs[i]]; };

    BspData tmp;
    // Shaders (72-byte records, 64-byte name)
    for (uint32_t o = 0; o + 72 <= lumpLen[1]; o += 72) {
        const char* nm = (const char*)lumpPtr(1) + o;
        tmp.shaderNames.emplace_back(nm, strnlen(nm, 64));
        tmp.shaderContents.push_back(rdi32(lumpPtr(1) + o + 68));
    }

    // Entities: spawn points (priority pick), all info_player* points,
    // and submodel entity origins ("model" "*N").
    {
        std::string ents((const char*)lumpPtr(0), lumpLen[0]);
        const char* spawnClasses[] = {"info_player_start", "info_player_deathmatch",
                                      "team_player_start", "team_player_deathmatch"};
        int chosenRank = 99;
        size_t pos = 0;
        while (true) {
            size_t bs = ents.find('{', pos);
            if (bs == std::string::npos) break;
            size_t be = ents.find('}', bs);
            if (be == std::string::npos) break;
            std::string block = ents.substr(bs, be - bs);
            pos = be + 1;
            std::string cn = entValue(block, "classname");
            if (cn.empty()) continue;
            float org[3] = {0, 0, 0};
            std::string orgStr = entValue(block, "origin");
            if (!orgStr.empty()) sscanf(orgStr.c_str(), "%f %f %f", &org[0], &org[1], &org[2]);
            if (cn.rfind("info_player", 0) == 0)
                tmp.spawnPointsQ.push_back({org[0], org[1], org[2]});
            if (cn == "team_CTF_redspawn" || cn == "team_CTF_bluespawn" ||
                cn == "team_CTF_redplayer" || cn == "team_CTF_blueplayer")
                tmp.teamSpawnPointsQ.push_back({org[0], org[1], org[2]});
            if ((cn.rfind("item_", 0) == 0 || cn.rfind("weapon_", 0) == 0) &&
                entValue(block, "notfree") != "1") {
                BspData::ItemSpawn is;
                is.classname = cn;
                for (int a = 0; a < 3; a++) is.originQ[a] = org[a];
                is.suspended = (atoi(entValue(block, "spawnflags").c_str()) & 1) != 0;
                tmp.itemSpawns.push_back(is);
            }
            for (int r = 0; r < 4; r++) {
                if (cn == spawnClasses[r] && r < chosenRank) {
                    chosenRank = r;
                    tmp.hasSpawn = true;
                    for (int a = 0; a < 3; a++) tmp.spawnOrgQ[a] = org[a];
                    tmp.spawnYawDeg = (float)atof(entValue(block, "angle").c_str());
                }
        }
    }
    }

    const uint32_t vertCount = lumpLen[10] / 44;
    const uint32_t indexCount = lumpLen[11] / 4;
    const uint32_t surfaceCount = lumpLen[13] / 104;
    if (vertCount == 0 || surfaceCount == 0) {
        error = "empty world geometry";
        return false;
    }
    const uint32_t* indices = (const uint32_t*)lumpPtr(11);
    tmp.lightmapCount = (int)(lumpLen[14] / (128 * 128 * 3));
    if (tmp.lightmapCount > 0)
        tmp.lightmapData.assign(lumpPtr(14), lumpPtr(14) + (size_t)tmp.lightmapCount * 128 * 128 * 3);

    // Submodels (lump 7, 40-byte records): surface/brush ranges.
    std::vector<int> surfModel(surfaceCount, 0);
    std::vector<int> brushModel;
    {
        uint32_t nModels = lumpLen[7] / 40;
        brushModel.assign(lumpLen[8] / 12, 0);
        tmp.modelOffsetsQ.assign(nModels, {0, 0, 0});
        for (uint32_t mi = 0; mi < nModels; mi++) {
            const unsigned char* m = lumpPtr(7) + mi * 40;
            int firstSurface = rdi32(m + 24), numSurfaces = rdi32(m + 28);
            int firstBrush = rdi32(m + 32), numBrushes = rdi32(m + 36);
            for (int i = firstSurface; i < firstSurface + numSurfaces && i >= 0 && (uint32_t)i < surfaceCount; i++)
                surfModel[i] = (int)mi;
            for (int i = firstBrush; i < firstBrush + numBrushes && i >= 0 && (uint32_t)i < brushModel.size(); i++)
                brushModel[i] = (int)mi;
        }
        // Entity model origins (second entity scan, cheap and local).
        std::string ents((const char*)lumpPtr(0), lumpLen[0]);
        size_t pos = 0;
        while (true) {
            size_t bs = ents.find('{', pos);
            if (bs == std::string::npos) break;
            size_t be = ents.find('}', bs);
            if (be == std::string::npos) break;
            std::string block = ents.substr(bs, be - bs);
            pos = be + 1;
            std::string modelStr = entValue(block, "model");
            int mi = -1;
            if (modelStr.size() > 1 && modelStr[0] == '*') {
                mi = atoi(modelStr.c_str() + 1);
                if (mi <= 0 || (size_t)mi >= tmp.modelOffsetsQ.size()) mi = -1;
            }
            const std::string cls = entValue(block, "classname");
            const bool brushEnt = cls == "func_door" || cls == "func_plat" ||
                                  cls == "func_button" || cls == "func_static" ||
                                  cls == "func_bobbing" || cls == "func_train" ||
                                  cls == "func_rotating" || cls == "trigger_multiple";
            const bool spawns = spawnsInFfa(block);
            if (mi > 0 && !spawns) tmp.unspawnedModels.push_back(mi);
            if ((brushEnt && mi > 0) || cls == "trigger_relay" || cls == "path_corner") {
                if (spawns) {
                    BspData::MoverEntity me;
                    me.classname = cls;
                    me.keys = entKeys(block);
                    me.model = mi;
                    if (mi > 0) {
                        const unsigned char* m = lumpPtr(7) + (size_t)mi * 40;
                        for (int a = 0; a < 3; a++) {
                            me.minsQ[a] = rdf32(m + a * 4);
                            me.maxsQ[a] = rdf32(m + 12 + a * 4);
                        }
                    }
                    tmp.moverEntities.push_back(std::move(me));
                }
            }
            if (mi <= 0) continue;
            float o3[3] = {0, 0, 0};
            std::string orgStr = entValue(block, "origin");
            if (!orgStr.empty()) sscanf(orgStr.c_str(), "%f %f %f", &o3[0], &o3[1], &o3[2]);
            tmp.modelOffsetsQ[mi] = {o3[0], o3[1], o3[2]};
        }

        // Teleporters and jump pads: trigger_teleport / trigger_push
        // "model" "*N" + "target" -> the entity with that "targetname"
        // (third scan; needs the model bounds above). Triggers without a
        // model or a known target are skipped.
        struct Dest { float org[3]; float yaw; };
        std::vector<std::pair<std::string, Dest>> dests;
        struct Trig { int model; std::string target; bool push; };
        std::vector<Trig> trigs;
        pos = 0;
        while (true) {
            size_t bs = ents.find('{', pos);
            if (bs == std::string::npos) break;
            size_t be = ents.find('}', bs);
            if (be == std::string::npos) break;
            std::string block = ents.substr(bs, be - bs);
            pos = be + 1;
            std::string tn = entValue(block, "targetname");
            if (!tn.empty()) {
                Dest d{{0, 0, 0}, 0.0f};
                std::string orgStr = entValue(block, "origin");
                if (!orgStr.empty()) sscanf(orgStr.c_str(), "%f %f %f", &d.org[0], &d.org[1], &d.org[2]);
                std::string ang = entValue(block, "angle");
                std::string angs = entValue(block, "angles");  // "pitch yaw roll"
                if (!ang.empty()) d.yaw = (float)atof(ang.c_str());
                else if (!angs.empty()) { float p = 0, y = 0; sscanf(angs.c_str(), "%f %f", &p, &y); d.yaw = y; }
                dests.push_back({tn, d});
            }
            const std::string cls = entValue(block, "classname");
            if (cls == "trigger_hurt") {
                const std::string modelStr = entValue(block, "model");
                const int flags = atoi(entValue(block, "spawnflags").c_str());
                const int mi = modelStr.size() > 1 && modelStr[0] == '*' ? atoi(modelStr.c_str() + 1) : 0;
                if (mi > 0 && (uint32_t)mi < nModels && !(flags & 1)) {  // 1: START_OFF
                    const unsigned char* m = lumpPtr(7) + (size_t)mi * 40;
                    const auto& off = tmp.modelOffsetsQ[(size_t)mi];
                    BspData::HurtZone hz;
                    for (int a = 0; a < 3; a++) {
                        hz.minsQ[a] = rdf32(m + a * 4) + off[a];
                        hz.maxsQ[a] = rdf32(m + 12 + a * 4) + off[a];
                    }
                    const std::string dmg = entValue(block, "dmg");
                    hz.dmg = dmg.empty() ? 5 : atoi(dmg.c_str());  // Q3 default 5
                    hz.slow = (flags & 16) != 0;
                    tmp.hurtZones.push_back(hz);
                }
            }
            if (cls == "trigger_teleport" || cls == "trigger_push") {
                std::string modelStr = entValue(block, "model");
                std::string target = entValue(block, "target");
                if (modelStr.size() > 1 && modelStr[0] == '*' && !target.empty())
                    trigs.push_back({atoi(modelStr.c_str() + 1), target, cls == "trigger_push"});
            }
        }
        for (const Trig& t : trigs) {
            if (t.model <= 0 || (uint32_t)t.model >= nModels) continue;
            const Dest* dest = nullptr;
            for (const auto& d : dests) if (d.first == t.target) { dest = &d.second; break; }
            if (!dest) continue;
            const unsigned char* m = lumpPtr(7) + (size_t)t.model * 40;
            const auto& moff = tmp.modelOffsetsQ[(size_t)t.model];
            if (t.push) {
                BspData::JumpPad jp;
                for (int a = 0; a < 3; a++) {
                    jp.minsQ[a] = rdf32(m + a * 4) + moff[a];
                    jp.maxsQ[a] = rdf32(m + 12 + a * 4) + moff[a];
                    jp.targetQ[a] = dest->org[a];
                }
                tmp.jumpPads.push_back(jp);
                continue;
            }
            BspData::Teleporter tp;
            const auto& off = tmp.modelOffsetsQ[(size_t)t.model];
            for (int a = 0; a < 3; a++) {
                tp.minsQ[a] = rdf32(m + a * 4) + off[a];
                tp.maxsQ[a] = rdf32(m + 12 + a * 4) + off[a];
                tp.destQ[a] = dest->org[a];
            }
            tp.destYawDeg = dest->yaw;
            tmp.teleporters.push_back(tp);
        }
    }

    auto shaderSkipped = [](const std::string& nm) {
        std::string l = lowerStr(nm);
        return l.find("caulk") != std::string::npos || l.find("hint") != std::string::npos ||
               l.find("trigger") != std::string::npos || l.find("noshader") != std::string::npos ||
               l.find("/sky") != std::string::npos || l.find("fog") != std::string::npos;
    };

    // Verts: 44-byte records -> GL (x, z, -y), 10 floats/vert (pos,
    // normal, st, lm). Patches append their tessellated verts below.
    tmp.verts.reserve((size_t)vertCount * 10);
    const unsigned char* verts = lumpPtr(10);
    for (uint32_t i = 0; i < vertCount; i++) {
        const unsigned char* v = verts + (size_t)i * 44;
        float x = rdf32(v + 0), y = rdf32(v + 4), z = rdf32(v + 8);
        float nx = rdf32(v + 28), ny = rdf32(v + 32), nz = rdf32(v + 36);
        tmp.verts.push_back(x); tmp.verts.push_back(z); tmp.verts.push_back(-y);
        tmp.verts.push_back(nx); tmp.verts.push_back(nz); tmp.verts.push_back(-ny);
        tmp.verts.push_back(rdf32(v + 12)); tmp.verts.push_back(rdf32(v + 16)); // st
        tmp.verts.push_back(rdf32(v + 20)); tmp.verts.push_back(rdf32(v + 24)); // lm
    }

    // Q3 surface types: 1 MST_PLANAR, 2 MST_PATCH, 3 MST_TRIANGLE_SOUP
    // (misc_models compiled in), 4 MST_FLARE (not drawn).
    std::vector<uint32_t> allIndices;
    allIndices.reserve(indexCount);
    tmp.surfToDraw.assign(surfaceCount, -1);
    for (uint32_t si = 0; si < surfaceCount; si++) {
        const unsigned char* s = lumpPtr(13) + (size_t)si * 104;
        int shaderNum = rdi32(s + 0);
        int surfType = rdi32(s + 8);
        int firstVert = rdi32(s + 12);
        int numVerts = rdi32(s + 16);
        int firstIndex = rdi32(s + 20);
        int numIndexes = rdi32(s + 24);
        int lightmapNum = rdi32(s + 28);
        int patchW = rdi32(s + 96), patchH = rdi32(s + 100);
        const bool patchOk = surfType == 2 && patchW >= 3 && patchH >= 3 && (patchW & 1) && (patchH & 1) &&
                             firstVert >= 0 && numVerts >= patchW * patchH &&
                             (int64_t)firstVert + (int64_t)patchW * patchH <= (int64_t)vertCount;
        if (patchOk && shaderNum >= 0 && shaderNum < (int)tmp.shaderContents.size() &&
            (tmp.shaderContents[(size_t)shaderNum] & (1 | 0x10000))) {
            BspData::PatchSolid ps;
            ps.firstTri = (uint32_t)(tmp.patchTrisQ.size() / 9);
            tessellatePatchQ(verts, (uint32_t)firstVert, patchW, patchH, tmp.patchTrisQ);
            ps.numTris = (uint32_t)(tmp.patchTrisQ.size() / 9) - ps.firstTri;
            ps.modelIdx = surfModel[si];
            ps.playerClip = (tmp.shaderContents[(size_t)shaderNum] & 1) == 0;
            if (ps.numTris > 0) tmp.patchSolids.push_back(ps);
        }
        if (shaderNum < 0 || shaderNum >= (int)tmp.shaderNames.size() ||
            shaderSkipped(tmp.shaderNames[shaderNum]))
            continue;
        BspDraw d;
        d.shaderNum = shaderNum;
        d.lightmapNum = lightmapNum;
        d.modelIdx = surfModel[si];
        if (surfType == 2) {  // MST_PATCH: biquadratic Bezier pieces
            if (patchW < 3 || patchH < 3 || (patchW & 1) == 0 || (patchH & 1) == 0 || firstVert < 0 ||
                (int64_t)firstVert + (int64_t)patchW * patchH > (int64_t)vertCount || numVerts < patchW * patchH)
                continue;
            d.indexOffset = (uint32_t)allIndices.size();
            tessellatePatch(tmp.verts, (uint32_t)firstVert, patchW, patchH, kPatchLevel, allIndices);
            d.indexCount = (uint32_t)allIndices.size() - d.indexOffset;
        } else if (surfType == 1 || surfType == 3) {  // PLANAR / TRIANGLE_SOUP
            if (firstIndex < 0 || numIndexes <= 0 ||
                (uint32_t)(firstIndex + numIndexes) > indexCount)
                continue;
            // v46 indexes are surface-local
            d.indexOffset = (uint32_t)allIndices.size();
            for (int k = 0; k < numIndexes; k++)
                allIndices.push_back(indices[firstIndex + k] + (uint32_t)firstVert);
            d.indexCount = (uint32_t)numIndexes;
        } else {
            continue;
        }
        if (d.indexCount == 0) continue;
        tmp.surfToDraw[si] = (int)tmp.draws.size();
        tmp.draws.push_back(d);
    }
    tmp.indices = std::move(allIndices);

    // Planes + brush sides (kept whole for collision).
    tmp.planes.reserve(lumpLen[2] / 16);
    for (uint32_t o = 0; o + 16 <= lumpLen[2]; o += 16) {
        const unsigned char* pl = lumpPtr(2) + o;
        tmp.planes.push_back({{rdf32(pl + 0), rdf32(pl + 4), rdf32(pl + 8)}, rdf32(pl + 12)});
    }
    tmp.brushSides.reserve(lumpLen[9] / 8);
    for (uint32_t o = 0; o + 8 <= lumpLen[9]; o += 8)
        tmp.brushSides.push_back({rdi32(lumpPtr(9) + o)});

    // Solid brushes (CONTENTS_SOLID = 1 in the shader record flags) and
    // player clip (CONTENTS_PLAYERCLIP = 0x10000) for movement.
    uint32_t nBrush = lumpLen[8] / 12;
    for (uint32_t i = 0; i < nBrush; i++) {
        const unsigned char* b = lumpPtr(8) + (size_t)i * 12;
        int firstSide = rdi32(b + 0), numSides = rdi32(b + 4), shaderNum = rdi32(b + 8);
        if (shaderNum < 0 || shaderNum >= (int)tmp.shaderNames.size()) continue;
        int cflags = rdi32(lumpPtr(1) + (size_t)shaderNum * 72 + 68);
        if (cflags & (1 | 0x10000))
            tmp.solidBrushes.push_back({firstSide, numSides,
                                        i < brushModel.size() ? brushModel[i] : 0,
                                        (cflags & 1) == 0});
        else if (cflags & (8 | 16 | 32))
            tmp.liquidBrushes.push_back({firstSide, numSides,
                                         i < brushModel.size() ? brushModel[i] : 0,
                                         (cflags & 8) ? 8 : (cflags & 16) ? 16 : 32});
    }

    // Visibility: nodes (lump 3, 36 B), leafs (lump 4, 48 B), leaf
    // surfaces (lump 5), cluster PVS (lump 16). Bad indices drop the
    // tree, so drawing falls back to "everything".
    for (uint32_t o = 0; o + 36 <= lumpLen[3]; o += 36) {
        const unsigned char* n = lumpPtr(3) + o;
        BspData::Node nd;
        nd.plane = rdi32(n + 0);
        nd.child[0] = rdi32(n + 4);
        nd.child[1] = rdi32(n + 8);
        tmp.nodes.push_back(nd);
    }
    for (uint32_t o = 0; o + 48 <= lumpLen[4]; o += 48) {
        const unsigned char* l = lumpPtr(4) + o;
        BspData::Leaf lf;
        lf.cluster = rdi32(l + 0);
        for (int a = 0; a < 3; a++) {
            lf.mins[a] = (float)rdi32(l + 8 + a * 4);
            lf.maxs[a] = (float)rdi32(l + 20 + a * 4);
        }
        lf.firstSurf = rdi32(l + 32);
        lf.numSurfs = rdi32(l + 36);
        tmp.leafs.push_back(lf);
    }
    for (uint32_t o = 0; o + 4 <= lumpLen[5]; o += 4) tmp.leafSurfaces.push_back(rdi32(lumpPtr(5) + o));
    if (lumpLen[16] >= 8) {
        int nVecs = rdi32(lumpPtr(16)), szVecs = rdi32(lumpPtr(16) + 4);
        if (nVecs > 0 && szVecs > 0 && (uint64_t)nVecs * (uint64_t)szVecs + 8 <= lumpLen[16]) {
            tmp.visClusters = nVecs;
            tmp.visRowBytes = szVecs;
            tmp.visBits.assign(lumpPtr(16) + 8, lumpPtr(16) + 8 + (size_t)nVecs * szVecs);
        }
    }
    bool treeOk = !tmp.nodes.empty() && !tmp.leafs.empty();
    for (const auto& nd : tmp.nodes) {
        if (nd.plane < 0 || (size_t)nd.plane >= tmp.planes.size()) treeOk = false;
        for (int c : nd.child)
            if (c >= 0 ? (size_t)c >= tmp.nodes.size() : (size_t)(-(c + 1)) >= tmp.leafs.size()) treeOk = false;
    }
    for (const auto& lf : tmp.leafs)
        if (lf.firstSurf < 0 || lf.numSurfs < 0 || (size_t)lf.firstSurf + lf.numSurfs > tmp.leafSurfaces.size())
            treeOk = false;
    if (!treeOk) {
        tmp.nodes.clear();
        tmp.leafs.clear();
        tmp.leafSurfaces.clear();
    }

    out = std::move(tmp);
    return true;
}

int WorldBsp::pointLeaf(const BspData& data, const float q[3]) {
    if (data.nodes.empty()) return -1;
    int n = 0;
    for (size_t guard = 0; guard <= data.nodes.size(); guard++) {
        const auto& nd = data.nodes[(size_t)n];
        const auto& pl = data.planes[(size_t)nd.plane];
        float d = pl.n[0] * q[0] + pl.n[1] * q[1] + pl.n[2] * q[2] - pl.d;
        int c = nd.child[d >= 0.0f ? 0 : 1];
        if (c < 0) return -(c + 1);
        n = c;
    }
    return -1;  // cycle in a broken tree
}

bool WorldBsp::clusterVisible(const BspData& data, int from, int to) {
    if (data.visBits.empty() || from < 0 || to < 0 || from >= data.visClusters || to >= data.visClusters)
        return true;
    return (data.visBits[(size_t)from * data.visRowBytes + (size_t)(to >> 3)] >> (to & 7)) & 1;
}

namespace {
// Leaf AABB (Q3) vs the frustum of a column-major clip matrix that takes
// GL-converted Q3 coordinates (x, z, -y). Gribb/Hartmann plane extraction.
bool leafInFrustum(const float* m, const float mins[3], const float maxs[3]) {
    const float lo[3] = {mins[0], mins[2], -maxs[1]}, hi[3] = {maxs[0], maxs[2], -mins[1]};
    auto row = [&](int r, int c) { return m[c * 4 + r]; };
    for (int p = 0; p < 6; p++) {
        int r = p / 2;
        float s = (p & 1) ? -1.0f : 1.0f;
        float a = row(3, 0) + s * row(r, 0), b = row(3, 1) + s * row(r, 1);
        float c = row(3, 2) + s * row(r, 2), d = row(3, 3) + s * row(r, 3);
        // corner farthest along the plane normal
        float x = a >= 0 ? hi[0] : lo[0], y = b >= 0 ? hi[1] : lo[1], z = c >= 0 ? hi[2] : lo[2];
        if (a * x + b * y + c * z + d < 0.0f) return false;
    }
    return true;
}
}  // namespace

int WorldBsp::markVisibleDraws(const BspData& data, const float camQ[3], const float* clipGL,
                               std::vector<unsigned char>& mask) {
    const size_t nd = data.draws.size();
    mask.assign(nd, 0);
    int leaf = pointLeaf(data, camQ);
    int cam = leaf >= 0 ? data.leafs[(size_t)leaf].cluster : -1;
    if (cam < 0) {
        mask.assign(nd, 1);
        return (int)nd;
    }
    // Draws no leaf lists (submodels: doors, lifts) are always drawn.
    std::vector<unsigned char> listed(nd, 0);
    for (int s : data.leafSurfaces)
        if (s >= 0 && (size_t)s < data.surfToDraw.size() && data.surfToDraw[(size_t)s] >= 0)
            listed[(size_t)data.surfToDraw[(size_t)s]] = 1;
    for (size_t d = 0; d < nd; d++)
        if (!listed[d] || data.draws[d].modelIdx != 0) mask[d] = 1;
    for (const auto& lf : data.leafs) {
        if (lf.cluster < 0 || lf.numSurfs == 0 || !clusterVisible(data, cam, lf.cluster)) continue;
        if (clipGL && !leafInFrustum(clipGL, lf.mins, lf.maxs)) continue;
        for (int k = lf.firstSurf; k < lf.firstSurf + lf.numSurfs; k++) {
            int s = data.leafSurfaces[(size_t)k];
            if (s >= 0 && (size_t)s < data.surfToDraw.size() && data.surfToDraw[(size_t)s] >= 0)
                mask[(size_t)data.surfToDraw[(size_t)s]] = 1;
        }
    }
    int n = 0;
    for (unsigned char m : mask) n += m;
    return n;
}

bool WorldBsp::pointInBrushData(const BspData& data, float qx, float qy, float qz,
                                const BspData::BrushSolid& br) {
    for (int s = br.firstSide; s < br.firstSide + br.numSides; s++) {
        if (s < 0 || (size_t)s >= data.brushSides.size()) continue;
        int pn = data.brushSides[s].planeNum;
        uint32_t pi = pn >= 0 ? (uint32_t)pn : (uint32_t)(-pn);
        if (pi >= data.planes.size()) continue;
        const auto& pl = data.planes[pi];
        float nx = pl.n[0], ny = pl.n[1], nz = pl.n[2], d = pl.d;
        if (pn < 0) { nx = -nx; ny = -ny; nz = -nz; d = -d; }
        if (nx * qx + ny * qy + nz * qz - d > 0.01f) return false;
    }
    return true;
}

bool WorldBsp::boxCollidesData(const BspData& data, float fx, float fy, float fz) {
    const float xs[2] = {fx - 15.0f, fx + 15.0f};
    const float ys[2] = {fy - 15.0f, fy + 15.0f};
    const float zs[2] = {fz + 1.0f, fz + 55.0f};
    for (const auto& b : data.solidBrushes) {
        float ox = 0.0f, oy = 0.0f, oz = 0.0f;
        if (b.modelIdx > 0 && (size_t)b.modelIdx < data.modelOffsetsQ.size()) {
            ox = data.modelOffsetsQ[b.modelIdx][0];
            oy = data.modelOffsetsQ[b.modelIdx][1];
            oz = data.modelOffsetsQ[b.modelIdx][2];
        }
        for (float px : xs)
            for (float py : ys)
                for (float pz : zs)
                    if (pointInBrushData(data, px - ox, py - oy, pz - oz, b)) return true;
        if (pointInBrushData(data, fx - ox, fy - oy, fz + 28.0f - oz, b)) return true;
    }
    return false;
}

bool WorldBsp::boxCollides(float fx, float fy, float fz) const {
    return boxCollidesData(data_, fx, fy, fz);
}

bool WorldBsp::moveAxis(float feetQ[3], int axis, float delta) const {
    int steps = (int)ceilf(fabsf(delta) / 4.0f);
    if (steps < 1) steps = 1;
    float step = delta / steps;
    for (int i = 0; i < steps; i++) {
        feetQ[axis] += step;
        if (boxCollides(feetQ[0], feetQ[1], feetQ[2])) {
            feetQ[axis] -= step;
            return true;
        }
    }
    return false;
}

int WorldBsp::appendModel2Meshes(BspData& data, const std::vector<std::string>& pk3Paths) {
    int added = 0;
    for (const auto& e : data.moverEntities) {
        if (e.model <= 0) continue;
        std::string path = e.value("model2");
        if (path.empty()) continue;
        std::replace(path.begin(), path.end(), '\\', '/');
        while (!path.empty() && path[0] == '/') path.erase(0, 1);
        if (lowerStr(path).size() < 4 || lowerStr(path).compare(path.size() - 4, 4, ".md3") != 0) continue;
        std::vector<unsigned char> bytes;
        Md3PartData part;
        if (!findEntry(pk3Paths, path, bytes) || !Md3Library::parsePart(bytes, part)) {
            fprintf(stderr, "world_bsp: model2 %s not loaded\n", path.c_str());
            continue;
        }
        for (const auto& surf : part.surfs) {
            // Frame 0 only (map objects do not animate); its shader by
            // name without the extension, as textureForShader looks it up.
            std::string shader = surf.shaderName;
            const size_t dot = shader.rfind('.');
            if (dot != std::string::npos && shader.find('/', dot) == std::string::npos) shader.erase(dot);
            if (shader.empty()) continue;
            int shaderNum = -1;
            for (size_t k = 0; k < data.shaderNames.size() && shaderNum < 0; k++)
                if (data.shaderNames[k] == shader) shaderNum = (int)k;
            if (shaderNum < 0) {
                shaderNum = (int)data.shaderNames.size();
                data.shaderNames.push_back(shader);
                data.shaderContents.push_back(0);
            }
            const uint32_t base = (uint32_t)(data.verts.size() / 10);
            const size_t v0 = (size_t)surf.baseVert * 10;
            data.verts.insert(data.verts.end(), part.verts.begin() + (long)v0,
                              part.verts.begin() + (long)(v0 + (size_t)surf.numVerts * 10));
            BspDraw d;
            d.shaderNum = shaderNum;
            d.lightmapNum = -1;
            d.modelIdx = e.model;
            d.indexOffset = (uint32_t)data.indices.size();
            for (uint32_t k = 0; k < surf.indexCount; k++)
                data.indices.push_back(base + part.indices[surf.indexOffset + k]);
            d.indexCount = surf.indexCount;
            data.draws.push_back(d);
            added++;
        }
    }
    return added;
}

void WorldBsp::setModelRotation(int model, int axis, float deg) {
    if (model <= 0) return;
    if (modelRotGL_.size() <= (size_t)model) modelRotGL_.resize((size_t)model + 1, std::array<float, 17>{});
    std::array<float, 17>& r = modelRotGL_[(size_t)model];
    r.fill(0.0f);
    r[0] = 1.0f;
    float* m = r.data() + 1;
    m[15] = 1.0f;
    const float a = deg * 0.017453293f, c = std::cos(a), s = std::sin(a);
    // Q3 (x, y, z) is GL (x, -z, y): about Q3 x is about GL x, about Q3 z
    // about GL y by the same angle, about Q3 y about GL z the other way.
    if (axis == 0) {
        m[0] = 1; m[5] = c; m[6] = s; m[9] = -s; m[10] = c;
    } else if (axis == 1) {
        m[0] = c; m[1] = -s; m[4] = s; m[5] = c; m[10] = 1;
    } else {
        m[0] = c; m[2] = -s; m[5] = 1; m[8] = s; m[10] = c;
    }
}

unsigned int WorldBsp::textureForShader(int shaderNum) {
    if (shaderNum < 0 || shaderNum >= (int)data_.shaderNames.size()) return whiteTex_;
    unsigned int& slot = diffuseCache_[shaderNum];
    if (slot != 0) return slot;
    slot = whiteTex_;
    const Uint64 t0 = SDL_GetTicksNS();
    const std::string& nm = data_.shaderNames[shaderNum];
    const char* exts[] = {".jpg", ".png", ".tga"};
    std::vector<unsigned char> img;
    for (const char* ext : exts) {
        if (findEntry(pk3Paths_, nm + ext, img)) break;
    }
    if (!img.empty()) {
        stbi_set_flip_vertically_on_load(1);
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
            slot = t;
        }
    }
    texLoadNs_ += SDL_GetTicksNS() - t0;
    texLoads_++;
    return slot;
}

bool WorldBsp::readPk3Entry(const std::vector<std::string>& pk3Paths,
                            const std::string& entry, std::vector<unsigned char>& out) {
    return findEntry(pk3Paths, entry, out);
}

bool WorldBsp::load(const std::string& bspPath, const std::vector<std::string>& pk3Paths) {
    std::vector<unsigned char> bytes = readFileBytes(bspPath);
    if (bytes.empty()) {
        fprintf(stderr, "world_bsp: cannot read %s\n", bspPath.c_str());
        return false;
    }
    return loadBytes(bytes, bspPath, pk3Paths);
}

bool WorldBsp::loadBytes(const std::vector<unsigned char>& bytes, const std::string& bspPath,
                         const std::vector<std::string>& pk3Paths) {
    shutdown();
    std::string error;
    if (!parse(bytes, data_, error)) {
        fprintf(stderr, "world_bsp: %s: %s\n", bspPath.c_str(), error.c_str());
        return false;
    }
    pk3Paths_ = pk3Paths;
    appendModel2Meshes(data_, pk3Paths);

    GLuint vs = compileShaderW(GL_VERTEX_SHADER, kVertSrc);
    GLuint fs = compileShaderW(GL_FRAGMENT_SHADER, kFragSrc);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[1024];
        glGetProgramInfoLog(prog, sizeof(log), nullptr, log);
        fprintf(stderr, "world_bsp shader link failed: %s\n", log);
        glDeleteProgram(prog);
        return false;
    }
    program_ = prog;
    locProj_ = glGetUniformLocation(prog, "uProj");
    locView_ = glGetUniformLocation(prog, "uView");
    locModel_ = glGetUniformLocation(prog, "uModel");
    locCam_ = glGetUniformLocation(prog, "uCamPos");
    locLinear_ = glGetUniformLocation(prog, "uLinearOut");
    locNeon_ = glGetUniformLocation(prog, "uNeon");
    locTime_ = glGetUniformLocation(prog, "uTime");
    locLiquid_ = glGetUniformLocation(prog, "uLiquid");
    glUseProgram(prog);
    glUniform1i(glGetUniformLocation(prog, "uDiffuse"), 0);
    glUniform1i(glGetUniformLocation(prog, "uLightmap"), 1);

    // White fallback texture
    {
        unsigned char px[16] = {255, 255, 255, 255, 255, 255, 255, 255,
                                255, 255, 255, 255, 255, 255, 255, 255};
        glGenTextures(1, &whiteTex_);
        glBindTexture(GL_TEXTURE_2D, whiteTex_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    // Lightmap pages
    lightmapTex_.clear();
    for (int i = 0; i < data_.lightmapCount; i++) {
        GLuint t;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 128, 128, 0, GL_RGB, GL_UNSIGNED_BYTE,
                     data_.lightmapData.data() + (size_t)i * 128 * 128 * 3);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        lightmapTex_.push_back(t);
    }
    diffuseCache_.assign(data_.shaderNames.size(), 0);
    // All the map's textures now, under the loading screen, not the first
    // time each comes into view mid-game.
    {
        const Uint64 t0 = SDL_GetTicksNS();
        int n = 0;
        for (const auto& d : data_.draws)
            if (d.shaderNum >= 0 && (size_t)d.shaderNum < diffuseCache_.size() && diffuseCache_[(size_t)d.shaderNum] == 0) {
                textureForShader(d.shaderNum);
                n++;
            }
        texLoads_ = 0;
        texLoadNs_ = 0;
        printf("world_bsp: %d map textures loaded in %.0f ms\n", n, (SDL_GetTicksNS() - t0) / 1e6);
    }

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ebo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, data_.verts.size() * sizeof(float), data_.verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, data_.indices.size() * sizeof(uint32_t), data_.indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(6 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(8 * sizeof(float)));
    glBindVertexArray(0);

    loaded_ = true;
    printf("world_bsp: %s: %zu draws, %zu solid brushes, %zu spawns\n", bspPath.c_str(),
           data_.draws.size(), data_.solidBrushes.size(), data_.spawnPointsQ.size());
    return true;
}

void WorldBsp::deleteGL() {
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (ebo_) glDeleteBuffers(1, &ebo_);
    vao_ = vbo_ = ebo_ = 0;
    for (GLuint t : lightmapTex_) glDeleteTextures(1, &t);
    lightmapTex_.clear();
    for (GLuint t : diffuseCache_) {
        if (t && t != whiteTex_) glDeleteTextures(1, &t);
    }
    diffuseCache_.clear();
    if (whiteTex_) glDeleteTextures(1, &whiteTex_);
    whiteTex_ = 0;
    if (program_) glDeleteProgram(program_);
    program_ = 0;
}

void WorldBsp::shutdown() {
    deleteGL();
    loaded_ = false;
    hiddenModels_.clear();
    modelRotGL_.clear();
}

void WorldBsp::draw(const float* proj, const float* view, const Vec3& camPosGL) {
    if (!loaded_ || !program_) return;
    glUseProgram(program_);
    glUniformMatrix4fv(locProj_, 1, GL_FALSE, proj);
    glUniformMatrix4fv(locView_, 1, GL_FALSE, view);
    glUniform3f(locCam_, camPosGL.x, camPosGL.y, camPosGL.z);
    glUniform1i(locLinear_, linearOutput_ ? 1 : 0);
    glUniform1f(locNeon_, neon_);
    glUniform1f(locTime_, time_);
    glBindVertexArray(vao_);
    int curModel = -1;
    float ident[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    // PVS + frustum: only surfaces of leafs the camera's cluster can see
    // and that lie in the view. NEON_NO_PVS=1 draws everything (compare).
    static const bool noPvs = getenv("NEON_NO_PVS") && *getenv("NEON_NO_PVS") == '1';
    float clip[16];
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++) {
            float v = 0.0f;
            for (int k = 0; k < 4; k++) v += proj[k * 4 + r] * view[c * 4 + k];
            clip[c * 4 + r] = v;
        }
    const float camQ[3] = {camPosGL.x, -camPosGL.z, camPosGL.y};
    if (noPvs) visMask_.assign(data_.draws.size(), 1);
    else markVisibleDraws(data_, camQ, clip, visMask_);
    lastDrawn_ = 0;
    // Liquid kind per draw: 0 solid, 1 water, 2 slime, 3 lava.
    auto liquidOf = [&](const BspDraw& d) {
        if (d.shaderNum < 0 || (size_t)d.shaderNum >= data_.shaderContents.size()) return 0;
        const int c = data_.shaderContents[(size_t)d.shaderNum];
        return (c & 8) ? 3 : (c & 16) ? 2 : (c & 32) ? 1 : 0;
    };
    // Pass 0: solid surfaces; pass 1: liquids, blended over them without
    // depth writes.
    const GLboolean blendWas = glIsEnabled(GL_BLEND);
    glUniform1i(locLiquid_, 0);
    for (int pass = 0; pass < 2; pass++) {
    if (pass == 1) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
    }
    for (size_t di = 0; di < data_.draws.size(); di++) {
        if (!visMask_[di]) continue;
        const auto& d = data_.draws[di];
        const int liq = liquidOf(d);
        if ((liq > 0) != (pass == 1)) continue;
        if (pass == 1) glUniform1i(locLiquid_, liq);
        lastDrawn_++;
        if (d.modelIdx > 0 && (size_t)d.modelIdx < hiddenModels_.size() &&
            hiddenModels_[(size_t)d.modelIdx]) continue;
        if (d.modelIdx != curModel) {
            curModel = d.modelIdx;
            float mm[16];
            memcpy(mm, ident, sizeof(mm));
            if (curModel > 0 && (size_t)curModel < data_.modelOffsetsQ.size()) {
                const auto& o = data_.modelOffsetsQ[curModel];
                if ((size_t)curModel < modelRotGL_.size() && modelRotGL_[(size_t)curModel][0] != 0.0f)
                    memcpy(mm, modelRotGL_[(size_t)curModel].data() + 1, 16 * sizeof(float));
                mm[12] = o[0];
                mm[13] = o[2];
                mm[14] = -o[1];
            }
            glUniformMatrix4fv(locModel_, 1, GL_FALSE, mm);
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, textureForShader(d.shaderNum));
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D,
                      (d.lightmapNum >= 0 && (size_t)d.lightmapNum < lightmapTex_.size())
                          ? lightmapTex_[d.lightmapNum]
                          : whiteTex_);
        glDrawElements(GL_TRIANGLES, (GLsizei)d.indexCount, GL_UNSIGNED_INT,
                       (void*)(d.indexOffset * sizeof(uint32_t)));
    }
    }
    glDepthMask(GL_TRUE);
    if (!blendWas) glDisable(GL_BLEND);
    glUniform1i(locLiquid_, 0);
    glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE0); // callers' texture code assumes unit 0
}

bool WorldBsp::runExplore(const std::string& bspPath, const std::vector<std::string>& pk3Paths) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        fprintf(stderr, "world_bsp explore: SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_Window* win = SDL_CreateWindow("NeonArena BSP Explorer", 1280, 720, SDL_WINDOW_OPENGL);
    if (!win) {
        fprintf(stderr, "world_bsp explore: SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return false;
    }
    SDL_GLContext ctx = SDL_GL_CreateContext(win);
    if (!ctx) {
        fprintf(stderr, "world_bsp explore: SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(win);
        SDL_Quit();
        return false;
    }
    // GLEW needs a current context; glewExperimental for a core profile (as in main).
    if (!SDL_GL_MakeCurrent(win, ctx)) {
        fprintf(stderr, "world_bsp explore: SDL_GL_MakeCurrent failed: %s\n", SDL_GetError());
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return false;
    }
    if (!initGlLoader()) {
        fprintf(stderr, "world_bsp explore: GL loader init failed\n");
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return false;
    }
    glEnable(GL_DEPTH_TEST);
    WorldBsp world;
    bool ok = world.load(bspPath, pk3Paths);
    if (!ok) {
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(win);
        SDL_Quit();
        return false;
    }
    const BspData& data = world.data();
    float feetQ[3] = {data.spawnOrgQ[0], data.spawnOrgQ[1], data.spawnOrgQ[2]};
    float yaw = data.spawnYawDeg * 3.14159265f / 180.0f;
    float pitch = 0.0f;
    float velY = 0.0f;
    bool grounded = world.boxCollides(feetQ[0], feetQ[1], feetQ[2] - 2.0f);
    bool flyMode = false;
    Vec3 camPos(feetQ[0], feetQ[2] + 44.0f, -feetQ[1]);
    if (getenv("MAP_OVERVIEW")) { // debug: high orbit view of the whole map
        flyMode = true;
        camPos = Vec3(feetQ[0], feetQ[2] + 900.0f, -feetQ[1]);
        pitch = -1.25f;
    }
    printf("map explore (%s): WASD move, mouse look (click to grab), SPACE jump, SHIFT sprint, F fly/walk, ESC quit\n",
           bspPath.c_str());

    bool running = true;
    Uint64 last = SDL_GetTicks();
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
                    feetQ[0] = camPos.x;
                    feetQ[1] = -camPos.z;
                    feetQ[2] = camPos.y - 44.0f;
                    velY = 0.0f;
                }
                printf("mode: %s\n", flyMode ? "fly" : "walk");
            }
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
                SDL_SetWindowRelativeMouseMode(win, true);
            if (ev.type == SDL_EVENT_MOUSE_MOTION) {
                yaw -= ev.motion.xrel * 0.0022f;
                pitch -= ev.motion.yrel * 0.0022f;
                if (pitch > 1.4f) pitch = 1.4f;
                if (pitch < -1.4f) pitch = -1.4f;
            }
        }
        Vec3 fwd{cosf(yaw) * cosf(pitch), sinf(pitch), -sinf(yaw) * cosf(pitch)};
        const bool* keys = SDL_GetKeyboardState(nullptr);
        if (flyMode) {
            Vec3 right = fwd.cross(Vec3(0, 1, 0)).normalized();
            float speed = (keys[SDL_SCANCODE_LSHIFT] ? 600.0f : 200.0f) * dt;
            if (keys[SDL_SCANCODE_W]) { camPos.x += fwd.x * speed; camPos.y += fwd.y * speed; camPos.z += fwd.z * speed; }
            if (keys[SDL_SCANCODE_S]) { camPos.x -= fwd.x * speed; camPos.y -= fwd.y * speed; camPos.z -= fwd.z * speed; }
            if (keys[SDL_SCANCODE_A]) { camPos.x -= right.x * speed; camPos.z -= right.z * speed; }
            if (keys[SDL_SCANCODE_D]) { camPos.x += right.x * speed; camPos.z += right.z * speed; }
            if (keys[SDL_SCANCODE_SPACE]) camPos.y += speed;
            if (keys[SDL_SCANCODE_C]) camPos.y -= speed;
        } else {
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
            world.moveAxis(feetQ, 0, mvx * wSpeed);
            world.moveAxis(feetQ, 1, mvy * wSpeed);
            if (grounded && keys[SDL_SCANCODE_SPACE]) { velY = 270.0f; grounded = false; }
            velY -= 800.0f * dt;
            bool hitZ = world.moveAxis(feetQ, 2, velY * dt);
            grounded = hitZ && velY < 0.0f;
            if (!grounded && world.boxCollides(feetQ[0], feetQ[1], feetQ[2] - 2.0f)) grounded = true;
            if (grounded && velY < 0.0f) velY = 0.0f;
            camPos = Vec3(feetQ[0], feetQ[2] + 44.0f, -feetQ[1]);
        }
        Mat4 proj = Mat4::perspective(1.2f, 1280.0f / 720.0f, 1.0f, 3000.0f);
        Vec3 center{camPos.x + fwd.x, camPos.y + fwd.y, camPos.z + fwd.z};
        Mat4 view = Mat4::lookAt(camPos, center, Vec3(0, 1, 0));
        glViewport(0, 0, 1280, 720);
        glClearColor(0.05f, 0.02f, 0.08f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        world.draw(proj.ptr(), view.ptr(), camPos);
        SDL_GL_SwapWindow(win);
    }
    world.shutdown();
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return true;
}
