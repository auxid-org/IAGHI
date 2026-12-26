// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.
module;

#include <auxid/macros.hpp>

export module iaghi.utils;

import auxid;
export import iaghi;

// Shortcuts that need other libraries, or that only some programs want.
export namespace iaghi::utils
{
  using namespace au;

  struct AU_LIFETIME(a) RgbaImageOptions
  {
    Format format{Format::R8G8B8A8Srgb};
    bool has_mip_maps{true};
    // For debuggers.
    StringView AU_IN(a) name{};
  };

  // `texels` has 4 bytes for each, row by row.
  [[nodiscard]] auto create_image_from_rgba(Device &device, u32 width, u32 height, Span<const u8> texels,
                                            const RgbaImageOptions &options = {}) -> Result<Image>;
  // Reads PNG, JPEG, BMP, TGA and the other formats of stb_image.
  [[nodiscard]] auto load_image(Device &device, StringView path, const RgbaImageOptions &options = {}) -> Result<Image>;
  // 32 x 32, violet and white. For what has no image yet.
  [[nodiscard]] auto create_checkerboard_image(Device &device) -> Result<Image>;

  // Compiles GLSL for Vulkan. The errors of the compiler are in the text of the error.
  [[nodiscard]] auto create_shader_from_glsl(Device &device, StringView code, ShaderStage stage) -> Result<Shader>;
} // namespace iaghi::utils
