file(GLOB DS_CORE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.c")
list(REMOVE_ITEM DS_CORE_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/host_linux.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/host_android.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/host_vita.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/synth_null.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/stub_gen.c")

file(GLOB DS_GEN_SOURCES CONFIGURE_DEPENDS "${DS_GEN_DIR}/*.c")
if(NOT DS_GEN_SOURCES)
    message(WARNING "demonstar: ${DS_GEN_DIR} has no generated code, linking the stub table "
                    "(the runtime will start but the guest image cannot run)")
    list(APPEND DS_CORE_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/stub_gen.c")
else()
    list(LENGTH DS_GEN_SOURCES DS_GEN_COUNT)
    message(STATUS "demonstar: ${DS_GEN_COUNT} generated source file(s) from ${DS_GEN_DIR}")
endif()

add_library(ds_core STATIC ${DS_CORE_SOURCES} ${DS_GEN_SOURCES})
target_include_directories(ds_core PUBLIC
    "${DS_ROOT}/core"
    "${DS_ROOT}/gen"
    "${DS_ROOT}/debug"
    "${DS_ROOT}/mod")
target_compile_options(ds_core PRIVATE ${DS_COMMON_C_FLAGS})
target_link_libraries(ds_core PUBLIC ds_debug ds_mod)
if(ANDROID)
    target_link_libraries(ds_core PUBLIC log)
endif()
ds_apply_sanitizer_flags(ds_core)
