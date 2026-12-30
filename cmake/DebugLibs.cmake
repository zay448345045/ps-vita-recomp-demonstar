# DebugLibs.cmake - sanitizer / coverage switches shared by every target.

function(ds_apply_sanitizer_flags target)
    if(DS_SANITIZE AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer -g)
        target_link_options(${target} PUBLIC -fsanitize=address,undefined)
    endif()
    if(DS_COVERAGE AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PUBLIC --coverage -O0 -g)
        target_link_options(${target} PUBLIC --coverage)
    endif()
endfunction()

# Sanitizer/coverage switches are also installed as directory-wide defaults.
# ds_apply_sanitizer_flags() is called per target, but a static library only
# links its own archive: any executable that forgets the call (mod_smoke, the
# crash smoke harness, ...) then fails with "undefined reference to __asan_*".
# Directory-level options cover everything registered after this include.
if(DS_SANITIZE AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()
if(DS_COVERAGE AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(--coverage -O0 -g)
    add_link_options(--coverage)
endif()
