set(SRC_FILES
    "cpp/main.cpp"
)

add_executable(hello-compute ${SRC_FILES})

set_target_properties(hello-compute PROPERTIES CXX_SCAN_FOR_MODULES ON)

target_link_libraries(hello-compute PRIVATE
        IAGHI
)