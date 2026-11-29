add_executable(webgpu-rotating-cube
    cpp/main.cpp
)

set_target_properties(webgpu-rotating-cube PROPERTIES
    CXX_SCAN_FOR_MODULES ON
    SUFFIX ".mjs"
)

target_link_libraries(webgpu-rotating-cube PRIVATE
    IAGHI
    glm::glm
)

if(EMSCRIPTEN)
    target_link_options(webgpu-rotating-cube PRIVATE
        -sMODULARIZE=1
        -sEXPORT_ES6=1
        -sEXPORT_NAME=createIaghiCubeModule
        -sALLOW_MEMORY_GROWTH=1
        -sNO_EXIT_RUNTIME=1
        -sENVIRONMENT=web,worker
    )

    add_custom_command(TARGET webgpu-rotating-cube POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/index.html"
            "$<TARGET_FILE_DIR:webgpu-rotating-cube>/webgpu-rotating-cube.html"
        COMMENT "Copying webgpu-rotating-cube.html"
    )
endif()
