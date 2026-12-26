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

#include <memory>
#include <vector>

#include <auxid/macros.hpp>
#include <auxid/validator.hpp>

#if defined(IAGHI_HAS_GLSLANG)
#  include <glslang/Public/ShaderLang.h>
#  include <glslang/Public/ResourceLimits.h>
#  include <SPIRV/GlslangToSpv.h>
#endif

#include <stb_image.h>

import auxid;

module iaghi.utils;

namespace iaghi::utils
{
  using namespace au;

  auto create_image_from_rgba(Device &device, u32 width, u32 height, Span<const u8> texels,
                              const RgbaImageOptions &options) -> Result<Image>
  {
    const auto image = AU_TRY(device.create_image({
        .width = width,
        .height = height,
        .mip_level_count = options.has_mip_maps ? mip_level_count_of(width, height) : 1,
        .format = options.format,
        .name = options.name,
    }));
    if (auto uploaded = device.upload_image(image, texels, options.has_mip_maps); uploaded.is_err())
    {
      device.destroy_image(image);
      return fail(std::move(uploaded).unwrap_err());
    }
    return image;
  }

  AU_TRUSTED("stb_image gets a text that ends, and says how large its picture is")
  auto load_image(Device &device, StringView path, const RgbaImageOptions &options) -> Result<Image>
  {
    const String path_text(path);
    int width = 0;
    int height = 0;
    int channel_count = 0;
    const std::unique_ptr<u8, void (*)(void *)> texels(
        stbi_load(path_text.c_str(), &width, &height, &channel_count, STBI_rgb_alpha), stbi_image_free);
    if (!texels)
      return fail(Status::IoError, "cannot load the image {}: {}", path, stbi_failure_reason());
    const usize size = static_cast<usize>(width) * static_cast<usize>(height) * 4;
    return create_image_from_rgba(device, static_cast<u32>(width), static_cast<u32>(height),
                                  Span<const u8>(texels.get(), size), options);
  }

  auto create_checkerboard_image(Device &device) -> Result<Image>
  {
    constexpr u32 SIZE = 32;
    constexpr u32 TILE_SIZE = 4;
    Vec<u8> texels(static_cast<usize>(SIZE) * SIZE * 4, u8{255});
    for (u32 y = 0; y < SIZE; ++y)
    {
      for (u32 x = 0; x < SIZE; ++x)
      {
        if ((x / TILE_SIZE + y / TILE_SIZE) % 2 == 0)
          texels[(y * SIZE + x) * 4 + 1] = 0;
      }
    }
    return create_image_from_rgba(device, SIZE, SIZE, bytes_of(texels),
                                  {.format = Format::R8G8B8A8Unorm, .name = "checkerboard"});
  }

#if defined(IAGHI_HAS_GLSLANG)
  namespace
  {
    // glslang counts how often it was started.
    struct Compiler
    {
      AU_TRUSTED("it counts under a lock") Compiler()
      {
        glslang::InitializeProcess();
      }

      AU_TRUSTED("it counts under a lock") ~Compiler()
      {
        glslang::FinalizeProcess();
      }
    };
  } // namespace

  AU_TRUSTED("glslang gets the text with its length, and everything it is given outlives it")
  auto create_shader_from_glsl(Device &device, StringView code, ShaderStage stage) -> Result<Shader>
  {
    static const Compiler s_compiler;

    const EShLanguage language = stage == ShaderStage::Vertex     ? EShLangVertex
                                 : stage == ShaderStage::Fragment ? EShLangFragment
                                                                  : EShLangCompute;
    glslang::TShader shader(language);
    const char *const text = code.data();
    const int length = static_cast<int>(code.size());
    shader.setStringsWithLengths(&text, &length, 1);
    shader.setEntryPoint("main");
    shader.setEnvInput(glslang::EShSourceGlsl, language, glslang::EShClientVulkan, 100);
    shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_0);
    shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_0);

    const auto messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules);
    if (!shader.parse(GetDefaultResources(), 100, false, messages))
      return fail(Status::ParseError, "the shader is wrong:\n{}{}", shader.getInfoLog(), shader.getInfoDebugLog());

    glslang::TProgram program;
    program.addShader(&shader);
    if (!program.link(messages))
      return fail(Status::ParseError, "the shader cannot be linked:\n{}{}", program.getInfoLog(),
                  program.getInfoDebugLog());

    std::vector<unsigned int> spirv;
    glslang::SpvOptions options;
    glslang::GlslangToSpv(*program.getIntermediate(language), spirv, &options);
    return device.create_shader_from_spirv(Span<const u32>(spirv.data(), spirv.size()), stage);
  }
#else
  auto create_shader_from_glsl(Device &, StringView, ShaderStage) -> Result<Shader>
  {
    return fail(Status::Unsupported, "IAGHI was built without IAGHI_BUILD_UTILS_GLSL. On the web, use WGSL");
  }
#endif
} // namespace iaghi::utils
