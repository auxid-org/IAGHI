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

IAGHI is a C++20 graphics and compute library over Vulkan 1.3 and WebGPU (WebAssembly via Emscripten `emdawnwebgpu`). It keeps the explicit parts of modern graphics APIs, such as pipelines, descriptor tables, command buffers and barriers, and takes care of device setup, memory allocation, the swapchain and per-frame synchronization. `import iaghi;` gives you a `Device` that makes everything else, and a `Frame` that records what to draw. Mistakes, such as using a buffer that was destroyed, are errors that say what is wrong, and not crashes.

The native build passes as Strict with the [Auxid validator](https://github.com/auxid-org/auxid-cli), without warnings. `Device`, `Commands` and `Frame` are checked. The code that calls Vulkan and WebGPU, the tests and the window of the examples are marked as trusted and say why.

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

IAGHI has no stable API yet, so pin a commit. CI builds it for every platform, and runs the tests on Linux with a software driver. Planned next:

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

import auxid;
import iaghi;
import iaghi.utils; // optional: GLSL shaders, image files

using namespace au;
using namespace iaghi;

constexpr const char *SHADER = R"(
#version 460
layout(local_size_x = 64) in;
layout(binding = 0) buffer Output { uint data[]; } result;
void main() { result.data[gl_GlobalInvocationID.x] = gl_GlobalInvocationID.x * 2; }
)";

auto run() -> Result<u32>
{
  auto device = AU_TRY(Device::create({.app_name = "my_app"}));

  const auto buffer = AU_TRY(device.create_buffer({
      .size = 64 * sizeof(u32),
      .usage = BufferUsage::StaticStorage,
      .is_cpu_visible = true,
  }));

  const BindingLayoutEntry entries[] = {
      {.binding = 0, .stages = ShaderStage::Compute, .type = BindingType::StorageBuffer}};
  const auto layout = AU_TRY(device.create_binding_layout(entries));
  const auto table = AU_TRY(device.create_descriptor_table(layout));
  const DescriptorUpdate updates[] = {{.binding = 0, .buffer = buffer}};
  AU_TRY_DISCARD(device.update_descriptor_table(table, updates));

  const auto shader = AU_TRY(utils::create_shader_from_glsl(device, SHADER, ShaderStage::Compute));
  const BindingLayout layouts[] = {layout};
  const auto pipeline = AU_TRY(device.create_compute_pipeline({.compute_shader = shader, .binding_layouts = layouts}));

  // Runs at once, and waits for the GPU. To draw, use device.begin_frame().
  AU_TRY_DISCARD(device.execute([&](Commands &commands) {
    commands.bind_pipeline(pipeline);
    commands.bind_descriptor_table(0, table);
    commands.dispatch(1);
  }));

  u32 last = 0;
  AU_TRY_DISCARD(device.read_buffer_into(buffer, writable_bytes_of(last), 63 * sizeof(u32)));
  return last;
}

auto main() -> int
{
  const auxid::MainThreadGuard guard;
  Logger &log = auxid::get_thread_logger();

  const auto last = run();
  if (last.is_err())
  {
    log.error("{}", last.unwrap_err().describe());
    return 1;
  }
  log.info("last element: {}", last.unwrap()); // 126
  return 0;
}
```

Nothing has to be destroyed by hand: the device ends what it made. If you do it earlier, with `destroy_buffer()` for example, IAGHI waits until the GPU has finished with it.

To draw to a window or canvas, set `surface.create` to a function that returns a `VkSurfaceKHR` (Vulkan) or a `WGPUSurface` (WebGPU). On Vulkan, any windowing library with Vulkan support works, and the native examples use SDL3; on WebGPU, pass a canvas selector via `WGPUEmscriptenSurfaceSourceCanvasHTMLSelector`. Without it, IAGHI renders off-screen, and `read_screen_into()` gives you the picture.

IAGHI and everything linked into it use Auxid's compile flags: no exceptions and no RTTI. They must also share one C++ standard. The default is C++20, so set `CMAKE_CXX_STANDARD` before `FetchContent_MakeAvailable` if you want a newer one. `auxid_setup_project()` turns CMake's module scanning off, which is why the target turns it back on.

## What's in it

- Buffers, images and samplers. Images can have mip maps made for them, and block-compressed formats are supported.
- Binding layouts and descriptor tables. Frame-bound buffers and tables hold one copy per frame in flight.
- Graphics and compute pipelines from SPIR-V (Vulkan) or WGSL (WebGPU). `iaghi.utils` also compiles GLSL on Vulkan.
- Dynamic rendering to the screen or to your own images, with no render pass objects.
- Ids instead of pointers. An id of something that was destroyed is an error wherever it is used, and never means something newer.
- Errors at the end of a frame: after a mistake, the rest of the commands is ignored, and `end()` says what the first one was.
- `Device::create()`, and `Device::create_async()` for browser apps without Asyncify.
- Barriers written as a change from one `ResourceState` to another.
- Device selection that prefers a discrete GPU, then an integrated one, then a virtual one.

| Module | Contents |
| --- | --- |
| [`iaghi`](src/modules/iaghi.cppm) | The API |
| [`iaghi.types`](src/modules/iaghi.types.cppm) | Formats and the other enums. Exported by `iaghi` |
| [`iaghi.utils`](src/modules/iaghi.utils.cppm) | GLSL to SPIR-V (optional via `-DIAGHI_BUILD_UTILS_GLSL=ON/OFF`) and image files. Turn it off with `-DIAGHI_BUILD_UTILS=OFF` |

The API reference is at [docs.iasoft.dev/iaghi](https://docs.iasoft.dev/iaghi).

## WebGPU support

IAGHI includes a WebGPU backend targeting standard `webgpu.h` via Emscripten's `emdawnwebgpu` port. `IAGHI_BACKEND` defaults to `AUTO`, which selects `WEBGPU` under Emscripten and `VULKAN` on native builds.

Key differences when targeting WebGPU:

- **Initialization:** Use `Device::create_async(options, on_done)` for browser apps without Asyncify. `Device::create()`, `wait_idle()`, `read_buffer_into()` and `read_screen_into()` work when linking with `-sASYNCIFY=1` (or `-sJSPI=1`), which enables WebGPU `TimedWaitAny`.
- **Shaders:** Provide WGSL via `device.create_shader_from_wgsl(code, stage, entry_point)`. One text can have several entry points (e.g., `vs_main` and `fs_main`). `IAGHI_BUILD_UTILS_GLSL` defaults to `OFF` on WebGPU so `glslang` and `SPIRV-Tools` are not pulled into WASM builds.
- **Descriptors & pipelines:** Use separate `BindingType::SampledImage` and `BindingType::Sampler` bindings instead of `CombinedImageSampler`, mark read-only storage buffers with `BindingLayoutEntry::is_read_only`, and use `BufferUsage::FrameBoundUniform` instead of push constants. What WebGPU does not have (push constants, bindless arrays, `CombinedImageSampler`, non-`Fill` polygon modes, mip maps of 3D images) gives an error that says so.
- **Writing buffers:** The offset and the size must be multiples of 4.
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

[CI](.github/workflows/ci.yaml) runs on every push and pull request to `main`. It builds the library and the examples with Clang 21 and 23 on Linux x64, the newest Clang on Windows x64, and Emscripten WebAssembly (WebGPU). It runs the tests on Linux with Mesa's software driver, but not the examples. [CMakePresets.json](CMakePresets.json) has presets for more targets that CI doesn't cover.

After changing code, commit it and run `python3 tools/authorship_map.py` to update the [AI-Human Map](AI-Human-Map.md). CI checks that it is up to date.

## Contributing

Issues and feature requests are welcome. Contributions to the core code aren't being accepted at the moment.

## Dependencies

IAGHI downloads its dependencies at configure time, each under its own license: [volk](https://github.com/zeux/volk), [Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator), [emdawnwebgpu (Dawn)](https://dawn.googlesource.com/dawn) (on WebAssembly), [glslang](https://github.com/KhronosGroup/glslang), [SPIRV-Tools](https://github.com/KhronosGroup/SPIRV-Tools), [SPIRV-Headers](https://github.com/KhronosGroup/SPIRV-Headers) and [stb](https://github.com/nothings/stb), plus [SDL](https://github.com/libsdl-org/SDL), [iamath](https://github.com/auxid-org/iamath) and [Dear ImGui](https://github.com/ocornut/imgui) for the examples.

## License

Copyright © 2026 IASoft (PVT) LTD. Licensed under the [Apache License, Version 2.0](LICENSE).
