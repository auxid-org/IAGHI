# IAGHI

**IA Graphics Hardware Interface** — a C++20 graphics and compute library over Vulkan 1.3 and WebGPU (WebAssembly).

IAGHI reduces graphics API boilerplate while keeping explicit control: a `Device` and its ids, dynamic rendering, simplified resource states, and Auxid `Result<T>` error handling.

## Requirements

- **Clang 21** or newer, or Emscripten
- **Vulkan SDK** (for native Vulkan builds) or **Emscripten** with `emdawnwebgpu` (for WebAssembly WebGPU builds)
- **CMake** 3.28+
- **LibAuxid** (submodule) for `import auxid`
- **Documentation build:** [Doxygen](https://www.doxygen.nl/) 1.9.8+ (1.11+ recommended for modules), Python 3 with packages in `docs/requirements.txt`

## Using the library

Link against the CMake target `IAGHI` and import modules (no public headers):

```cpp
import iaghi;
import iaghi.utils; // optional: GLSL shaders, image files
```

See the [README](https://github.com/auxid-org/iaghi#quick-start) for a complete program.

## Features

- Buffers, images and samplers, known by ids that notice when they are out of date
- Simplified synchronization via `ResourceState`
- Dynamic descriptor tables and binding layouts
- SPIR-V (Vulkan) and WGSL (WebGPU) shaders, off-screen rendering, render-to-texture
- Synchronous and asynchronous (`Device::create_async()`) device initialization
- Automatic GPU selection (discrete → integrated → virtual)
- Optional `iaghi.utils` for GLSL→SPIR-V and image loading

## Examples

| Example | Path | Topic |
|---------|------|--------|
| Hello Triangle | `examples/hello-triangle` | Device init, basic drawing |
| Rotating Cube | `examples/rotating-cube` | Uniforms, push constants, depth |
| Off-screen Rendering | `examples/offscreen-rendering` | Headless rendering |
| Hello Compute | `examples/hello-compute` | Compute pipeline |
| Render to Texture | `examples/render-to-texture` | Multi-pass rendering |
| WebGPU Rotating Cube | `examples/webgpu-rotating-cube` | Async WebGPU init, WGSL, textured cube |
| WebGPU Hello Compute | `examples/webgpu-hello-compute` | Headless WebGPU compute & CPU readback |

## API reference

Generated from Doxygen comments in the public modules. Start here:

- [API overview](iaghi/links.md)
- [Main module (`iaghi`)](iaghi/iaghi_8cppm.md)
- [Types (`iaghi.types`)](iaghi/iaghi_8types_8cppm.md)
- [`iaghi` namespace](iaghi/namespaceiaghi.md)
- [Utils (`iaghi.utils`)](iaghi/iaghi_8utils_8cppm.md)
- [`iaghi::utils` namespace](iaghi/namespaceiaghi_1_1utils.md)

## License

Copyright © 2026 IASoft (PVT) LTD. Licensed under the [Apache License, Version 2.0](https://www.apache.org/licenses/LICENSE-2.0).
