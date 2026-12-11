# NEON ARENA - SDL3 + OpenGL 3.3+ Core Profile Prototype
# Modern OpenGL with shaders, VBOs, VAOs and bloom post-processing

cmake_minimum_required(VERSION 3.16)
project(neon-arena-gl3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra)
endif()

# Local SDL3 + SDL3_mixer prefix from scripts/setup-sdl3-local.sh. Distros
# ship no SDL3_mixer package, so local builds use this prefix when it exists
# (CI passes its own CMAKE_PREFIX_PATH; the directory does not exist there).
set(NEON_SDL3_PREFIX "$ENV{HOME}/.local/opt/neon-sdl3" CACHE PATH
    "SDL3/SDL3_mixer prefix from scripts/setup-sdl3-local.sh")
if(NOT WIN32 AND EXISTS "${NEON_SDL3_PREFIX}/lib/cmake/SDL3")
    list(PREPEND CMAKE_PREFIX_PATH "${NEON_SDL3_PREFIX}")
endif()

find_package(OpenGL REQUIRED)
find_package(ZLIB REQUIRED)
find_package(SDL3 REQUIRED)
find_package(GLEW REQUIRED)

# Find SDL3_mixer (config package if available, else path/library search)
find_package(SDL3_mixer QUIET)
if(TARGET SDL3_mixer::SDL3_mixer)
    set(SDL3_MIXER_LIBRARY SDL3_mixer::SDL3_mixer)
else()
    find_path(SDL3_MIXER_INCLUDE_DIR SDL_mixer.h
        PATHS /usr/include/SDL3_mixer
    )
    find_library(SDL3_MIXER_LIBRARY NAMES SDL3_mixer)
endif()

add_executable(neon-arena
    src/main.cpp
    src/shader.cpp
    src/renderer.cpp
    src/game.cpp
    src/texture.cpp
    src/audio_manager.cpp
    src/spatial_hash.cpp
    src/savegame.cpp
    src/music_generator.cpp
    src/particle_ecs.cpp
    src/overclock.cpp
    src/echo.cpp
    src/bot_ai.cpp
    src/menu.cpp
    src/text.cpp
    src/menu_text.cpp
    src/weapons.cpp
    src/wave_config.h
    src/bots.cpp
    src/wave_system.cpp
    src/input_system.cpp
    src/player_system.cpp
    src/menu_system.cpp
    src/gamepad.cpp
    src/balancing.cpp
    src/playtest.cpp
    src/audio_polish.cpp
    src/wave_editor.cpp
    src/map_validator.cpp
    src/replay_recorder.cpp
    src/perf_profiler.cpp
    src/achievements.cpp
    src/score.cpp
    src/powerups.cpp
    src/specials.cpp
    src/hud.cpp
    src/md3.cpp
    src/world_bsp.cpp
    src/map_arena.cpp
    src/map_nav.cpp
    src/map_movers.cpp
    src/sim_map.cpp
    src/cover.cpp
    src/modifier.cpp
    src/screenshot.cpp
    src/wave_stats.cpp
)

target_include_directories(neon-arena PRIVATE src)
if(MSVC)
    target_compile_definitions(neon-arena PRIVATE _USE_MATH_DEFINES)
else()
    target_link_options(neon-arena PRIVATE "LINKER:-no-pie")
endif()
target_link_libraries(neon-arena PRIVATE
    OpenGL::GL
    SDL3::SDL3
    GLEW::GLEW
    ZLIB::ZLIB
    ${SDL3_MIXER_LIBRARY}
)
# Windows: SDL_main.h renames main -> SDL_main, so the real entry point
# comes from SDL3main. Linux/module-mode SDL3 has no such target.
if(TARGET SDL3::SDL3main)
    target_link_libraries(neon-arena PRIVATE SDL3::SDL3main)
elseif(WIN32)
    find_library(SDL3_MAIN_LIBRARY NAMES SDL3main SDL3main-static)
    if(SDL3_MAIN_LIBRARY)
        target_link_libraries(neon-arena PRIVATE ${SDL3_MAIN_LIBRARY})
    endif()
endif()

# Ship the baked menu font atlas next to the binary: MenuTextRenderer falls
# back to the 5x7 bitmap font when assets/fonts/menu_atlas.png is missing,
# which makes dev builds look noticeably worse than the packaged tarball.
add_custom_command(TARGET neon-arena POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts
        $<TARGET_FILE_DIR:neon-arena>/assets/fonts
    COMMENT "Copying menu font atlas next to the binary"
)
