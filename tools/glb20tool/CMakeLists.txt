add_executable(glb20tool src/Main.cpp src/GLBCMD.cpp src/GLBShared.cpp)
target_include_directories(glb20tool PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(glb20tool PRIVATE cxx_std_11)
