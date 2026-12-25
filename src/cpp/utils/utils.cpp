// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

module;

#define STBIDEF static
#define STB_IMAGE_IMPLEMENTATION

#include <cstring>

#include <auxid/macros.hpp>

#if defined(IAGHI_HAS_GLSLANG)
#  include <glslang/Public/ShaderLang.h>
#  include <glslang/Public/ResourceLimits.h>
#  include <SPIRV/GlslangToSpv.h>
#endif

#include <stb_image.h>

#include <algorithm>
#include <cmath>

import auxid;

module iaghi.utils;

namespace ghi::utils
{
  using namespace au;

  namespace
  {
    constexpr usize FIRST_STAGING_BUFFER_SIZE = 64 * 1024;

    /// What initialize makes for a device.
    struct Helpers
    {
      Device device{};
      Buffer staging_buffer{};
      usize staging_buffer_size{};
      Image default_image{};
      Sampler default_sampler{};
    };

    // One entry for each device, so that a program can have more than one.
    Vec<Helpers> g_helpers;

    auto find_helpers(Device device) -> Helpers *
    {
      for (Helpers &helpers : g_helpers)
      {
        if (helpers.device == device)
          return &helpers;
      }
      return nullptr;
    }

    // A staging buffer with room for `size` bytes.
    auto staging_buffer_for(Device device, usize size) -> Result<Buffer>
    {
      Helpers *const helpers = find_helpers(device);
      if (!helpers)
        return fail("call ghi::utils::initialize for this device first");

      if (helpers->staging_buffer && helpers->staging_buffer_size >= size)
        return helpers->staging_buffer;

      Buffer larger{};
      const BufferDesc buffer_desc{
          .size_bytes = size,
          .usage = EBufferUsage::TransferSrc,
          .cpu_visible = true,
      };
      AU_TRY_DISCARD(ghi::create_buffers(device, span_from({buffer_desc}), span_from({&larger})));

      if (helpers->staging_buffer)
        ghi::destroy_buffers(device, span_from({helpers->staging_buffer}));
      helpers->staging_buffer = larger;
      helpers->staging_buffer_size = size;
      return larger;
    }
  } // namespace

  auto initialize(Device device) -> Result<void>
  {
    if (find_helpers(device))
      return fail("ghi::utils::initialize was already called for this device");

#if defined(IAGHI_HAS_GLSLANG)
    glslang::InitializeProcess(); // counts its calls
#endif
    g_helpers.push_back(Helpers{.device = device});

    AU_TRY_DISCARD(staging_buffer_for(device, FIRST_STAGING_BUFFER_SIZE));

    ghi::SamplerDesc sampler_desc{
        .linear_filter = false,
        .repeat_uv = true,
    };
    AU_TRY_DISCARD(
        ghi::create_samplers(device, span_from({sampler_desc}), span_from({&find_helpers(device)->default_sampler})));

    { // Default Image
      const u32 width = 32;
      const u32 height = 32;
      const u32 checker_size = 4;

      Vec<u8> rgba_data(width * height * 4);

      for (u32 y = 0; y < height; ++y)
      {
        for (u32 x = 0; x < width; ++x)
        {
          bool is_violet = ((x / checker_size) % 2) == ((y / checker_size) % 2);

          u32 index = (y * width + x) * 4;

          if (is_violet)
          {
            rgba_data[index + 0] = 255;
            rgba_data[index + 1] = 0;
            rgba_data[index + 2] = 255;
            rgba_data[index + 3] = 255;
          }
          else
          {
            rgba_data[index + 0] = 255;
            rgba_data[index + 1] = 255;
            rgba_data[index + 2] = 255;
            rgba_data[index + 3] = 255;
          }
        }
      }

      AU_TRY_VAR(img, create_image_from_rgba(device, width, height, rgba_data.data(), EFormat::R8G8B8A8Unorm));
      find_helpers(device)->default_image = img;
    }

    return {};
  }

  auto shutdown(Device device) -> void
  {
    Helpers *const helpers = find_helpers(device);
    if (!helpers)
      return;

    if (helpers->default_image)
      ghi::destroy_images(device, span_from({helpers->default_image}));
    if (helpers->default_sampler)
      ghi::destroy_samplers(device, span_from({helpers->default_sampler}));
    if (helpers->staging_buffer)
      ghi::destroy_buffers(device, span_from({helpers->staging_buffer}));
    g_helpers.erase(g_helpers.begin() + (helpers - g_helpers.data()));

#if defined(IAGHI_HAS_GLSLANG)
    glslang::FinalizeProcess();
#endif
  }

  auto create_device_local_buffer(Device device, EBufferUsage usage, usize size, const void *initial_data,
                                  usize initial_data_size) -> Result<Buffer>
  {
    AU_TRY_VAR(staging_buffer, staging_buffer_for(device, initial_data_size));

    Buffer buffer;
    BufferDesc buffer_desc{
        .size_bytes = size,
        .usage = usage,
        .cpu_visible = false,
    };
    AU_TRY_DISCARD(ghi::create_buffers(device, span_from({buffer_desc}), span_from({&buffer})));

    if (!initial_data)
      return buffer;

    const auto ptr = ghi::map_buffer(device, staging_buffer);
    memcpy(ptr, initial_data, initial_data_size);
    ghi::unmap_buffer(device, staging_buffer);

    AU_TRY_DISCARD(ghi::execute_single_time_commands(device, [&](CommandBuffer cmd) {
      ghi::cmd_copy_buffer(cmd, staging_buffer, buffer, initial_data_size, 0, 0);
    }));

    return buffer;
  }

  auto get_default_image(Device device) -> Image
  {
    const Helpers *const helpers = find_helpers(device);
    return helpers ? helpers->default_image : Image{};
  }

  auto get_default_sampler(Device device) -> Sampler
  {
    const Helpers *const helpers = find_helpers(device);
    return helpers ? helpers->default_sampler : Sampler{};
  }

  auto create_image_from_file(Device device, const char *filepath, EFormat format, bool generate_mipmaps)
      -> Result<Image>
  {
    i32 w, h, nr;
    const auto data = stbi_load(filepath, &w, &h, &nr, STBI_rgb_alpha);
    if (!data)
      return fail("failed to load image");
    const auto result = create_image_from_rgba(device, w, h, data, format, generate_mipmaps);
    stbi_image_free(data);
    return result;
  }

  auto create_image_from_rgba(Device device, u32 width, u32 height, const u8 *rgba_data, EFormat format,
                              bool generate_mipmaps) -> Result<Image>
  {
    Image image;
    u32 mip_levels = generate_mipmaps ? static_cast<u32>(std::floor(std::log2(std::max(width, height)))) + 1 : 1;
    const ImageDesc desc{
        .width = width,
        .height = height,
        .mip_levels = mip_levels,
        .format = format,
        .array_layers = 1,         // [IATODO]
        .type = ETextureType::_2D, // [IATODO]
    };
    AU_TRY_DISCARD(ghi::create_images(device, span_from({desc}), span_from({&image})));

    AU_TRY_DISCARD(ghi::upload_image_data(device, span_from({image}), span_from({rgba_data}), generate_mipmaps));

    return image;
  }

  auto create_shader_from_glsl(Device device, const char *glsl, EShaderStage stage, const char *entry_point)
      -> Result<Shader>
  {
#if defined(IAGHI_HAS_GLSLANG)
    const auto map_stage_to_glslang = [](EShaderStage stage) {
      switch (stage)
      {
      case EShaderStage::Vertex:
        return EShLangVertex;
      case EShaderStage::Fragment:
        return EShLangFragment;
      case EShaderStage::Compute:
        return EShLangCompute;
      default:
        return EShLangVertex;
      }
    };

    EShLanguage glslang_stage = map_stage_to_glslang(stage);
    glslang::TShader shader(glslang_stage);

    shader.setStrings(&glsl, 1);
    shader.setEntryPoint(entry_point);

    shader.setEnvInput(glslang::EShSourceGlsl, glslang_stage, glslang::EShClientVulkan, 100);
    shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_0);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_0);

    const TBuiltInResource *resources = GetDefaultResources();
    EShMessages messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules);

    if (!shader.parse(resources, 100, false, messages))
    {
      return fail("shader parsing failed:\n{}\n{}", shader.getInfoLog(), shader.getInfoDebugLog());
    }

    glslang::TProgram program;
    program.addShader(&shader);

    if (!program.link(messages))
    {
      return fail("shader linking failed:\n{}\n{}", program.getInfoLog(), program.getInfoDebugLog());
    }

    std::vector<uint32_t> spirv;
    glslang::SpvOptions spv_options;
    spv_options.generateDebugInfo = false;
    spv_options.disableOptimizer = false;
    spv_options.optimizeSize = false;

    glslang::GlslangToSpv(*program.getIntermediate(glslang_stage), spirv, &spv_options);

    const auto size_bytes = spirv.size() * sizeof(uint32_t);
    const auto shader_obj = create_shader(device, spirv.data(), size_bytes, stage);

    if (!shader_obj)
      return fail("failed to create shader");

    return *shader_obj;
#else
    AU_UNUSED(device);
    AU_UNUSED(glsl);
    AU_UNUSED(stage);
    AU_UNUSED(entry_point);
    return fail("GLSL shader compilation is disabled (build with -DIAGHI_BUILD_UTILS_GLSL=ON or use WGSL on WebGPU)");
#endif
  }
} // namespace ghi::utils
