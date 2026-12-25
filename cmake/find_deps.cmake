include(FetchContent)

if(IAGHI_BACKEND_VULKAN)
    FetchContent_Declare(
            volk
            GIT_REPOSITORY https://github.com/zeux/volk.git
            GIT_TAG        vulkan-sdk-1.4.363.0
            SYSTEM
            EXCLUDE_FROM_ALL
    )

    FetchContent_Declare(
            VulkanMemoryAllocator
            GIT_REPOSITORY https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git
            GIT_TAG        v3.5.0
            SYSTEM
            EXCLUDE_FROM_ALL
    )

    FetchContent_MakeAvailable(volk VulkanMemoryAllocator)
endif()

if(IAGHI_BUILD_UTILS)
    FetchContent_Declare(
            STB_CMake
            GIT_REPOSITORY https://github.com/I-A-S/stb-cmake
            GIT_TAG        52c3ff4d11294d8ca944474c9381f7af972a8c03
            OVERRIDE_FIND_PACKAGE
    )

    if(IAGHI_BUILD_UTILS_GLSL)
        FetchContent_Declare(
                spirv-headers
                GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Headers.git
                GIT_TAG        vulkan-sdk-1.4.341.0
                SYSTEM
                EXCLUDE_FROM_ALL
        )

        FetchContent_MakeAvailable(STB_CMake spirv-headers)

        FetchContent_Declare(
                spirv-tools
                GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Tools.git
                GIT_TAG        v2026.1
                SYSTEM
                EXCLUDE_FROM_ALL
        )
        set(SPIRV_SKIP_TESTS ON CACHE BOOL "" FORCE)
        set(SPIRV_SKIP_EXECUTABLES ON CACHE BOOL "" FORCE)

        FetchContent_MakeAvailable(spirv-tools)

        FetchContent_Declare(
                glslang
                GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
                GIT_TAG        vulkan-sdk-1.4.341.0
                SYSTEM
                EXCLUDE_FROM_ALL
        )
        set(GLSLANG_TESTS OFF CACHE BOOL "" FORCE)
        set(ENABLE_CTEST OFF CACHE BOOL "" FORCE)

        FetchContent_MakeAvailable(glslang)
    else()
        FetchContent_MakeAvailable(STB_CMake)
    endif()
endif()

if(IAGHI_BUILD_SANDBOX OR IAGHI_BUILD_EXAMPLES)
    if(NOT TARGET iamath)
        FetchContent_Declare(
                iamath
                GIT_REPOSITORY https://github.com/auxid-org/iamath.git
                GIT_TAG        a53ae578d6d9b08eb16f677418b46bfaae607509
        )
        FetchContent_MakeAvailable(iamath)
    endif()

    if(IAGHI_BACKEND_VULKAN)
        FetchContent_Declare(
                DearImGui_CMake
                GIT_REPOSITORY https://github.com/I-A-S/imgui-cmake
                GIT_TAG        6cc029fb9a0d89424759fe60b680413b1f35bcd4
                OVERRIDE_FIND_PACKAGE
        )

        FetchContent_Declare(
                SDL
                GIT_REPOSITORY https://github.com/libsdl-org/SDL
                GIT_TAG        release-3.4.20
                OVERRIDE_FIND_PACKAGE
        )

        FetchContent_MakeAvailable(SDL DearImGui_CMake)
    endif()
endif()
