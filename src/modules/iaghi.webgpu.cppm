// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

// IAGHI: WebGPU backend (library-internal module).
module;

#include <functional>

#include <webgpu/webgpu.h>

#include <auxid/macros.hpp>
#include <auxid/validator.hpp>

export module iaghi.webgpu;

import auxid;
import iaghi.backend;
export import iaghi.types;

AU_PROFILE(trusted, "it calls the C functions of WebGPU, and only Device and Commands use it, which check first");

export namespace iaghi::backend
{
  inline constexpr u32 WEBGPU_NUM_FRAMES_BUFFERED = 3;

  class WebGPUDevice;
  class WebGPUBuffer;
  class WebGPUImage;
  class WebGPUPipelineBase;
  struct WebGPUDescriptorTable;

  class WebGPUBackend
  {
public:
    static constexpr bool HAS_PUSH_CONSTANTS = false;

    static auto create_device(const InitInfo &init_info) -> Result<Device>;
    static auto create_device_async(const InitInfo &init_info, std::function<void(Result<Device>)> on_complete) -> void;
    static auto destroy_device(Device device) -> void;

    static auto create_buffers(Device device, Span<const BufferDesc> descs, Span<Buffer *const> out_handles)
        -> Result<void>;
    static auto destroy_buffers(Device device, Span<const Buffer> handles) -> void;
    static auto write_buffer(Device device, Buffer buffer, u64 offset, Span<const u8> bytes) -> Result<bool>;
    static auto read_buffer(Device device, Buffer buffer, u64 offset, Span<u8> out) -> Result<void>;

    static auto create_images(Device device, Span<const ImageDesc> descs, Span<Image *const> out_handles)
        -> Result<void>;
    static auto destroy_images(Device device, Span<const Image> handles) -> void;
    static auto upload_image_data(Device device, Span<const Image> handles, Span<const u8 *const> image_data,
                                  bool generate_mip_maps) -> Result<void>;

    static auto create_samplers(Device device, Span<const SamplerDesc> descs, Span<Sampler *const> out_handles)
        -> Result<void>;
    static auto destroy_samplers(Device device, Span<const Sampler> handles) -> void;

    static auto create_binding_layouts(Device device, Span<const Span<const BindingLayoutEntry>> entry_sets,
                                       Span<BindingLayout *const> out_layouts) -> Result<void>;
    static auto destroy_binding_layouts(Device device, Span<const BindingLayout> layouts) -> void;

    static auto create_descriptor_tables(Device device, bool is_frame_bound, BindingLayout layout,
                                         Span<DescriptorTable *const> out_tables) -> Result<void>;
    static auto destroy_descriptor_table(Device device, DescriptorTable table) -> void;
    static auto update_descriptor_tables(Device device, Span<const DescriptorUpdate> updates) -> void;

    static auto create_shader(Device device, const void *spirv_code, usize size, ShaderStage stage) -> Result<Shader>;
    static auto create_shader_from_wgsl(Device device, StringView wgsl_code, ShaderStage stage,
                                        const char *entry_point = "main") -> Result<Shader>;
    static auto destroy_shaders(Device device, Span<const Shader> shaders) -> void;

    static auto create_graphics_pipeline(Device device, const GraphicsPipelineDesc &desc) -> Result<Pipeline>;
    static auto create_compute_pipeline(Device device, const ComputePipelineDesc &desc) -> Result<Pipeline>;
    static auto destroy_pipeline(Device device, Pipeline pipeline) -> void;

    static auto resize_swapchain(Device device, u32 width, u32 height) -> Result<void>;
    static auto get_swapchain_format(Device device) -> Format;
    static auto get_swapchain_depth_format(Device device) -> Format;
    static auto get_swapchain_extent(Device device, u32 &width, u32 &height) -> void;
    static auto get_swapchain_image_count(Device device) -> u32;

    static auto begin_frame(Device device) -> Result<CommandBuffer>;
    static auto end_frame(Device device) -> Result<void>;
    static auto get_active_frame_index(Device device) -> u32;

    static auto copy_backbuffer_to_cpu(Device device, Span<u8> out_data) -> Result<void>;

    static auto wait_idle(Device device) -> void;

    static auto execute_single_time_commands(Device device, const std::function<void(CommandBuffer)> &commands_callback)
        -> Result<void>;

    static auto cmd_copy_buffer(CommandBuffer cmd, Buffer src, Buffer dst, u64 size, u64 src_offset = 0,
                                u64 dst_offset = 0) -> void;

    static auto cmd_bind_vertex_buffers(CommandBuffer cmd, u32 first_binding, Span<const Buffer> buffers,
                                        Span<const u64> offsets) -> void;
    static auto cmd_bind_index_buffer(CommandBuffer cmd, Buffer buffer, u64 offset, bool use_32_bit_indices) -> void;

    static auto cmd_begin_pipeline(CommandBuffer cmd, Pipeline pipeline) -> void;
    static auto cmd_end_pipeline(CommandBuffer cmd, Pipeline pipeline) -> void;

    static auto cmd_begin_rendering(Device device, CommandBuffer cmd, const RenderingInfo &info) -> void;
    static auto cmd_end_rendering(CommandBuffer cmd) -> void;

    static auto cmd_push_constants(CommandBuffer cmd, Pipeline pipeline, u32 offset, u32 size, const void *data)
        -> void;

    static auto cmd_bind_frame_bound_descriptor_table(CommandBuffer cmd, u32 set_index, Pipeline pipeline,
                                                      DescriptorTable table) -> void;
    static auto cmd_bind_descriptor_table(CommandBuffer cmd, u32 set_index, Pipeline pipeline, DescriptorTable table,
                                          Span<const u32> offsets) -> void;

    static auto cmd_set_viewport(CommandBuffer cmd, f32 x, f32 y, f32 w, f32 h) -> void;
    static auto cmd_set_scissor(CommandBuffer cmd, i32 x, i32 y, i32 w, i32 h) -> void;

    static auto cmd_draw(CommandBuffer cmd, u32 vertex_count, u32 instance_count, u32 first_vertex, u32 first_instance)
        -> void;
    static auto cmd_draw_indexed(CommandBuffer cmd, u32 index_count, u32 instance_count, u32 first_index,
                                 u32 first_vertex, u32 first_instance) -> void;
    static auto cmd_draw_indirect(CommandBuffer cmd, Buffer indirect_buffer, u64 offset, u32 draw_count, u32 stride)
        -> void;
    static auto cmd_draw_indexed_indirect(CommandBuffer cmd, Buffer indirect_buffer, u64 offset, u32 draw_count,
                                          u32 stride) -> void;
    static auto cmd_dispatch(CommandBuffer cmd, u32 group_count_x, u32 group_count_y, u32 group_count_z) -> void;

    static auto cmd_pipeline_barrier(CommandBuffer cmd, Span<const BufferBarrier> buffer_barriers,
                                     Span<const ImageBarrier> image_barriers) -> void;

public:
    static auto is_wgpu_depth_format(WGPUTextureFormat format) -> bool;
    static auto is_wgpu_depth_stencil_format(WGPUTextureFormat format) -> bool;
    static auto map_format_enum_to_wgpu(Format format) -> WGPUTextureFormat;
    static auto map_wgpu_to_format_enum(WGPUTextureFormat format) -> Format;
    static auto map_vertex_format_enum_to_wgpu(Format format) -> WGPUVertexFormat;
    static auto map_shader_stage_enum_to_wgpu(ShaderStage stage) -> WGPUShaderStage;
    static auto map_buffer_usage_enum_to_wgpu(u32 usage_flags) -> WGPUBufferUsage;
    static auto map_input_rate_enum_to_wgpu(InputRate rate) -> WGPUVertexStepMode;
    static auto map_cull_mode_to_wgpu(CullMode mode) -> WGPUCullMode;
    static auto map_primitive_type_to_wgpu(PrimitiveType type) -> WGPUPrimitiveTopology;
    static auto map_blend_mode_to_wgpu(BlendMode mode, WGPUBlendState &out_state) -> bool;
  };

  class AU_TRUSTED("it owns what it points to, or belongs to the device") WebGPUImage
  {
public:
    static auto create(WGPUDevice device, WGPUTextureFormat format, WGPUExtent3D extent, WGPUTextureUsage usage,
                       ImageType type = ImageType::Image2D, u32 layer_count = 1, u32 mip_level_count = 1,
                       const char *debug_name = nullptr) -> Result<WebGPUImage>;
    auto destroy() -> void;

    [[nodiscard]] auto get_handle() const -> WGPUTexture
    {
      return m_handle;
    }

    [[nodiscard]] auto get_view() const -> WGPUTextureView
    {
      return m_view;
    }

    [[nodiscard]] auto get_format() const -> WGPUTextureFormat
    {
      return m_format;
    }

    [[nodiscard]] auto get_format_enum() const -> Format
    {
      return m_format_enum;
    }

    [[nodiscard]] auto get_extent() const -> WGPUExtent3D
    {
      return m_extent;
    }

    [[nodiscard]] auto get_layer_count() const -> u32
    {
      return m_layer_count;
    }

    [[nodiscard]] auto get_mip_level_count() const -> u32
    {
      return m_mip_level_count;
    }

    [[nodiscard]] auto get_type() const -> ImageType
    {
      return m_type;
    }

private:
    WGPUTexture m_handle{nullptr};
    WGPUTextureView m_view{nullptr};
    WGPUTextureFormat m_format{WGPUTextureFormat_Undefined};
    Format m_format_enum{Format::Undefined};
    WGPUExtent3D m_extent{};
    u32 m_layer_count{1};
    u32 m_mip_level_count{1};
    ImageType m_type{ImageType::Image2D};
  };

  class AU_TRUSTED("it owns what it points to, or belongs to the device") WebGPUSwapchain
  {
public:
    static auto create(WebGPUDevice &device, u32 width, u32 height) -> Result<WebGPUSwapchain>;
    auto destroy(WebGPUDevice &device) -> void;

    auto recreate(WebGPUDevice &device, u32 width, u32 height) -> Result<void>;
    auto acquire_next(WebGPUDevice &device) -> Result<bool>;
    auto present(WebGPUDevice &device) -> void;

    [[nodiscard]] auto get_width() const -> u32
    {
      return m_width;
    }

    [[nodiscard]] auto get_height() const -> u32
    {
      return m_height;
    }

    [[nodiscard]] auto get_color_format() const -> WGPUTextureFormat
    {
      return m_format;
    }

    [[nodiscard]] auto get_depth_format() const -> WGPUTextureFormat
    {
      return m_depth_format;
    }

    [[nodiscard]] auto get_backbuffer_image_count() const -> u32
    {
      return m_buffer_count;
    }

    [[nodiscard]] auto get_current_frame_index() const -> u32
    {
      return m_current_frame_index;
    }

    [[nodiscard]] auto get_backbuffer_view() const -> WGPUTextureView;
    [[nodiscard]] auto get_backbuffer_texture() const -> WGPUTexture;
    [[nodiscard]] auto get_depth_view() const -> WGPUTextureView
    {
      return m_depth_image.get_view();
    }

private:
    auto release_acquired_texture() -> void;

    u32 m_width{1};
    u32 m_height{1};
    // m_format is what pipelines render to. For a surface it is the sRGB view of m_surface_format
    // (canvases only offer non-sRGB storage formats), matching the sRGB swapchain the Vulkan backend picks.
    WGPUTextureFormat m_format{WGPUTextureFormat_BGRA8Unorm};
    WGPUTextureFormat m_surface_format{WGPUTextureFormat_BGRA8Unorm};
    WGPUTextureFormat m_depth_format{WGPUTextureFormat_Depth32Float};
    WGPUTextureUsage m_surface_usage{WGPUTextureUsage_RenderAttachment};
    u32 m_buffer_count{WEBGPU_NUM_FRAMES_BUFFERED};
    u32 m_current_frame_index{0};

    WGPUSurfaceTexture m_current_surface_texture{};
    WGPUTextureView m_current_surface_view{nullptr};
    bool m_has_acquired_texture{false};

    WebGPUImage m_offscreen_color_image{};
    WebGPUImage m_depth_image{};

    friend class WebGPUDevice;
    friend class WebGPUBackend;
  };

  struct AU_TRUSTED("it owns what it points to, or belongs to the device") WebGPUCommandBuffer
  {
    WebGPUDevice *device{nullptr};
    WGPUCommandEncoder encoder{nullptr};
    WGPURenderPassEncoder render_pass{nullptr};
    WGPUComputePassEncoder compute_pass{nullptr};
    WebGPUPipelineBase *pending_graphics_pipeline{nullptr};
    WebGPUPipelineBase *active_pipeline{nullptr};

    auto reset(WebGPUDevice *dev, WGPUCommandEncoder enc) -> void;
    auto ensure_compute_pass_ended() -> void;
    auto ensure_render_pass_ended() -> void;
    auto finish_and_release() -> WGPUCommandBuffer;
  };

  class AU_TRUSTED("it owns what it points to, or belongs to the device") WebGPUDevice
  {
public:
    static auto create(const InitInfo &init_info) -> Result<WebGPUDevice *>;
    static auto create_async(const InitInfo &init_info, std::function<void(Result<Device>)> on_complete) -> void;
    auto destroy() -> void;

    auto wait_idle() -> void;
    auto execute_single_time_commands(const std::function<void(CommandBuffer)> &commands) -> Result<void>;
    auto generate_mipmaps(WGPUCommandEncoder encoder, WebGPUImage &image) -> Result<void>;

    auto track_descriptor_table(WebGPUDescriptorTable *table) -> void;
    auto untrack_descriptor_table(WebGPUDescriptorTable *table) -> void;

    // Wrap object creation in these so validation errors (bad WGSL, layout mismatches, ...) come back
    // as a failed Result. WebGPU never returns null for an invalid object, so a null check catches
    // nothing. The errors can only be awaited when the instance supports TimedWaitAny (on Emscripten:
    // link with -sASYNCIFY or -sJSPI); without it these do nothing and errors go to the log via the
    // uncaptured-error callback.
    auto push_error_scope() -> void;
    auto pop_error_scope(const char *what) -> Result<void>;

public:
    [[nodiscard]] auto get_instance() const -> WGPUInstance
    {
      return m_instance;
    }

    [[nodiscard]] auto get_surface() const -> WGPUSurface
    {
      return m_surface;
    }

    [[nodiscard]] auto get_adapter() const -> WGPUAdapter
    {
      return m_adapter;
    }

    [[nodiscard]] auto get_handle() const -> WGPUDevice
    {
      return m_device;
    }

    [[nodiscard]] auto get_queue() const -> WGPUQueue
    {
      return m_queue;
    }

    [[nodiscard]] auto get_swapchain() -> WebGPUSwapchain &
    {
      return m_swapchain;
    }

    [[nodiscard]] auto get_frame_command_buffer() -> WebGPUCommandBuffer &
    {
      return m_frame_cmd;
    }

    [[nodiscard]] auto supports_timed_wait() const -> bool
    {
      return m_supports_timed_wait;
    }

    [[nodiscard]] auto has_bc_compression() const -> bool
    {
      return m_has_bc_compression;
    }

    [[nodiscard]] auto get_min_uniform_buffer_offset_alignment() const -> u32
    {
      return m_limits.minUniformBufferOffsetAlignment ? m_limits.minUniformBufferOffsetAlignment : 256u;
    }

    [[nodiscard]] auto get_min_storage_buffer_offset_alignment() const -> u32
    {
      return m_limits.minStorageBufferOffsetAlignment ? m_limits.minStorageBufferOffsetAlignment : 256u;
    }

    [[nodiscard]] auto get_max_uniform_buffer_range() const -> u64
    {
      return m_limits.maxUniformBufferBindingSize ? m_limits.maxUniformBufferBindingSize : 65536ull;
    }

    [[nodiscard]] auto get_max_storage_buffer_range() const -> u64
    {
      return m_limits.maxStorageBufferBindingSize ? m_limits.maxStorageBufferBindingSize : (128ull * 1024ull * 1024ull);
    }

private:
    auto finalize_device(WGPUDevice device, u32 width, u32 height) -> Result<void>;
    auto get_or_create_mipmap_pipeline(WGPUTextureFormat format) -> Result<WGPURenderPipeline>;

    WGPUInstance m_instance{nullptr};
    WGPUSurface m_surface{nullptr};
    WGPUAdapter m_adapter{nullptr};
    WGPUDevice m_device{nullptr};
    WGPUQueue m_queue{nullptr};
    WGPULimits m_limits{};

    bool m_supports_timed_wait{false};
    bool m_has_bc_compression{false};
    bool m_validation_enabled{false};

    WebGPUSwapchain m_swapchain{};
    WebGPUCommandBuffer m_frame_cmd{};

    Vec<WebGPUDescriptorTable *> m_descriptor_tables{};

    // Cached mipmap blit resources
    WGPUShaderModule m_mipmap_shader{nullptr};
    WGPUSampler m_mipmap_sampler{nullptr};
    WGPUBindGroupLayout m_mipmap_bgl{nullptr};
    HashMap<u32, WGPURenderPipeline> m_mipmap_pipelines{};

    friend class WebGPUBackend;
    friend class WebGPUSwapchain;
    friend struct WebGPUAsyncInitContext;
  };

  class AU_TRUSTED("it owns what it points to, or belongs to the device") WebGPUBuffer
  {
public:
    explicit WebGPUBuffer(WebGPUDevice &device_ref) : m_device_ref(device_ref)
    {
    }

    static auto create(WebGPUDevice &device, u64 size, WGPUBufferUsage usage, bool is_dynamic, bool is_frame_bound,
                       bool host_visible, const char *debug_name = nullptr) -> Result<WebGPUBuffer>;

    auto destroy() -> void;

    auto write(u32 frame_index, u64 offset, Span<const u8> bytes) -> Result<bool>;
    auto read(u64 offset, Span<u8> out) -> Result<void>;

public:
    [[nodiscard]] auto get_device() -> WebGPUDevice &
    {
      return m_device_ref;
    }

    [[nodiscard]] auto get_handle() const -> WGPUBuffer
    {
      return m_handle;
    }

    [[nodiscard]] auto get_stride() const -> u64
    {
      return m_stride;
    }

    [[nodiscard]] auto is_dynamic() const -> bool
    {
      return m_is_dynamic;
    }

    [[nodiscard]] auto is_frame_bound() const -> bool
    {
      return m_is_frame_bound;
    }

    [[nodiscard]] auto get_unit_size() const -> u64
    {
      return m_unit_size;
    }

    [[nodiscard]] auto get_size() const -> u64
    {
      return m_size;
    }

    [[nodiscard]] auto get_unit_count() const -> u64
    {
      return m_stride ? (m_size / m_stride) : 0u;
    }

private:
    u64 m_size{0};
    u64 m_alloc_size{0};
    u64 m_stride{0};
    u64 m_unit_size{0};
    bool m_is_dynamic{false};
    bool m_is_frame_bound{false};
    bool m_host_visible{false};
    WGPUBuffer m_handle{nullptr};
    WebGPUDevice &m_device_ref;
    Vec<u8> m_cpu_shadow{};
  };

  struct AU_TRUSTED("it owns what it points to, or belongs to the device") WebGPUShaderModule
  {
    WGPUShaderModule handle{nullptr};
    ShaderStage stage{ShaderStage::Vertex};
    String entry_point{};

    static auto create_wgsl(WebGPUDevice &device, StringView wgsl_code, ShaderStage stage, const char *entry_point)
        -> Result<WebGPUShaderModule>;
    auto destroy() -> void;
  };

  struct AU_TRUSTED("it owns what it points to, or belongs to the device") WebGPUBindingLayout
  {
    WGPUBindGroupLayout handle{nullptr};
    Vec<BindingLayoutEntry> entries{};
    HashMap<u32, BindingLayoutEntry> binding_map{};

    static auto create(WebGPUDevice &device, Span<const BindingLayoutEntry> entries) -> Result<WebGPUBindingLayout>;
    auto destroy() -> void;
  };

  struct AU_TRUSTED("it owns what it points to, or belongs to the device") WebGPUDescriptorTable
  {
    struct BoundEntry
    {
      WebGPUBuffer *buffer{nullptr};
      u64 buffer_offset{0};
      u64 buffer_range{0};
      WebGPUImage *image{nullptr};
      WGPUSampler sampler{nullptr};
    };

    u32 handle_count{1};
    WGPUBindGroup handles[WEBGPU_NUM_FRAMES_BUFFERED]{};
    bool dirty[WEBGPU_NUM_FRAMES_BUFFERED]{};
    WebGPUBindingLayout *layout{nullptr};
    HashMap<u32, BoundEntry> bound_entries{};

    static auto create(WebGPUDevice &device, bool is_frame_bound, WebGPUBindingLayout *layout)
        -> Result<WebGPUDescriptorTable>;
    auto destroy() -> void;
    auto ensure_bind_group(WebGPUDevice &device, u32 frame_index) -> WGPUBindGroup;
  };

  class WebGPUPipelineBase
  {
public:
    virtual ~WebGPUPipelineBase() = default;
    [[nodiscard]] virtual auto is_compute() const -> bool = 0;
    [[nodiscard]] virtual auto get_device() const -> WebGPUDevice * = 0;
    virtual auto destroy() -> void = 0;
  };

  class AU_TRUSTED("it owns what it points to, or belongs to the device") WebGPUGraphicsPipeline : public WebGPUPipelineBase
  {
public:
    static auto create(WebGPUDevice &device, const GraphicsPipelineDesc &desc) -> Result<WebGPUGraphicsPipeline *>;
    auto destroy() -> void override;

    [[nodiscard]] auto is_compute() const -> bool override
    {
      return false;
    }

    [[nodiscard]] auto get_device() const -> WebGPUDevice * override
    {
      return m_device;
    }

    [[nodiscard]] auto get_handle() const -> WGPURenderPipeline
    {
      return m_handle;
    }

private:
    WebGPUDevice *m_device{nullptr};
    WGPURenderPipeline m_handle{nullptr};
    WGPUPipelineLayout m_layout{nullptr};
  };

  class AU_TRUSTED("it owns what it points to, or belongs to the device") WebGPUComputePipeline : public WebGPUPipelineBase
  {
public:
    static auto create(WebGPUDevice &device, const ComputePipelineDesc &desc) -> Result<WebGPUComputePipeline *>;
    auto destroy() -> void override;

    [[nodiscard]] auto is_compute() const -> bool override
    {
      return true;
    }

    [[nodiscard]] auto get_device() const -> WebGPUDevice * override
    {
      return m_device;
    }

    [[nodiscard]] auto get_handle() const -> WGPUComputePipeline
    {
      return m_handle;
    }

private:
    WebGPUDevice *m_device{nullptr};
    WGPUComputePipeline m_handle{nullptr};
    WGPUPipelineLayout m_layout{nullptr};
  };

  static_assert(IAGHI_BACKEND<WebGPUBackend>, "Each backend must satisfy the IAGHI_BACKEND concept");
} // namespace iaghi::backend
