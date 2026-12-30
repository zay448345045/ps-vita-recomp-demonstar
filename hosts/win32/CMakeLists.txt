# Win32 backend: GDI + waveOut + WinMM joystick. Console subsystem on purpose so
# DS_LOG / stderr stays visible when the release build is started from a shell.
add_executable(demonstar_win32 host_win32.c)
set_target_properties(demonstar_win32 PROPERTIES
    OUTPUT_NAME demonstar
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
target_compile_options(demonstar_win32 PRIVATE ${DS_COMMON_C_FLAGS})
target_link_libraries(demonstar_win32 PRIVATE ds_core ds_debug ds_mod winmm gdi32 user32)
ds_apply_sanitizer_flags(demonstar_win32)
