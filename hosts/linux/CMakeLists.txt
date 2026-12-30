add_executable(demonstar_unified host_linux.c)
set_target_properties(demonstar_unified PROPERTIES
    OUTPUT_NAME demonstar
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
target_compile_options(demonstar_unified PRIVATE ${DS_COMMON_C_FLAGS})
target_link_libraries(demonstar_unified PRIVATE ds_core ds_debug ds_mod m dl pthread)
ds_apply_sanitizer_flags(demonstar_unified)
install(TARGETS demonstar_unified RUNTIME DESTINATION bin)
