# The tests draw off-screen with a real Vulkan driver (Mesa's lavapipe is enough) and look at the
# pixels. A test also fails if the validation layer has something to say, or if it is not there.
add_executable(iaghi-tests cpp/main.cpp)
target_link_libraries(iaghi-tests PRIVATE IAGHI)
set_target_properties(iaghi-tests PROPERTIES CXX_SCAN_FOR_MODULES ON)

set(IAGHI_TESTS
    formats device two-devices buffers clear triangle indexed instanced indirect
    depth blend texture mip-maps cube-image array-image volume-image
    several-targets render-to-texture frame-bound dynamic-offsets bindless-images
    compute resize errors recording-errors lifetimes utils)

foreach(name IN LISTS IAGHI_TESTS)
    add_test(NAME ${name} COMMAND iaghi-tests ${name})
    set_tests_properties(${name} PROPERTIES
        TIMEOUT 120
        FAIL_REGULAR_EXPRESSION "\\[Validation\\];validation layer .* not found")
endforeach()
