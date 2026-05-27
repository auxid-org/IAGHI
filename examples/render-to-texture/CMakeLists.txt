set(SRC_FILES
    "cpp/main.cpp"
)

add_executable(render-to-texture ${SRC_FILES})

set_target_properties(render-to-texture PROPERTIES CXX_SCAN_FOR_MODULES ON)

target_link_libraries(render-to-texture PRIVATE
        IAGHI
        glm::glm
        SDL3::SDL3
)
