cmake_minimum_required(VERSION 3.22)
project(demonstar_unified VERSION 2.0.0 LANGUAGES C CXX)

# DemonStar unified build: one tree that carries the recompiled runtime, the
# Linux / Android / Vita host backends, the oldroid WebView host, the bundled
# binary tools (demonator, glb20tool), the debugging library and the mod layer.
# Everything is built inside a GitHub Actions runner and uploaded straight to a
# GitHub Release; no artifact is produced outside that pipeline.

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/cmake")

set(DS_ROOT "${CMAKE_CURRENT_LIST_DIR}" CACHE PATH "Unified source root")
set(DS_GEN_DIR "${DS_ROOT}/gen" CACHE PATH "Generated recompiler sources")

include(Options)
include(DebugLibs)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# gnu99 keeps clock_gettime / strcasecmp / dirent visible, which the original
# runtime relied on; the guest code itself is compiled with it upstream.
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 14)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

add_subdirectory(debug)
add_subdirectory(mod)

if(DS_BUILD_RUNTIME)
    add_subdirectory(core)
    if(DS_PLATFORM STREQUAL "android")
        add_subdirectory(hosts/android)
    elseif(DS_PLATFORM STREQUAL "linux")
        add_subdirectory(hosts/linux)
    elseif(DS_PLATFORM STREQUAL "win32")
        add_subdirectory(hosts/win32)
    elseif(DS_PLATFORM STREQUAL "vita")
        message(STATUS "demonstar: the PS Vita target is built by hosts/vita/Makefile with vitasdk")
    else()
        message(FATAL_ERROR "unknown DS_PLATFORM '${DS_PLATFORM}'")
    endif()
endif()

if(DS_BUILD_TOOLS)
    add_subdirectory(tools)
endif()
