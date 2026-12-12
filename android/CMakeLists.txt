# The Android native build: libSDL2.so and libmain.so (the game) for arm64-v8a.
# Configured and built by tools/android/build.sh, never by hand (AGENTS.md).
#
#   -DPS3RECOMP_DIR=<toolkit>        the patched toolkit (../ps3recomp-pes-up)
#   -DRECOMP_DIR=<lift>              recompiled/BLUS31029 (ppu_recomp.h + chunks)
#   -DSPU_DIR=<port/spu>             the lifted SPU images
#   -DPES_SDL2_SOURCE=<SDL2 source>  SDL 2.32 release tree
#   -DPES_GLSLANG_SOURCE=<glslang>   glslang 15 release tree
cmake_minimum_required(VERSION 3.20)
project(PES2013Android C CXX)
# Everything ends up inside shared objects.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(NOT ANDROID OR NOT CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a" AND NOT ANDROID_ABI STREQUAL "arm64-v8a")
    message(FATAL_ERROR "android/ is the arm64-v8a build: use the NDK toolchain with ANDROID_ABI=arm64-v8a")
endif()

foreach(v PES_SDL2_SOURCE PES_GLSLANG_SOURCE)
    if(NOT EXISTS "${${v}}/CMakeLists.txt")
        message(FATAL_ERROR "${v} does not point at a source tree (${${v}})")
    endif()
endforeach()

# SDL2 as the shared library SDLActivity loads (it calls into Java by name, so
# it is libSDL2.so, not linked into libmain.so).
set(SDL_SHARED ON  CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST   OFF CACHE BOOL "" FORCE)
add_subdirectory("${PES_SDL2_SOURCE}" sdl2)

# glslang, static, for HLSL -> SPIR-V on the device (rsx_shader_spirv.cpp),
# with SPIRV-Tools: glslang's HLSL front end leaves the legalization passes
# to the optimizer, and without them every program reached the driver with
# the decompiler's float4 r[64]/h[64] as function arrays and its init loops.
# Adreno's compiler (libllvm-qgl) crashed in vkCreateGraphicsPipelines on the
# larger ones. glslang's own pass list does not remove them (no loop
# unrolling), so rsx_shader_spirv.cpp runs SPIRV-Tools' legalization and
# performance passes after it; tools/android/pipetest.c replays a pipeline.
# SPIRV-Tools and SPIRV-Headers go in External/ at the commits glslang's
# known_good.json names. No binaries, no tests, no install.
if(NOT IS_DIRECTORY "${PES_GLSLANG_SOURCE}/External/spirv-tools/external/spirv-headers/include")
    message(FATAL_ERROR "glslang needs SPIRV-Tools in External/spirv-tools and SPIRV-Headers in "
                        "External/spirv-tools/external/spirv-headers (commits in known_good.json)")
endif()
set(BUILD_SHARED_LIBS         OFF CACHE BOOL "" FORCE)
set(ENABLE_OPT                ON  CACHE BOOL "" FORCE)
set(ENABLE_HLSL               ON  CACHE BOOL "" FORCE)
set(ENABLE_GLSLANG_BINARIES   OFF CACHE BOOL "" FORCE)
set(ENABLE_SPVREMAPPER        OFF CACHE BOOL "" FORCE)
set(GLSLANG_TESTS             OFF CACHE BOOL "" FORCE)
set(GLSLANG_ENABLE_INSTALL    OFF CACHE BOOL "" FORCE)
set(BUILD_EXTERNAL            ON  CACHE BOOL "" FORCE)
set(SPIRV_SKIP_EXECUTABLES    ON  CACHE BOOL "" FORCE)
set(SPIRV_SKIP_TESTS          ON  CACHE BOOL "" FORCE)
set(SPIRV_WERROR              OFF CACHE BOOL "" FORCE)
set(SKIP_SPIRV_TOOLS_INSTALL  ON  CACHE BOOL "" FORCE)
add_subdirectory("${PES_GLSLANG_SOURCE}" glslang EXCLUDE_FROM_ALL)
# The runtime is built at -O2 by the toolkit; glslang only runs on new shaders.
foreach(t glslang SPIRV glslang-default-resource-limits SPIRV-Tools-static SPIRV-Tools-opt)
    if(TARGET ${t})
        set_target_properties(${t} PROPERTIES POSITION_INDEPENDENT_CODE ON)
        target_compile_options(${t} PRIVATE -O2 -w)
    endif()
endforeach()

# An installed glslang has <glslang/SPIRV/...>; its source tree has SPIRV/ at
# the top. A shim directory gives the installed spelling.
set(_glslang_shim "${CMAKE_BINARY_DIR}/glslang_shim")
file(MAKE_DIRECTORY "${_glslang_shim}/glslang")
file(CREATE_LINK "${PES_GLSLANG_SOURCE}/SPIRV" "${_glslang_shim}/glslang/SPIRV" SYMBOLIC)
target_include_directories(SPIRV INTERFACE "$<BUILD_INTERFACE:${_glslang_shim}>")

# The Vulkan RSX backend is the Android renderer; the toolkit's libraries are
# linked into a shared object, so everything is position independent.
set(PS3RECOMP_RSX_VULKAN ON CACHE BOOL "" FORCE)

add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../port" port)
