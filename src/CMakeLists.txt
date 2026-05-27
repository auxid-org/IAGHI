add_library(IAGHI STATIC
        cpp/iaghi.cpp
        cpp/backends/vulkan/backend.cpp
        cpp/backends/vulkan/buffer.cpp
        cpp/backends/vulkan/device.cpp
        cpp/backends/vulkan/pipeline.cpp
        cpp/backends/vulkan/image.cpp
        cpp/backends/vulkan/swapchain.cpp
)

set(IAGHI_PUBLIC_MODULE_FILES
        modules/iaghi-definitions.cppm
        modules/iaghi.cppm
)

if(IAGHI_BUILD_UTILS)
    target_sources(IAGHI PRIVATE cpp/utils/utils.cpp)
    list(APPEND IAGHI_PUBLIC_MODULE_FILES modules/iaghi-utils.cppm)
    target_link_libraries(IAGHI PUBLIC
            SPIRV
            glslang
            STB_CMake
            glslang-default-resource-limits
    )
endif()

target_sources(IAGHI
        PUBLIC FILE_SET iaghi_modules TYPE CXX_MODULES
        BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
        FILES ${IAGHI_PUBLIC_MODULE_FILES}
        PRIVATE FILE_SET iaghi_internal_modules TYPE CXX_MODULES
        BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
        FILES modules/iaghi-vulkan.cppm
)

set_target_properties(IAGHI PROPERTIES CXX_SCAN_FOR_MODULES ON)

target_link_libraries(IAGHI PUBLIC
        libauxid
)

target_link_libraries(IAGHI PRIVATE
        volk::volk
        GPUOpen::VulkanMemoryAllocator
)

target_include_directories(IAGHI PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
)
