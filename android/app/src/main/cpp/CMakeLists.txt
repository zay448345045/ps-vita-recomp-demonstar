cmake_minimum_required(VERSION 3.22.1)
project(demonstar C)

set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../../../..)

file(GLOB RT_SOURCES ${ROOT}/rt/*.c)
list(REMOVE_ITEM RT_SOURCES
    ${ROOT}/rt/host_linux.c
    ${ROOT}/rt/host_vita.c
    ${ROOT}/rt/synth_null.c
    ${ROOT}/rt/stub_gen.c)

file(GLOB GEN_SOURCES ${ROOT}/gen/*.c)
if(NOT GEN_SOURCES)
    message(WARNING "gen/*.c is empty: bundling placeholder game tables (run tools/recomp.py against ds.exe for a playable build)")
    list(APPEND RT_SOURCES ${ROOT}/rt/stub_gen.c)
endif()

add_library(demonstar SHARED ${RT_SOURCES} ${GEN_SOURCES})

target_include_directories(demonstar PRIVATE ${ROOT}/rt ${ROOT}/gen ${ROOT})
target_compile_options(demonstar PRIVATE -O2 -fno-strict-aliasing -fwrapv -Wno-unused-parameter)
target_link_libraries(demonstar log android aaudio m)
