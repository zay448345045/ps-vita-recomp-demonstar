# Gradle entry point: reuse the unified top-level project so the Android build and
# the desktop builds compile the exact same core, debug library and mod layer.
cmake_minimum_required(VERSION 3.22)

get_filename_component(DS_ROOT
    "${CMAKE_CURRENT_LIST_DIR}/../../../../../../.." ABSOLUTE)

set(DS_PLATFORM       "android" CACHE STRING "" FORCE)
set(DS_BUILD_RUNTIME  ON        CACHE BOOL   "" FORCE)
set(DS_BUILD_TOOLS    OFF       CACHE BOOL   "" FORCE)
set(DS_DEBUG_SUPPORT  ON        CACHE BOOL   "" FORCE)
set(DS_GEN_DIR        "${DS_ROOT}/gen" CACHE PATH "" FORCE)

message(STATUS "demonstar android: DS_ROOT=${DS_ROOT} gen=${DS_GEN_DIR}")

add_subdirectory("${DS_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/unified")
