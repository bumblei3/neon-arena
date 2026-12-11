// neon-bsp-info - inspect OpenArena/Quake3 pk3 archives and BSP maps
//
// First step of OA compatibility for the prototype (ROADMAP: Stufe 0):
// prove we can read the data side — list .bsp maps inside a pk3, parse
// the BSP38 header/lumps, and summarize entities, shaders and bounds.
// Rendering/collision come in later steps; this tool only reads.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <zlib.h>

namespace {

// Quake3 (v38) lump names
const char* kLumpNames38[17] = {
    "entities", "shaders", "planes", "nodes", "leafs", "leaffaces",
    "leafbrushes", "models", "brushes", "brushsides", "vertices",
    "indices", "faces", "lightmaps", "lightgrid", "visibility", "faces2"
};
// OpenArena/ioquake3 (v46) lump names — see oa-gamecode qcommon/qfiles.h:
// lump 12 = fogs, 13 = surfaces (drawsurfs), 14 = lightmaps, 16 = visibility.
const char* kLumpNames46[17] = {
    "entities", "shaders", "planes", "nodes", "leafs", "leaffaces",
    "leafbrushes", "models", "brushes", "brushsides", "vertices",
    "indices", "fogs", "surfaces", "lightmaps", "lightgrid", "visibility"
};

uint32_t rd32(const unsigned char* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
uint16_t rd16(const unsigned char* p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

std::vector<unsigned char> readFile(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return {};
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<unsigned char> buf((size_t)n);
    if (n > 0 && fread(buf.data(), 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        return {};
    }
    fclose(f);
    return buf;
}

struct ZipEntry {
    std::string name;
    uint16_t method = 0;
    uint32_t compSize = 0;
    uint32_t uncompSize = 0;
    uint32_t localOffset = 0;
};

// Minimal PK3 (zip) reader: central directory + store/deflate extract.
bool listZip(const std::vector<unsigned char>& buf, std::vector<ZipEntry>& out) {
    if (buf.size() < 22) return false;
    // Find End Of Central Directory by scanning backwards.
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
        e.name.assign((const char*)&buf[p + 46], nameLen);
        if (e.compSize == 0xFFFFFFFFu || e.uncompSize == 0xFFFFFFFFu) {
            fprintf(stderr, "  zip64 entry not supported: %s\n", e.name.c_str());
            return false;
        }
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
    fprintf(stderr, "  unsupported zip method %u for %s\n", e.method, e.name.c_str());
    return false;
}

// Parse one BSP image. Returns false on structural errors.
bool parseBsp(const unsigned char* data, size_t size, const char* label) {
    printf("== %s (%zu bytes)\n", label, size);
    if (size < 8 + 17 * 8 || memcmp(data, "IBSP", 4) != 0) {
        printf("  ERROR: not a BSP file (bad magic/size)\n");
        return false;
    }
    int32_t version = (int32_t)rd32(data + 4);
    // OA/ioquake3 maps use BSP v46 (44-byte drawverts with packed color;
    // surfaces in lump 13, lightmaps in lump 14 — see oa-gamecode
    // qcommon/qfiles.h). Q3 retail is v38 (56-byte verts, faces lump 12).
    bool isV38 = version == 38, isV46 = version == 46;
    const char* const* lumpNames = isV46 ? kLumpNames46 : kLumpNames38;
    printf("  BSP version %d%s\n", version,
           (isV38 || isV46) ? "" : " (expected 38 Q3 / 46 OA)");
    struct Lump { uint32_t ofs, len; };
    Lump lumps[17];
    bool ok = true;
    for (int i = 0; i < 17; i++) {
        lumps[i].ofs = rd32(data + 8 + i * 8);
        lumps[i].len = rd32(data + 8 + i * 8 + 4);
        bool valid = lumps[i].len == 0 ||
                     (size_t)lumps[i].ofs + lumps[i].len <= size;
        if (!valid) {
            printf("  ERROR: lump %s out of bounds (ofs %u len %u)\n",
                   lumpNames[i], lumps[i].ofs, lumps[i].len);
            ok = false;
        }
    }
    struct Sized { const char* name; uint32_t per; };
    // Well-known strides: dshader 72, dplane 16, dvertex 56 (v38) / 44
    // (v46, packed color), dindex 2 (ushort), dface 96 (v38 lump 12),
    // dsurface 104 (v46 lump 13), lightmap page 128*128*3, dmodel 40.
    const Sized sized[] = {
        {"shaders", 72}, {"planes", 16}, {"vertices", (uint32_t)(isV46 ? 44 : 56)},
        {"indices", (uint32_t)(isV46 ? 4 : 2)}, {"faces", 96}, {"surfaces", 104},
        {"lightmaps", 128 * 128 * 3}, {"models", 40},
    };
    for (int i = 0; i < 17; i++) {
        printf("  %-12s %8u bytes", lumpNames[i], lumps[i].len);
        for (const auto& s : sized) {
            if (strcmp(lumpNames[i], s.name) == 0) {
                printf("  (= %u entries", lumps[i].len / s.per);
                if (lumps[i].len % s.per) printf(", NOT multiple of %u!", s.per);
                printf(")");
            }
        }
        printf("\n");
    }
    if (!isV38 && !isV46) ok = false;

    // Entities: count classnames.
    if (lumps[0].len > 0 && (size_t)lumps[0].ofs + lumps[0].len <= size) {
        std::string ents((const char*)data + lumps[0].ofs, lumps[0].len);
        std::map<std::string, int> counts;
        size_t pos = 0;
        const std::string needle = "\"classname\"";
        while ((pos = ents.find(needle, pos)) != std::string::npos) {
            size_t q1 = ents.find('"', pos + needle.size());
            size_t q2 = q1 == std::string::npos ? q1 : ents.find('"', q1 + 1);
            if (q1 != std::string::npos && q2 != std::string::npos) {
                counts[ents.substr(q1 + 1, q2 - q1 - 1)]++;
            }
            pos += needle.size();
        }
        printf("  entities: %zu classnames\n", counts.size());
        int shown = 0;
        for (const auto& kv : counts) {
            if (shown++ >= 10) { printf("  ... (%zu more)\n", counts.size() - 10); break; }
            printf("    %-24s x%d\n", kv.first.c_str(), kv.second);
        }
    }

    // Shaders: 64-byte names.
    if (lumps[1].len >= 72) {
        uint32_t n = lumps[1].len / 72;
        printf("  shaders (%u):", n);
        for (uint32_t i = 0; i < n && i < 8; i++) {
            const char* nm = (const char*)data + lumps[1].ofs + i * 72;
            printf(" %s", nm);
        }
        if (n > 8) printf(" ...");
        printf("\n");
    }

    // World bounds from model 0 (mins/maxs floats).
    if (lumps[7].len >= 40 && (size_t)lumps[7].ofs + 40 <= size) {
        const float* f = (const float*)(data + lumps[7].ofs);
        printf("  world bounds mins(%.0f %.0f %.0f) maxs(%.0f %.0f %.0f)\n",
               f[0], f[1], f[2], f[3], f[4], f[5]);
    }
    printf("\n");
    return ok;
}

bool hasSuffix(const std::string& s, const char* suf) {
    size_t n = strlen(suf);
    return s.size() >= n && s.compare(s.size() - n, n, suf) == 0;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        printf("Usage: %s <map.pk3|map.bsp> [map-name-substring]\n", argv[0]);
        return 1;
    }
    const char* path = argv[1];
    const char* filter = argc > 2 ? argv[2] : "";
    std::vector<unsigned char> buf = readFile(path);
    if (buf.empty()) {
        fprintf(stderr, "cannot read %s\n", path);
        return 1;
    }
    if (hasSuffix(path, ".bsp")) {
        return parseBsp(buf.data(), buf.size(), path) ? 0 : 1;
    }
    std::vector<ZipEntry> entries;
    if (!listZip(buf, entries)) {
        fprintf(stderr, "%s is not a readable zip/pk3 archive\n", path);
        return 1;
    }
    int maps = 0, parsed = 0;
    bool allOk = true;
    for (const auto& e : entries) {
        if (!hasSuffix(e.name, ".bsp")) continue;
        if (filter[0] && e.name.find(filter) == std::string::npos) continue;
        maps++;
        std::vector<unsigned char> data;
        if (!extractZip(buf, e, data)) {
            printf("== %s\n  ERROR: extract failed\n", e.name.c_str());
            allOk = false;
            continue;
        }
        if (parseBsp(data.data(), data.size(), e.name.c_str())) parsed++;
        else allOk = false;
    }
    printf("maps in archive: %d, parsed ok: %d/%d\n", maps, parsed, maps);
    return (maps > 0 && allOk) ? 0 : 1;
}
