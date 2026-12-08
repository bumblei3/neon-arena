// menu_text.cpp - Menu font from a baked DejaVu Sans Mono Bold atlas
//
// Atlas layout (tools/generate_menu_font.py): ASCII 32..126 in a
// 10-column grid of uniform cells. Constants below must match the
// generator output.
#include "menu_text.h"
#include "perf_profiler.h"
#include "shader.h"
#include <SDL.h>
#include <GL/glew.h>
#include <cstdio>
#include <cstring>
#include <vector>
#include "vendor/stb_image.h" // declarations only; texture.cpp provides the implementation

namespace {

constexpr int MENU_FONT_COLS = 10;
constexpr int MENU_FONT_CELL_W = 41;
constexpr int MENU_FONT_CELL_H = 69;
constexpr float MENU_FONT_ADVANCE_PX = 28.906f;
// Full cell height in NDC at scale 1.0 (cap height ends up ≈ the old
// bitmap font's glyph height, so menu layout metrics barely move).
constexpr float MENU_FONT_GLYPH_H_NDC = 0.09f;

const char* menuTextVertSrc = R"(
    #version 330 core
    layout(location = 0) in vec2 aPos;
    layout(location = 1) in vec2 aUV;
    layout(location = 2) in vec3 aColor;
    uniform mat4 proj;
    out vec2 vUV;
    out vec3 vColor;
    void main() {
        gl_Position = proj * vec4(aPos, 0.0, 1.0);
        vUV = aUV;
        vColor = aColor;
    }
)";

const char* menuTextFragSrc = R"(
    #version 330 core
    in vec2 vUV;
    in vec3 vColor;
    out vec4 FragColor;
    uniform sampler2D uTexture;
    void main() {
        float alpha = texture(uTexture, vUV).r;
        FragColor = vec4(vColor, alpha);
    }
)";

std::vector<std::string> atlasCandidates() {
    std::vector<std::string> paths;
    const char* base = SDL_GetBasePath();
    std::string baseStr = base ? base : "";
    paths.push_back(baseStr + "assets/fonts/menu_atlas.png");                    // tarball / repo build dir
    paths.push_back(baseStr + "fonts/menu_atlas.png");                           // flat windows staging
    paths.push_back(baseStr + "../share/neon-arena-prototype/fonts/menu_atlas.png"); // AppImage usr/bin -> usr/share
    paths.push_back("assets/fonts/menu_atlas.png");                              // cwd = prototype dir (dev/CI)
    paths.push_back("prototypes/sdl2-gl3/assets/fonts/menu_atlas.png");          // cwd = repo root
    return paths;
}

} // namespace

bool MenuTextRenderer::init(TextRenderer* fallback) {
    fallback_ = fallback;

    unsigned char* pixels = nullptr;
    int w = 0, h = 0, channels = 0;
    for (const std::string& path : atlasCandidates()) {
        pixels = stbi_load(path.c_str(), &w, &h, &channels, 1);
        if (pixels) break;
    }
    if (!pixels) {
        return false; // draw calls fall back to the bitmap renderer
    }
    atlasWidth_ = w;
    atlasHeight_ = h;

    glGenTextures(1, &atlasTexture_);
    glBindTexture(GL_TEXTURE_2D, atlasTexture_);
    // Atlas rows are 410 bytes (not a multiple of 4): without this the
    // default unpack alignment shifts every row and shears the glyphs.
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, pixels);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_2D);
    stbi_image_free(pixels);

    textShader_ = new Shader();
    if (!textShader_->load(menuTextVertSrc, menuTextFragSrc)) {
        fprintf(stderr, "Failed to load menu text shader\n");
        shutdown();
        return false;
    }

    glGenVertexArrays(1, &textVAO_);
    glGenBuffers(1, &textVBO_);
    glBindVertexArray(textVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, textVBO_);
    glBufferData(GL_ARRAY_BUFFER, 256 * 6 * 8 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(4 * sizeof(float)));
    glBindVertexArray(0);

    enabled_ = true;
    return true;
}

void MenuTextRenderer::shutdown() {
    if (atlasTexture_) {
        glDeleteTextures(1, &atlasTexture_);
        atlasTexture_ = 0;
    }
    if (textVAO_) {
        glDeleteVertexArrays(1, &textVAO_);
        glDeleteBuffers(1, &textVBO_);
        textVAO_ = 0;
        textVBO_ = 0;
    }
    delete textShader_;
    textShader_ = nullptr;
    enabled_ = false;
}

void MenuTextRenderer::drawText(const std::string& text, float x, float y, float scale, Vec3 color) {
    if (!enabled_) {
        if (fallback_) fallback_->drawText(text, x, y, scale, color);
        return;
    }
    if (text.empty()) return;

    const float pxToNdc = (scale * MENU_FONT_GLYPH_H_NDC) / (float)MENU_FONT_CELL_H;
    const float charH = MENU_FONT_CELL_H * pxToNdc;
    const float advance = MENU_FONT_ADVANCE_PX * pxToNdc;
    const float cellW = MENU_FONT_CELL_W * pxToNdc;

    int len = (int)text.size();
    if (len > 256) len = 256;

    float verts[256 * 6 * 8];
    int vertCount = 0;

    for (int i = 0; i < len; i++) {
        unsigned char c = (unsigned char)text[i];
        float cx = x + i * advance;
        if (c < 32 || c > 126) continue;

        int idx = c - 32;
        int col = idx % MENU_FONT_COLS;
        int row = idx / MENU_FONT_COLS;
        float u0 = (float)(col * MENU_FONT_CELL_W) / (float)atlasWidth_;
        float v0 = (float)(row * MENU_FONT_CELL_H) / (float)atlasHeight_;
        float uw = (float)MENU_FONT_CELL_W / (float)atlasWidth_;
        float vh = (float)MENU_FONT_CELL_H / (float)atlasHeight_;

        float vx[6] = {cx, cx + cellW, cx + cellW, cx, cx + cellW, cx};
        float vy[6] = {y, y, y + charH, y, y + charH, y + charH};
        float uu[6] = {u0, u0 + uw, u0 + uw, u0, u0 + uw, u0};
        float vv[6] = {v0 + vh, v0 + vh, v0, v0 + vh, v0, v0};

        for (int j = 0; j < 6; j++) {
            float* vptr = &verts[vertCount * 8];
            vptr[0] = vx[j];
            vptr[1] = vy[j];
            vptr[2] = uu[j];
            vptr[3] = vv[j];
            vptr[4] = color.x;
            vptr[5] = color.y;
            vptr[6] = color.z;
            vptr[7] = 1.0f;
            vertCount++;
        }
    }

    if (vertCount == 0) return;

    glBindVertexArray(textVAO_);
    glBindBuffer(GL_ARRAY_BUFFER, textVBO_);
    glBufferSubData(GL_ARRAY_BUFFER, 0, vertCount * 8 * sizeof(float), verts);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, atlasTexture_);

    Mat4 proj = Mat4::ortho(-1, 1, -1, 1, -1, 1);

    textShader_->use();
    textShader_->setMat4("proj", proj.ptr());
    textShader_->setInt("uTexture", 0);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);

    glDrawArrays(GL_TRIANGLES, 0, vertCount);
    PerfProfiler::addDrawCalls(1, vertCount > 0 ? (uint32_t)(vertCount / 3) : 0);
    glBindVertexArray(0);
}

void MenuTextRenderer::drawTextCentered(const std::string& text, float y, float scale, Vec3 color) {
    if (!enabled_) {
        if (fallback_) fallback_->drawTextCentered(text, y, scale, color);
        return;
    }
    float width = getTextWidth(text, scale);
    drawText(text, -width / 2.0f, y, scale, color);
}

float MenuTextRenderer::getTextWidth(const std::string& text, float scale) {
    if (!enabled_) {
        return fallback_ ? fallback_->getTextWidth(text, scale) : 0.0f;
    }
    float pxToNdc = (scale * MENU_FONT_GLYPH_H_NDC) / (float)MENU_FONT_CELL_H;
    return (float)text.size() * MENU_FONT_ADVANCE_PX * pxToNdc;
}
