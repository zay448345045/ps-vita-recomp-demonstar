add_subdirectory(demonator)
add_subdirectory(glb20tool)

# both tools land in the same bin/ directory as the runtime so the release
# staging step only has to copy one folder
set_target_properties(demonator glb20tool PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
