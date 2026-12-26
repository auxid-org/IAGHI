// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

module;

#include <concepts>
#include <cstdint>
#include <functional>
#include <type_traits>
#include <utility>

#include <auxid/macros.hpp>
#include <auxid/validator.hpp>

export module iaghi.backend;

import auxid;
export import iaghi.types;

AU_PROFILE(trusted, "only the backends and gpu.hpp use the pointers in these structs, and only during one call");

export namespace iaghi::backend
{
  using namespace au;

  // What the backends work with. The device in front of them turns ids into these handles.

  // They are the addresses of what a backend keeps, as numbers, so that nobody else can follow them. 0 is none.

  enum class Device : std::uintptr_t {};
  enum class Buffer : std::uintptr_t {};
  enum class Image : std::uintptr_t {};
  enum class Sampler : std::uintptr_t {};
  enum class Shader : std::uintptr_t {};
  enum class Pipeline : std::uintptr_t {};
  enum class BindingLayout : std::uintptr_t {};
  enum class DescriptorTable : std::uintptr_t {};
  enum class CommandBuffer : std::uintptr_t {};

  template<typename Handle>
    requires std::is_enum_v<Handle>
  [[nodiscard]] constexpr auto is_null(Handle handle) -> bool
  {
    return handle == Handle{};
  }

  // The way back is a reinterpret_cast.
  template<typename Handle>
    requires std::is_enum_v<Handle>
  [[nodiscard]] auto to_handle(const void *address) -> Handle
  {
    return static_cast<Handle>(reinterpret_cast<std::uintptr_t>(address));
  }

  // What a backend keeps behind a handle, until drop().
  template<typename T> [[nodiscard]] auto keep(T value) -> T *
  {
    return make_box<T>(std::move(value)).release();
  }

  template<typename T> AU_NEEDS_TRUSTED("it is from keep(), and nobody uses it any more") auto drop(T *kept) -> void
  {
    const Box<T> owner(kept);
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
  struct AU_LIFETIME(a) InitInfo
  {
    const char *AU_IN(a) app_name;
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
  struct AU_LIFETIME(a) BufferDesc
  {
    u64 size_bytes;
    BufferUsage usage;
    u8 cpu_visible;
    const char *AU_IN(a) debug_name;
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
  struct AU_LIFETIME(a) ImageDesc
  {
    u32 width{1};
    u32 height{1};
    u32 depth{1};
    u32 mip_levels{1};
    Format format{};
    u32 array_layers{1};
    ImageType type{ImageType::Image2D};
    ImageUsage usage{ImageUsage::Sampled | ImageUsage::TransferDst | ImageUsage::TransferSrc};
    const char *AU_IN(a) debug_name;
  };

  /**
   * @brief Parameters for creating a sampler state object.
   * @param linear_filter Non-zero for linear filtering; zero for nearest.
   * @param repeat_uv Non-zero to repeat UVs; zero for clamp-to-edge.
   * @param debug_name Optional debug label for tools and validation layers.
   */
  struct AU_LIFETIME(a) SamplerDesc
  {
    u8 linear_filter; // TRUE = Linear, FALSE = Nearest
    u8 repeat_uv;     // TRUE = Repeat, FALSE = Clamp to Edge
    const char *AU_IN(a) debug_name;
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
  struct AU_LIFETIME(a) GraphicsPipelineDesc
  {
    Shader vertex_shader;
    Shader fragment_shader;

    Format depth_target_format{Format::Undefined};
    Span<const Format> AU_IN(a) color_target_formats{};

    bool enable_depth_test{true};
    CullMode cull_mode{CullMode::Back};
    BlendMode blend_mode{BlendMode::Alpha};
    PolygonMode polygon_mode{PolygonMode::Fill};
    PrimitiveType primitive_type{PrimitiveType::TriangleList};

    Span<const BindingLayout> AU_IN(a) binding_layouts;
    Span<const VertexBinding> AU_IN(a) vertex_bindings;
    Span<const VertexAttribute> AU_IN(a) vertex_attributes;
    Span<const PushConstantRange> AU_IN(a) push_constant_ranges;
  };

  /**
   * @brief Description of a compute pipeline state object.
   * @param compute_shader Compute stage SPIR-V module handle.
   * @param binding_layouts Descriptor set layouts used by the pipeline.
   */
  struct AU_LIFETIME(a) ComputePipelineDesc
  {
    Shader compute_shader;

    Span<const BindingLayout> AU_IN(a) binding_layouts;
    Span<const PushConstantRange> AU_IN(a) push_constant_ranges;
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
  struct AU_LIFETIME(a) RenderingInfo
  {
    u32 width;
    u32 height;
    Span<const ColorAttachment> AU_IN(a) color_attachments;
    const DepthAttachment *AU_IN(a) depth_attachment;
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
    ResourceState old_state;
    ResourceState new_state;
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
    ResourceState old_state;
    ResourceState new_state;
    u64 offset{0};
    u64 size{~0ull};
  };

  template<typename BackendT>
  concept IAGHI_BACKEND = requires() {
    { BackendT::create_device(std::declval<const InitInfo &>()) } -> std::same_as<Result<Device>>;
    {
      BackendT::create_device_async(std::declval<const InitInfo &>(),
                                    std::declval<std::function<void(Result<Device>)>>())
    } -> std::same_as<void>;
    { BackendT::destroy_device(std::declval<Device>()) } -> std::same_as<void>;

    {
      BackendT::create_buffers(std::declval<Device>(), std::declval<Span<const BufferDesc>>(),
                               std::declval<Span<Buffer *const>>())
    } -> std::same_as<Result<void>>;
    { BackendT::destroy_buffers(std::declval<Device>(), std::declval<Span<const Buffer>>()) } -> std::same_as<void>;
    // False if the CPU cannot write into the buffer, and it needs a copy on the GPU.
    {
      BackendT::write_buffer(std::declval<Device>(), std::declval<Buffer>(), std::declval<u64>(),
                             std::declval<Span<const u8>>())
    } -> std::same_as<Result<bool>>;
    {
      BackendT::read_buffer(std::declval<Device>(), std::declval<Buffer>(), std::declval<u64>(),
                            std::declval<Span<u8>>())
    } -> std::same_as<Result<void>>;
    { BackendT::HAS_PUSH_CONSTANTS } -> std::convertible_to<bool>;

    {
      BackendT::create_images(std::declval<Device>(), std::declval<Span<const ImageDesc>>(),
                              std::declval<Span<Image *const>>())
    } -> std::same_as<Result<void>>;
    { BackendT::destroy_images(std::declval<Device>(), std::declval<Span<const Image>>()) } -> std::same_as<void>;
    {
      BackendT::upload_image_data(std::declval<Device>(), std::declval<Span<const Image>>(),
                                  std::declval<Span<const u8 *const>>(), std::declval<bool>())
    } -> std::same_as<Result<void>>;

    {
      BackendT::create_samplers(std::declval<Device>(), std::declval<Span<const SamplerDesc>>(),
                                std::declval<Span<Sampler *const>>())
    } -> std::same_as<Result<void>>;
    { BackendT::destroy_samplers(std::declval<Device>(), std::declval<Span<const Sampler>>()) } -> std::same_as<void>;

    {
      BackendT::create_binding_layouts(std::declval<Device>(),
                                       std::declval<Span<const Span<const BindingLayoutEntry>>>(),
                                       std::declval<Span<BindingLayout *const>>())
    } -> std::same_as<Result<void>>;
    {
      BackendT::destroy_binding_layouts(std::declval<Device>(), std::declval<Span<const BindingLayout>>())
    } -> std::same_as<void>;

    {
      BackendT::create_descriptor_tables(std::declval<Device>(), std::declval<bool>(), std::declval<BindingLayout>(),
                                         std::declval<Span<DescriptorTable *const>>())
    } -> std::same_as<Result<void>>;
    {
      BackendT::destroy_descriptor_table(std::declval<Device>(), std::declval<DescriptorTable>())
    } -> std::same_as<void>;
    {
      BackendT::update_descriptor_tables(std::declval<Device>(), std::declval<Span<const DescriptorUpdate>>())
    } -> std::same_as<void>;

    {
      BackendT::create_shader(std::declval<Device>(), std::declval<const void *>(), std::declval<usize>(),
                              std::declval<ShaderStage>())
    } -> std::same_as<Result<Shader>>;
    {
      BackendT::create_shader_from_wgsl(std::declval<Device>(), std::declval<StringView>(),
                                        std::declval<ShaderStage>(), std::declval<const char *>())
    } -> std::same_as<Result<Shader>>;
    { BackendT::destroy_shaders(std::declval<Device>(), std::declval<Span<const Shader>>()) } -> std::same_as<void>;

    {
      BackendT::create_graphics_pipeline(std::declval<Device>(), std::declval<const GraphicsPipelineDesc &>())
    } -> std::same_as<Result<Pipeline>>;

    {
      BackendT::create_compute_pipeline(std::declval<Device>(), std::declval<const ComputePipelineDesc &>())
    } -> std::same_as<Result<Pipeline>>;

    { BackendT::destroy_pipeline(std::declval<Device>(), std::declval<Pipeline>()) } -> std::same_as<void>;

    {
      BackendT::resize_swapchain(std::declval<Device>(), std::declval<u32>(), std::declval<u32>())
    } -> std::same_as<Result<void>>;
    { BackendT::get_swapchain_format(std::declval<Device>()) } -> std::same_as<Format>;
    { BackendT::get_swapchain_depth_format(std::declval<Device>()) } -> std::same_as<Format>;
    {
      BackendT::get_swapchain_extent(std::declval<Device>(), std::declval<u32 &>(), std::declval<u32 &>())
    } -> std::same_as<void>;
    { BackendT::get_swapchain_image_count(std::declval<Device>()) } -> std::same_as<u32>;

    // Null if there is nothing to draw on for now.
    { BackendT::begin_frame(std::declval<Device>()) } -> std::same_as<Result<CommandBuffer>>;
    { BackendT::end_frame(std::declval<Device>()) } -> std::same_as<Result<void>>;
    { BackendT::get_active_frame_index(std::declval<Device>()) } -> std::same_as<u32>;

    { BackendT::copy_backbuffer_to_cpu(std::declval<Device>(), std::declval<Span<u8>>()) } -> std::same_as<Result<void>>;

    { BackendT::wait_idle(std::declval<Device>()) } -> std::same_as<void>;

    {
      BackendT::execute_single_time_commands(std::declval<Device>(),
                                             std::declval<const std::function<void(CommandBuffer)> &>())
    } -> std::same_as<Result<void>>;

    {
      BackendT::cmd_copy_buffer(std::declval<CommandBuffer>(), std::declval<Buffer>(), std::declval<Buffer>(),
                                std::declval<u64>(), std::declval<u64>(), std::declval<u64>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_bind_vertex_buffers(std::declval<CommandBuffer>(), std::declval<u32>(),
                                        std::declval<Span<const Buffer>>(), std::declval<Span<const u64>>())
    } -> std::same_as<void>;
    {
      BackendT::cmd_bind_index_buffer(std::declval<CommandBuffer>(), std::declval<Buffer>(), std::declval<u64>(),
                                      std::declval<bool>())
    } -> std::same_as<void>;

    { BackendT::cmd_begin_pipeline(std::declval<CommandBuffer>(), std::declval<Pipeline>()) } -> std::same_as<void>;
    { BackendT::cmd_end_pipeline(std::declval<CommandBuffer>(), std::declval<Pipeline>()) } -> std::same_as<void>;

    {
      BackendT::cmd_begin_rendering(std::declval<Device>(), std::declval<CommandBuffer>(),
                                    std::declval<const RenderingInfo &>())
    } -> std::same_as<void>;
    { BackendT::cmd_end_rendering(std::declval<CommandBuffer>()) } -> std::same_as<void>;

    {
      BackendT::cmd_push_constants(std::declval<CommandBuffer>(), std::declval<Pipeline>(), std::declval<u32>(),
                                   std::declval<u32>(), std::declval<const void *>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_bind_frame_bound_descriptor_table(std::declval<CommandBuffer>(), std::declval<u32>(),
                                                      std::declval<Pipeline>(), std::declval<DescriptorTable>())
    } -> std::same_as<void>;
    {
      BackendT::cmd_bind_descriptor_table(std::declval<CommandBuffer>(), std::declval<u32>(), std::declval<Pipeline>(),
                                          std::declval<DescriptorTable>(), std::declval<Span<const u32>>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_set_viewport(std::declval<CommandBuffer>(), std::declval<f32>(), std::declval<f32>(),
                                 std::declval<f32>(), std::declval<f32>())
    } -> std::same_as<void>;
    {
      BackendT::cmd_set_scissor(std::declval<CommandBuffer>(), std::declval<i32>(), std::declval<i32>(),
                                std::declval<i32>(), std::declval<i32>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_draw(std::declval<CommandBuffer>(), std::declval<u32>(), std::declval<u32>(), std::declval<u32>(),
                         std::declval<u32>())
    } -> std::same_as<void>;
    {
      BackendT::cmd_draw_indexed(std::declval<CommandBuffer>(), std::declval<u32>(), std::declval<u32>(),
                                 std::declval<u32>(), std::declval<u32>(), std::declval<u32>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_draw_indirect(std::declval<CommandBuffer>(), std::declval<Buffer>(), std::declval<u64>(),
                                  std::declval<u32>(), std::declval<u32>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_draw_indexed_indirect(std::declval<CommandBuffer>(), std::declval<Buffer>(), std::declval<u64>(),
                                          std::declval<u32>(), std::declval<u32>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_dispatch(std::declval<CommandBuffer>(), std::declval<u32>(), std::declval<u32>(),
                             std::declval<u32>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_pipeline_barrier(std::declval<CommandBuffer>(), std::declval<Span<const BufferBarrier>>(),
                                     std::declval<Span<const ImageBarrier>>())
    } -> std::same_as<void>;
  };
} // namespace iaghi::backend
