cmake_minimum_required(VERSION 3.20)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
project(Prebuild LANGUAGES CXX)
add_executable(prebuild)

set_property(TARGET prebuild PROPERTY CXX_STANDARD 20)
target_sources(prebuild PRIVATE
Prebuild/src/Core/Platform.cpp
Prebuild/src/Core/Utils.cpp
Prebuild/src/Platform/CMake/CMakePlatform.cpp
Prebuild/src/prebuild.cpp
)

target_precompile_headers(prebuild PRIVATE Prebuild/src/pbpch.h)

target_include_directories(prebuild PRIVATE
Prebuild/src
)

target_link_libraries(prebuild
lua
)


