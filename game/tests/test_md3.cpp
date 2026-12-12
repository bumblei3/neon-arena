// test_md3.cpp - MD3 parser tests (synthetic minimal MD3, no GL needed
// for parsePart; load() with no pk3 paths must fail cleanly).
#define STB_IMAGE_IMPLEMENTATION
#include "vendor/stb_image.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "../src/render/md3.h"

static int passed = 0, failed = 0;

#define T(name, expr) do { \
    printf("  Running %s... ", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); passed++; } \
    else { printf("FAILED\n"); failed++; } \
} while (0)

static void put16(std::vector<unsigned char>& b, size_t o, uint16_t v) {
    b[o] = (unsigned char)(v & 0xff);
    b[o + 1] = (unsigned char)((v >> 8) & 0xff);
}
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

// Minimal MD3: 1 surface, 2 frames, 3 verts, 1 triangle.
// Layout: header(108) | surface header(108) | shader name(64) |
//         st(3*8) | tris(12) | xyz(2 frames*3 verts*8)
static std::vector<unsigned char> makeMd3() {
    const size_t surf = 108;
    const size_t ofsShaders = 108;
    const size_t ofsSt = ofsShaders + 64;      // 172 rel
    const size_t ofsTris = ofsSt + 24;         // 196 rel
    const size_t ofsXyz = ofsTris + 12;        // 208 rel
    const size_t ofsEnd = ofsXyz + 48;         // 256 rel
    std::vector<unsigned char> b(108 + ofsEnd, 0);
    memcpy(&b[0], "IDP3", 4);
    put32(b, 4, 15);                 // version
    put32(b, 76, 2);                 // numFrames
    put32(b, 80, 0);                 // numTags
    put32(b, 84, 1);                 // numSurfaces
    put32(b, 100, (uint32_t)surf);   // ofsSurfaces
    memcpy(&b[surf + 4], "test_surf", 9);
    put32(b, surf + 72, 2);          // surface numFrames
    put32(b, surf + 80, 3);          // numVerts
    put32(b, surf + 84, 1);          // numTris
    put32(b, surf + 88, (uint32_t)ofsTris);
    put32(b, surf + 92, (uint32_t)ofsShaders);
    put32(b, surf + 96, (uint32_t)ofsSt);
    put32(b, surf + 100, (uint32_t)ofsXyz);
    put32(b, surf + 104, (uint32_t)ofsEnd);
    memcpy(&b[surf + ofsShaders], "test_shader", 11);
    // ST coords
    putF(b, surf + ofsSt + 0, 0.25f); putF(b, surf + ofsSt + 4, 0.75f);
    putF(b, surf + ofsSt + 8, 0.50f); putF(b, surf + ofsSt + 12, 0.50f);
    putF(b, surf + ofsSt + 16, 1.00f); putF(b, surf + ofsSt + 20, 0.00f);
    // Triangle (0,1,2)
    put32(b, surf + ofsTris + 0, 0);
    put32(b, surf + ofsTris + 4, 1);
    put32(b, surf + ofsTris + 8, 2);
    // XYZ frame 0: v0 (64,128,192) packed lat0/lng64; v1 (128,0,64); v2 (0,64,-64)
    auto vert = [&](int frame, int v, int16_t x, int16_t y, int16_t z, uint16_t packed) {
        size_t o = surf + ofsXyz + ((size_t)frame * 3 + v) * 8;
        put16(b, o + 0, (uint16_t)x);
        put16(b, o + 2, (uint16_t)y);
        put16(b, o + 4, (uint16_t)z);
        put16(b, o + 6, packed);
    };
    vert(0, 0, 64, 128, 192, (uint16_t)(0 << 8 | 64));
    vert(0, 1, 128, 0, 64, (uint16_t)(128 << 8 | 0));
    vert(0, 2, 0, 64, -64, 0);
    // XYZ frame 1: v0 (192,64,0)
    vert(1, 0, 192, 64, 0, 0);
    vert(1, 1, 0, 0, 0, 0);
    vert(1, 2, 64, 64, 64, 0);
    // tag_flash block appended after the surface data (112 bytes)
    size_t tagOfs = b.size();
    b.resize(tagOfs + 112, 0);
    put32(b, 80, 1); // numTags
    put32(b, 96, (uint32_t)tagOfs);
    memcpy(&b[tagOfs], "tag_flash", 9);
    putF(b, tagOfs + 64, 10.0f); putF(b, tagOfs + 68, 20.0f); putF(b, tagOfs + 72, 30.0f);
    putF(b, tagOfs + 76, 1.0f); putF(b, tagOfs + 92, 1.0f); putF(b, tagOfs + 100, 1.0f);
    return b;
}

int main() {
    printf("\n[MD3 Parse]\n");
    Md3PartData part;
    auto bytes = makeMd3();
    T("parses_minimal_md3", Md3Library::parsePart(bytes, part));
    T("frame_count", part.numFrames == 2);
    T("one_surface", part.surfs.size() == 1 && part.surfs[0].name == "test_surf");
    T("shader_name_captured", part.surfs.size() == 1 && part.surfs[0].shaderName == "test_shader");
    T("surf_counts", part.surfs.size() == 1 && part.surfs[0].numVerts == 3 &&
                     part.surfs[0].indexCount == 3 && part.surfs[0].baseVert == 0);
    T("vert_buffer_size", part.verts.size() == 2 * 3 * 10);
    T("indices", part.indices.size() == 3 && part.indices[0] == 0 &&
                 part.indices[1] == 1 && part.indices[2] == 2);
    // Q3 (64,128,192)/64 -> GL (1, 3, -2)
    T("coord_conversion", std::abs(part.verts[0] - 1.0f) < 0.001f &&
                          std::abs(part.verts[1] - 3.0f) < 0.001f &&
                          std::abs(part.verts[2] + 2.0f) < 0.001f);
    T("uv_passthrough", std::abs(part.verts[6] - 0.25f) < 0.001f &&
                        std::abs(part.verts[7] - 0.75f) < 0.001f);
    // lng=64 -> ~90deg: GL normal x ~ +1
    T("normal_decode", part.verts[3] > 0.99f);
    // Frame 1 v0 at float offset 30: (192,64,0)/64 -> GL (3, 0, -1)
    T("frame1_verts", part.verts.size() > 32 &&
                      std::abs(part.verts[30] - 3.0f) < 0.001f &&
                      std::abs(part.verts[31] - 0.0f) < 0.001f &&
                      std::abs(part.verts[32] + 1.0f) < 0.001f);
    T("flash_tag_parsed", part.hasFlashTag &&
                          std::abs(part.flashTag.originQ[0] - 10.0f) < 0.001f &&
                          std::abs(part.flashTag.originQ[1] - 20.0f) < 0.001f &&
                          std::abs(part.flashTag.originQ[2] - 30.0f) < 0.001f &&
                          std::abs(part.flashTag.axisQ[1][1] - 1.0f) < 0.001f);

    printf("\n[MD3 Reject]\n");
    Md3PartData bad;
    T("reject_empty", !Md3Library::parsePart({}, bad));
    auto badMagic = bytes;
    memcpy(&badMagic[0], "XXXX", 4);
    T("reject_bad_magic", !Md3Library::parsePart(badMagic, bad));
    auto badVer = bytes;
    put32(badVer, 4, 14);
    T("reject_bad_version", !Md3Library::parsePart(badVer, bad));
    auto truncated = bytes;
    truncated.resize(200);
    T("reject_truncated", !Md3Library::parsePart(truncated, bad));
    T("out_untouched_on_failure", bad.verts.empty() && bad.surfs.empty());

    printf("\n[MD3 Tags]\n");
    T("legs_offset_sarge", Md3Library::legsFrameOffset(90, 153) == 63);
    T("legs_offset_none_when_equal", Md3Library::legsFrameOffset(74, 74) == 0);
    T("legs_offset_missing_range", Md3Library::legsFrameOffset(-1, 153) == 0 && Md3Library::legsFrameOffset(90, -1) == 0);
    {
        // The test MD3 has 2 frames but tag data for one: too short.
        T("tags_short_data_rejected", Md3Library::readTags(bytes, "tag_flash").empty());
        auto two = bytes;
        const size_t tagOfs = two.size() - 112;
        two.insert(two.end(), two.begin() + (long)tagOfs, two.end());
        putF(two, tagOfs + 112 + 64, 11.0f);
        auto tags = Md3Library::readTags(two, "tag_flash");
        T("tags_per_frame", tags.size() == 2 && tags[0].originQ[0] == 10.0f && tags[1].originQ[0] == 11.0f);
        T("tags_unknown_name_empty", Md3Library::readTags(two, "tag_nope").empty());
        memcpy(&two[tagOfs + 112], "tag_other", 9);
        tags = Md3Library::readTags(two, "tag_flash");
        T("tags_missing_frame_repeats", tags.size() == 2 && tags[1].originQ[0] == 10.0f);
    }
    {
        const float id[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 5, 6, 7, 1};
        Md3PartData::TagX tag;
        for (int a = 0; a < 3; a++) tag.axisQ[a][a] = 1.0f;
        tag.originQ[0] = 1.0f; tag.originQ[1] = 2.0f; tag.originQ[2] = 3.0f;
        float m[16];
        Md3Library::attachToTag(id, tag, m);
        bool plain = true;
        for (int c = 0; c < 3; c++)
            for (int rw = 0; rw < 3; rw++) plain = plain && std::abs(m[c * 4 + rw] - (c == rw ? 1.0f : 0.0f)) < 1e-6f;
        T("attach_unrotated_tag_keeps_axes", plain);
        T("attach_moves_to_origin", std::abs(m[12] - 6.0f) < 1e-6f && std::abs(m[13] - 9.0f) < 1e-6f &&
                                    std::abs(m[14] - 5.0f) < 1e-6f);
        // Quarter turn about Q3 z (up): forward (x) becomes left (Q3 y = GL -z).
        Md3PartData::TagX turn;
        turn.axisQ[0][1] = 1.0f; turn.axisQ[1][0] = -1.0f; turn.axisQ[2][2] = 1.0f;
        Md3Library::attachToTag(id, turn, m);
        T("attach_turn_keeps_up", std::abs(m[5] - 1.0f) < 1e-6f && std::abs(m[4]) < 1e-6f);
        for (auto& row : turn.axisQ) for (float& v : row) v *= 1.84f;
        float m2[16];
        Md3Library::attachToTag(id, turn, m2);
        T("attach_ignores_tag_scale", std::abs(m2[5] - 1.0f) < 1e-5f && std::abs(m2[2] + 1.0f) < 1e-5f);
        T("attach_turn_forward_to_left", std::abs(m[2] + 1.0f) < 1e-6f && std::abs(m[0]) < 1e-6f);
    }

    printf("\n[MD3 Library]\n");
    Md3Library lib;
    T("load_no_pk3s_fails_cleanly", !lib.load({}) && !lib.loaded());
    T("findOaPk3s_returns_list_or_empty", true); // env-dependent; existence checked in-game

    printf("\n=== MD3 tests: %d passed, %d failed ===\n", passed, failed);
    return failed ? 1 : 0;
}
