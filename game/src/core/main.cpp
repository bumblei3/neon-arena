// main.cpp - NeonArena entry point (SDL3 + OpenGL 4.3 Core Profile)
#include <vector>
#include <SDL3/SDL.h>
#include <GL/glew.h>
#include "render/gl_loader.h"
#include <cstdio>
#include <cstring>
#include "core/game.h"
#include "audio/audio_manager.h"
#include "audio/audio_polish.h"
#include "audio/music_generator.h"
#include "sim/playtest.h"
#include "gameplay/mimic.h"
#include "world/sim_map.h"
#include <memory>
#include <string>
#include "render/md3.h"
#include "world/world_bsp.h"
#include <cstdlib>
#include "core/perf_profiler.h"

// Global music generator
MusicGenerator* g_music = nullptr;

int main(int argc, char* argv[]) {
    // Headless balance simulation (no SDL/GL needed):
    // --playtest [waves]                     Arena weapons + upgrades
    // --playtest [waves] --ghost             Ghost sniper sim
    // --playtest [waves] --max-deaths N       run until N deaths (default 1, like the game: one death ends a solo run)
    // --playtest [waves] --modifiers        model all implemented wave mods
    // --playtest [waves] --force-mod 0xNN  force a modifier mask (e.g. 0x40 VAMPIRE)
    // --playtest [waves] --accuracy A       aim accuracy 0..1 or percent (default 1 = perfect)
    // --splash                             show the title card at start (it only comes on a start without arguments)
    // --arena-map <name> [--ghost]         play the waves on an OpenArena map (e.g. oa_dm1)
    // --playtest [waves] --arena-map <name>  run the sim on that map (walls, sight lines, bot paths)
    // --playtest [waves] --reaction S       seconds to line up each new target (default 0 = instant)
    // --playtest [waves] --kite-speed V     u/s the player backs away from close bots (default 6)
    // --playtest [waves] --no-items         map runs ignore the map's pickups (default: use them)
    // --playtest [waves] --mimic damage|range|health|speed  drones copy that upgrade at full level from wave 5 on
    // --playtest [waves] --spec 1|2         buys that weapon path (weapon_spec.h) as soon as it can (rail paths only; --autoplay --spec N for all)
    // --playtest [waves] --realistic        a real player, refit 2026-12-18 to the wave-stats since the melee fix:
    //                                       --accuracy 80 --reaction 1.25 --kite-speed 0
    //                                       (flags given as well override it)
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--playtest") == 0 || strcmp(argv[i], "--playtest-ghost") == 0) {
            SimLoadout loadout = SimLoadout::Arena;
            int waves = 50;
            int maxDeaths = 1;
            bool modifiers = false;
            bool haveForcedMods = false;
            unsigned forcedMods = 0;
            float accuracy = 1.0f;
            std::string simMapName;
            float reaction = 0.0f;
            float kiteSpeed = 6.0f;
            bool useItems = true;
            int mimic = Mimic::NONE;
            int spec = 0;
            for (int j = 1; j < argc; j++) {
                if (strcmp(argv[j], "--no-items") == 0) {
                    useItems = false;
                } else if (strcmp(argv[j], "--realistic") == 0) {
                    accuracy = 0.8f;
                    reaction = 1.25f;
                    kiteSpeed = 0.0f;
                }
            }
            for (int j = 1; j < argc; j++) {
                if (strcmp(argv[j], "--ghost") == 0 ||
                    strcmp(argv[j], "--playtest-ghost") == 0)
                    loadout = SimLoadout::Ghost;
                else if (strcmp(argv[j], "--modifiers") == 0)
                    modifiers = true;
                else if (strcmp(argv[j], "--force-mod") == 0 && j + 1 < argc) {
                    forcedMods = strtoul(argv[++j], nullptr, 0);
                    haveForcedMods = true;
                } else if (strcmp(argv[j], "--accuracy") == 0 && j + 1 < argc) {
                    accuracy = static_cast<float>(atof(argv[++j]));
                    if (accuracy > 1.0f) accuracy /= 100.0f;  // "50" means 50%
                    if (accuracy < 0.05f) accuracy = 0.05f;
                    if (accuracy > 1.0f) accuracy = 1.0f;
                } else if (strcmp(argv[j], "--reaction") == 0 && j + 1 < argc) {
                    reaction = static_cast<float>(atof(argv[++j]));
                    if (reaction < 0.0f) reaction = 0.0f;
                    if (reaction > 10.0f) reaction = 10.0f;
                } else if (strcmp(argv[j], "--kite-speed") == 0 && j + 1 < argc) {
                    kiteSpeed = static_cast<float>(atof(argv[++j]));
                    if (kiteSpeed < 0.0f) kiteSpeed = 0.0f;
                    if (kiteSpeed > 20.0f) kiteSpeed = 20.0f;
                } else if (strcmp(argv[j], "--arena-map") == 0 && j + 1 < argc) {
                    simMapName = argv[++j];
                } else if (strcmp(argv[j], "--spec") == 0 && j + 1 < argc) {
                    spec = atoi(argv[++j]);
                } else if (strcmp(argv[j], "--mimic") == 0 && j + 1 < argc) {
                    j++;
                    for (int u = Mimic::DAMAGE; u < Mimic::COUNT; u++)
                        if (SDL_strcasecmp(argv[j], Mimic::name(u)) == 0) mimic = u;
                    if (mimic == Mimic::NONE) {
                        fprintf(stderr, "--mimic %s: use damage, range, health or speed\n", argv[j]);
                        return 1;
                    }
                } else if (strcmp(argv[j], "--max-deaths") == 0 && j + 1 < argc) {
                    maxDeaths = atoi(argv[++j]);
                    if (maxDeaths < 1) maxDeaths = 1;
                } else if (argv[j][0] >= '0' && argv[j][0] <= '9') {
                    int v = atoi(argv[j]);
                    if (v > 0) waves = v;
                }
            }
            std::unique_ptr<SimMap> simMap;
            if (!simMapName.empty()) {
                std::string err;
                simMap = loadSimMap(simMapName, err);
                if (!simMap) {
                    fprintf(stderr, "--playtest --arena-map %s: %s\n", simMapName.c_str(), err.c_str());
                    return 1;
                }
            }
            PlaytestSimulator::SimulationResult result =
                PlaytestSimulator::run(waves, 1, loadout, maxDeaths, modifiers,
                    haveForcedMods ? static_cast<EnemyModifier>(forcedMods)
                                   : EnemyModifier::NONE,
                    true, accuracy, simMap.get(), reaction, kiteSpeed, useItems, mimic, spec);
            PlaytestSimulator::printReport(result);
            fflush(stdout);
            return 0;
        }
    }

    // BSP map exploration (own loop, no Game): --map <file.bsp>
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--map") == 0 && i + 1 < argc) {
            WorldBsp world;
            std::vector<std::string> pk3s = findOaPk3s();
            for (const auto& p : siblingPk3Paths(argv[i + 1])) {
                bool dup = false;
                for (const auto& q : pk3s) dup = dup || (q == p);
                if (!dup) pk3s.push_back(p);
            }
            return world.runExplore(argv[i + 1], pk3s) ? 0 : 1;
        }
    }

    // --autoplay [runs]: the automatic player (sim/auto_player.h) plays the
    // real game, hidden, silent and as fast as it goes; needs a display
    // (xvfb-run). One AutoRun line per run, WaveStats per wave as always.
    //   --ghost --waves N --start-wave N --lives N --seed N
    //   --style lightning|mixed|plasma --skill F --spec N (weapon path, -1: none)
    //   --masterpiece N (masterpiece.h: saves for it; 0, the default: none; 99: all it can)
    //   --arena-map NAME (plays there; walks the map's nav graph)
    AutoPlayer::Config autoCfg;
    for (int i = 1; i < argc; i++) {
        const bool more = i + 1 < argc;
        if (strcmp(argv[i], "--autoplay") == 0) autoCfg.runs = more && atoi(argv[i + 1]) > 0 ? atoi(argv[++i]) : 10;
        else if (strcmp(argv[i], "--ghost") == 0) autoCfg.ghost = true;
        else if (strcmp(argv[i], "--waves") == 0 && more) autoCfg.maxWave = std::max(1, atoi(argv[++i]));
        else if (strcmp(argv[i], "--start-wave") == 0 && more) autoCfg.startWave = atoi(argv[++i]);
        else if (strcmp(argv[i], "--lives") == 0 && more) autoCfg.lives = std::max(1, atoi(argv[++i]));
        else if (strcmp(argv[i], "--seed") == 0 && more) autoCfg.seed = (unsigned)atoi(argv[++i]);
        else if (strcmp(argv[i], "--spec") == 0 && more) autoCfg.spec = atoi(argv[++i]);
        else if (strcmp(argv[i], "--masterpiece") == 0 && more) autoCfg.master = atoi(argv[++i]);
        else if (strcmp(argv[i], "--arena-map") == 0 && more) autoCfg.map = argv[++i];
        else if (strcmp(argv[i], "--skill") == 0 && more) autoCfg.skill = (float)atof(argv[++i]);
        else if (strcmp(argv[i], "--style") == 0 && more) {
            const char* s = argv[++i];
            for (int k = 0; k < AutoPlayer::NUM_STYLES; k++) if (strcmp(s, AutoPlayer::styleName(k)) == 0) autoCfg.style = k;
        }
    }
    if (autoCfg.runs > 0) {
        const char* dir = getenv("NEON_DATA_DIR");
        if (!dir || !*dir) {  // its runs are not the player's: high score, list of runs, achievements
            fprintf(stderr, "--autoplay: set NEON_DATA_DIR to a directory of its own\n");
            return 1;
        }
        SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    }

    // Initialize SDL
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    // Set OpenGL attributes BEFORE creating window
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 4);

    // Create window
    SDL_Window* window = SDL_CreateWindow(
        "NEON ARENA - OpenGL 4.3 Core Profile",
        1280,
        720,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | (autoCfg.runs > 0 ? SDL_WINDOW_HIDDEN : 0)
    );

    if (!window) {
        // Software-GL stacks (llvmpipe under Xvfb, VMs) often expose no
        // multisampled GLX visuals — retry once without MSAA instead of
        // failing startup entirely.
        fprintf(stderr, "SDL_CreateWindow with MSAA failed (%s), retrying without multisampling\n", SDL_GetError());
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
        window = SDL_CreateWindow(
            "NEON ARENA - OpenGL 4.3 Core Profile",
            1280,
            720,
            SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | (autoCfg.runs > 0 ? SDL_WINDOW_HIDDEN : 0)
        );
    }

    if (!window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    // SDL3 CreateWindow has no position args; center explicitly.
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);

    // Create OpenGL context
    SDL_GLContext ctx = SDL_GL_CreateContext(window);
    if (!ctx) {
        fprintf(stderr, "SDL_GL_CreateContext failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    // Make context current
    SDL_GL_MakeCurrent(window, ctx);

    // Initialize GLEW (tolerates the GLX-less EGL context on Wayland)
    if (!initGlLoader()) {
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    printf("OpenGL version: %s\n", (const char*)glGetString(GL_VERSION));
    printf("GLSL version: %s\n", (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION));
    printf("Vendor: %s\n", (const char*)glGetString(GL_VENDOR));
    printf("Renderer: %s\n", (const char*)glGetString(GL_RENDERER));
    printf("Video driver: %s\n", SDL_GetCurrentVideoDriver());

    // Enable VSync
    SDL_GL_SetSwapInterval(1);

    // Enable multisampling
    glEnable(GL_MULTISAMPLE);

    // Initialize Audio Manager
    AudioManager audio;
    if (!audio.init()) {
        fprintf(stderr, "Audio system init failed\n");
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    // Initialize Music Generator (procedural synthwave)
    MusicGenerator music;
    if (!music.init()) {
        fprintf(stderr, "Music generator init failed\n");
        audio.shutdown();
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    g_music = &music;

    // MusicGenerator opens its own SDL audio stream in init(); no
    // mixer hook needed any more.
    AudioPolish::init();
    // Music/SFX volumes come from the persisted options, applied by
    // Game::init -> loadOptions -> applyAudioOptions (defaults: music
    // 0.5, sfx 1.0, matching the former hardcoded music level).

    // Play menu music
    music.playScene(MusicScene::MENU);

    // Create game
    Game game;
    if (!game.init(window)) {
        fprintf(stderr, "Failed to initialize game\n");
        music.shutdown();
        audio.shutdown();
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    if (autoCfg.runs > 0) {
        if (!autoCfg.map.empty()) {
            game.chosenMap = autoCfg.map;
            if (!game.loadMap(autoCfg.map)) {
                fprintf(stderr, "--autoplay: map '%s' could not be loaded\n", autoCfg.map.c_str());
                autoCfg.runs = 0;
            }
        }
        const int stuck = autoCfg.runs > 0 ? game.runAuto(autoCfg) : 1;
        fflush(stdout);
        music.shutdown();
        AudioPolish::shutdown();
        game.shutdown();
        audio.shutdown();
        SDL_GL_DestroyContext(ctx);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return stuck ? 2 : 0;
    }

    bool ghost = false, arenaRun = false, holdFire = false, haveLook = false;
    int tutorialStep = 0;
    int viewMover = -1;     // --view-mover N / --ride-mover N
    bool rideMover = false;
    int viewLiquid = -1;    // --view-liquid N / --swim-liquid N
    int hurtZone = -1;      // --hurt-zone N
    bool swimLiquid = false;
    int viewItem = -1;      // --view-item N / --take-item N (map mode screenshots)
    bool takeItem = false;  // --tutorial (1) / --tutorial-step N: start the tutorial there
    float lookDx = 0.0f, lookDy = 0.0f;
    int weaponNum = 0;
    int startWave = 0;
    int forcedModifier = -1;
    int upgradeLevels = 1;
    const char* arenaMap = nullptr;
    bool upgradeShop = false;
    const char* overclockList = nullptr;
    const char* specArg = nullptr;
    std::vector<int> masterArgs;
    int dailyArg = -1;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--ghost") == 0) ghost = true;
        // Scripted scenes (tests/visual_check.sh): --arena starts an
        // Arena run on the flat arena without the menu; --look dx dy
        // turns the view like a mouse motion of dx/dy pixels (dy > 0 =
        // down); --weapon 1..3 picks the Arena weapon; --fire holds the
        // trigger.
        else if (strcmp(argv[i], "--arena") == 0) arenaRun = true;
        else if (strcmp(argv[i], "--tutorial") == 0) tutorialStep = 1;
        else if ((strcmp(argv[i], "--view-item") == 0 || strcmp(argv[i], "--take-item") == 0) && i + 1 < argc) {
            takeItem = strcmp(argv[i], "--take-item") == 0;
            viewItem = atoi(argv[++i]);
        }
        // --view-mover N / --ride-mover N: camera facing map mover N (door,
        // lift, button) from beside it, or standing on it (a lift rises).
        else if ((strcmp(argv[i], "--view-mover") == 0 || strcmp(argv[i], "--ride-mover") == 0) && i + 1 < argc) {
            rideMover = strcmp(argv[i], "--ride-mover") == 0;
            viewMover = atoi(argv[++i]);
        }
        // --view-liquid N / --swim-liquid N: look at liquid brush N from
        // beside it, or float in it.
        else if ((strcmp(argv[i], "--view-liquid") == 0 || strcmp(argv[i], "--swim-liquid") == 0) && i + 1 < argc) {
            swimLiquid = strcmp(argv[i], "--swim-liquid") == 0;
            viewLiquid = atoi(argv[++i]);
        }
        else if (strcmp(argv[i], "--hurt-zone") == 0 && i + 1 < argc) hurtZone = atoi(argv[++i]);
        else if (strcmp(argv[i], "--tutorial-step") == 0 && i + 1 < argc) tutorialStep = atoi(argv[++i]);
        else if (strcmp(argv[i], "--look") == 0 && i + 2 < argc) {
            lookDx = (float)atof(argv[++i]);
            lookDy = (float)atof(argv[++i]);
            haveLook = true;
        }
        else if (strcmp(argv[i], "--weapon") == 0 && i + 1 < argc) weaponNum = atoi(argv[++i]);
        // --start-wave N: a scripted run jumps to wave N (boss checks).
        else if (strcmp(argv[i], "--start-wave") == 0 && i + 1 < argc) startWave = atoi(argv[++i]);
        // --modifier N: a scripted run's waves get modifier N (modifier.h,
        // e.g. 11 SURGE, 12 FROST); modifiers start at wave 5, so use it
        // with --start-wave 5 or later.
        else if (strcmp(argv[i], "--modifier") == 0 && i + 1 < argc) forcedModifier = atoi(argv[++i]);
        // --upgrade-levels N: a scripted run starts with the base upgrades
        // at level N (1-5; Mimic checks with --start-wave 9).
        else if (strcmp(argv[i], "--upgrade-levels") == 0 && i + 1 < argc) upgradeLevels = atoi(argv[++i]);
        else if (strcmp(argv[i], "--fire") == 0) holdFire = true;
        // --spec PATH[,LEVEL]: start with that weapon path (weapon_spec.h).
        else if (strcmp(argv[i], "--spec") == 0 && i + 1 < argc) specArg = argv[++i];
        // --masterpiece N: start with it (masterpiece.h: 1 storm, 2 chance, 2 + path); can be given again.
        else if (strcmp(argv[i], "--masterpiece") == 0 && i + 1 < argc) masterArgs.push_back(atoi(argv[++i]));
        // --overclock 0,0,5: buy these overclocks at the start, one level
        // per entry (ids: overclock_rules.h; checks and quick tries).
        else if (strcmp(argv[i], "--overclock") == 0 && i + 1 < argc) overclockList = argv[++i];
        else if (strcmp(argv[i], "--arena-map") == 0 && i + 1 < argc) arenaMap = argv[++i];
        // --screenshot <file.png> [--screenshot-frame N]: save frame N
        // (default 120) as PNG and quit (look checks, docs).
        else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) game.screenshotPath = argv[++i];
        else if (strcmp(argv[i], "--screenshot-frame") == 0 && i + 1 < argc) game.screenshotFrame = atoi(argv[++i]);
        // --map-select: open the menu on the map page (screenshot checks).
        else if (strcmp(argv[i], "--map-select") == 0) game.openMapSelect();
        else if (strcmp(argv[i], "--options") == 0) game.openOptions();
        else if (strcmp(argv[i], "--achievements") == 0) game.openAchievements();
        else if (strcmp(argv[i], "--daily-page") == 0) game.openDaily();
        // --daily KEY: straight into the challenge of that day (YYYYMMDD, 0 = today).
        else if (strcmp(argv[i], "--daily") == 0 && i + 1 < argc) dailyArg = atoi(argv[++i]);
        else if (strcmp(argv[i], "--upgrades") == 0) upgradeShop = true;
    }
    // --arena-map <name>: waves on maps/<name>.bsp from the OA pk3s,
    // straight into a run (Arena kit, or Ghost with --ghost).
    if (arenaMap) {
        game.chosenMap = arenaMap;
        if (!game.loadMap(arenaMap)) {
            fprintf(stderr, "Map '%s' could not be loaded (needs maps/%s.bsp in an OpenArena pk3, "
                            "see NEON_OA_BASE)\n", arenaMap, arenaMap);
            game.shutdown();
            music.shutdown();
            audio.shutdown();
            SDL_GL_DestroyContext(ctx);
            SDL_DestroyWindow(window);
            SDL_Quit();
            return 1;
        }
        if (!ghost) {
            game.startNewRun(Loadout::ARENA);
            printf("\n=== NEON ARENA — MAP %s ===\n", arenaMap);
            printf("  WASD move   Mouse look   LMB fire   SPACE jump   TAB next wave   ESC pause\n\n");
        }
    }
    if (tutorialStep > 0 && !ghost) {
        game.startTutorial();
        if (tutorialStep > 1) game.tutorialSkipTo(tutorialStep);
        printf("\n=== NEON ARENA — TUTORIAL ===\n");
    } else if (arenaRun && !ghost && !arenaMap) {
        game.forceModifier(forcedModifier);
        game.startNewRun(Loadout::ARENA);
        game.grantUpgrades(upgradeLevels);
        game.jumpToWave(startWave);
        printf("\n=== NEON ARENA — ARENA RUN ===\n");
    }
    if (dailyArg >= 0) {
        game.startDaily(Daily::validKey(dailyArg) ? dailyArg : Daily::today());
        game.jumpToWave(startWave);
    }
    if (ghost) {
        game.startNewRun(Loadout::GHOST);
        if (!arenaMap) game.jumpToWave(startWave);
        printf("\n=== NEON ARENA — GHOST PROTOCOL ===\n");
        printf("  WASD move   Mouse look   LMB snipe   RMB ADS\n");
        printf("  G scan   H EMP   N/I nuke   J cloak   TAB next wave   ESC pause\n");
        printf("\n");
    } else {
        printf("\n=== NEON ARENA ===\n");
        fflush(stdout); // startup log must survive a later kill (CI smoke)
        printf("Controls:\n");
        printf("  WASD - Move\n");
        printf("  Mouse - Look around\n");
        printf("  Left Click - Shoot (Railgun)\n");
        printf("  TAB - Start next wave\n");
        printf("  ESC - Quit\n");
        printf("  Launch with --ghost to skip the menu into Ghost kit\n\n");
    }

    if (viewItem >= 0 && !game.viewMapItem(viewItem, takeItem))
        fprintf(stderr, "--view-item %d: no such map item or no view of it\n", viewItem);
    if (viewMover >= 0 && !game.viewMapMover(viewMover, rideMover))
        fprintf(stderr, "--view-mover %d: no such map mover or no view of it\n", viewMover);
    if (hurtZone >= 0 && !game.dropIntoHurtZone(hurtZone))
        fprintf(stderr, "--hurt-zone %d: no such trigger_hurt on this map\n", hurtZone);
    if (viewLiquid >= 0 && !game.viewMapLiquid(viewLiquid, swimLiquid))
        fprintf(stderr, "--view-liquid %d: no such map liquid or no view of it\n", viewLiquid);
    game.applySceneOptions(haveLook, lookDx, lookDy, weaponNum, holdFire);
    if (overclockList) game.buyOverclocks(overclockList);
    if (specArg) {
        int path = 0, level = 1;
        sscanf(specArg, "%d,%d", &path, &level);
        game.grantSpec(path, level);
    }
    for (int m : masterArgs) game.grantMaster(m);
    if (upgradeShop) game.openUpgradeShop();
    // The title card (ui/splash.h): on a plain start only, never in a
    // scripted run (--screenshot, scenes, tests); --splash forces it.
    bool splash = argc == 1;
    for (int i = 1; i < argc; i++) if (strcmp(argv[i], "--splash") == 0) splash = true;
    if (splash) game.startSplash();

    // Main loop
    game.run();

    // Frame-time report from the profiler wired into the game loop.
    PerfProfiler::printReport();
    fflush(stdout);

    // Cleanup
    music.shutdown();
    AudioPolish::shutdown();
    game.shutdown();
    // audio and music are stack objects: their destructors would run after
    // SDL_Quit() below and call MIX_DestroyTrack on torn-down SDL state
    // (heap corruption / abort on quit). Shut them down explicitly first;
    // both shutdowns are idempotent, so the destructors become no-ops.
    audio.shutdown();
    SDL_GL_DestroyContext(ctx);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}
