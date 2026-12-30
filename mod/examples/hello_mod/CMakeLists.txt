add_library(hello_mod MODULE hello_mod.c)
target_include_directories(hello_mod PRIVATE "${DS_ROOT}/mod")
target_compile_options(hello_mod PRIVATE ${DS_COMMON_C_FLAGS})
set_target_properties(hello_mod PROPERTIES
    PREFIX ""
    OUTPUT_NAME hello_mod
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/mods/hello_mod"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/mods/hello_mod")
add_custom_command(TARGET hello_mod POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/mod.json"
        "${CMAKE_BINARY_DIR}/mods/hello_mod/mod.json")
add_custom_command(TARGET hello_mod POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "${CMAKE_BINARY_DIR}/mods/hello_mod/assets")
