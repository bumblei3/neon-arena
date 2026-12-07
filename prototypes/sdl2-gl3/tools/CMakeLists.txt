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
