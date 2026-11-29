add_executable(webgpu-hello-compute
    cpp/main.cpp
)

set_target_properties(webgpu-hello-compute PROPERTIES
    CXX_SCAN_FOR_MODULES ON
    SUFFIX ".mjs"
)

target_link_libraries(webgpu-hello-compute PRIVATE
    IAGHI
)

if(EMSCRIPTEN)
    target_link_options(webgpu-hello-compute PRIVATE
        -sASYNCIFY=1
        -sMODULARIZE=1
        -sEXPORT_ES6=1
        -sEXPORT_NAME=createIaghiComputeModule
        -sALLOW_MEMORY_GROWTH=1
        -sNO_EXIT_RUNTIME=1
        -sENVIRONMENT=web,worker
        "-sEXPORTED_RUNTIME_METHODS=['ccall','UTF8ToString']"
    )

    add_custom_command(TARGET webgpu-hello-compute POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/index.html"
            "$<TARGET_FILE_DIR:webgpu-hello-compute>/webgpu-hello-compute.html"
        COMMENT "Copying webgpu-hello-compute.html"
    )
endif()
