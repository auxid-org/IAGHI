set(SRC_FILES
    "cpp/main.cpp"
)

add_executable(rotating-cube ${SRC_FILES})

set_target_properties(rotating-cube PROPERTIES CXX_SCAN_FOR_MODULES ON)

target_link_libraries(rotating-cube PRIVATE
        IAGHI
        glm::glm
        SDL3::SDL3
)
