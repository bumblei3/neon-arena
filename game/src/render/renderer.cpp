// renderer.cpp - OpenGL 4.3+ Core Profile renderer with bloom
#include "render/color_aid.h"
#include "ui/hud_space.h"
#include "render/renderer.h"
#include "core/perf_profiler.h"
#include <cstdio>
#include <cstring>

// Embedded shaders to avoid file loading issues
static const char* lineVertSrc = R"(
    #version 430 core
    layout(location = 0) in vec3 aPos;
    layout(location = 2) in vec3 aColor;
    uniform mat4 proj;
    uniform mat4 view;
    uniform mat4 model;
    out vec3 vColor;
    void main() {
        gl_Position = proj * view * model * vec4(aPos, 1.0);
        gl_PointSize = 8.0;
        vColor = aColor;
    }
)";

static const char* lineFragSrc = R"(
    #version 430 core
    in vec3 vColor;
    out vec4 FragColor;
    void main() {
        FragColor = vec4(vColor, 1.0);
    }
)";

// Particles: a soft round dot, its size in world units. (They went through
// the line shader, whose colour slot got the size: every burst was a
// dark red 8 px square, whatever its colour.)
static const char* particleVertSrc = R"(
    #version 430 core
    layout(location = 0) in vec3 aPos;
    layout(location = 1) in vec4 aColor;
    layout(location = 2) in float aSize;
    uniform mat4 proj;
    uniform mat4 view;
    uniform float halfHeight;  // of the view, px
    out vec4 vColor;
    void main() {
        gl_Position = proj * view * vec4(aPos, 1.0);
        gl_PointSize = clamp(aSize * proj[1][1] * halfHeight / max(gl_Position.w, 0.1), 2.0, 48.0);
        vColor = aColor;
    }
)";

static const char* particleFragSrc = R"(
    #version 430 core
    in vec4 vColor;
    out vec4 FragColor;
    void main() {
        float d = length(gl_PointCoord - 0.5) * 2.0;
        if (d > 1.0) discard;
        float core = 1.0 - d;
        FragColor = vec4(vColor.rgb * (0.6 + 1.2 * core * core), vColor.a * core);
    }
)";

static const char* triangleVertSrc = R"(
    #version 430 core
    layout(location = 0) in vec3 aPos;
    layout(location = 1) in vec3 aNormal;
    layout(location = 2) in vec3 aColor;
    uniform mat4 proj;
    uniform mat4 view;
    uniform mat4 model;
    out vec3 vColor;
    out vec3 vNormal;
    out vec3 vWorldPos;
    void main() {
        vec4 worldPos = model * vec4(aPos, 1.0);
        gl_Position = proj * view * worldPos;
        vColor = aColor;
        vNormal = mat3(model) * aNormal;
        vWorldPos = worldPos.xyz;
    }
)";

static const char* triangleFragSrc = R"(
    #version 430 core
    in vec3 vColor;
    in vec3 vNormal;
    in vec3 vWorldPos;
    out vec4 FragColor;
    uniform vec3 viewPos;
    uniform vec3 lightDir = normalize(vec3(0.5, 1.0, 0.3));
    uniform vec3 lightColor = vec3(1.0, 0.95, 0.8);
    uniform vec3 ambientColor = vec3(0.15, 0.15, 0.2);
    uniform float fresnelPower = 2.0;
    uniform vec3 fresnelColor = vec3(0.0, 0.8, 1.0);
    uniform float fresnelIntensity = 0.6;
    void main() {
        vec3 normal = normalize(vNormal);
        vec3 viewDir = normalize(viewPos - vWorldPos);
        
        // Diffuse lighting
        float diff = max(dot(normal, lightDir), 0.0);
        vec3 diffuse = diff * lightColor;
        
        // Fresnel glow (edge glow)
        float fresnel = pow(1.0 - max(dot(viewDir, normal), 0.0), fresnelPower);
        vec3 fresnelGlow = fresnel * fresnelColor * fresnelIntensity;
        
        vec3 result = (ambientColor + diffuse) * vColor + fresnelGlow;
        FragColor = vec4(result, 1.0);
    }
)";

static const char* hudVertSrc = R"(
    #version 430 core
    layout(location = 0) in vec2 aPos;
    layout(location = 1) in vec2 aTexCoord;
    out vec2 vTexCoord;
    void main() {
        gl_Position = vec4(aPos, 0.0, 1.0);
        vTexCoord = aTexCoord;
    }
)";

static const char* hudFragSrc = R"(
    #version 430 core
    in vec2 vTexCoord;
    out vec4 FragColor;
    uniform sampler2D uTexture;
    uniform vec3 uColor;
    void main() {
        float alpha = texture(uTexture, vTexCoord).r;
        FragColor = vec4(uColor, alpha);
    }
)";

static const char* postVertSrc = R"(
    #version 430 core
    layout(location = 0) in vec2 aPos;
    out vec2 vTexCoord;
    void main() {
        vTexCoord = aPos * 0.5 + 0.5;
        gl_Position = vec4(aPos, 0.0, 1.0);
    }
)";

static const char* brightPassFragSrc = R"(
    #version 430 core
    in vec2 vTexCoord;
    out vec4 FragColor;
    uniform sampler2D screenTexture;
    uniform float threshold;
    void main() {
        vec3 color = texture(screenTexture, vTexCoord).rgb;
        float brightness = dot(color, vec3(0.2126, 0.7152, 0.0722));
        if (brightness > threshold) {
            FragColor = vec4(color, 1.0);
        } else {
            FragColor = vec4(0.0, 0.0, 0.0, 1.0);
        }
    }
)";

static const char* blurFragSrc = R"(
    #version 430 core
    in vec2 vTexCoord;
    out vec4 FragColor;
    uniform sampler2D screenTexture;
    uniform vec2 direction;
    void main() {
        vec2 texelSize = 1.0 / vec2(textureSize(screenTexture, 0));
        vec3 result = vec3(0.0);
        float weights[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
        result += texture(screenTexture, vTexCoord).rgb * weights[0];
        for (int i = 1; i < 5; i++) {
            vec2 offset = direction * texelSize * float(i);
            result += texture(screenTexture, vTexCoord + offset).rgb * weights[i];
            result += texture(screenTexture, vTexCoord - offset).rgb * weights[i];
        }
        FragColor = vec4(result, 1.0);
    }
)";

static const char* colorAidFragSrc = R"(
    #version 430 core
    in vec2 vTexCoord;
    out vec4 FragColor;
    uniform sampler2D picture;
    uniform vec3 simR, simG, simB;  // rows of the simulation
    uniform vec3 backR, backG, backB;  // rows of what the loss gives back
    void main() {
        vec3 c = pow(texture(picture, vTexCoord).rgb, vec3(2.2));
        vec3 lost = c - clamp(vec3(dot(simR, c), dot(simG, c), dot(simB, c)), 0.0, 1.0);
        c += vec3(dot(backR, lost), dot(backG, lost), dot(backB, lost));
        FragColor = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), 1.0);
    }
)";

static const char* groundVertSrc = R"(
    #version 430 core
    layout(location = 0) in vec3 aPos;
    layout(location = 1) in vec3 aNormal;
    layout(location = 2) in vec3 aColor;
    layout(location = 3) in vec2 aUV;
    uniform mat4 proj;
    uniform mat4 view;
    uniform mat4 model;
    out vec2 vUV;
    out vec3 vWorldPos;
    void main() {
        vec4 worldPos = model * vec4(aPos, 1.0);
        gl_Position = proj * view * worldPos;
        vUV = aUV;
        vWorldPos = worldPos.xyz;
    }
)";

static const char* groundFragSrc = R"(
    #version 430 core
    in vec2 vUV;
    in vec3 vWorldPos;
    out vec4 FragColor;
    uniform float time;
    uniform float uArenaSize;
    void main() {
        vec2 uv = vUV * 20.0;
        
        // Plasma effect (slow drift, subtle tint only)
        float plasma = 0.0;
        plasma += sin(uv.x * 0.5 + time * 0.05);
        plasma += sin(uv.y * 0.3 + time * 0.07);
        plasma += sin((uv.x + uv.y) * 0.4 + time * 0.06);
        plasma += sin(length(uv - vec2(10.0, 10.0)) * 0.5 - time * 0.08);
        plasma = plasma * 0.25;
        
        // Muted palette: dark blue-purple floor. Full-saturation
        // magenta/cyan everywhere read as a broken screen.
        vec3 colDark = vec3(0.03, 0.04, 0.12);
        vec3 colMid  = vec3(0.10, 0.05, 0.28);
        vec3 colLite = vec3(0.05, 0.12, 0.30);
        
        float t = plasma * 0.5 + 0.5;
        vec3 color = mix(colDark, colMid, smoothstep(0.0, 0.5, t));
        color = mix(color, colLite, smoothstep(0.5, 1.0, t) * 0.7);
        
        // Grid overlay
        vec2 grid = abs(fract(uv) - 0.5);
        float gridLine = min(grid.x, grid.y);
        float gridGlow = 1.0 - smoothstep(0.0, 0.04, gridLine);
        color += vec3(0.0, 0.45, 0.6) * gridGlow * 0.35;
        
        // Arena boundary: bright square edge where floor meets the
        // walls (follows fusion shrink via uArenaSize), and darker
        // floor outside the playable square.
        float edgeDist = max(abs(vWorldPos.x), abs(vWorldPos.z));
        float edgeGlow = 1.0 - smoothstep(0.0, 3.2, abs(edgeDist - uArenaSize));
        color += vec3(0.0, 0.75, 1.0) * edgeGlow * (0.70 + 0.25 * sin(time * 1.2));
        float outside = smoothstep(uArenaSize, uArenaSize + 18.0, edgeDist);
        color *= mix(1.0, 0.40, outside);

        // Distance fade into the sky clear color (no hard horizon line)
        float dist = length(vWorldPos.xz);
        float fade = 1.0 / (1.0 + dist * 0.015);
        color *= fade;
        color = mix(color, vec3(0.02, 0.02, 0.05), smoothstep(35.0, 78.0, dist));
        
        FragColor = vec4(color, 1.0);
    }
)";

static const char* skyVertSrc = R"(
    #version 430 core
    layout(location = 0) in vec3 aPos;
    uniform mat4 proj;
    uniform mat4 view;
    out vec3 vLocal;
    void main() {
        vLocal = aPos;
        gl_Position = proj * view * vec4(aPos, 1.0);
    }
)";

static const char* skyFragSrc = R"(
    #version 430 core
    in vec3 vLocal;
    out vec4 FragColor;
    uniform float time;
    float hash13(vec3 p) {
        return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
    }
    void main() {
        vec3 dir = normalize(vLocal);
        float t = clamp(vLocal.y / 80.0, -0.1, 1.0);
        // Bottom matches the ground distance-fade target exactly, so
        // the horizon seam stays invisible.
        vec3 col = mix(vec3(0.02, 0.02, 0.05), vec3(0.04, 0.05, 0.16),
                       smoothstep(0.0, 0.35, t));
        col = mix(col, vec3(0.005, 0.01, 0.045), smoothstep(0.3, 1.0, t));
        // Synthwave horizon glow band
        float band = exp(-abs(vLocal.y - 3.0) / 7.0);
        col += vec3(0.26, 0.08, 0.30) * band * 0.55;
        // Stars above the glow band, gentle twinkle
        vec3 cell = floor(dir * 220.0);
        float h = hash13(cell);
        float star = smoothstep(0.997, 1.0, h)
            * smoothstep(0.12, 0.40, dir.y)
            * (0.75 + 0.25 * sin(time * 2.0 + h * 80.0));
        col += vec3(0.9, 0.95, 1.0) * star * 0.7;
        FragColor = vec4(col, 1.0);
    }
)";

static const char* compositeFragSrc = R"(
    #version 430 core
    in vec2 vTexCoord;
    out vec4 FragColor;
    uniform sampler2D sceneTexture;
    uniform sampler2D bloomTexture;
    uniform float bloomIntensity;
    uniform float time;
    uniform vec2 resolution;
    uniform float hitFlash;          // Screen flash [0..1]
    uniform vec3 hitFlashColor;
    uniform int hitFlashEdge;        // 1: at the rim, the middle stays clear
    uniform float gameOverVignette;  // Extra darkening at game over [0..1]
    uniform float caAmount;          // Chromatic aberration intensity multiplier
    uniform int underLiquid;         // eye in a liquid: 0 no, 1 water, 2 slime, 3 lava

    // Chromatic aberration sample
    vec3 sampleCA(sampler2D tex, vec2 uv, float offset) {
        float r = texture(tex, uv + vec2(offset, 0.0)).r;
        float g = texture(tex, uv).g;
        float b = texture(tex, uv - vec2(offset, 0.0)).b;
        return vec3(r, g, b);
    }

    // ACES Filmic Tone Mapping (Stephen Hill approximation)
    vec3 ACESFilm(vec3 x) {
        float a = 2.51;
        float b = 0.03;
        float c = 2.43;
        float d = 0.59;
        float e = 0.14;
        return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
    }

    void main() {
        vec2 uv = vTexCoord;
        vec2 center = uv - 0.5;
        float dist = length(center);
        // Under a liquid surface: the view wobbles.
        if (underLiquid > 0) {
            uv += vec2(sin(uv.y * 23.0 + time * 2.1), cos(uv.x * 19.0 + time * 1.7)) * 0.0035;
        }

        // Chromatic aberration (stronger at edges, adjustable)
        float caStrength = caAmount * (0.004 + dist * 0.015);
        vec3 color = sampleCA(sceneTexture, uv, caStrength);

        // Bloom (multi-pass: small + medium + large)
        vec3 bloom = texture(bloomTexture, uv).rgb;
        color += bloom * bloomIntensity * 1.5;

        // Hit flash (red when hurt, white for a nuke)
        if (hitFlash > 0.001) {
            float amount = hitFlashEdge == 1 ? 0.06 + 0.8 * smoothstep(0.2, 0.75, dist) : 0.5;
            color = mix(color, hitFlashColor, hitFlash * amount);
        }

        // Under a liquid surface: its colour, murkier toward the edges
        // (lava all but blinds).
        if (underLiquid > 0) {
            vec3 tint = underLiquid == 1 ? vec3(0.25, 0.6, 0.95)
                      : underLiquid == 2 ? vec3(0.45, 0.85, 0.2) : vec3(1.0, 0.4, 0.08);
            float murk = (underLiquid == 3 ? 0.75 : 0.3) + dist * 0.5;
            color = mix(color * tint, tint * 0.18, clamp(murk, 0.0, 0.9));
        }

        // Vignette (standard + game over extra darkening)
        float vignette = 1.0 - dist * 1.2;
        vignette = clamp(vignette, 0.0, 1.0);
        vignette *= (1.0 - gameOverVignette * dist * 2.0);
        color *= vignette;

        // NOTE: no scanlines/grain here — the old sin() scanline term,
        // amplified by the gamma curve below, striped the whole frame
        // (especially dark areas) like a broken CRT.

        // ACES Filmic Tone Mapping
        color = ACESFilm(color);

        // Gamma correction
        color = pow(color, vec3(1.0 / 2.2));

        FragColor = vec4(color, 1.0);
    }
)";

bool Renderer::init(SDL_Window* window, int w, int h) {
    width_ = w;
    height_ = h;
    setHudViewport(w, h);

    // Context is already created and GLEW initialized in main
    // Just set up GL state
    SDL_GL_MakeCurrent(window, SDL_GL_GetCurrentContext());

    printf("OpenGL: %s\n", glGetString(GL_VERSION));
    printf("GLSL: %s\n", glGetString(GL_SHADING_LANGUAGE_VERSION));
    printf("Renderer: %s\n", glGetString(GL_RENDERER));

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH);
    glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);

    // Create shaders
    particleShader = new Shader();
    if (!particleShader->load(particleVertSrc, particleFragSrc)) {
        fprintf(stderr, "Failed to load particle shader\n");
        return false;
    }
    lineShader = new Shader();
    if (!lineShader->load(lineVertSrc, lineFragSrc)) {
        fprintf(stderr, "Failed to load line shader\n");
        return false;
    }

    triangleShader = new Shader();
    if (!triangleShader->load(triangleVertSrc, triangleFragSrc)) {
        fprintf(stderr, "Failed to load triangle shader\n");
        return false;
    }

    hudShader = new Shader();
    if (!hudShader->load(hudVertSrc, hudFragSrc)) {
        fprintf(stderr, "Failed to load HUD shader\n");
        return false;
    }

    brightPassShader = new Shader();
    if (!brightPassShader->load(postVertSrc, brightPassFragSrc)) {
        fprintf(stderr, "Failed to load bright pass shader\n");
        return false;
    }

    blurShader = new Shader();
    if (!blurShader->load(postVertSrc, blurFragSrc)) {
        fprintf(stderr, "Failed to load blur shader\n");
        return false;
    }

    colorAidShader = new Shader();
    if (!colorAidShader->load(postVertSrc, colorAidFragSrc)) {
        fprintf(stderr, "Failed to load color aid shader\n");
        return false;
    }
    compositeShader = new Shader();
    if (!compositeShader->load(postVertSrc, compositeFragSrc)) {
        fprintf(stderr, "Failed to load composite shader\n");
        return false;
    }

    groundShader = new Shader();
    if (!groundShader->load(groundVertSrc, groundFragSrc)) {
        fprintf(stderr, "Failed to load ground shader\n");
        return false;
    }

    skyShader = new Shader();
    if (!skyShader->load(skyVertSrc, skyFragSrc)) {
        fprintf(stderr, "Failed to load sky shader\n");
        return false;
    }

    setupVBOs();
    setupSkyDome();
    setupBloom();
    setupFullscreenQuad();

    return true;
}

void Renderer::shutdown() {
    delete lineShader;
    delete particleShader;
    delete triangleShader;
    delete hudShader;
    delete brightPassShader;
    delete blurShader;
    delete compositeShader;
    delete colorAidShader;
    if (colorAidTexture) glDeleteTextures(1, &colorAidTexture);
    delete groundShader;
    delete skyShader;

    glDeleteVertexArrays(1, &VAOVertex);
    glDeleteBuffers(1, &VBOVertex);
    glDeleteVertexArrays(1, &VAOQuad);
    glDeleteBuffers(1, &VBOQuad);

    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &fboTexture);
    if (fboDepth) {
        glDeleteRenderbuffers(1, &fboDepth);
        fboDepth = 0;
    }
    glDeleteFramebuffers(1, &brightFbo);
    glDeleteTextures(1, &brightTexture);
    glDeleteFramebuffers(3, blurFbo);
    glDeleteTextures(3, blurTexture);
    glDeleteFramebuffers(1, &bloomResultFbo);
    glDeleteTextures(1, &bloomResultTexture);

    glDeleteVertexArrays(1, &fsQuadVAO);
    glDeleteBuffers(1, &fsQuadVBO);

    glDeleteVertexArrays(1, &skyVAO);
    glDeleteBuffers(1, &skyVBO);
}

void Renderer::setupFullscreenQuad() {
    // Persistent fullscreen quad for post-processing
    float quadVerts[] = {
        -1.0f, -1.0f,
         1.0f, -1.0f,
         1.0f,  1.0f,
        -1.0f,  1.0f
    };
    glGenVertexArrays(1, &fsQuadVAO);
    glGenBuffers(1, &fsQuadVBO);
    glBindVertexArray(fsQuadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, fsQuadVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (void*)0);
    glBindVertexArray(0);
}

void Renderer::drawFullscreenQuad() {
    glBindVertexArray(fsQuadVAO);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    PerfProfiler::addDrawCalls(1, 2);
    glBindVertexArray(0);
}

void Renderer::setupVBOs() {
    // Line VAO
    glGenVertexArrays(1, &VAOVertex);
    glGenBuffers(1, &VBOVertex);
    glBindVertexArray(VAOVertex);
    glBindBuffer(GL_ARRAY_BUFFER, VBOVertex);
    glBufferData(GL_ARRAY_BUFFER, sizeof(Vertex) * 1024, nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, color));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, u));
    glBindVertexArray(0);

    // Quad VAO
    glGenVertexArrays(1, &VAOQuad);
    glGenBuffers(1, &VBOQuad);
    glBindVertexArray(VAOQuad);
    glBindBuffer(GL_ARRAY_BUFFER, VBOQuad);
    glBufferData(GL_ARRAY_BUFFER, sizeof(Vertex) * 1024, nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, color));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, u));
    glBindVertexArray(0);

    // Particle Instanced VAO/VBO
    glGenVertexArrays(1, &particleVAO);
    glGenBuffers(1, &instanceVBO);
    glBindVertexArray(particleVAO);
    glBindBuffer(GL_ARRAY_BUFFER, instanceVBO);
    // Attributes werden in drawParticlesInstanced gesetzt
    glBindVertexArray(0);
}

void Renderer::setupBloom() {
    // Scene framebuffer
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &fboTexture);
    glBindTexture(GL_TEXTURE_2D, fboTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width_, height_, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fboTexture, 0);

    glGenRenderbuffers(1, &fboDepth);
    glBindRenderbuffer(GL_RENDERBUFFER, fboDepth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width_, height_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, fboDepth);

    // Bright pass framebuffer
    glGenFramebuffers(1, &brightFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, brightFbo);
    glGenTextures(1, &brightTexture);
    glBindTexture(GL_TEXTURE_2D, brightTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width_ / 2, height_ / 2, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, brightTexture, 0);

    // 3-stage blur framebuffers (small / medium / large)
    int sizes[3][2] = {
        {width_ / 2, height_ / 2},
        {width_ / 4, height_ / 4},
        {width_ / 8, height_ / 8}
    };
    for (int i = 0; i < 3; i++) {
        glGenFramebuffers(1, &blurFbo[i]);
        glBindFramebuffer(GL_FRAMEBUFFER, blurFbo[i]);
        glGenTextures(1, &blurTexture[i]);
        glBindTexture(GL_TEXTURE_2D, blurTexture[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, sizes[i][0], sizes[i][1], 0, GL_RGBA, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, blurTexture[i], 0);
    }

    // Bloom result framebuffer (combine 3 blurs)
    glGenFramebuffers(1, &bloomResultFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, bloomResultFbo);
    glGenTextures(1, &bloomResultTexture);
    glBindTexture(GL_TEXTURE_2D, bloomResultTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, width_ / 2, height_ / 2, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloomResultTexture, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::resize(int w, int h) {
    width_ = w;
    height_ = h;
    setHudViewport(w, h);
    // Recreate framebuffers at new size
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &fboTexture);
    if (fboDepth) {
        glDeleteRenderbuffers(1, &fboDepth);
        fboDepth = 0;
    }
    glDeleteFramebuffers(1, &brightFbo);
    glDeleteTextures(1, &brightTexture);
    glDeleteFramebuffers(3, blurFbo);
    glDeleteTextures(3, blurTexture);
    glDeleteFramebuffers(1, &bloomResultFbo);
    glDeleteTextures(1, &bloomResultTexture);
    setupBloom();
}

void Renderer::beginFrame() {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, width_, height_);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Renderer::beginOverlay() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_DEPTH_TEST);
    glViewport(0, 0, width_, height_);
    view = Mat4(true);
    setHudZoom(0.0f, 0.0f, 1.0f);
}

void Renderer::setHudZoom(float x, float y, float scale) {
    hudZoom() = {x, y, scale};
    projection = hudOrtho();
}

void Renderer::applyColorAid(int mode) {
    mode = ColorAid::sanitize(mode);
    if (mode == ColorAid::OFF || width_ <= 0 || height_ <= 0) return;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    if (!colorAidTexture) glGenTextures(1, &colorAidTexture);
    glBindTexture(GL_TEXTURE_2D, colorAidTexture);
    if (colorAidW != width_ || colorAidH != height_) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width_, height_, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        colorAidW = width_;
        colorAidH = height_;
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width_, height_);
    glViewport(0, 0, width_, height_);
    glDisable(GL_DEPTH_TEST);
    const GLboolean blend = glIsEnabled(GL_BLEND);
    glDisable(GL_BLEND);
    colorAidShader->use();
    const float* m = ColorAid::simulation(mode);
    glUniform1i(glGetUniformLocation(colorAidShader->id, "picture"), 0);
    glUniform3f(glGetUniformLocation(colorAidShader->id, "simR"), m[0], m[1], m[2]);
    glUniform3f(glGetUniformLocation(colorAidShader->id, "simG"), m[3], m[4], m[5]);
    glUniform3f(glGetUniformLocation(colorAidShader->id, "simB"), m[6], m[7], m[8]);
    const float* a = ColorAid::giveBack(mode);
    glUniform3f(glGetUniformLocation(colorAidShader->id, "backR"), a[0], a[1], a[2]);
    glUniform3f(glGetUniformLocation(colorAidShader->id, "backG"), a[3], a[4], a[5]);
    glUniform3f(glGetUniformLocation(colorAidShader->id, "backB"), a[6], a[7], a[8]);
    drawFullscreenQuad();
    if (blend) glEnable(GL_BLEND);
}

void Renderer::endFrame() {
    float time = SDL_GetTicks() / 1000.0f;
    glDisable(GL_DEPTH_TEST);

    // Bright pass
    glBindFramebuffer(GL_FRAMEBUFFER, brightFbo);
    glViewport(0, 0, width_ / 2, height_ / 2);
    glClear(GL_COLOR_BUFFER_BIT);
    brightPassShader->use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fboTexture);
    glUniform1i(glGetUniformLocation(brightPassShader->id, "screenTexture"), 0);
    glUniform1f(glGetUniformLocation(brightPassShader->id, "threshold"), bloomThreshold);
    drawFullscreenQuad();

    // Multi-pass bloom: 3 blur stages at different resolutions
    // Stage 1: 1/2 resolution (small details)
    int sizes[3][2] = {
        {width_ / 2, height_ / 2},
        {width_ / 4, height_ / 4},
        {width_ / 8, height_ / 8}
    };
    
    unsigned int srcTexture = brightTexture;
    for (int stage = 0; stage < 3; stage++) {
        int w = sizes[stage][0];
        int h = sizes[stage][1];
        
        // Horizontal blur
        glBindFramebuffer(GL_FRAMEBUFFER, blurFbo[stage]);
        glViewport(0, 0, w, h);
        glClear(GL_COLOR_BUFFER_BIT);
        blurShader->use();
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, srcTexture);
        glUniform1i(glGetUniformLocation(blurShader->id, "screenTexture"), 0);
        glUniform2f(glGetUniformLocation(blurShader->id, "direction"), 1.0f, 0.0f);
        drawFullscreenQuad();
        
        // Vertical blur (ping-pong back to same FBO for simplicity)
        // For production we'd use a second FBO, but this works for now
        // The result is in blurTexture[stage]
        srcTexture = blurTexture[stage];
    }

    // Composite to screen
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width_, height_);
    glClear(GL_COLOR_BUFFER_BIT);
    compositeShader->use();
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fboTexture);
    glUniform1i(glGetUniformLocation(compositeShader->id, "sceneTexture"), 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, blurTexture[2]); // Use the largest blur for bloom
    glUniform1i(glGetUniformLocation(compositeShader->id, "bloomTexture"), 1);
    glUniform1f(glGetUniformLocation(compositeShader->id, "bloomIntensity"), bloomIntensity);
    glUniform1f(glGetUniformLocation(compositeShader->id, "time"), time);
    glUniform2f(glGetUniformLocation(compositeShader->id, "resolution"), (float)width_, (float)height_);
    glUniform1f(glGetUniformLocation(compositeShader->id, "hitFlash"), hitFlashIntensity);
    glUniform3f(glGetUniformLocation(compositeShader->id, "hitFlashColor"), hitFlashColor.x, hitFlashColor.y, hitFlashColor.z);
    glUniform1i(glGetUniformLocation(compositeShader->id, "hitFlashEdge"), hitFlashEdge ? 1 : 0);
    glUniform1f(glGetUniformLocation(compositeShader->id, "gameOverVignette"), gameOverVignette);
    glUniform1f(glGetUniformLocation(compositeShader->id, "caAmount"), chromaticAberrationAmount);
    glUniform1i(glGetUniformLocation(compositeShader->id, "underLiquid"), underLiquid);
    drawFullscreenQuad();

    // Bind default framebuffer for subsequent 2D rendering
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width_, height_);
}

void Renderer::drawLineLoop(const Vertex* verts, int count, const Vec3& color) {
    std::vector<Vertex> coloredVerts(count);
    for (int i = 0; i < count; i++) {
        coloredVerts[i] = verts[i];
        coloredVerts[i].color = color;
    }

    Mat4 model(true);
    lineShader->use();
    lineShader->setMat4("proj", projection.ptr());
    lineShader->setMat4("view", view.ptr());
    lineShader->setMat4("model", model.ptr());

    glBindVertexArray(VAOVertex);
    glBindBuffer(GL_ARRAY_BUFFER, VBOVertex);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(Vertex) * count, coloredVerts.data());
    glDrawArrays(GL_LINE_LOOP, 0, count);
    PerfProfiler::addDrawCalls(1, count >= 3 ? (uint32_t)(count - 2) : 0);
    glBindVertexArray(0);
}

void Renderer::drawTriangles(const Vertex* verts, int count, const Vec3& color) {
    std::vector<Vertex> coloredVerts(count);
    for (int i = 0; i < count; i++) {
        coloredVerts[i] = verts[i];
        coloredVerts[i].color = color;
    }

    Mat4 model(true);
    triangleShader->use();
    triangleShader->setMat4("proj", projection.ptr());
    triangleShader->setMat4("view", view.ptr());
    triangleShader->setMat4("model", model.ptr());
    triangleShader->setVec3("viewPos", viewPos);

    glBindVertexArray(VAOVertex);
    glBindBuffer(GL_ARRAY_BUFFER, VBOVertex);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(Vertex) * count, coloredVerts.data());
    glDrawArrays(GL_TRIANGLES, 0, count);
    PerfProfiler::addDrawCalls(1, count > 0 ? (uint32_t)(count / 3) : 0);
    glBindVertexArray(0);
}

void Renderer::drawQuad(const Vertex* verts) {
    // Persistent quad VAO from setupVBOs (pos/normal/color/uv attribs);
    // streaming upload only — no per-call VAO/VBO creation.
    glBindVertexArray(VAOQuad);
    glBindBuffer(GL_ARRAY_BUFFER, VBOQuad);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(Vertex) * 4, verts);

    // Use line shader with triangle fan
    lineShader->use();
    Mat4 model(true);
    Mat4 proj = hudOrtho();
    Mat4 view(true);
    lineShader->setMat4("proj", proj.ptr());
    lineShader->setMat4("view", view.ptr());
    lineShader->setMat4("model", model.ptr());

    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    PerfProfiler::addDrawCalls(1, 2);

    glBindVertexArray(0);
}

void Renderer::drawSceneQuad(const Vertex* verts) {
    // Like drawQuad, but in scene space (member proj/view, not ortho) —
    // for arena walls and other 3D panels. Vertex order: TRIANGLE_FAN.
    // Persistent quad VAO from setupVBOs; streaming upload only.
    glBindVertexArray(VAOQuad);
    glBindBuffer(GL_ARRAY_BUFFER, VBOQuad);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(Vertex) * 4, verts);

    lineShader->use();
    Mat4 model(true);
    lineShader->setMat4("proj", projection.ptr());
    lineShader->setMat4("view", view.ptr());
    lineShader->setMat4("model", model.ptr());

    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    PerfProfiler::addDrawCalls(1, 2);

    glBindVertexArray(0);
}

void Renderer::drawParticles(const Particle* particles, int count) {
    if (count == 0) return;

    int maxCount = count;
    if (maxCount > 2048) maxCount = 2048;

    std::vector<Vertex> verts(maxCount);
    for (int i = 0; i < maxCount; i++) {
        const Particle& p = particles[i];
        verts[i] = Vertex(p.pos, p.color);
    }

    lineShader->use();
    Mat4 model(true);
    lineShader->setMat4("proj", projection.ptr());
    lineShader->setMat4("view", view.ptr());
    lineShader->setMat4("model", model.ptr());

    glEnable(GL_PROGRAM_POINT_SIZE);
    glEnable(GL_POINT_SPRITE);

    glBindVertexArray(VAOVertex);
    glBindBuffer(GL_ARRAY_BUFFER, VBOVertex);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(Vertex) * maxCount, verts.data());
    glDrawArrays(GL_POINTS, 0, maxCount);
    PerfProfiler::addDrawCalls(1, 0);

    glDisable(GL_PROGRAM_POINT_SIZE);
    glDisable(GL_POINT_SPRITE);
    glBindVertexArray(0);
}

void Renderer::drawParticlesECS(const float* data, int count) {
    if (count == 0) return;

    // ECS render buffer format: [x,y,z, r,g,b,a, size] per particle (8 floats)
    // Use instanced rendering: 1 draw call for all particles

    glBindBuffer(GL_ARRAY_BUFFER, instanceVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 8 * count, data, GL_DYNAMIC_DRAW);

    glBindVertexArray(particleVAO);

    // Position attribute (vec3)
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(float) * 8, (void*)0);
    glVertexAttribDivisor(0, 1);

    // Color attribute (vec4)
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(float) * 8, (void*)(sizeof(float) * 3));
    glVertexAttribDivisor(1, 1);

    // Size attribute (float)
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(float) * 8, (void*)(sizeof(float) * 7));
    glVertexAttribDivisor(2, 1);

    particleShader->use();
    particleShader->setMat4("proj", projection.ptr());
    particleShader->setMat4("view", view.ptr());
    glUniform1f(glGetUniformLocation(particleShader->id, "halfHeight"), height_ * 0.5f);

    // Light adds up; nothing hides behind a spark.
    const GLboolean blend = glIsEnabled(GL_BLEND);
    GLint src = GL_SRC_ALPHA, dst = GL_ONE_MINUS_SRC_ALPHA;
    glGetIntegerv(GL_BLEND_SRC_RGB, &src);
    glGetIntegerv(GL_BLEND_DST_RGB, &dst);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glDepthMask(GL_FALSE);
    glEnable(GL_PROGRAM_POINT_SIZE);
    glDrawArraysInstanced(GL_POINTS, 0, 1, count);
    glDepthMask(GL_TRUE);
    glBlendFunc(src, dst);
    if (!blend) glDisable(GL_BLEND);
    PerfProfiler::addDrawCalls(1, 0);

    glBindVertexArray(0);
}

void Renderer::drawParticlesInstanced(const Particle* particles, int count) {
    if (count == 0) return;

    int maxCount = count;
    if (maxCount > 4096) maxCount = 4096;

    // Instanced rendering: 1 Draw-Call für alle Partikel
    struct InstanceData {
        Vec3 pos;
        Vec3 color;
        float size;
    };

    std::vector<InstanceData> instances(maxCount);
    for (int i = 0; i < maxCount; i++) {
        instances[i].pos = particles[i].pos;
        instances[i].color = particles[i].color;
        instances[i].size = particles[i].size;
    }

    // Upload instance data
    glBindBuffer(GL_ARRAY_BUFFER, instanceVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(InstanceData) * maxCount, instances.data(), GL_DYNAMIC_DRAW);

    // Set up instanced attributes
    glBindVertexArray(particleVAO);

    // Position attribute
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(InstanceData), (void*)0);
    glVertexAttribDivisor(0, 1);

    // Color attribute
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(InstanceData), (void*)offsetof(InstanceData, color));
    glVertexAttribDivisor(1, 1);

    // Size attribute
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(InstanceData), (void*)offsetof(InstanceData, size));
    glVertexAttribDivisor(2, 1);

    // Draw instanced
    lineShader->use();
    Mat4 model(true);
    lineShader->setMat4("proj", projection.ptr());
    lineShader->setMat4("view", view.ptr());
    lineShader->setMat4("model", model.ptr());

    glEnable(GL_PROGRAM_POINT_SIZE);
    glDrawArraysInstanced(GL_POINTS, 0, 1, maxCount);
    PerfProfiler::addDrawCalls(1, 0);

    glBindVertexArray(0);
}

void Renderer::setupSkyDome() {
    // Cylinder wall (rings) + top fan, radius 150 (inside far plane),
    // opened at the bottom below the ground plane.
    const float radius = 150.0f;
    const float rings[] = {-5.0f, 0.0f, 4.0f, 10.0f, 20.0f, 40.0f, 80.0f};
    const int ringCount = 7;
    const int segs = 48;
    std::vector<float> verts;
    auto ringPt = [&](int seg, float y) {
        float a = (float)seg / (float)segs * 6.2831853f;
        return Vec3(cosf(a) * radius, y, sinf(a) * radius);
    };
    auto tri = [&](const Vec3& a, const Vec3& b, const Vec3& c) {
        verts.push_back(a.x); verts.push_back(a.y); verts.push_back(a.z);
        verts.push_back(b.x); verts.push_back(b.y); verts.push_back(b.z);
        verts.push_back(c.x); verts.push_back(c.y); verts.push_back(c.z);
    };
    for (int r = 0; r < ringCount - 1; r++) {
        for (int s = 0; s < segs; s++) {
            Vec3 a = ringPt(s, rings[r]), b = ringPt(s + 1, rings[r]);
            Vec3 c = ringPt(s + 1, rings[r + 1]), d = ringPt(s, rings[r + 1]);
            tri(a, b, c);
            tri(a, c, d);
        }
    }
    Vec3 center(0, 80.0f, 0);
    for (int s = 0; s < segs; s++) {
        tri(center, ringPt(s + 1, 80.0f), ringPt(s, 80.0f));
    }
    skyVertCount = (int)(verts.size() / 3);
    glGenVertexArrays(1, &skyVAO);
    glGenBuffers(1, &skyVBO);
    glBindVertexArray(skyVAO);
    glBindBuffer(GL_ARRAY_BUFFER, skyVBO);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, (void*)0);
    glBindVertexArray(0);
}

void Renderer::drawSky(float time) {
    if (!skyShader || skyVertCount == 0) return;
    skyShader->use();
    skyShader->setMat4("proj", projection.ptr());
    skyShader->setMat4("view", view.ptr());
    skyShader->setFloat("time", time);
    glDepthMask(GL_FALSE);
    glBindVertexArray(skyVAO);
    glDrawArrays(GL_TRIANGLES, 0, skyVertCount);
    glBindVertexArray(0);
    glDepthMask(GL_TRUE);
    PerfProfiler::addDrawCalls(1, skyVertCount / 3);
}

void Renderer::drawGround(float time, float arenaSize) {
    // Draw a large ground quad with plasma shader
    float s = 80.0f;
    Vec3 up(0, 1, 0);
    Vertex verts[] = {
        Vertex(Vec3(-s, 0, -s), Vec3(0, 0, 0), up, 0, 0),
        Vertex(Vec3( s, 0, -s), Vec3(0, 0, 0), up, 1, 0),
        Vertex(Vec3( s, 0,  s), Vec3(0, 0, 0), up, 1, 1),
        Vertex(Vec3(-s, 0,  s), Vec3(0, 0, 0), up, 0, 1),
    };

    Mat4 model(true);
    groundShader->use();
    groundShader->setMat4("proj", projection.ptr());
    groundShader->setMat4("view", view.ptr());
    groundShader->setMat4("model", model.ptr());
    groundShader->setFloat("time", time);
    groundShader->setFloat("uArenaSize", arenaSize);

    glBindVertexArray(VAOVertex);
    glBindBuffer(GL_ARRAY_BUFFER, VBOVertex);
    glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(Vertex) * 4, verts);
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    glDisableVertexAttribArray(2);
    glDisableVertexAttribArray(3);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, color));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, u));
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
    PerfProfiler::addDrawCalls(1, 2);
    glBindVertexArray(0);
}

void Renderer::clear(float r, float g, float b, float a) {
    glClearColor(r, g, b, a);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}
