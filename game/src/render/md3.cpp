// md3.cpp - MD3 player models for bots (see md3.h).
// PK3 reading and MD3 parsing adapted from tools/src/bsp_view.cpp.
#include "render/md3.h"
#include "vendor/stb_image.h" // declarations only; stb_image_impl.cpp provides the implementation
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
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
    pk.bytes = readFile(path);
    pk.loaded = !pk.bytes.empty() && listZip(pk.bytes, pk.entries);
    auto res = cache.emplace(path, std::move(pk));
    return &res.first->second;
}

std::string lowerStr(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)tolower(c); });
    return s;
}

bool findEntry(const std::vector<std::string>& pk3paths, const std::string& want,
               std::vector<unsigned char>& out) {
    std::string wantL = lowerStr(want);
    for (const auto& path : pk3paths) {
        Pk3* pk = loadPk3(path);
        if (!pk->loaded) continue;
        for (const auto& e : pk->entries) {
            if (lowerStr(e.name) == wantL && extractZip(pk->bytes, e, out)) return true;
        }
    }
    return false;
}

bool hasEntry(const std::vector<std::string>& pk3paths, const std::string& want) {
    std::string wantL = lowerStr(want);
    for (const auto& path : pk3paths) {
        Pk3* pk = loadPk3(path);
        if (!pk->loaded) continue;
        for (const auto& e : pk->entries) {
            if (lowerStr(e.name) == wantL) return true;
        }
    }
    return false;
}

void scanPk3Dir(const std::string& dir, std::vector<std::string>& out) {
    std::vector<std::string> names;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        std::string p = entry.path().string();
        if (p.size() > 4 && p.substr(p.size() - 4) == ".pk3") names.push_back(p);
    }
    std::sort(names.begin(), names.end());
    for (const auto& n : names) {
        if (std::find(out.begin(), out.end(), n) == out.end()) out.push_back(n);
    }
}

std::string trimStr(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
}

// MD3 textured lit shader. Skin textures are sRGB-encoded; decode to
// linear here because the game's composite pass applies ACES + gamma.
const char* kMd3VertSrc = R"(
    #version 430 core
    layout(location = 0) in vec3 aPos;
    layout(location = 1) in vec3 aNormal;
    layout(location = 2) in vec2 aST;
    uniform mat4 uProj;
    uniform mat4 uView;
    uniform mat4 uModel;
    uniform vec3 uCamPos;
    out vec2 vST;
    out vec3 vNormal;
    out float vDist;
    void main() {
        vST = aST;
        vec3 wp = (uModel * vec4(aPos, 1.0)).xyz;
        vNormal = mat3(uModel) * aNormal;
        vDist = length(wp - uCamPos);
        gl_Position = uProj * uView * vec4(wp, 1.0);
    }
)";
const char* kMd3FragSrc = R"(
    #version 430 core
    in vec2 vST;
    in vec3 vNormal;
    in float vDist;
    uniform sampler2D uDiffuse;
    uniform vec3 uTint;
    uniform float uAlpha;
    out vec4 frag;
    void main() {
        vec3 diffLin = pow(texture(uDiffuse, vST).rgb, vec3(2.2));
        vec3 n = normalize(vNormal);
        vec3 lightDir = normalize(vec3(0.45, 0.8, 0.35));
        float ndl = max(dot(n, lightDir), 0.0);
        vec3 col = diffLin * uTint * (0.42 + 0.58 * ndl);
        vec3 fogColor = vec3(0.02, 0.02, 0.05);
        col = mix(col, fogColor, smoothstep(60.0, 160.0, vDist));
        frag = vec4(col, uAlpha);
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
        fprintf(stderr, "md3 shader compile failed: %s\n", log);
    }
    return s;
}

} // namespace

std::vector<std::string> findOaPk3s() {
    std::vector<std::string> out;
    const char* env = getenv("NEON_OA_BASE");
    if (env && *env) {
        std::string e = env;
        if (e.size() > 4 && e.substr(e.size() - 4) == ".pk3") out.push_back(e);
        else scanPk3Dir(e, out);
        return out; // explicit override: only this location
    }
    scanPk3Dir("/usr/share/games/openarena/baseoa", out);
    scanPk3Dir("baseoa", out);
    scanPk3Dir("../baseoa", out);
    return out;
}

std::vector<std::string> listPk3Entries(const std::vector<std::string>& pk3Paths) {
    std::vector<std::string> out;
    for (const auto& path : pk3Paths) {
        Pk3* pk = loadPk3(path);
        if (!pk->loaded) continue;
        for (const auto& e : pk->entries) out.push_back(e.name);
    }
    return out;
}

bool Md3Library::parsePart(const std::vector<unsigned char>& bytes, Md3PartData& out) {
    if (bytes.size() < 108 || memcmp(bytes.data(), "IDP3", 4) != 0) return false;
    auto rdI = [&](size_t o) -> int32_t { return rdi32(&bytes[o]); };
    if (rdI(4) != 15) return false;
    int numFrames = rdI(76), numSurfaces = rdI(84);
    int ofsSurfaces = rdI(100);
    if (numFrames <= 0 || numSurfaces <= 0 || ofsSurfaces < 0 ||
        (size_t)ofsSurfaces >= bytes.size())
        return false;

    Md3PartData tmp;
    tmp.numFrames = numFrames;
    size_t surfOfs = (size_t)ofsSurfaces;
    for (int si = 0; si < numSurfaces; si++) {
        if (surfOfs + 108 > bytes.size()) return false;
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
        if (sNumFrames <= 0 || numVerts <= 0 || numTris <= 0 || ofsEnd <= 0) return false;
        if (surfOfs + (size_t)ofsEnd > bytes.size() + 108) return false;

        Md3SurfaceData ms;
        ms.name = surfName;
        if (ofsShaders >= 0 && surfOfs + ofsShaders + 64 <= bytes.size()) {
            ms.shaderName.assign((const char*)&bytes[surfOfs + ofsShaders],
                                 strnlen((const char*)&bytes[surfOfs + ofsShaders], 64));
            std::replace(ms.shaderName.begin(), ms.shaderName.end(), '\\', '/');
        }
        ms.numVerts = numVerts;
        ms.baseVert = (int)(tmp.verts.size() / 10);
        ms.indexOffset = (uint32_t)tmp.indices.size();
        ms.indexCount = (uint32_t)numTris * 3;

        for (int f = 0; f < sNumFrames; f++) {
            for (int v = 0; v < numVerts; v++) {
                size_t vo = surfOfs + ofsXyz + ((size_t)f * numVerts + v) * 8;
                size_t so2 = surfOfs + ofsSt + (size_t)v * 8;
                if (vo + 8 > bytes.size() || so2 + 8 > bytes.size()) return false;
                float x = (float)(int16_t)rd16(&bytes[vo]) * (1.0f / 64.0f);
                float y = (float)(int16_t)rd16(&bytes[vo + 2]) * (1.0f / 64.0f);
                float z = (float)(int16_t)rd16(&bytes[vo + 4]) * (1.0f / 64.0f);
                uint16_t packed = rd16(&bytes[vo + 6]);
                float lat = (packed >> 8) * (2.0f * 3.14159265f) / 255.0f;
                float lng = (packed & 0xff) * (2.0f * 3.14159265f) / 255.0f;
                float nx = cosf(lat) * sinf(lng), ny = sinf(lat), nz = cosf(lat) * cosf(lng);
                // Q3 (x, y-north, z-up) -> GL (x, z, -y)
                tmp.verts.push_back(x); tmp.verts.push_back(z); tmp.verts.push_back(-y);
                tmp.verts.push_back(nx); tmp.verts.push_back(nz); tmp.verts.push_back(-ny);
                tmp.verts.push_back(rdf32(&bytes[so2])); tmp.verts.push_back(rdf32(&bytes[so2 + 4]));
                tmp.verts.push_back(0); tmp.verts.push_back(0);
            }
        }
        for (int t = 0; t < numTris; t++) {
            size_t to = surfOfs + ofsTris + (size_t)t * 12;
            if (to + 12 > bytes.size()) return false;
            tmp.indices.push_back(rd32(&bytes[to]));
            tmp.indices.push_back(rd32(&bytes[to + 4]));
            tmp.indices.push_back(rd32(&bytes[to + 8]));
        }
        tmp.surfs.push_back(ms);
        surfOfs += (size_t)ofsEnd;
    }
    // tag_flash on frame 0 (weapon models; used for muzzle flashes)
    {
        int numTags = rdI(80);
        int ofsTags = rdI(96);
        for (int t = 0; t < numTags; t++) {
            size_t to = (size_t)ofsTags + (size_t)t * 112;
            if (to + 112 > bytes.size()) break;
            std::string tn((const char*)&bytes[to], strnlen((const char*)&bytes[to], 64));
            if (tn == "tag_flash") {
                for (int a = 0; a < 3; a++) tmp.flashTag.originQ[a] = rdf32(&bytes[to + 64 + a * 4]);
                for (int a = 0; a < 3; a++)
                    for (int b = 0; b < 3; b++)
                        tmp.flashTag.axisQ[a][b] = rdf32(&bytes[to + 76 + (a * 3 + b) * 4]);
                tmp.hasFlashTag = true;
                break;
            }
        }
    }
    out = std::move(tmp);
    return true;
}

bool Md3Library::ensureShader() {
    if (shaderTried_) return shaderProgram_ != 0;
    shaderTried_ = true;
    GLuint vs = compileShader(GL_VERTEX_SHADER, kMd3VertSrc);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, kMd3FragSrc);
    shaderProgram_ = glCreateProgram();
    glAttachShader(shaderProgram_, vs);
    glAttachShader(shaderProgram_, fs);
    glLinkProgram(shaderProgram_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(shaderProgram_, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(shaderProgram_, sizeof(log), nullptr, log);
        fprintf(stderr, "md3 shader link failed: %s\n", log);
        glDeleteProgram(shaderProgram_);
        shaderProgram_ = 0;
        return false;
    }
    locProj_ = glGetUniformLocation(shaderProgram_, "uProj");
    locView_ = glGetUniformLocation(shaderProgram_, "uView");
    locModel_ = glGetUniformLocation(shaderProgram_, "uModel");
    locTint_ = glGetUniformLocation(shaderProgram_, "uTint");
    locCamPos_ = glGetUniformLocation(shaderProgram_, "uCamPos");
    locAlpha_ = glGetUniformLocation(shaderProgram_, "uAlpha");
    // White fallback texture for surfaces without a skin image
    unsigned char px[16] = {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255};
    // Soft round glow for muzzle flashes: OA draws those with shaders, not
    // images, so they came out as opaque white squares.
    {
        const int N = 32;
        std::vector<unsigned char> px((size_t)N * N * 4);
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                const float dx = (x + 0.5f) / N * 2.0f - 1.0f, dy = (y + 0.5f) / N * 2.0f - 1.0f;
                const float v = fmaxf(0.0f, 1.0f - sqrtf(dx * dx + dy * dy));
                unsigned char* t = &px[((size_t)y * N + x) * 4];
                t[0] = (unsigned char)(255.0f * powf(v, 0.5f));
                t[1] = (unsigned char)(255.0f * powf(v, 0.7f));
                t[2] = (unsigned char)(255.0f * v);
                t[3] = 255;
            }
        glGenTextures(1, &glowTex_);
        glBindTexture(GL_TEXTURE_2D, glowTex_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, N, N, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glGenTextures(1, &whiteTex_);
    glBindTexture(GL_TEXTURE_2D, whiteTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    return true;
}

bool Md3Library::uploadPart(Md3PartData& part, const std::string& texDir,
                            const std::vector<std::string>& pk3Paths) {
    // Skin map: <texDir>_default.skin lines "surfaceName,texturePath"
    std::map<std::string, std::string> skinMap;
    {
        std::vector<unsigned char> sk;
        if (findEntry(pk3Paths, texDir + "_default.skin", sk)) {
            std::string txt((const char*)sk.data(), sk.size());
            size_t p2 = 0;
            while (p2 < txt.size()) {
                size_t eol = txt.find('\n', p2);
                std::string line = txt.substr(p2, eol == std::string::npos ? std::string::npos : eol - p2);
                p2 = (eol == std::string::npos) ? txt.size() : eol + 1;
                size_t comma = line.find(',');
                if (comma == std::string::npos) continue;
                skinMap[trimStr(line.substr(0, comma))] = trimStr(line.substr(comma + 1));
            }
        }
    }
    for (auto& sf : part.surfs) {
        sf.tex = whiteTex_;
        std::string texPath;
        auto it = skinMap.find(sf.name);
        if (it != skinMap.end()) texPath = it->second;
        if (texPath.empty()) texPath = sf.shaderName; // weapons: shader-named textures
        if (texPath.empty()) continue;
        std::replace(texPath.begin(), texPath.end(), '\\', '/');
        std::vector<unsigned char> img;
        const std::string cands[4] = {texPath, texPath + ".tga", texPath + ".jpg", texPath + ".png"};
        for (const auto& c : cands) {
            if (findEntry(pk3Paths, c, img)) break;
        }
        if (img.empty()) continue;
        int w = 0, h = 0, comp = 0;
        unsigned char* px = stbi_load_from_memory(img.data(), (int)img.size(), &w, &h, &comp, 4);
        if (!px) continue;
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
        sf.tex = t;
    }
    glGenVertexArrays(1, &part.vao);
    glGenBuffers(1, &part.vbo);
    glGenBuffers(1, &part.ebo);
    glBindVertexArray(part.vao);
    glBindBuffer(GL_ARRAY_BUFFER, part.vbo);
    glBufferData(GL_ARRAY_BUFFER, part.verts.size() * sizeof(float), part.verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, part.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, part.indices.size() * sizeof(uint32_t), part.indices.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 10 * sizeof(float), (void*)(6 * sizeof(float)));
    glBindVertexArray(0);
    return part.vao != 0;
}

int Md3Library::legsFrameOffset(int torsoGestureFirst, int legsWalkcrFirst) {
    if (torsoGestureFirst < 0 || legsWalkcrFirst < 0) return 0;
    const int skip = legsWalkcrFirst - torsoGestureFirst;
    return skip > 0 ? skip : 0;
}

std::vector<Md3PartData::TagX> Md3Library::readTags(const std::vector<unsigned char>& bytes, const char* name) {
    std::vector<Md3PartData::TagX> out;
    if (bytes.size() < 108) return out;
    const int numFrames = rdi32(&bytes[76]), numTags = rdi32(&bytes[80]), ofsTags = rdi32(&bytes[96]);
    if (numFrames <= 0 || numTags <= 0 || ofsTags < 0) return out;
    if ((size_t)ofsTags + (size_t)numFrames * (size_t)numTags * 112 > bytes.size()) return out;
    bool any = false;
    out.assign((size_t)numFrames, Md3PartData::TagX{});
    for (int f = 0; f < numFrames; f++) {
        bool found = false;
        for (int t = 0; t < numTags && !found; t++) {
            const size_t to = (size_t)ofsTags + ((size_t)f * numTags + t) * 112;
            if (std::string((const char*)&bytes[to], strnlen((const char*)&bytes[to], 64)) != name) continue;
            for (int a = 0; a < 3; a++) out[f].originQ[a] = rdf32(&bytes[to + 64 + a * 4]);
            for (int a = 0; a < 3; a++)
                for (int b = 0; b < 3; b++) out[f].axisQ[a][b] = rdf32(&bytes[to + 76 + (a * 3 + b) * 4]);
            found = any = true;
        }
        if (!found && f > 0) out[f] = out[f - 1];
    }
    if (!any) out.clear();
    return out;
}

void Md3Library::attachToTag(const float parent[16], const Md3PartData::TagX& tag, float out[16]) {
    // Model space: GL x = Q3 x, GL y = Q3 z, GL z = -Q3 y. A vertex
    // (x, y, z) in GL is x * axis0 + y * axis2 - z * axis1 in Q3.
    // Some models (beret, the weapons' tag_flash) have scaled tag axes;
    // Quake 3 normalizes them, else the next part comes out too big.
    const float* ax[3] = {tag.axisQ[0], tag.axisQ[2], tag.axisQ[1]};
    const float sign[3] = {1.0f, 1.0f, -1.0f};
    float tm[16] = {};
    for (int c = 0; c < 3; c++) {
        const float len = sqrtf(ax[c][0] * ax[c][0] + ax[c][1] * ax[c][1] + ax[c][2] * ax[c][2]);
        const float k = len > 1e-6f ? sign[c] / len : 0.0f;
        tm[c * 4 + 0] = k * ax[c][0];
        tm[c * 4 + 1] = k * ax[c][2];
        tm[c * 4 + 2] = k * -ax[c][1];
    }
    tm[12] = tag.originQ[0];
    tm[13] = tag.originQ[2];
    tm[14] = -tag.originQ[1];
    tm[15] = 1.0f;
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++) {
            float sum = 0.0f;
            for (int k = 0; k < 4; k++) sum += parent[k * 4 + row] * tm[c * 4 + k];
            out[c * 4 + row] = sum;
        }
}

bool Md3Library::load(const std::vector<std::string>& pk3Paths) {
    if (loaded_) return true;
    // Candidate model dirs: prefer sarge, else first complete found.
    std::vector<std::string> candidates;
    auto consider = [&](const std::string& dir) {
        if (std::find(candidates.begin(), candidates.end(), dir) == candidates.end())
            candidates.push_back(dir);
    };
    if (hasEntry(pk3Paths, "models/players/sarge/lower.md3"))
        consider("models/players/sarge");
    for (const auto& path : pk3Paths) {
        Pk3* pk = loadPk3(path);
        if (!pk->loaded) continue;
        for (const auto& e : pk->entries) {
            const std::string& n = e.name;
            if (n.rfind("models/players/", 0) == 0 && n.size() > 10 &&
                n.substr(n.size() - 10) == "/lower.md3")
                consider(n.substr(0, n.size() - 10));
        }
    }
    std::sort(candidates.begin(), candidates.end());
    // Preferred models first (stable), then the rest alphabetically.
    static const char* const kPreferred[] = {
        "models/players/sarge", "models/players/beret", "models/players/gargoyle",
        "models/players/major", "models/players/sorceress"
    };
    auto prefRank = [&](const std::string& d) {
        for (int i = 0; i < 5; i++) {
            if (d == kPreferred[i]) return i;
        }
        return 99;
    };
    std::stable_sort(candidates.begin(), candidates.end(),
                     [&](const std::string& a, const std::string& b) { return prefRank(a) < prefRank(b); });
    // Keep only dirs whose three parts exist somewhere in the pk3s.
    {
        std::vector<std::string> complete;
        for (const auto& d : candidates) {
            if (hasEntry(pk3Paths, d + "/lower.md3") && hasEntry(pk3Paths, d + "/upper.md3") &&
                hasEntry(pk3Paths, d + "/head.md3"))
                complete.push_back(d);
        }
        candidates = complete;
    }

    // Animation ranges from animation.cfg of the chosen model dir.
    struct AnimEntry { std::string name; int first, num; float fps; };
    std::vector<AnimEntry> anims;
    auto parseAnims = [&](const std::string& dir) {
        anims.clear();
        std::vector<unsigned char> acfg;
        if (!findEntry(pk3Paths, dir + "/animation.cfg", acfg)) return;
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
                // The first word only: gargoyle's file has notes behind the
                // name ("LEGS_WALK 124"), and without a match the legs fell
                // back to frames 92-101, the end of its death animation.
                size_t end = name.find_first_of(" \t\r");
                if (end != std::string::npos) name.erase(end);
                anims.push_back({name, f0, nf, fps});
            }
        }
        // The LEGS_ ranges used to be taken as written: past the end or
        // in the jump frames, so the legs did not walk.
        int gesture = -1, walkcr = -1;
        for (const auto& a : anims) {
            if (a.name == "TORSO_GESTURE") gesture = a.first;
            if (a.name == "LEGS_WALKCR") walkcr = a.first;
        }
        const int skip = legsFrameOffset(gesture, walkcr);
        for (auto& a : anims)
            if (a.name.rfind("LEGS_", 0) == 0) a.first -= skip;
    };
    auto animFramesFor = [&](const char* partName, const char* want1, const char* want2,
                             std::vector<int>& frames, float& fpsOut) {
        for (const auto& a : anims) {
            if (a.name == want1 || a.name == want2) {
                frames.clear();
                for (int i = 0; i < a.num; i++) frames.push_back(a.first + i);
                fpsOut = a.fps > 0 ? a.fps : 15.0f;
                return;
            }
        }
        // Standard Q3 animation layout fallback (models without animation.cfg)
        frames.clear();
        fpsOut = 15.0f;
        if (strcmp(partName, "lower") == 0) {
            for (int i = 0; i < 10; i++) frames.push_back(92 + i); // LEGS_WALK
        } else if (strcmp(partName, "upper") == 0) {
            for (int i = 0; i < 16; i++) frames.push_back(155 + i); // TORSO_STAND
            fpsOut = 16.0f;
        }
    };

    const char* partFiles[3] = {"lower", "upper", "head"};
    const char* wantA[3] = {"LEGS_WALK", "TORSO_WALK", "HEAD_IDLE"};
    const char* wantB[3] = {"LEGS_RUN", "TORSO_STAND", ""};

    for (const auto& dir : candidates) {
        if (modelCount_ >= 3) break;
        parseAnims(dir);
        Md3Model mdl;
        for (const auto& a : anims) {
            if (a.name == "BOTH_DEATH1") mdl.deathRanges[0] = {a.first, a.num, a.fps};
            else if (a.name == "BOTH_DEATH2") mdl.deathRanges[1] = {a.first, a.num, a.fps};
            else if (a.name == "BOTH_DEATH3") mdl.deathRanges[2] = {a.first, a.num, a.fps};
        }
        Md3PartData loadedParts[3];
        bool okAll = true;
        for (int pi = 0; pi < 3 && okAll; pi++) {
            std::vector<unsigned char> bytes;
            if (!findEntry(pk3Paths, dir + "/" + partFiles[pi] + ".md3", bytes)) { okAll = false; break; }
            if (!parsePart(bytes, loadedParts[pi])) { okAll = false; break; }
            animFramesFor(partFiles[pi], wantA[pi], wantB[pi],
                          loadedParts[pi].walkFrames, loadedParts[pi].walkFps);
            if (loadedParts[pi].walkFrames.empty()) loadedParts[pi].walkFrames = {0};
            // Clamp frames to the part's frame count
            for (int& f : loadedParts[pi].walkFrames)
                f = f < 0 ? 0 : (f >= loadedParts[pi].numFrames ? loadedParts[pi].numFrames - 1 : f);
            if (pi == 0) loadedParts[pi].bodyTags = readTags(bytes, "tag_torso");
            if (pi == 1) {
                loadedParts[pi].bodyTags = readTags(bytes, "tag_head");
                loadedParts[pi].weaponTags = readTags(bytes, "tag_weapon");
            }
        }
        if (!okAll) continue;
        if (!ensureShader()) return false;
        for (int pi = 0; pi < 3; pi++) {
            if (!uploadPart(loadedParts[pi], dir + "/" + partFiles[pi], pk3Paths)) { okAll = false; break; }
            mdl.parts[pi] = std::move(loadedParts[pi]);
        }
        if (!okAll) {
            for (auto& p : mdl.parts) deletePartGL(p);
            continue;
        }
        mdl.loaded = true;
        mdl.dir = dir;
        models_[modelCount_++] = std::move(mdl);
        if (modelCount_ == 1) modelDir_ = dir;
        loaded_ = true;
        // Weapons (frame 0), attached via tag_weapon at draw time.
        // Missing weapons are non-fatal: bots stay unarmed then.
        // Loaded once, on the first successful model.
        if (modelCount_ == 1) {
            const char* weaponPaths[5] = {
                "models/weapons2/gauntlet/gauntlet.md3",
                "models/weapons2/railgun/railgun.md3",
                "models/weapons2/rocketl/rocketl.md3",
                "models/weapons2/lightning/lightning.md3",
                "models/weapons2/plasma/plasma.md3",
            };
            const char* weaponTexDirs[5] = {
                "models/weapons2/gauntlet/gauntlet",
                "models/weapons2/railgun/railgun",
                "models/weapons2/rocketl/rocketl",
                "models/weapons2/lightning/lightning",
                "models/weapons2/plasma/plasma",
            };
            int loadedWeapons = 0;
            for (int wi = 0; wi < 5; wi++) {
                std::vector<unsigned char> wbytes;
                if (!findEntry(pk3Paths, weaponPaths[wi], wbytes)) continue;
                Md3PartData wp;
                if (!parsePart(wbytes, wp)) continue;
                wp.walkFrames = {0};
                if (!uploadPart(wp, weaponTexDirs[wi], pk3Paths)) continue;
                weaponParts_[wi] = std::move(wp);
                weaponLoaded_[wi] = true;
                loadedWeapons++;
            }
            if (loadedWeapons > 0)
                printf("md3 weapons: %d/5 loaded (gauntlet/railgun/rocketl/lightning/plasma)\n", loadedWeapons);
            // Muzzle flashes per weapon (gauntlet has none)
            const char* flashPaths[5] = {
                nullptr,
                "models/weapons2/railgun/railgun_flash.md3",
                "models/weapons2/rocketl/rocketl_flash.md3",
                "models/weapons2/lightning/lightning_flash.md3",
                "models/weapons2/plasma/plasma_flash.md3",
            };
            const char* flashTexDirs[5] = {
                nullptr,
                "models/weapons2/railgun/railgun_flash",
                "models/weapons2/rocketl/rocketl_flash",
                "models/weapons2/lightning/lightning_flash",
                "models/weapons2/plasma/plasma_flash",
            };
            int loadedFlashes = 0;
            for (int wi = 1; wi < 5; wi++) {
                std::vector<unsigned char> fbytes;
                if (!findEntry(pk3Paths, flashPaths[wi], fbytes)) continue;
                Md3PartData fp;
                if (!parsePart(fbytes, fp)) continue;
                fp.walkFrames = {0};
                if (!uploadPart(fp, flashTexDirs[wi], pk3Paths)) continue;
                for (auto& sf : fp.surfs)
                    if (sf.tex == whiteTex_) sf.tex = glowTex_;
                flashParts_[wi] = std::move(fp);
                flashLoaded_[wi] = true;
                loadedFlashes++;
            }
            if (loadedFlashes > 0)
                printf("md3 flashes: %d/4 loaded\n", loadedFlashes);
        }
        printf("md3 model[%d]: %s (lower/upper/head, walk frames %zu/%zu/%zu)\n",
               modelCount_ - 1, dir.c_str(),
               models_[modelCount_ - 1].parts[0].walkFrames.size(),
               models_[modelCount_ - 1].parts[1].walkFrames.size(),
               models_[modelCount_ - 1].parts[2].walkFrames.size());
        if (modelCount_ >= 3) break;
    }
    if (modelCount_ > 0) {
        printf("md3 models: %d loaded (%s%s%s%s%s)\n", modelCount_,
               models_[0].dir.c_str(),
               modelCount_ > 1 ? ", " : "", modelCount_ > 1 ? models_[1].dir.c_str() : "",
               modelCount_ > 2 ? ", " : "", modelCount_ > 2 ? models_[2].dir.c_str() : "");
    }
    return modelCount_ > 0;
}

void Md3Library::deletePartGL(Md3PartData& part) {
    if (part.vao) glDeleteVertexArrays(1, &part.vao);
    if (part.vbo) glDeleteBuffers(1, &part.vbo);
    if (part.ebo) glDeleteBuffers(1, &part.ebo);
    part.vao = part.vbo = part.ebo = 0;
    for (auto& sf : part.surfs) {
        if (sf.tex && sf.tex != whiteTex_ && sf.tex != glowTex_) glDeleteTextures(1, &sf.tex);
        sf.tex = 0;
    }
}

void Md3Library::shutdown() {
    for (auto& mdl : models_)
        for (auto& p : mdl.parts) deletePartGL(p);
    for (auto& p : weaponParts_) deletePartGL(p);
    for (auto& p : flashParts_) deletePartGL(p);
    if (whiteTex_) glDeleteTextures(1, &whiteTex_);
    whiteTex_ = 0;
    if (glowTex_) glDeleteTextures(1, &glowTex_);
    glowTex_ = 0;
    if (shaderProgram_) glDeleteProgram(shaderProgram_);
    shaderProgram_ = 0;
    shaderTried_ = false;
    loaded_ = false;
}

// Muzzle flash: additive, so its dark edges vanish; no depth write.
void Md3Library::drawFlash(const Md3PartData& fp, const float m[16], const Vec3& tint) {
    const GLboolean blendWasOn = glIsEnabled(GL_BLEND);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE);
    glBindVertexArray(fp.vao);
    glUniformMatrix4fv(locModel_, 1, GL_FALSE, m);
    glUniform3f(locTint_, tint.x, tint.y, tint.z);
    for (const auto& sf : fp.surfs) {
        glBindTexture(GL_TEXTURE_2D, sf.tex ? sf.tex : whiteTex_);
        glDrawElementsBaseVertex(GL_TRIANGLES, (GLsizei)sf.indexCount, GL_UNSIGNED_INT,
                                 (void*)(sf.indexOffset * sizeof(uint32_t)), sf.baseVert);
    }
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (!blendWasOn) glDisable(GL_BLEND);
}

void Md3Library::draw(const float* proj, const float* view, const Vec3& viewPos,
                      const float model[16], float animTime, float seed, const Vec3& tint,
                      int weaponIdx, int deathKind, float deathElapsed, float flashTimer,
                      int modelIdx, float alpha) {
    if (!loaded_ || !shaderProgram_) return;
    if (alpha < 1.0f) {
        // Depth only first, so the far side of the body does not shine
        // through the near one; no muzzle flash in that pass.
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        draw(proj, view, viewPos, model, animTime, seed, tint, weaponIdx, deathKind, deathElapsed, 0.0f, modelIdx);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }
    GLint depthFunc = GL_LESS;
    const GLboolean blendWasOn = glIsEnabled(GL_BLEND);
    if (alpha < 1.0f) {
        glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
        glDepthFunc(GL_LEQUAL);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    const Md3Model& mdl = (modelIdx >= 0 && modelIdx < modelCount_ && models_[modelIdx].loaded)
                              ? models_[modelIdx]
                              : models_[0];
    glUseProgram(shaderProgram_);
    glUniformMatrix4fv(locProj_, 1, GL_FALSE, proj);
    glUniformMatrix4fv(locView_, 1, GL_FALSE, view);
    glUniformMatrix4fv(locModel_, 1, GL_FALSE, model);
    glUniform3f(locTint_, tint.x, tint.y, tint.z);
    glUniform3f(locCamPos_, viewPos.x, viewPos.y, viewPos.z);
    glUniform1f(locAlpha_, alpha);
    glActiveTexture(GL_TEXTURE0);
    int upperFrame = -1;
    // Each part hangs on the tag of the one below. All three used to be
    // drawn at the pelvis: heads sat inside the torso, and a crouching
    // pose left the torso floating above the legs.
    float partM[16], upperM[16];
    memcpy(partM, model, sizeof(partM));
    memcpy(upperM, model, sizeof(upperM));
    for (int pi = 0; pi < 3; pi++) {
        const auto& part = mdl.parts[pi];
        if (part.vao == 0 || part.walkFrames.empty()) continue;
        int frame;
        if (deathKind >= 0 && deathKind <= 2) {
            const DeathRange& dr = mdl.deathRanges[deathKind];
            int di = dr.fps > 0 ? (int)(deathElapsed * dr.fps) : 0;
            if (di < 0) di = 0;
            if (di >= dr.num) di = dr.num - 1;
            frame = dr.first + di;
            if (frame >= part.numFrames) frame = part.numFrames - 1;
        } else {
            int idx = (int)(animTime * part.walkFps + seed) % (int)part.walkFrames.size();
            if (idx < 0) idx += (int)part.walkFrames.size();
            frame = part.walkFrames[idx];
        }
        if (pi == 1) {
            upperFrame = frame;
            memcpy(upperM, partM, sizeof(upperM));
        }
        glUniformMatrix4fv(locModel_, 1, GL_FALSE, partM);
        glBindVertexArray(part.vao);
        for (const auto& sf : part.surfs) {
            glBindTexture(GL_TEXTURE_2D, sf.tex ? sf.tex : whiteTex_);
            glDrawElementsBaseVertex(GL_TRIANGLES, (GLsizei)sf.indexCount, GL_UNSIGNED_INT,
                                     (void*)(sf.indexOffset * sizeof(uint32_t)),
                                     sf.baseVert + frame * sf.numVerts);
        }
        if (frame < (int)part.bodyTags.size()) {
            float next[16];
            attachToTag(partM, part.bodyTags[frame], next);
            memcpy(partM, next, sizeof(partM));
        }
    }
    // Weapon attached via the upper part's tag_weapon (frame-matched).
    if (deathKind < 0 && weaponIdx >= 0 && weaponIdx < 5 && weaponLoaded_[weaponIdx] &&
        upperFrame >= 0 && upperFrame < (int)mdl.parts[1].weaponTags.size() &&
        !mdl.parts[1].weaponTags.empty()) {
        float wm[16];
        attachToTag(upperM, mdl.parts[1].weaponTags[upperFrame], wm);
        const Md3PartData& wp = weaponParts_[weaponIdx];
        glBindVertexArray(wp.vao);
        glUniformMatrix4fv(locModel_, 1, GL_FALSE, wm);
        for (const auto& sf : wp.surfs) {
            glBindTexture(GL_TEXTURE_2D, sf.tex ? sf.tex : whiteTex_);
            glDrawElementsBaseVertex(GL_TRIANGLES, (GLsizei)sf.indexCount, GL_UNSIGNED_INT,
                                     (void*)(sf.indexOffset * sizeof(uint32_t)), sf.baseVert);
        }
        // Muzzle flash at the weapon's tag_flash while the flash timer runs
        if (flashTimer > 0.0f && flashLoaded_[weaponIdx] && wp.hasFlashTag) {
            float fm[16];
            attachToTag(wm, wp.flashTag, fm);
            drawFlash(flashParts_[weaponIdx], fm, Vec3(1.6f, 1.4f, 1.0f));
            glUniform3f(locTint_, tint.x, tint.y, tint.z);
        }
        glUniformMatrix4fv(locModel_, 1, GL_FALSE, model);
    }
    glBindVertexArray(0);
    if (alpha < 1.0f) {
        glUniform1f(locAlpha_, 1.0f);
        glDepthFunc((GLenum)depthFunc);
        if (!blendWasOn) glDisable(GL_BLEND);
    }
}

bool Md3Library::drawViewmodel(const float* proj, const float* view, const Vec3& camPos,
                               float yaw, float pitch, int weaponIdx, float kick, float time) {
    if (!loaded_ || !shaderProgram_ || weaponIdx < 0 || weaponIdx >= 5 ||
        !weaponLoaded_[weaponIdx])
        return false;
    Vec3 fwd(sinf(yaw) * cosf(pitch), -sinf(pitch), -cosf(yaw) * cosf(pitch));
    Vec3 right = fwd.cross(Vec3(0, 1, 0)).normalized();
    Vec3 upv = right.cross(fwd);
    float bob = sinf(time * 7.0f) * 0.02f;
    float fwdDist = 0.85f - kick * 0.12f;
    float rightDist = 0.55f;
    float upDist = -0.52f + bob + kick * 0.04f;
    Vec3 pos = camPos + fwd * fwdDist + right * rightDist + upv * upDist;
    const float sc = 0.038f; // Q3 units -> game units (same scale as bots)
    // Model space is Q3 converted like the vertices (x, z, -y): local +x
    // is the barrel (Q3 forward), +y up, +z Q3 right. Map them onto the
    // view's forward / up / right. (This used to put +x on right, so the
    // gun hung sideways across the screen, seen from its side.)
    float vm[16] = {
        fwd.x * sc, fwd.y * sc, fwd.z * sc, 0,
        upv.x * sc, upv.y * sc, upv.z * sc, 0,
        right.x * sc, right.y * sc, right.z * sc, 0,
        pos.x, pos.y, pos.z, 1
    };
    glUseProgram(shaderProgram_);
    glUniformMatrix4fv(locProj_, 1, GL_FALSE, proj);
    glUniformMatrix4fv(locView_, 1, GL_FALSE, view);
    glUniformMatrix4fv(locModel_, 1, GL_FALSE, vm);
    glUniform3f(locTint_, 1.0f, 1.0f, 1.0f);
    glUniform3f(locCamPos_, camPos.x, camPos.y, camPos.z);
    glUniform1f(locAlpha_, 1.0f);
    const Md3PartData& wp = weaponParts_[weaponIdx];
    glBindVertexArray(wp.vao);
    glActiveTexture(GL_TEXTURE0);
    for (const auto& sf : wp.surfs) {
        glBindTexture(GL_TEXTURE_2D, sf.tex ? sf.tex : whiteTex_);
        glDrawElementsBaseVertex(GL_TRIANGLES, (GLsizei)sf.indexCount, GL_UNSIGNED_INT,
                                 (void*)(sf.indexOffset * sizeof(uint32_t)), sf.baseVert);
    }
    // Muzzle flash while the recoil kick is high (just fired)
    if (kick > 0.35f && flashLoaded_[weaponIdx] && wp.hasFlashTag) {
        float fm[16];
        attachToTag(vm, wp.flashTag, fm);
        // Viewmodel flash is ~1.4u from the camera: shrink it so the
        // burst frames the muzzle instead of filling the screen.
        const float flashScale = 0.35f;
        for (int i = 0; i < 3; i++) {
            fm[i * 4 + 0] *= flashScale;
            fm[i * 4 + 1] *= flashScale;
            fm[i * 4 + 2] *= flashScale;
        }
        drawFlash(flashParts_[weaponIdx], fm, Vec3(0.95f, 0.85f, 0.65f));
        glUniform3f(locTint_, 1.0f, 1.0f, 1.0f);
    }
    glBindVertexArray(0);
    return true;
}
