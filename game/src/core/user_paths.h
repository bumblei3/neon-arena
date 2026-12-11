#pragma once

// Where the game keeps per-user files (options, savegame, highscore,
// achievements, wave stats). They used to sit in the working directory, so
// starting the game from another folder (desktop entry, build-release/)
// lost the options and the savegame.
//
// Order: NEON_DATA_DIR if set (tests, isolated runs), else SDL's per-user
// pref path (~/.local/share/neon-arena/ on Linux, neon-arena in %APPDATA%
// on Windows), else the working directory.
//
// First use of a file in the pref path copies an existing file of the
// same name from the working directory, so old options and saves carry
// over. The old file is left in place.

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>

#include <cstdio>
#include <cstdlib>
#include <string>

namespace UserPaths {

struct Dir {
    std::string path;     // ends in a separator, or empty for the working directory
    bool migrate = false; // copy old working-directory files over on first use
};

inline const Dir& dir() {
    static const Dir d = [] {
        Dir r;
        if (const char* env = std::getenv("NEON_DATA_DIR"); env && *env) {
            r.path = env;
            if (r.path.back() != '/' && r.path.back() != '\\') r.path += '/';
            return r;
        }
        if (char* pref = SDL_GetPrefPath(nullptr, "neon-arena")) {
            r.path = pref;
            r.migrate = true;
            SDL_free(pref);
        }
        return r;
    }();
    return d;
}

inline bool fileExists(const std::string& p) {
    if (FILE* f = std::fopen(p.c_str(), "rb")) {
        std::fclose(f);
        return true;
    }
    return false;
}

inline bool copyFile(const std::string& from, const std::string& to) {
    FILE* in = std::fopen(from.c_str(), "rb");
    if (!in) return false;
    FILE* out = std::fopen(to.c_str(), "wb");
    if (!out) {
        std::fclose(in);
        return false;
    }
    char buf[8192];
    size_t n;
    bool ok = true;
    while ((n = std::fread(buf, 1, sizeof buf, in)) > 0)
        if (std::fwrite(buf, 1, n, out) != n) ok = false;
    std::fclose(in);
    if (std::fclose(out) != 0) ok = false;
    return ok;
}

// Full path of a per-user file, e.g. file("savegame.dat").
inline std::string file(const char* name) {
    const Dir& d = dir();
    std::string p = d.path + name;
    if (d.migrate && !fileExists(p) && fileExists(name)) {
        if (copyFile(name, p))
            std::printf("Copied %s to %s (old file kept)\n", name, d.path.c_str());
        else
            return name;  // pref dir not writable: keep using the old file
    }
    return p;
}

}  // namespace UserPaths
