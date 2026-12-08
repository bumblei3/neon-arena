# NeonArena Tools — CLI tools for modding and community
# Standalone executable, no SDL/game dependencies

cmake_minimum_required(VERSION 3.16)
project(neon-arena-tools LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(neon-tools
    src/main.cpp
    src/wave_editor.cpp
    src/map_validator.cpp
)
target_include_directories(neon-tools PRIVATE src)

find_package(ZLIB REQUIRED)
add_executable(neon-bsp-info src/bsp_info.cpp)
target_link_libraries(neon-bsp-info PRIVATE ZLIB::ZLIB)

find_package(OpenGL REQUIRED)
find_package(SDL2 REQUIRED)
find_package(GLEW REQUIRED)
add_executable(neon-bsp-view src/bsp_view.cpp)
target_include_directories(neon-bsp-view PRIVATE src ${CMAKE_CURRENT_SOURCE_DIR}/../src)
target_link_libraries(neon-bsp-view PRIVATE OpenGL::GL SDL2::SDL2 GLEW::GLEW ZLIB::ZLIB)
# Windows: SDL_main.h renames main -> SDL_main; SDL2main provides the real
# entry point (same pattern as the main prototype target).
if(TARGET SDL2::SDL2main)
    target_link_libraries(neon-bsp-view PRIVATE SDL2::SDL2main)
elseif(WIN32)
    find_library(SDL2_MAIN_LIBRARY NAMES SDL2main SDL2main-static)
    if(SDL2_MAIN_LIBRARY)
        target_link_libraries(neon-bsp-view PRIVATE ${SDL2_MAIN_LIBRARY})
    endif()
endif()
