/**
 * @file iaghi-definitions.cppm
 * @brief Shared IAGHI types, enums, and descriptors (namespace ghi).
 */
module;

#include <initializer_list>

export module iaghi.definitions;

import auxid;

export namespace ghi
{
  using namespace au;

  /**
   * @brief Builds a read-only Auxid span from a braced initializer list.
   * @tparam T Element type.
   * @param items Values to view (lifetime must cover use of the returned span).
   * @return Span over the initializer list storage.
   */
  template<typename T>
  [[nodiscard]] inline constexpr auto span_from(std::initializer_list<T> items) noexcept -> Span<const T>
  {
    return Span<const T>(items.begin(), static_cast<usize>(items.size()));
  }

  // -----------------------------------------------------------------------------
  // Types
  // -----------------------------------------------------------------------------

  /** @cond INTERNAL */
  struct Device_T;
  struct Buffer_T;
  struct Image_T;
  struct Sampler_T;
  struct Shader_T;
  struct Pipeline_T;
  struct BindingLayout_T;
  struct DescriptorTable_T;
  struct CommandBuffer_T;
  /** @endcond */

  /** @brief Opaque handle to a graphics device and swapchain (or offscreen context). */
  using Device = Device_T *;
  /** @brief Opaque handle to a GPU buffer. */
  using Buffer = Buffer_T *;
  /** @brief Opaque handle to a GPU image (texture). */
  using Image = Image_T *;
  /** @brief Opaque handle to a sampler state object. */
  using Sampler = Sampler_T *;
  /** @brief Opaque handle to a SPIR-V shader module. */
  using Shader = Shader_T *;
  /** @brief Opaque handle to a graphics or compute pipeline. */
  using Pipeline = Pipeline_T *;
  /** @brief Opaque handle to a descriptor binding layout. */
  using BindingLayout = BindingLayout_T *;
  /** @brief Opaque handle to a descriptor table (set instance). */
  using DescriptorTable = DescriptorTable_T *;
  /** @brief Opaque handle to a command buffer for one frame of recording. */
  using CommandBuffer = CommandBuffer_T *;

  // -----------------------------------------------------------------------------
  // Enums
  // -----------------------------------------------------------------------------

  /** @brief Image usage flags (sampled, storage, render target, transfer). */
  enum class EImageUsage
  {
    Sampled = 0x1,
    Storage = 0x2,
    ColorTarget = 0x4,
    DepthTarget = 0x8,
    TransferSrc = 0x10,
    TransferDst = 0x20,
  };

  /** @brief Texel and block-compressed surface formats. */
  enum class EFormat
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
  enum class ETextureType
  {
    _2D,
    _3D,
    Cube,
    _2DArray,
  };

  /** @brief Shader pipeline stage mask. */
  enum class EShaderStage
  {
    Vertex = 0x1,
    Fragment = 0x2,
    Compute = 0x4
  };

  /** @brief Buffer usage flags (vertex, index, uniform, storage, transfer, indirect). */
  enum class EBufferUsage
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
  enum class EResourceState
  {
    Undefined = 0,
    GeneralRead,
    GeneralWrite,
    ColorTarget,
    DepthTarget,
    Present,
  };

  /** @brief Descriptor binding type for layout entries and updates. */
  enum class EDescriptorType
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
  enum class EInputRate
  {
    Vertex = 0,
    Instance = 1
  };

  /** @brief Polygon rasterization mode. */
  enum class EPolygonMode
  {
    Fill,
    Line,
    Point,
  };

  /** @brief Face culling mode for triangles. */
  enum class ECullMode
  {
    None,
    Back,
    Front,
  };

  /** @brief Fragment color blending preset. */
  enum class EBlendMode
  {
    Opaque,
    Alpha,
    Premultiplied,
    Additive,
    Multiply,
    Modulate
  };

  /** @brief Primitive topology for assembly. */
  enum class EPrimitiveType
  {
    PointList,
    LineList,
    LineStrip,
    TriangleList,
    TriangleStrip,
  };

  inline EImageUsage operator|(EImageUsage a, EImageUsage b)
  {
    return static_cast<EImageUsage>(static_cast<int>(a) | static_cast<int>(b));
  }

  inline EImageUsage operator&(EImageUsage a, EImageUsage b)
  {
    return static_cast<EImageUsage>(static_cast<int>(a) & static_cast<int>(b));
  }

  inline EBufferUsage operator|(EBufferUsage a, EBufferUsage b)
  {
    return static_cast<EBufferUsage>(static_cast<int>(a) | static_cast<int>(b));
  }

  inline EBufferUsage operator&(EBufferUsage a, EBufferUsage b)
  {
    return static_cast<EBufferUsage>(static_cast<int>(a) & static_cast<int>(b));
  }

  inline EShaderStage operator|(EShaderStage a, EShaderStage b)
  {
    return static_cast<EShaderStage>(static_cast<int>(a) | static_cast<int>(b));
  }

  inline EShaderStage operator&(EShaderStage a, EShaderStage b)
  {
    return static_cast<EShaderStage>(static_cast<int>(a) & static_cast<int>(b));
  }

  // -----------------------------------------------------------------------------
  // Callbacks
  // -----------------------------------------------------------------------------

  /**
   * @brief Creates a native surface for presentation; used when rendering to a window.
   * @param instance_handle Backend-specific instance handle passed by the implementation.
   * @param user_data Opaque pointer supplied via InitInfo::surface_creation_callback_user_data.
   * @return Opaque surface handle for the backend, or nullptr on failure.
   */
  using SurfaceCreationCallback = void *(*) (void *instance_handle, void *user_data);

  // -----------------------------------------------------------------------------
  // Structs
  // -----------------------------------------------------------------------------

  /**
   * @brief Initialization information for the device.
   * @param app_name The name of the application.
   * @param validation_enabled Whether validation is enabled.
   * @param surface_width The width of the surface.
   * @param surface_height The height of the surface.
   * @param surface_creation_callback The callback to create a surface. if `nullptr`, then will be rendered off-screen.
   * @param surface_creation_callback_user_data The user data for the surface creation callback.
   */
  struct InitInfo
  {
    const char *app_name;
    u8 validation_enabled;
    u32 surface_width;
    u32 surface_height;
    SurfaceCreationCallback surface_creation_callback;
    void *surface_creation_callback_user_data;
    u32 max_uniform_buffers{1000};
    u32 max_storage_buffers{1000};
    u32 max_sampled_images{1000};
    u32 max_storage_images{1000};
    u32 max_samplers{1000};
  };

  /**
   * @brief Parameters for creating a buffer resource.
   * @param size_bytes Size of the buffer in bytes.
   * @param usage Intended usage (vertex, index, uniform, storage, transfer, etc.).
   * @param cpu_visible Non-zero if the buffer should be mappable for CPU access.
   * @param debug_name Optional debug label for tools and validation layers.
   */
  struct BufferDesc
  {
    u64 size_bytes;
    EBufferUsage usage;
    u8 cpu_visible;
    const char *debug_name;
  };

  /**
   * @brief Parameters for creating an image (texture) resource.
   * @param width Image width in texels.
   * @param height Image height in texels.
   * @param depth Depth for 3D textures; use 1 for 2D and array types.
   * @param mip_levels Number of mipmap levels.
   * @param format Texel format.
   * @param array_layers Number of array layers (for array and cube types).
   * @param type Dimensionality and layout (2D, 3D, cube, array).
   * @param debug_name Optional debug label for tools and validation layers.
   */
  struct ImageDesc
  {
    u32 width{1};
    u32 height{1};
    u32 depth{1};
    u32 mip_levels{1};
    EFormat format{};
    u32 array_layers{1};
    ETextureType type{ETextureType::_2D};
    EImageUsage usage{EImageUsage::Sampled | EImageUsage::TransferDst | EImageUsage::TransferSrc};
    const char *debug_name;
  };

  /**
   * @brief Parameters for creating a sampler state object.
   * @param linear_filter Non-zero for linear filtering; zero for nearest.
   * @param repeat_uv Non-zero to repeat UVs; zero for clamp-to-edge.
   * @param debug_name Optional debug label for tools and validation layers.
   */
  struct SamplerDesc
  {
    u8 linear_filter; // TRUE = Linear, FALSE = Nearest
    u8 repeat_uv;     // TRUE = Repeat, FALSE = Clamp to Edge
    const char *debug_name;
  };

  /**
   * @brief One binding slot in a descriptor binding layout.
   * @param binding Shader binding index.
   * @param count Number of descriptors at this binding (array size).
   * @param visibility Which shader stages may access this binding.
   * @param type Kind of descriptor (uniform buffer, sampled image, etc.).
   */
  struct BindingLayoutEntry
  {
    u32 binding;
    u32 count;
    EShaderStage visibility;
    EDescriptorType type;
    bool is_bindless{false};
    bool read_only{false};
    // SampledImage only: the image has a depth format (for example a shadow map). WebGPU declares
    // it as a depth texture, read with textureLoad or a comparison sampler; Vulkan ignores it.
    bool depth_texture{false};
  };

  /**
   * @brief Describes a single descriptor table update (bind resources to a table slot).
   * @param table Descriptor table to update.
   * @param binding Binding index within the layout.
   * @param array_element Array element index when the binding is an array.
   * @param buffer Buffer bound for buffer-backed descriptors; otherwise unused.
   * @param buffer_offset Byte offset into buffer for dynamic offsets or sub-range binding.
   * @param buffer_range Byte range for buffer views; 0 may mean whole buffer per implementation.
   * @param image Image bound for image-backed descriptors; otherwise unused.
   * @param sampler Sampler bound for combined image/sampler or sampler descriptors; otherwise unused.
   */
  struct DescriptorUpdate
  {
    DescriptorTable table;
    u32 binding;
    u32 array_element;

    Buffer buffer;
    u64 buffer_offset{0};
    u64 buffer_range{0};

    Image image;
    Sampler sampler;
  };

  /**
   * @brief Vertex input binding: stride and rate for a vertex buffer slot.
   * @param binding Vertex buffer binding index matching shader inputs.
   * @param stride Byte stride between consecutive vertex elements.
   * @param input_rate Per-vertex or per-instance advancement.
   */
  struct VertexInputBinding
  {
    u32 binding;
    u32 stride;
    EInputRate input_rate;
  };

  /**
   * @brief Vertex attribute description for the graphics pipeline.
   * @param location Shader attribute location.
   * @param binding Vertex buffer binding index supplying this attribute.
   * @param format Attribute component format.
   * @param offset Byte offset from the start of the vertex structure.
   */
  struct VertexInputAttribute
  {
    u32 location;
    u32 binding;
    EFormat format;
    u32 offset;
  };

  /**
   * @brief Push constant range visible to selected shader stages.
   * @param offset Byte offset into the push constant block.
   * @param size Size in bytes of this range.
   * @param stages Mask of shader stages that read this range.
   */
  struct PushConstantRange
  {
    u32 offset;
    u32 size;
    EShaderStage stages;
  };

  /**
   * @brief Full description of a graphics pipeline state object.
   * @param vertex_shader Vertex stage SPIR-V module handle.
   * @param fragment_shader Fragment stage SPIR-V module handle.
   * @param depth_target_format Format of the depth attachment.
   * @param color_target_formats Formats of the color attachments.
   * @param enable_depth_test Whether depth testing is enabled.
   * @param cull_mode Triangle face culling mode.
   * @param blend_mode Fragment color blending mode.
   * @param polygon_mode Rasterization fill mode (fill, line, point).
   * @param primitive_type Assembly primitive topology.
   * @param binding_layouts Descriptor set layouts used by the pipeline.
   * @param vertex_bindings Vertex buffer binding descriptions.
   * @param vertex_attributes Vertex attribute layout.
   * @param push_constant_ranges Push constant ranges declared by the pipeline layout.
   */
  struct GraphicsPipelineDesc
  {
    Shader vertex_shader;
    Shader fragment_shader;

    EFormat depth_target_format{EFormat::Undefined};
    Span<const EFormat> color_target_formats{};

    bool enable_depth_test{true};
    ECullMode cull_mode{ECullMode::Back};
    EBlendMode blend_mode{EBlendMode::Alpha};
    EPolygonMode polygon_mode{EPolygonMode::Fill};
    EPrimitiveType primitive_type{EPrimitiveType::TriangleList};

    Span<const BindingLayout> binding_layouts;
    Span<const VertexInputBinding> vertex_bindings;
    Span<const VertexInputAttribute> vertex_attributes;
    Span<const PushConstantRange> push_constant_ranges;
  };

  /**
   * @brief Description of a compute pipeline state object.
   * @param compute_shader Compute stage SPIR-V module handle.
   * @param binding_layouts Descriptor set layouts used by the pipeline.
   */
  struct ComputePipelineDesc
  {
    Shader compute_shader;

    Span<const BindingLayout> binding_layouts;
    Span<const PushConstantRange> push_constant_ranges;
  };

  /**
   * @brief Color attachment configuration for a render pass slice or clear/load/store ops.
   * @param texture Color attachment image.
   * @param resolve_target Multisample resolve destination; unused if not resolving.
   * @param clear_color RGBA clear values when clearing.
   * @param load_op_clear Non-zero to clear on load; zero to load existing contents.
   * @param store_op_store Non-zero to store results; zero for dont-care.
   */
  struct ColorAttachment
  {
    Image texture;
    Image resolve_target;
    f32 clear_color[4];
    u8 load_op_clear;  // TRUE = CLEAR, FALSE = LOAD
    u8 store_op_store; // TRUE = STORE, FALSE = DONT_CARE
  };

  /**
   * @brief Depth attachment configuration for a render pass slice.
   * @param texture Depth (or depth-stencil) attachment image.
   * @param clear_depth Depth clear value when clearing.
   * @param load_op_clear Non-zero to clear on load; zero to load existing contents.
   * @param store_op_store Non-zero to store results; zero for dont-care.
   */
  struct DepthAttachment
  {
    Image texture;
    f32 clear_depth;
    u8 load_op_clear;
    u8 store_op_store;
  };

  /**
   * @brief Information for beginning a dynamic rendering pass.
   * @param width Width of the render area.
   * @param height Height of the render area.
   * @param color_attachments Color attachments to render to.
   * @param depth_attachment Depth attachment to render to (optional).
   */
  struct RenderingInfo
  {
    u32 width;
    u32 height;
    Span<const ColorAttachment> color_attachments;
    const DepthAttachment *depth_attachment;
  };

  /**
   * @brief Image layout / access transition for pipeline barriers.
   * @param image Image whose state is transitioning.
   * @param old_state Resource state before the barrier.
   * @param new_state Resource state after the barrier.
   */
  struct ImageBarrier
  {
    Image image;
    EResourceState old_state;
    EResourceState new_state;
    u32 base_mip{0};
    u32 mip_count{~0u};
    u32 base_layer{0};
    u32 layer_count{~0u};
  };

  /**
   * @brief Buffer layout / access transition for pipeline barriers.
   * @param buffer Buffer whose state is transitioning.
   * @param old_state Resource state before the barrier.
   * @param new_state Resource state after the barrier.
   */
  struct BufferBarrier
  {
    Buffer buffer;
    EResourceState old_state;
    EResourceState new_state;
    u64 offset{0};
    u64 size{~0ull};
  };

  /**
   * @brief Returns true if the format is a depth or depth-stencil format.
   * @param format Format to test.
   */
  [[nodiscard]] inline auto is_depth_format(EFormat format) -> bool
  {
    return (format == EFormat::D16Unorm || format == EFormat::D16UnormS8Uint || format == EFormat::D24UnormS8Uint ||
            format == EFormat::D32Sfloat || format == EFormat::D32SfloatS8Uint);
  }

  /**
   * @brief Returns true if the format is a block-compressed (BC) format.
   * @param format Format to test.
   */
  [[nodiscard]] inline auto is_compressed_format(EFormat format) -> bool
  {
    switch (format)
    {
    case EFormat::Bc1RgbUnormBlock:
    case EFormat::Bc1RgbSrgbBlock:
    case EFormat::Bc1RgbaUnormBlock:
    case EFormat::Bc1RgbaSrgbBlock:
    case EFormat::Bc2UnormBlock:
    case EFormat::Bc2SrgbBlock:
    case EFormat::Bc3UnormBlock:
    case EFormat::Bc3SrgbBlock:
    case EFormat::Bc5UnormBlock:
    case EFormat::Bc5SnormBlock:
      return true;
    default:
      return false;
    }
  }

  /**
   * @brief Returns bytes per uncompressed texel (0 for compressed or undefined formats).
   * @param format Format to query.
   */
  [[nodiscard]] inline auto get_format_byte_size(EFormat format) -> u32
  {
    switch (format)
    {
    case EFormat::R8Unorm:
      return 1;

    case EFormat::R8G8B8A8Unorm:
    case EFormat::R8G8B8A8Srgb:
    case EFormat::B8G8R8A8Srgb:
    case EFormat::B8G8R8A8Unorm:
      return 4;

    case EFormat::R32Uint:
    case EFormat::R32Float:
      return 4;
    case EFormat::R32G32Float:
      return 8;
    case EFormat::R32G32B32Float:
      return 12;
    case EFormat::R32G32B32A32Float:
      return 16;

    case EFormat::D16Unorm:
      return 2;
    case EFormat::D16UnormS8Uint:
      return 3;
    case EFormat::D24UnormS8Uint:
      return 4;
    case EFormat::D32Sfloat:
      return 4;
    case EFormat::D32SfloatS8Uint:
      return 5;

    case EFormat::Bc1RgbUnormBlock:
    case EFormat::Bc1RgbSrgbBlock:
    case EFormat::Bc1RgbaUnormBlock:
    case EFormat::Bc1RgbaSrgbBlock:
    case EFormat::Bc2UnormBlock:
    case EFormat::Bc2SrgbBlock:
    case EFormat::Bc3UnormBlock:
    case EFormat::Bc3SrgbBlock:
    case EFormat::Bc5UnormBlock:
    case EFormat::Bc5SnormBlock:
      return 0;

    case EFormat::Undefined:
    default:
      return 0;
    }
  }

  /**
   * @brief Returns compressed block size in bytes (8 or 16 for BC formats; 0 if not compressed).
   * @param format Format to query.
   */
  [[nodiscard]] inline auto get_compressed_format_block_size(EFormat format) -> u32
  {
    if (!is_compressed_format(format))
      return 0;

    switch (format)
    {
    case EFormat::Bc1RgbUnormBlock:
    case EFormat::Bc1RgbaUnormBlock:
    case EFormat::Bc1RgbSrgbBlock:
    case EFormat::Bc1RgbaSrgbBlock:
      return 8;

    default:
      return 16;
    }
  }
}
