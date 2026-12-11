// gl_loader.h - GLEW initialization shared by the game, --map explore and
// the bsp-view tool.
#pragma once
#include <GL/glew.h>
#include <cstdio>

// Load GL entry points for the current context. Returns false on failure.
//
// GLEW 2.x built for GLX loads the core/extension pointers first
// (glewContextInit) and only then initializes GLX extensions. On Wayland,
// SDL3 creates an EGL context and there is no GLX display, so that last
// step returns GLEW_ERROR_NO_GLX_DISPLAY although every GL function the
// game uses is already loaded. Treat that one error as success instead of
// aborting startup (previously: "glewInit failed" unless
// SDL_VIDEO_DRIVER=x11 forced XWayland).
inline bool initGlLoader() {
    glewExperimental = GL_TRUE;
    const GLenum err = glewInit();
    if (err == GLEW_OK) return true;
#ifdef GLEW_ERROR_NO_GLX_DISPLAY
    if (err == GLEW_ERROR_NO_GLX_DISPLAY && glGetString(GL_VERSION) != nullptr) {
        return true;
    }
#endif
    fprintf(stderr, "glewInit failed: %s\n",
            reinterpret_cast<const char*>(glewGetErrorString(err)));
    return false;
}
