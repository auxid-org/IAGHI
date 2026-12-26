// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

module;

#include <auxid/validator.hpp>

export module iaghi.types;

import auxid;

export namespace iaghi
{
  using namespace au;

  // -----------------------------------------------------------------------------
  // Enums
  // -----------------------------------------------------------------------------

  /** @brief Image usage flags (sampled, storage, render target, transfer). */
  enum class ImageUsage
  {
    Sampled = 0x1,
    Storage = 0x2,
    ColorTarget = 0x4,
    DepthTarget = 0x8,
    TransferSrc = 0x10,
    TransferDst = 0x20,
  };

  /** @brief Texel and block-compressed surface formats. */
  enum class Format
  {
    Undefined = 0,
    R8Unorm,
    R8G8B8A8Unorm,
    R8G8B8A8Srgb,
    B8G8R8A8Srgb,
    B8G8R8A8Unorm,
    R32Uint,
    R32Float,
    R32G32Float,
    R32G32B32Float,
    R32G32B32A32Float,

    D16Unorm,
    D16UnormS8Uint,
    D24UnormS8Uint,
    D32Sfloat,
    D32SfloatS8Uint,

    Bc1RgbUnormBlock,
    Bc1RgbSrgbBlock,
    Bc1RgbaUnormBlock,
    Bc1RgbaSrgbBlock,
    Bc2UnormBlock,
    Bc2SrgbBlock,
    Bc3UnormBlock,
    Bc3SrgbBlock,
    Bc5UnormBlock,
    Bc5SnormBlock,
  };

  /** @brief Image dimensionality (2D, 3D, cube, array). */
  enum class ImageType
  {
    Image2D,
    Image3D,
    Cube,
    Array2D,
  };

  /** @brief Shader pipeline stage mask. */
  enum class ShaderStage
  {
    Vertex = 0x1,
    Fragment = 0x2,
    Compute = 0x4
  };

  /** @brief Buffer usage flags (vertex, index, uniform, storage, transfer, indirect). */
  enum class BufferUsage
  {
    Vertex = 0x1,
    Index = 0x2,

    StaticUniform = 0x4,
    StaticStorage = 0x8,

    FrameBoundUniform = 0x10,
    FrameBoundStorage = 0x20,

    DynamicOffsetUniform = 0x40,
    DynamicOffsetStorage = 0x80,

    TransferSrc = 0x100,
    TransferDst = 0x200,

    Indirect = 0x400,
  };

  /** @brief Simplified resource state for pipeline barriers (replaces Vulkan access/layout flags). */
  enum class ResourceState
  {
    Undefined = 0,
    GeneralRead,
    GeneralWrite,
    ColorTarget,
    DepthTarget,
    Present,
  };

  /** @brief Descriptor binding type for layout entries and updates. */
  enum class BindingType
  {
    UniformBuffer,
    StorageBuffer,

    DynamicUniformBuffer,
    DynamicStorageBuffer,

    SampledImage,
    StorageImage,
    Sampler,
    CombinedImageSampler,
  };

  /** @brief Vertex input rate (per-vertex or per-instance). */
  enum class InputRate
  {
    Vertex = 0,
    Instance = 1
  };

  /** @brief Polygon rasterization mode. */
  enum class PolygonMode
  {
    Fill,
    Line,
    Point,
  };

  /** @brief Face culling mode for triangles. */
  enum class CullMode
  {
    None,
    Back,
    Front,
  };

  /** @brief Fragment color blending preset. */
  enum class BlendMode
  {
    Opaque,
    Alpha,
    Premultiplied,
    Additive,
    Multiply,
    Modulate
  };

  /** @brief Primitive topology for assembly. */
  enum class PrimitiveType
  {
    PointList,
    LineList,
    LineStrip,
    TriangleList,
    TriangleStrip,
  };

  [[nodiscard]] constexpr auto operator|(ImageUsage a, ImageUsage b) -> ImageUsage
  {
    return static_cast<ImageUsage>(static_cast<int>(a) | static_cast<int>(b));
  }

  [[nodiscard]] constexpr auto operator&(ImageUsage a, ImageUsage b) -> ImageUsage
  {
    return static_cast<ImageUsage>(static_cast<int>(a) & static_cast<int>(b));
  }

  [[nodiscard]] constexpr auto operator|(BufferUsage a, BufferUsage b) -> BufferUsage
  {
    return static_cast<BufferUsage>(static_cast<int>(a) | static_cast<int>(b));
  }

  [[nodiscard]] constexpr auto operator&(BufferUsage a, BufferUsage b) -> BufferUsage
  {
    return static_cast<BufferUsage>(static_cast<int>(a) & static_cast<int>(b));
  }

  [[nodiscard]] constexpr auto operator|(ShaderStage a, ShaderStage b) -> ShaderStage
  {
    return static_cast<ShaderStage>(static_cast<int>(a) | static_cast<int>(b));
  }

  [[nodiscard]] constexpr auto operator&(ShaderStage a, ShaderStage b) -> ShaderStage
  {
    return static_cast<ShaderStage>(static_cast<int>(a) & static_cast<int>(b));
  }

  // One place in a table for a buffer, image or sampler.
  struct BindingLayoutEntry
  {
    // The number that the shader uses.
    u32 binding{0};
    // More than one makes it an array.
    u32 count{1};
    ShaderStage stages{ShaderStage::Fragment};
    BindingType type{BindingType::UniformBuffer};
    // Elements may be missing if no shader reads them, and may be added while a frame uses the table.
    bool is_bindless{false};
    bool is_read_only{false};
    // The image has a depth format, such as a shadow map. WebGPU has to know that, and Vulkan ignores it.
    bool is_depth_image{false};
  };

  // How far it is from one vertex, or instance, to the next in a vertex buffer.
  struct VertexBinding
  {
    u32 binding{0};
    u32 stride{0};
    InputRate input_rate{InputRate::Vertex};
  };

  // Where one input of the vertex shader is.
  struct VertexAttribute
  {
    u32 location{0};
    u32 binding{0};
    Format format{Format::Undefined};
    u32 offset{0};
  };

  // Offset and size are in bytes. The web has no push constants.
  struct PushConstantRange
  {
    u32 offset{0};
    u32 size{0};
    ShaderStage stages{ShaderStage::Vertex};
  };

  /**
   * @brief Returns true if the format is a depth or depth-stencil format.
   * @param format Format to test.
   */
  [[nodiscard]] constexpr auto is_depth_format(Format format) -> bool
  {
    return (format == Format::D16Unorm || format == Format::D16UnormS8Uint || format == Format::D24UnormS8Uint ||
            format == Format::D32Sfloat || format == Format::D32SfloatS8Uint);
  }

  /**
   * @brief Returns compressed block size in bytes (8 or 16 for BC formats; 0 if not compressed).
   * @param format Format to query.
   */
  [[nodiscard]] constexpr auto get_compressed_format_block_size(Format format) -> u32
  {
    AU_EXAMPLE(get_compressed_format_block_size(Format::Bc1RgbUnormBlock) == 8);
    AU_EXAMPLE(get_compressed_format_block_size(Format::Bc5UnormBlock) == 16);
    AU_EXAMPLE(get_compressed_format_block_size(Format::R8Unorm) == 0);
    switch (format)
    {
    case Format::Bc1RgbUnormBlock:
    case Format::Bc1RgbSrgbBlock:
    case Format::Bc1RgbaUnormBlock:
    case Format::Bc1RgbaSrgbBlock:
      return 8;

    case Format::Bc2UnormBlock:
    case Format::Bc2SrgbBlock:
    case Format::Bc3UnormBlock:
    case Format::Bc3SrgbBlock:
    case Format::Bc5UnormBlock:
    case Format::Bc5SnormBlock:
      return 16;

    case Format::Undefined:
    case Format::R8Unorm:
    case Format::R8G8B8A8Unorm:
    case Format::R8G8B8A8Srgb:
    case Format::B8G8R8A8Srgb:
    case Format::B8G8R8A8Unorm:
    case Format::R32Uint:
    case Format::R32Float:
    case Format::R32G32Float:
    case Format::R32G32B32Float:
    case Format::R32G32B32A32Float:
    case Format::D16Unorm:
    case Format::D16UnormS8Uint:
    case Format::D24UnormS8Uint:
    case Format::D32Sfloat:
    case Format::D32SfloatS8Uint:
      return 0;
    }
    return 0;
  }

  /**
   * @brief Returns true if the format is a block-compressed (BC) format.
   * @param format Format to test.
   */
  [[nodiscard]] constexpr auto is_compressed_format(Format format) -> bool
  {
    AU_EXAMPLE(is_compressed_format(Format::Bc3SrgbBlock));
    AU_EXAMPLE(!is_compressed_format(Format::R8G8B8A8Srgb));
    return get_compressed_format_block_size(format) != 0;
  }

  /**
   * @brief Returns bytes per uncompressed texel (0 for compressed or undefined formats).
   * @param format Format to query.
   */
  [[nodiscard]] constexpr auto get_format_byte_size(Format format) -> u32
  {
    AU_EXAMPLE(get_format_byte_size(Format::R8G8B8A8Srgb) == 4);
    AU_EXAMPLE(get_format_byte_size(Format::R32G32B32Float) == 12);
    AU_EXAMPLE(get_format_byte_size(Format::Bc1RgbUnormBlock) == 0);
    switch (format)
    {
    case Format::R8Unorm:
      return 1;

    case Format::R8G8B8A8Unorm:
    case Format::R8G8B8A8Srgb:
    case Format::B8G8R8A8Srgb:
    case Format::B8G8R8A8Unorm:
      return 4;

    case Format::R32Uint:
    case Format::R32Float:
      return 4;
    case Format::R32G32Float:
      return 8;
    case Format::R32G32B32Float:
      return 12;
    case Format::R32G32B32A32Float:
      return 16;

    case Format::D16Unorm:
      return 2;
    case Format::D16UnormS8Uint:
      return 3;
    case Format::D24UnormS8Uint:
      return 4;
    case Format::D32Sfloat:
      return 4;
    case Format::D32SfloatS8Uint:
      return 5;

    case Format::Bc1RgbUnormBlock:
    case Format::Bc1RgbSrgbBlock:
    case Format::Bc1RgbaUnormBlock:
    case Format::Bc1RgbaSrgbBlock:
    case Format::Bc2UnormBlock:
    case Format::Bc2SrgbBlock:
    case Format::Bc3UnormBlock:
    case Format::Bc3SrgbBlock:
    case Format::Bc5UnormBlock:
    case Format::Bc5SnormBlock:
      return 0;

    case Format::Undefined:
      return 0;
    }
    return 0;
  }

  // How many mip levels an image of this size can have, down to one texel.
  [[nodiscard]] constexpr auto mip_level_count_of(u32 width, u32 height, u32 depth = 1) -> u32
  {
    AU_EXAMPLE(mip_level_count_of(1, 1) == 1);
    AU_EXAMPLE(mip_level_count_of(800, 600) == 10);
    AU_EXAMPLE(mip_level_count_of(1, 1, 256) == 9);
    u32 largest = width > height ? width : height;
    largest = largest > depth ? largest : depth;
    u32 count = 1;
    while (largest > 1)
    {
      largest /= 2;
      ++count;
    }
    return count;
  }
} // namespace iaghi
