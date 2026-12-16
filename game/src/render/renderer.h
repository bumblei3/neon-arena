// renderer.h - OpenGL 4.3+ Core Profile renderer with bloom
#pragma once
#include <SDL3/SDL.h>
#include <GL/glew.h>
#include <vector>
#include "render/shader.h"
#include "core/game_math.h"
#include "render/particle.h"

struct Vertex {
    Vec3 pos;
    Vec3 normal;
    Vec3 color;
    float u, v;
    // NOTE: (pos, color, normal) order — most callers pass (pos, color);
    // the previous (pos, normal, color) order silently zeroed every
    // caller-supplied color (all drawQuad geometry rendered black).
    Vertex(Vec3 p = {}, Vec3 c = {}, Vec3 n = {}, float u = 0, float v = 0)
        : pos(p), normal(n), color(c), u(u), v(v) {}
};

class Renderer {
public:
    bool init(SDL_Window* window, int width, int height);
    void shutdown();

    void resize(int width, int height);

    void beginFrame();
    void endFrame();
    void beginOverlay();

    void drawLineLoop(const Vertex* verts, int count, const Vec3& color);
    void drawTriangles(const Vertex* verts, int count, const Vec3& color);
    void drawQuad(const Vertex* verts);
    void drawSceneQuad(const Vertex* verts);
    void drawParticles(const Particle* particles, int count);
    void drawParticlesInstanced(const Particle* particles, int count);
    void drawParticlesECS(const float* data, int count);

    void drawGround(float time, float arenaSize);
    void drawSky(float time);

    void clear(float r, float g, float b, float a = 1.0f);

    void setProjection(const Mat4& proj) { projection = proj; }
    const Mat4& getProjection() const { return projection; }
    const Mat4& getView() const { return view; }
    Vec3 getViewPos() const { return viewPos; }
    void setView(const Mat4& view) { this->view = view; }
    void setViewPos(const Vec3& pos) { viewPos = pos; }

    int getWidth() const { return width_; }
    int getHeight() const { return height_; }

    // Post-processing setters
    void setHitFlash(float intensity) { hitFlashIntensity = intensity; }
    // COLOR AID option (color_aid.h): over the finished picture, before the swap.
    void applyColorAid(int mode);
    // Overlay drawn from here on grows about (x, y); 1 is the normal size.
    void setHudZoom(float x, float y, float scale);
    // edge: the flash sits at the rim and leaves the middle readable
    void setHitFlashColor(const Vec3& c, bool edge) { hitFlashColor = c; hitFlashEdge = edge; }
    void setGameOverVignette(float amount) { gameOverVignette = amount; }
    void setChromaticAberration(float amount) { chromaticAberrationAmount = amount; }
    void setBloomIntensity(float i) { bloomIntensity = i; }
    // Eye in a liquid (0 none, 1 water, 2 slime, 3 lava): tint and wobble.
    void setUnderLiquid(int kind) { underLiquid = kind; }
    void setupBloom();

private:
    void setupVBOs();
    void setupSkyDome();
    void setupFullscreenQuad();
    void drawFullscreenQuad();

    int width_, height_;
    Mat4 projection;
    Mat4 view;
    Vec3 viewPos;

    // VBOs
    unsigned int VAOVertex = 0, VBOVertex = 0;
    unsigned int VAOQuad = 0, VBOQuad = 0;

    // Persistent fullscreen quad VAO/VBO (for post-processing)
    unsigned int fsQuadVAO = 0, fsQuadVBO = 0;

    // Sky dome (gradient + stars, drawn first in the scene pass)
    unsigned int skyVAO = 0, skyVBO = 0;
    int skyVertCount = 0;

    // Instanced rendering
    unsigned int instanceVBO = 0;
    unsigned int particleVAO = 0;
    unsigned int particleVBO = 0;

    // Shaders
    Shader* lineShader = nullptr;
    Shader* triangleShader = nullptr;
    Shader* hudShader = nullptr;
    Shader* brightPassShader = nullptr;
    Shader* blurShader = nullptr;
    Shader* compositeShader = nullptr;
    Shader* groundShader = nullptr;
    Shader* skyShader = nullptr;

    // Bloom framebuffer
    unsigned int fbo = 0;
    unsigned int fboTexture = 0;
    unsigned int fboDepth = 0;
    unsigned int brightFbo = 0;
    unsigned int brightTexture = 0;
    unsigned int blurFbo[3] = {0, 0, 0};      // 3 blur stages
    unsigned int blurTexture[3] = {0, 0, 0};  // small, medium, large
    unsigned int bloomResultFbo = 0;
    unsigned int bloomResultTexture = 0;

public:
    // Post-processing parameters (public for game logic access)
    float hitFlashIntensity = 0.0f;
    Vec3 hitFlashColor = Vec3(1.0f, 1.0f, 1.0f);
    bool hitFlashEdge = false;
    Shader* particleShader = nullptr;
    Shader* colorAidShader = nullptr;
    unsigned int colorAidTexture = 0;  // copy of the finished picture
    int colorAidW = 0, colorAidH = 0;
    float gameOverVignette = 0.0f;
    float chromaticAberrationAmount = 0.0f;
    int underLiquid = 0;
    float bloomThreshold = 0.6f;
    float bloomIntensity = 0.8f;
};
