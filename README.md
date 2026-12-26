<div align="center">
  <img src="logo.png" alt="IAGHI Logo" width="240" style="border-radius: 1.15rem;"/>
  <br/>

  <img src="https://img.shields.io/badge/license-Apache_2.0-darkblue.svg" alt="License"/>
  <img src="https://img.shields.io/badge/standard-C%2B%2B20-darkred.svg" alt="C++ Standard"/>
  <img src="https://img.shields.io/badge/compiler-Clang | Emscripten-darkgreen.svg" alt="Compiler"/>
  <img src="https://img.shields.io/badge/platforms-Linux | Windows | WebAssembly-darkslateblue.svg" alt="Platforms"/>

  <p style="padding-top: 0.2rem;">
    <b>IAGHI: IA Graphics Hardware Interface</b>
  </p>
</div>

IAGHI is a C++20 graphics and compute library over Vulkan 1.3 and WebGPU (WebAssembly via Emscripten `emdawnwebgpu`). It keeps the explicit parts of modern graphics APIs, such as pipelines, descriptor tables, command buffers and barriers, and takes care of device setup, memory allocation, the swapchain and per-frame synchronization. The API is free functions on opaque handles in the `ghi` namespace, from `import iaghi;`.

<div align="center">
  <table>
    <tr>
      <td align="center">
        <img src="example-1.png" alt="A triangle" width="420"/>
        <br/>
        <sub>hello-triangle</sub>
      </td>
      <td align="center">
        <img src="example-2.png" alt="A rotating cube" width="420"/>
        <br/>
        <sub>rotating-cube</sub>
      </td>
      <td align="center">
        <img src="example-3.png" alt="A post-processed scene" width="420"/>
        <br/>
        <sub>render-to-texture</sub>
      </td>
    </tr>
  </table>
</div>

## Use of AI in IAGHI

IAGHI is built on [Auxid](https://github.com/auxid-org/libauxid), IASoft's effort to build a platform that lets AI agents write safer and more stable code. **Human engineers make the design and architectural decisions and direct the agents that write code with them.** As our [AI-Human Map](AI-Human-Map.md) shows, **IASoft engineers wrote more than half of IAGHI themselves, and agents led by them wrote the rest.**

We're watching with curiosity how AI is shaping our industry. It's already a core part of software engineering, and we seem to be heading towards a future where agents write most production code.

## Status

IAGHI has no stable API yet, so pin a commit. CI builds it for every platform, but has no GPU to run it on. Planned next:

- Native desktop WebGPU backend support (Dawn / `wgpu-native`)
- A tool that generates pipeline layouts and descriptor sets from JSON

## Quick start

For **Vulkan**, you need CMake 3.28 or newer, Clang 21 or newer, the Vulkan headers, and a GPU with Vulkan 1.3. For **WebGPU**, you need CMake 3.28 or newer, Emscripten (`emcmake` / `em++`), and a WebGPU-capable browser.

```cmake
cmake_minimum_required(VERSION 3.28)
project(my_app CXX)

include(FetchContent)

FetchContent_Declare(
  IAGHI
  GIT_REPOSITORY https://github.com/auxid-org/iaghi.git
  GIT_TAG        main  # pin a commit
)
FetchContent_MakeAvailable(IAGHI)

auxid_setup_project()

add_executable(my_app main.cpp)
set_target_properties(my_app PROPERTIES CXX_SCAN_FOR_MODULES ON)
target_link_libraries(my_app PRIVATE IAGHI)
```

`main.cpp`, which fills a buffer on the GPU without opening a window (Vulkan/GLSL shown below; see [webgpu-hello-compute](examples/webgpu-hello-compute/cpp/main.cpp) for the WGSL/WebGPU equivalent):

```cpp
#include <auxid/macros.hpp>

#include <utility>

import auxid;
import iaghi;
import iaghi.utils; // optional: GLSL shaders, uploads, default textures

using namespace au;

const char *SHADER = R"(
#version 460
layout(local_size_x = 64) in;
layout(binding = 0) buffer Output { uint data[]; } result;
void main() { result.data[gl_GlobalInvocationID.x] = gl_GlobalInvocationID.x * 2; }
)";

auto run() -> Result<u32>
{
  AU_TRY_VAR(device, ghi::create_device({.app_name = "my_app", .surface_width = 1, .surface_height = 1}));
  AU_TRY_DISCARD(ghi::utils::initialize(device));

  ghi::Buffer buffer{};
  const ghi::BufferDesc buffer_desc{
      .size_bytes = 64 * sizeof(u32),
      .usage = ghi::EBufferUsage::StaticStorage,
      .cpu_visible = true,
  };
  AU_TRY_DISCARD(ghi::create_buffers(device, ghi::span_from({buffer_desc}), ghi::span_from({&buffer})));

  ghi::BindingLayout layout{};
  const ghi::BindingLayoutEntry entries[] = {{
      .binding = 0,
      .count = 1,
      .visibility = ghi::EShaderStage::Compute,
      .type = ghi::EDescriptorType::StorageBuffer,
  }};
  AU_TRY_DISCARD(ghi::create_binding_layouts(
      device, ghi::span_from({Span<const ghi::BindingLayoutEntry>(entries)}), ghi::span_from({&layout})));

  ghi::DescriptorTable table{};
  AU_TRY_DISCARD(ghi::create_descriptor_tables(device, false, layout, ghi::span_from({&table})));
  ghi::update_descriptor_tables(device, ghi::span_from({ghi::DescriptorUpdate{
                                            .table = table,
                                            .binding = 0,
                                            .buffer = buffer,
                                        }}));

  AU_TRY_VAR(shader, ghi::utils::create_shader_from_glsl(device, SHADER, ghi::EShaderStage::Compute));
  const ghi::ComputePipelineDesc pipeline_desc{
      .compute_shader = shader,
      .binding_layouts = Span<const ghi::BindingLayout>(&layout, 1),
  };
  AU_TRY_VAR(pipeline, ghi::create_compute_pipeline(device, pipeline_desc));

  const auto cmd = ghi::begin_frame(device);
  ghi::cmd_begin_pipeline(cmd, pipeline);
  ghi::cmd_bind_descriptor_table(cmd, 0, pipeline, table, {});
  ghi::cmd_dispatch(cmd, 1, 1, 1);
  ghi::cmd_end_pipeline(cmd, pipeline);
  ghi::end_frame(device);
  ghi::wait_idle(device);

  const u32 last = static_cast<const u32 *>(ghi::map_buffer(device, buffer))[63];
  ghi::unmap_buffer(device, buffer);

  ghi::utils::shutdown(device);
  ghi::destroy_pipeline(device, pipeline);
  ghi::destroy_shaders(device, ghi::span_from({shader}));
  ghi::destroy_binding_layouts(device, ghi::span_from({layout}));
  ghi::destroy_buffers(device, ghi::span_from({buffer}));
  ghi::destroy_device(device);
  return last;
}

auto main() -> int
{
  auxid::MainThreadGuard guard;
  Logger &log = auxid::get_thread_logger();

  auto last = run();
  if (last.is_err())
  {
    log.error("{}", last.unwrap_err().describe());
    return 1;
  }
  log.info("last element: {}", last.unwrap()); // 126
  return 0;
}
```

To draw to a window or canvas, set `surface_creation_callback` to a function that returns a `VkSurfaceKHR` (Vulkan) or a `WGPUSurface` (WebGPU). On Vulkan, any windowing library with Vulkan support works, and the native examples use SDL3; on WebGPU, pass a canvas selector via `WGPUEmscriptenSurfaceSourceCanvasHTMLSelector`. Without the callback, IAGHI renders off-screen and `copy_backbuffer_to_cpu` reads the image back.

`span_from({...})` is for arguments, because the list it points to only lives until the end of the statement. If you keep a span in a description struct, as `pipeline_desc` does above, point it at a variable.

IAGHI and everything linked into it use Auxid's compile flags: no exceptions and no RTTI. They must also share one C++ standard. The default is C++20, so set `CMAKE_CXX_STANDARD` before `FetchContent_MakeAvailable` if you want a newer one. `auxid_setup_project()` turns CMake's module scanning off, which is why the target turns it back on.

## What's in it

- Buffers, images and samplers, created and destroyed in batches. Images can generate their mipmaps, and block-compressed formats are supported.
- Binding layouts and descriptor tables. Frame-bound buffers and tables hold one copy per frame in flight.
- Graphics and compute pipelines from SPIR-V (Vulkan) or WGSL (WebGPU via `create_shader_from_wgsl`). `iaghi.utils` also compiles GLSL on Vulkan.
- Dynamic rendering to the swapchain or to your own images, with no render pass objects.
- Synchronous (`create_device`) and callback-based asynchronous (`create_device_async`) initialization for browser WebGPU apps without Asyncify overhead.
- Barriers written as a change from one `EResourceState` to another.
- Device selection that prefers a discrete GPU, then an integrated one, then a virtual one.

| Module | Contents |
| --- | --- |
| [`iaghi`](src/modules/iaghi.cppm) | The API |
| [`iaghi.definitions`](src/modules/iaghi-definitions.cppm) | Handles, enums and descriptions. Exported by `iaghi` |
| [`iaghi.utils`](src/modules/iaghi-utils.cppm) | GLSL to SPIR-V (optional via `-DIAGHI_BUILD_UTILS_GLSL=ON/OFF`), image files, staging uploads, default image and sampler. Turn it off with `-DIAGHI_BUILD_UTILS=OFF` |

The API reference is at [docs.iasoft.dev/iaghi](https://docs.iasoft.dev/iaghi).

## WebGPU support

IAGHI includes a WebGPU backend targeting standard `webgpu.h` via Emscripten's `emdawnwebgpu` port. `IAGHI_BACKEND` defaults to `AUTO`, which selects `WEBGPU` under Emscripten and `VULKAN` on native builds.

Key differences when targeting WebGPU:

- **Initialization:** Use `ghi::create_device_async(init_info, callback)` for zero-overhead browser apps (no Asyncify required). Synchronous `ghi::create_device`, `ghi::wait_idle`, `ghi::invalidate_buffer`, and `ghi::copy_backbuffer_to_cpu` also work when linking with `-sASYNCIFY=1` (or `-sJSPI=1`), which enables WebGPU `TimedWaitAny`.
- **Shaders:** Provide WGSL via `ghi::create_shader_from_wgsl(device, wgsl, stage, entry_point)`. A single WGSL module can host multiple entry points (e.g., `vs_main` and `fs_main`). `IAGHI_BUILD_UTILS_GLSL` defaults to `OFF` on WebGPU so `glslang` and `SPIRV-Tools` are not pulled into WASM builds.
- **Descriptors & pipelines:** Use separate `EDescriptorType::SampledImage` and `EDescriptorType::Sampler` bindings instead of `CombinedImageSampler`, mark read-only storage buffers with `BindingLayoutEntry::read_only = true`, and use `FrameBoundUniform` / `DynamicUniformBuffer` instead of push constants. Unsupported WebGPU features (push constants, bindless arrays, `CombinedImageSampler`, non-`Fill` polygon modes) return descriptive errors.
- **GPU-to-CPU readback:** Call `ghi::invalidate_buffer(device, buffer)` before `ghi::map_buffer` when reading back GPU-written storage buffer data.
- **Pthreads / COOP & COEP:** IAGHI takes `-pthread` from the `libauxid` target. By default LibAuxid builds WebAssembly with pthreads, so serve the examples with `Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp` so `SharedArrayBuffer` is enabled. Configure with `-DAUXID_WASM_THREADS=OFF` for a single-threaded build that needs neither header.

## Examples

| Example | Shows |
| --- | --- |
| [hello-triangle](examples/hello-triangle/cpp/main.cpp) | Device setup and a first draw (Vulkan) |
| [rotating-cube](examples/rotating-cube/cpp/main.cpp) | Uniforms, push constants, depth testing (Vulkan) |
| [render-to-texture](examples/render-to-texture/cpp/main.cpp) | Two passes with post-processing (Vulkan) |
| [offscreen-rendering](examples/offscreen-rendering/cpp/main.cpp) | Rendering to an image file without a window (Vulkan) |
| [hello-compute](examples/hello-compute/cpp/main.cpp) | A compute shader without a window (Vulkan) |
| [webgpu-rotating-cube](examples/webgpu-rotating-cube/cpp/main.cpp) | Async WebGPU init, WGSL, textures, mipmaps, depth testing (WebAssembly) |
| [webgpu-hello-compute](examples/webgpu-hello-compute/cpp/main.cpp) | Sync WebGPU compute shader & GPU-to-CPU readback with Asyncify (WebAssembly) |

## Building and testing

### Native (Vulkan)

```bash
git clone --recursive https://github.com/auxid-org/iaghi.git
cd iaghi
cmake --preset IAGHI-x64-linux
cmake --build --preset IAGHI-x64-linux --config Release
ctest --preset IAGHI-x64-linux
```

The [tests](tests/cpp/main.cpp) draw off-screen and look at the pixels, and fail if the Vulkan validation layer has
something to say. They need that layer and a Vulkan driver, for which the software driver of Mesa is enough
(`mesa-vulkan-drivers` and `vulkan-validationlayers` on Ubuntu).

### WebAssembly (WebGPU)

Requires Emscripten (`emcmake` / `em++`). `IAGHI_BACKEND` defaults to `AUTO`, which selects `WEBGPU` under Emscripten and `VULKAN` on native targets.

```bash
embuilder build sysroot
emcmake cmake --preset IAGHI-wasm32-emscripten
cmake --build --preset IAGHI-wasm32-emscripten --config Release
```

Serve `out/build/IAGHI-wasm32-emscripten/bin/Release` with COOP/COEP headers enabled:

```bash
python3 -c '
import http.server, socketserver
class H(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **kw): super().__init__(*a, directory="out/build/IAGHI-wasm32-emscripten/bin/Release", **kw)
    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        super().end_headers()
socketserver.TCPServer(("", 8080), H).serve_forever()
'
```

Then open `http://localhost:8080/webgpu-rotating-cube.html` or `http://localhost:8080/webgpu-hello-compute.html` in a WebGPU-capable browser.

The native examples use SDL3, which needs the [usual X11 and Wayland packages](https://wiki.libsdl.org/SDL3/README-linux#build-dependencies) on Linux. Wayland surfaces aren't supported yet, so on a Wayland desktop run them through XWayland with `SDL_VIDEODRIVER=x11`.

[CI](.github/workflows/ci.yaml) runs on every push and pull request to `main`. It builds the library and the examples with Clang 21 and 23 on Linux x64, the newest Clang on Windows x64, and Emscripten WebAssembly (WebGPU). It has no GPU, so it doesn't run them. [CMakePresets.json](CMakePresets.json) has presets for more targets that CI doesn't cover.

After changing code, commit it and run `python3 tools/authorship_map.py` to update the [AI-Human Map](AI-Human-Map.md). CI checks that it is up to date.

## Contributing

Issues and feature requests are welcome. Contributions to the core code aren't being accepted at the moment.

## Dependencies

IAGHI downloads its dependencies at configure time, each under its own license: [volk](https://github.com/zeux/volk), [Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator), [emdawnwebgpu (Dawn)](https://dawn.googlesource.com/dawn) (on WebAssembly), [glslang](https://github.com/KhronosGroup/glslang), [SPIRV-Tools](https://github.com/KhronosGroup/SPIRV-Tools), [SPIRV-Headers](https://github.com/KhronosGroup/SPIRV-Headers) and [stb](https://github.com/nothings/stb), plus [SDL](https://github.com/libsdl-org/SDL), [iamath](https://github.com/auxid-org/iamath) and [Dear ImGui](https://github.com/ocornut/imgui) for the examples.

## License

Copyright © 2026 IASoft (PVT) LTD. Licensed under the [Apache License, Version 2.0](LICENSE).
