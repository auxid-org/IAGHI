set(SRC_FILES
    "cpp/main.cpp"
)

add_executable(hello-triangle ${SRC_FILES})

set_target_properties(hello-triangle PROPERTIES CXX_SCAN_FOR_MODULES ON)

target_link_libraries(hello-triangle PRIVATE
        IAGHI
        glm::glm
        SDL3::SDL3
)
