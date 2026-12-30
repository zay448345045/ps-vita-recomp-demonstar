# Oldroid top level native build.
#
# Layout follows skynettx/raptor and Alexbeav/raptor-reclawed: the repository
# root owns one CMake project, the Android application module points its
# externalNativeBuild at this file, and the shipped tools live under tools/.
#
# Targets
#   demonator   - DemonStar .glb (pseudo archive) extractor, from
#                 PopovEvgeniy/Demonator
#   glb20tool   - GLB editor/compiler/extractor, from ShellyHerself/GLB2.0-Tool
#
# Both are plain C/C++ with no platform dependencies, so they build for the
# Android ABI when invoked by Gradle and for the host when invoked directly:
#   cmake -S . -B build && cmake --build build

cmake_minimum_required(VERSION 3.18)
project(oldroid C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 11)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# ---------------------------------------------------------------- Demonator --
set(DEMONATOR_DIR ${CMAKE_CURRENT_SOURCE_DIR}/tools/Demonator)
add_executable(demonator
    ${DEMONATOR_DIR}/demonator.c
)
target_include_directories(demonator PRIVATE ${DEMONATOR_DIR})
# Upstream code predates C99 (implicit int / K&R style declarations in places).
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(demonator PRIVATE
        -std=gnu89
        -Wno-implicit-int
        -Wno-implicit-function-declaration
        -Wno-incompatible-pointer-types
        -Wno-return-type)
endif()

# ------------------------------------------------------------- GLB2.0-Tool --
set(GLB20_DIR ${CMAKE_CURRENT_SOURCE_DIR}/tools/GLB20-Tool/src)
add_executable(glb20tool
    ${GLB20_DIR}/Main.cpp
    ${GLB20_DIR}/GLBCMD.cpp
    ${GLB20_DIR}/GLBShared.cpp
)
target_include_directories(glb20tool PRIVATE ${GLB20_DIR})

# ------------------------------------------------------------------ Android --
if(ANDROID)
    # An executable cannot be shipped inside an APK, but a file named
    # lib<name>.so inside lib/<abi>/ can. Rename the tool binaries so they are
    # packaged as native libraries and stay executable after extraction.
    foreach(tgt demonator glb20tool)
        set_target_properties(${tgt} PROPERTIES
            PREFIX "lib"
            SUFFIX ".so"
            OUTPUT_NAME ${tgt}
            LIBRARY_OUTPUT_DIRECTORY ${CMAKE_LIBRARY_OUTPUT_DIRECTORY})
    endforeach()
else()
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
endif()
