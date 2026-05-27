set(SRC_FILES
    "cpp/main.cpp"
)

add_executable(offscreen-rendering ${SRC_FILES})

set_target_properties(offscreen-rendering PROPERTIES CXX_SCAN_FOR_MODULES ON)

target_link_libraries(offscreen-rendering PRIVATE
        IAGHI
        glm::glm
)
