// test_user_paths.cpp - where per-user files go (src/user_paths.h)
// Run twice by run_tests.sh, because UserPaths::dir() is fixed per process:
//   test_user_paths env   NEON_DATA_DIR set: files go there, no copying
//   test_user_paths pref  NEON_DATA_DIR unset, XDG_DATA_HOME set to a test
//                         dir: files go to <XDG_DATA_HOME>/neon-arena/, and an
//                         old file in the working directory is copied once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include "../src/core/user_paths.h"

namespace fs = std::filesystem;
static int passed = 0, failed = 0;

#define T(name, expr) do { \
    printf("  Running %s... ", name); \
    fflush(stdout); \
    if (expr) { printf("PASSED\n"); passed++; } \
    else { printf("FAILED\n"); failed++; } \
} while (0)

static void write(const std::string& p, const char* s) {
    FILE* f = fopen(p.c_str(), "w");
    if (f) { fputs(s, f); fclose(f); }
}

static std::string read(const std::string& p) {
    char buf[64] = {};
    FILE* f = fopen(p.c_str(), "r");
    if (!f) return "";
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    return std::string(buf, n);
}

static void envMode() {
    printf("\n[NEON_DATA_DIR]\n");
    const fs::path d = fs::absolute("test_user_paths_env");
    fs::remove_all(d);
    fs::create_directories(d);
    setenv("NEON_DATA_DIR", d.string().c_str(), 1);  // no trailing slash
    write("legacy_env.cfg", "old");
    const std::string p = UserPaths::file("legacy_env.cfg");
    T("env_dir_used", p == (d / "legacy_env.cfg").string());
    T("env_no_copy", !UserPaths::fileExists(p));
    fs::remove("legacy_env.cfg");
    fs::remove_all(d);
}

static void prefMode() {
    printf("\n[Pref path and copying old files]\n");
    const fs::path home = fs::absolute("test_user_paths_xdg");
    fs::remove_all(home);
    fs::create_directories(home);
    unsetenv("NEON_DATA_DIR");
    setenv("XDG_DATA_HOME", home.string().c_str(), 1);
    write("legacy_pref.cfg", "old options");
    const std::string p = UserPaths::file("legacy_pref.cfg");
    T("pref_dir_used", p == (home / "neon-arena" / "legacy_pref.cfg").string());
    T("old_file_copied", read(p) == "old options");
    T("old_file_kept", read("legacy_pref.cfg") == "old options");
    write(p, "new options");
    T("no_second_copy", read(UserPaths::file("legacy_pref.cfg")) == "new options");
    T("missing_file_not_created", !UserPaths::fileExists(UserPaths::file("absent.dat")));
    fs::remove("legacy_pref.cfg");
    fs::remove_all(home);
}

int main(int argc, char** argv) {
    const char* mode = argc > 1 ? argv[1] : "";
    if (strcmp(mode, "env") == 0) envMode();
    else if (strcmp(mode, "pref") == 0) prefMode();
    else { fprintf(stderr, "usage: test_user_paths env|pref\n"); return 2; }
    printf("\n=== User paths tests (%s): %d passed, %d failed ===\n", mode, passed, failed);
    return failed ? 1 : 0;
}
