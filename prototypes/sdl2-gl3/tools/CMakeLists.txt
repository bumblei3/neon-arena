# NeonArena Tools — CLI tools for modding and community
# Standalone executable, no SDL/game dependencies

cmake_minimum_required(VERSION 3.16)
project(neon-arena-tools LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Local SDL3 + SDL3_mixer prefix from scripts/setup-sdl3-local.sh. Distros
# ship no SDL3_mixer package, so local builds use this prefix when it exists
# (CI passes its own CMAKE_PREFIX_PATH; the directory does not exist there).
set(NEON_SDL3_PREFIX "$ENV{HOME}/.local/opt/neon-sdl3" CACHE PATH
    "SDL3/SDL3_mixer prefix from scripts/setup-sdl3-local.sh")
if(NOT WIN32 AND EXISTS "${NEON_SDL3_PREFIX}/lib/cmake/SDL3")
    list(PREPEND CMAKE_PREFIX_PATH "${NEON_SDL3_PREFIX}")
endif()

add_executable(neon-tools
    src/main.cpp
    src/wave_editor.cpp
    src/map_validator.cpp
)
# ../src for wave_config.h/balancing.h: editor defaults come from the
# game's own wave formula (tools/src headers still win by order).
target_include_directories(neon-tools PRIVATE src ../src)

find_package(ZLIB REQUIRED)
add_executable(neon-bsp-info src/bsp_info.cpp)
target_link_libraries(neon-bsp-info PRIVATE ZLIB::ZLIB)

find_package(OpenGL REQUIRED)
find_package(SDL3 REQUIRED)
find_package(GLEW REQUIRED)
add_executable(neon-bsp-view src/bsp_view.cpp)
target_include_directories(neon-bsp-view PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_link_libraries(neon-bsp-view PRIVATE OpenGL::GL SDL3::SDL3 GLEW::GLEW ZLIB::ZLIB)
# Windows: SDL_main.h renames main -> SDL_main; SDL3main provides the real
# entry point (same pattern as the main prototype target).
if(TARGET SDL3::SDL3main)
    target_link_libraries(neon-bsp-view PRIVATE SDL3::SDL3main)
elseif(WIN32)
    find_library(SDL3_MAIN_LIBRARY NAMES SDL3main SDL3main-static)
    if(SDL3_MAIN_LIBRARY)
        target_link_libraries(neon-bsp-view PRIVATE ${SDL3_MAIN_LIBRARY})
    endif()
endif()
