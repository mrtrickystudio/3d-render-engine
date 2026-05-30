cmake_minimum_required(VERSION 3.10)
project(RenderEngine)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 -march=native")

# Raylib
find_package(raylib 4.0 QUIET)
if (NOT raylib_FOUND)
    include(FetchContent)
    FetchContent_Declare(raylib
        URL https://github.com/raysan5/raylib/archive/4.5.0.zip
    )
    FetchContent_MakeAvailable(raylib)
endif()

# GLM
find_package(glm QUIET)
if (NOT glm_FOUND)
    include(FetchContent)
    FetchContent_Declare(glm
        URL https://github.com/g-truc/glm/archive/0.9.9.8.zip
    )
    FetchContent_MakeAvailable(glm)
endif()

# tinygltf (header-only)
if (NOT TARGET tinygltf)
    include(FetchContent)
    FetchContent_Declare(tinygltf
        URL https://github.com/syoyo/tinygltf/archive/refs/tags/v2.8.17.zip
    )
    FetchContent_MakeAvailable(tinygltf)
    add_library(tinygltf INTERFACE)
    target_include_directories(tinygltf INTERFACE ${tinygltf_SOURCE_DIR})
endif()

add_executable(render_engine main.cpp)
target_link_libraries(render_engine raylib glm tinygltf)
