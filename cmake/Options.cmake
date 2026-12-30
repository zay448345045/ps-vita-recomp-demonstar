# Options.cmake - single place that defines the build matrix.
option(DS_BUILD_RUNTIME     "Build the recompiled runtime + host backend" ON)
option(DS_BUILD_TOOLS       "Build the bundled binary tools (demonator, glb20tool)" ON)
option(DS_BUILD_MOD_EXAMPLES "Build the reference mod plugin" ON)
option(DS_BUILD_MOD_TESTS   "Build the mod loader smoke test" ON)
option(DS_DEBUG_SUPPORT     "Build the dbg_* debugging library" ON)
option(DS_SANITIZE          "Build with ASan + UBSan" OFF)
option(DS_COVERAGE          "Build with gcov coverage instrumentation" OFF)
option(DS_STRICT_WARNINGS   "Treat implicit declaration / pointer mismatch as errors" OFF)

set(DS_PLATFORM "linux" CACHE STRING "Target platform: linux | win32 | android | vita | none")
set_property(CACHE DS_PLATFORM PROPERTY STRINGS linux win32 android vita none)

if(DS_PLATFORM STREQUAL "none")
    set(DS_BUILD_RUNTIME OFF CACHE BOOL "" FORCE)
endif()
if(DS_PLATFORM STREQUAL "android")
    # binary tools target the desktop, they are useless inside an APK
    set(DS_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
endif()

set(DS_COMMON_C_FLAGS -fno-strict-aliasing -fwrapv -Wno-unused-parameter)
if(DS_STRICT_WARNINGS)
    list(APPEND DS_COMMON_C_FLAGS -Werror=implicit-function-declaration -Werror=incompatible-pointer-types)
endif()

message(STATUS "demonstar: platform=${DS_PLATFORM} runtime=${DS_BUILD_RUNTIME} "
               "tools=${DS_BUILD_TOOLS} debug=${DS_DEBUG_SUPPORT} "
               "sanitize=${DS_SANITIZE} coverage=${DS_COVERAGE}")
