add_library(IAGHI STATIC
        cpp/commands.cpp
        cpp/device.cpp
)

set(IAGHI_PUBLIC_MODULE_FILES
        modules/iaghi.types.cppm
        modules/iaghi.cppm
)

set(IAGHI_INTERNAL_MODULE_FILES
        modules/iaghi.backend.cppm
)

if(IAGHI_BACKEND_VULKAN)
    target_sources(IAGHI PRIVATE
            cpp/backends/vulkan/backend.cpp
            cpp/backends/vulkan/buffer.cpp
            cpp/backends/vulkan/device.cpp
            cpp/backends/vulkan/pipeline.cpp
            cpp/backends/vulkan/image.cpp
            cpp/backends/vulkan/swapchain.cpp
    )
    list(APPEND IAGHI_INTERNAL_MODULE_FILES modules/iaghi.vulkan.cppm)
    target_compile_definitions(IAGHI PRIVATE IAGHI_BACKEND_VULKAN=1)
    target_link_libraries(IAGHI PRIVATE
            volk::volk
            GPUOpen::VulkanMemoryAllocator
    )
elseif(IAGHI_BACKEND_WEBGPU)
    target_sources(IAGHI PRIVATE
            cpp/backends/webgpu/backend.cpp
            cpp/backends/webgpu/buffer.cpp
            cpp/backends/webgpu/device.cpp
            cpp/backends/webgpu/pipeline.cpp
            cpp/backends/webgpu/image.cpp
            cpp/backends/webgpu/swapchain.cpp
    )
    list(APPEND IAGHI_INTERNAL_MODULE_FILES modules/iaghi.webgpu.cppm)
    target_compile_definitions(IAGHI PRIVATE IAGHI_BACKEND_WEBGPU=1)

    if(EMSCRIPTEN)
        # Clang C++20 module PCMs must be built with the same features as libauxid's.
        # -pthread (or its absence, with AUXID_WASM_THREADS=OFF) comes from the libauxid
        # target, which IAGHI links PUBLIC, so it is not repeated here.
        target_compile_options(IAGHI PUBLIC -msimd128 --use-port=emdawnwebgpu)
        target_link_options(IAGHI PUBLIC --use-port=emdawnwebgpu)

        # Ensure the emdawnwebgpu port is fetched and expose its include path
        # explicitly so C++20 module dependency scanning (clang-scan-deps)
        # resolves <webgpu/webgpu.h> reliably.
        execute_process(
                COMMAND "${CMAKE_CXX_COMPILER}" --use-port=emdawnwebgpu --cflags
                OUTPUT_VARIABLE _IAGHI_EMDAWN_CFLAGS
                RESULT_VARIABLE _IAGHI_EMDAWN_RC
                OUTPUT_STRIP_TRAILING_WHITESPACE
        )
        if(_IAGHI_EMDAWN_RC EQUAL 0)
            string(REGEX MATCHALL "-isystem ([^ ]*emdawnwebgpu[^ ]*)" _IAGHI_EMDAWN_ISYSTEMS "${_IAGHI_EMDAWN_CFLAGS}")
            foreach(_inc_flag IN LISTS _IAGHI_EMDAWN_ISYSTEMS)
                string(REGEX REPLACE "^-isystem " "" _inc_dir "${_inc_flag}")
                if(EXISTS "${_inc_dir}")
                    target_include_directories(IAGHI SYSTEM PUBLIC "${_inc_dir}")
                endif()
            endforeach()
        endif()
    else()
        message(FATAL_ERROR "IAGHI: Native desktop WebGPU backend is not yet configured; build with Emscripten (IAGHI-wasm32-emscripten).")
    endif()
endif()

if(IAGHI_BUILD_UTILS)
    target_sources(IAGHI PRIVATE cpp/utils/utils.cpp)
    list(APPEND IAGHI_PUBLIC_MODULE_FILES modules/iaghi.utils.cppm)
    target_link_libraries(IAGHI PUBLIC STB_CMake)

    if(IAGHI_BUILD_UTILS_GLSL)
        target_compile_definitions(IAGHI PRIVATE IAGHI_HAS_GLSLANG=1)
        target_link_libraries(IAGHI PUBLIC
                SPIRV
                glslang
                glslang-default-resource-limits
        )
    endif()
endif()

target_sources(IAGHI
        PUBLIC FILE_SET iaghi_modules TYPE CXX_MODULES
        BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
        FILES ${IAGHI_PUBLIC_MODULE_FILES}
        PRIVATE FILE_SET iaghi_internal_modules TYPE CXX_MODULES
        BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
        FILES ${IAGHI_INTERNAL_MODULE_FILES}
)

set_target_properties(IAGHI PROPERTIES CXX_SCAN_FOR_MODULES ON)

target_link_libraries(IAGHI PUBLIC
        libauxid
)

target_include_directories(IAGHI PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
)
