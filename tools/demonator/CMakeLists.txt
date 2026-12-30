add_executable(demonator demonator.c)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(demonator PRIVATE
        -std=gnu89
        -Wno-implicit-int
        -Wno-implicit-function-declaration
        -Wno-incompatible-pointer-types
        -Wno-return-type
        -Wno-pointer-sign)
endif()
