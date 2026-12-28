cmake_minimum_required(VERSION 3.20)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
project(Test-Assembly-Wks LANGUAGES C CXX)
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
enable_testing()
endif()

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR AND UNIX AND NOT APPLE)
enable_language(ASM)
enable_language(ASM_NASM)
endif()
if(UNIX AND NOT APPLE)
enable_language(ASM_NASM)
endif()

add_compile_options(
    $<$<COMPILE_LANGUAGE:C,CXX>:-fno-exceptions>
    $<$<COMPILE_LANGUAGE:ASM,ASM_NASM>:-DFROM_WORKSPACE=1>
)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
add_executable(Test-Assembly)

set_property(TARGET Test-Assembly PROPERTY CXX_STANDARD 20)
target_sources(Test-Assembly PRIVATE
src/main.cpp
)

target_compile_options(Test-Assembly PRIVATE
$<$<COMPILE_LANGUAGE:C,CXX>:-fno-rtti>
)

if (UNIX AND NOT APPLE)

target_sources(Test-Assembly PRIVATE
src/nasm.asm
src/plain.s
src/preprocessed.S
)
set_source_files_properties(
src/plain.s
src/preprocessed.S
PROPERTIES LANGUAGE ASM)
set_source_files_properties(
src/nasm.asm
PROPERTIES LANGUAGE ASM_NASM)

target_compile_definitions(Test-Assembly PUBLIC
HAS_ASSEMBLY
)

target_link_libraries(Test-Assembly
Test-Assembly-Only
)

target_include_directories(Test-Assembly PRIVATE $<TARGET_PROPERTY:Test-Assembly-Only,INCLUDE_DIRECTORIES>)

target_compile_options(Test-Assembly PRIVATE
$<$<COMPILE_LANGUAGE:ASM,ASM_NASM>:-DFROM_ASMFLAGS=1>
)

endif()
target_compile_options(Test-Assembly PRIVATE
$<$<COMPILE_LANGUAGE:ASM,ASM_NASM>:$<$<CONFIG:Debug>:-DFROM_DEBUG=1>>
)

add_test(NAME Test-Assembly COMMAND Test-Assembly WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()

add_library(Test-Assembly-Only SHARED)

set_property(TARGET Test-Assembly-Only PROPERTY LINKER_LANGUAGE C)
if (UNIX AND NOT APPLE)

target_sources(Test-Assembly-Only PRIVATE
src/only/only.asm
)
set_source_files_properties(
src/only/only.asm
PROPERTIES LANGUAGE ASM_NASM)

endif()

