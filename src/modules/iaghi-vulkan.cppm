// IAGHI: Vulkan backend (library-internal module).
module;

#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 0

#include <functional>

#include <volk.h>
#include <vk_mem_alloc.h>

#include <auxid/macros.hpp>

import auxid;
export import iaghi.definitions;

#include "../internal/vulkan_macros.hpp"

export module iaghi.vulkan;

export namespace ghi
{
  inline constexpr u32 NUM_FRAMES_BUFFERED = 3;

  inline constexpr u32 VULKAN_API_VERSION = VK_MAKE_VERSION(1, 3, 0);

  class VulkanBackend
  {
public:
    static auto create_device(const InitInfo &init_info) -> Result<Device>;
    static auto destroy_device(Device device) -> void;

    static auto create_buffers(Device device, Span<const BufferDesc> descs, Span<Buffer *const> out_handles)
        -> Result<void>;
    static auto destroy_buffers(Device device, Span<const Buffer> handles) -> void;
    static auto map_frame_bound_buffer(Device device, Buffer buffer) -> void *;
    static auto map_buffer(Device device, Buffer buffer) -> void *;
    static auto unmap_buffer(Device device, Buffer buffer) -> void;
    static auto invalidate_buffer(Device device, Buffer buffer) -> void;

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
    static auto update_descriptor_tables(Device device, Span<const DescriptorUpdate> updates) -> void;

    static auto create_shader(Device device, const void *spirv_code, usize size, EShaderStage stage) -> Result<Shader>;
    static auto destroy_shaders(Device device, Span<const Shader> shaders) -> void;

    static auto create_graphics_pipeline(Device device, const GraphicsPipelineDesc &desc) -> Result<Pipeline>;
    static auto create_compute_pipeline(Device device, const ComputePipelineDesc &desc) -> Result<Pipeline>;
    static auto destroy_pipeline(Device device, Pipeline pipeline) -> void;

    static auto resize_swapchain(Device device, u32 width, u32 height) -> Result<void>;
    static auto get_swapchain_format(Device device) -> EFormat;
    static auto get_swapchain_extent(Device device, u32 &width, u32 &height) -> void;
    static auto get_swapchain_image_count(Device device) -> u32;

    static auto begin_frame(Device device) -> CommandBuffer;
    static auto end_frame(Device device) -> void;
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
    static auto cmd_draw_indexed_indirect(CommandBuffer cmd, Buffer indirect_buffer, u64 offset, u32 draw_count,
                                          u32 stride) -> void;
    static auto cmd_dispatch(CommandBuffer cmd, u32 group_count_x, u32 group_count_y, u32 group_count_z) -> void;

    static auto cmd_pipeline_barrier(CommandBuffer cmd, Span<const BufferBarrier> buffer_barriers,
                                     Span<const ImageBarrier> image_barriers) -> void;

public:
    static auto is_vk_depth_format(VkFormat format) -> bool;
    static auto is_vk_depth_stencil_format(VkFormat format) -> bool;
    static auto map_format_enum_to_vk(EFormat format) -> VkFormat;
    static auto map_vk_to_format_enum(VkFormat format) -> EFormat;
    static auto map_shader_stage_enum_to_vk(EShaderStage stage) -> VkShaderStageFlags;
    static auto map_buffer_usage_enum_to_vk(u32 usage_flags) -> VkBufferUsageFlags;
    static auto map_descriptor_type_enum_to_vk(EDescriptorType type) -> VkDescriptorType;
    static auto map_input_rate_enum_to_vk(EInputRate rate) -> VkVertexInputRate;
    static auto map_polygon_mode_to_vk(EPolygonMode mode) -> VkPolygonMode;
    static auto map_cull_mode_to_vk(ECullMode mode) -> VkCullModeFlags;
    static auto map_primitive_type_to_vk(EPrimitiveType type) -> VkPrimitiveTopology;
    static auto map_blend_mode_to_vk(EBlendMode mode) -> VkPipelineColorBlendAttachmentState;
  };


  class VulkanImage
  {
public:
    static auto create(VkDevice device, VmaAllocator allocator, VkFormat format, VkExtent3D extent,
                       VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                       VkImageUsageFlags aspect_flags = VK_IMAGE_ASPECT_COLOR_BIT, u32 layer_count = 1,
                       u32 mip_level_count = 1) -> Result<VulkanImage>;
    auto destroy(VkDevice device, VmaAllocator allocator) -> void;

    [[nodiscard]] auto get_handle() const -> VkImage
    {
      return m_handle;
    }

    [[nodiscard]] auto get_view() const -> VkImageView
    {
      return m_view;
    }

    [[nodiscard]] auto get_format() const -> VkFormat
    {
      return m_format;
    }

    [[nodiscard]] auto get_format_enum() const -> EFormat
    {
      return m_format_enum;
    }

    [[nodiscard]] auto get_extent() const -> VkExtent3D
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

private:
    VkImage m_handle{};
    VkImageView m_view{};
    VkFormat m_format{};
    VkExtent3D m_extent{};
    u32 m_layer_count{};
    u32 m_mip_level_count{};
    VmaAllocation m_allocation{};
    VmaAllocationInfo m_allocation_info{};
    EFormat m_format_enum{};
  };

  class VulkanDevice;

  class VulkanSwapchain
  {
public:
    struct Frame
    {
      VkFence in_use_fence;
      VkSemaphore image_available_semaphore;
      VkSemaphore render_finished_semaphore;
      VkCommandBuffer command_buffer;
      VkCommandPool command_pool;

      VkImage swapchain_image;
      VkImageView swapchain_image_view;

      VulkanImage depth_image;
      VulkanImage offscreen_color_image;
    };

public:
    static auto create(VulkanDevice &device, u32 width, u32 height) -> Result<VulkanSwapchain>;
    auto destroy(VulkanDevice &device) -> void;

    auto recreate(VulkanDevice &device) -> Result<void>;
    auto recreate(VulkanDevice &device, u32 width, u32 height) -> Result<void>;

    auto advance_frame(VkDevice device, VkSurfaceKHR surface) -> Result<bool>;

    auto present(VkQueue graphics_queue, VkSurfaceKHR surface) -> void;

public:
    auto get_frame() -> Frame &
    {
      return m_frames[m_current_sync_frame_index];
    }

    auto get_extent() const -> VkExtent2D
    {
      return m_extent;
    }

    auto get_backbuffer_images(VkImage &color, VkImage &depth) const -> void
    {
      color = m_frames[m_current_frame_index].swapchain_image;
      depth = m_frames[m_current_frame_index].depth_image.get_handle();
    }

    auto get_backbuffer_views(VkImageView &color, VkImageView &depth) const -> void
    {
      color = m_frames[m_current_frame_index].swapchain_image_view;
      depth = m_frames[m_current_frame_index].depth_image.get_view();
    }

    [[nodiscard]] auto get_backbuffer_image_count() const -> u32
    {
      return m_buffer_count;
    }

    [[nodiscard]] auto get_current_frame_index() const -> u32
    {
      return m_current_sync_frame_index;
    }

    [[nodiscard]] auto get_color_format() const -> VkFormat
    {
      return m_format;
    }

    [[nodiscard]] auto get_depth_format() const -> VkFormat
    {
      return m_depth_format;
    }

private:
    VkSwapchainKHR m_handle{};
    VkExtent2D m_extent{};
    VkFormat m_format{};
    VkFormat m_depth_format{};
    VkColorSpaceKHR m_colorspace{};
    VkExtent2D m_min_extent{};
    VkExtent2D m_max_extent{};
    u32 m_buffer_count{};

    u32 m_current_frame_index{};
    u32 m_current_sync_frame_index{};
    Frame m_frames[NUM_FRAMES_BUFFERED]{};

    friend class VulkanDevice;
    friend class VulkanBackend;
  };

  class VulkanDevice
  {
public:
    static auto create(const InitInfo &init_info) -> Result<VulkanDevice>;
    auto destroy() -> void;

    auto submit_and_present(VkCommandBuffer cmd, VkFence fence) -> bool;

    auto wait_idle() -> void;

    auto execute_single_time_commands(std::function<void(VkCommandBuffer)> commands) -> Result<void>;

public:
    [[nodiscard]] auto get_handle() const -> VkDevice
    {
      return m_handle;
    }

    auto get_swapchain() -> VulkanSwapchain &
    {
      return m_swapchain;
    }

    auto get_descriptor_pool() -> VkDescriptorPool &
    {
      return m_descriptor_pool;
    }

    auto get_allocator() -> VmaAllocator &
    {
      return m_allocator;
    }

    auto get_min_uniform_buffer_offset_alignment() const -> u32
    {
      return m_physical_device_properties.limits.minUniformBufferOffsetAlignment;
    }

    auto get_min_storage_buffer_offset_alignment() const -> u32
    {
      return m_physical_device_properties.limits.minStorageBufferOffsetAlignment;
    }

    auto get_max_uniform_buffer_range() const -> u32
    {
      return m_physical_device_properties.limits.maxUniformBufferRange;
    }

    auto get_max_storage_buffer_range() const -> u32
    {
      return m_physical_device_properties.limits.maxStorageBufferRange;
    }

private:
    VkDevice m_handle{};
    VkInstance m_instance{};
    VmaAllocator m_allocator{};
    VkPhysicalDevice m_physical_device{};
    VkDebugUtilsMessengerEXT m_debug_messenger{};

    Vec<const char *> m_device_extensions{};
    Vec<const char *> m_instance_extensions{};

    u32 m_graphics_queue_family_index{UINT32_MAX};
    u32 m_compute_queue_family_index{UINT32_MAX};
    u32 m_transfer_queue_family_index{UINT32_MAX};

    VkQueue m_graphics_queue{};
    VkQueue m_compute_queue{};
    VkQueue m_transfer_queue{};

    VkSurfaceKHR m_surface{VK_NULL_HANDLE};

    VulkanSwapchain m_swapchain{};

    VkFence m_single_time_command_fence{};
    VkCommandPool m_single_time_command_pool{};

    VkDescriptorPool m_descriptor_pool{};

    VkPhysicalDeviceProperties m_physical_device_properties{};

private:
    auto select_physical_device() -> Result<Pair<VkPhysicalDevice, VkPhysicalDeviceProperties>>;

    friend class VulkanBackend;
    friend class VulkanSwapchain;
  };

  class VulkanDevice;

  class VulkanBuffer
  {
public:
    explicit VulkanBuffer(VulkanDevice &device_ref) : m_device_ref(device_ref)
    {
    }

    static auto create(VulkanDevice &device, u64 size, VkBufferUsageFlags usage, bool is_dynamic, bool is_frame_bound,
                       bool host_visible, const char *debug_name = "<not_set>") -> Result<VulkanBuffer>;

    auto destroy() -> void;

    auto map(u32 frame_index) -> void *;
    auto unmap() -> void;
    auto flush(u64 offset = 0, u64 size = VK_WHOLE_SIZE) -> void;
    auto invalidate(u64 offset = 0, u64 size = VK_WHOLE_SIZE) -> void;

public:
    auto get_device() -> VulkanDevice &
    {
      return m_device_ref;
    }

    auto get_handle() const -> VkBuffer
    {
      return m_handle;
    }

    auto get_stride() -> u64
    {
      return m_stride;
    }

    auto is_dynamic() -> bool
    {
      return m_is_dynamic;
    }

    auto is_frame_bound() -> bool
    {
      return m_is_frame_bound;
    }

    auto get_unit_size() -> u64
    {
      return m_unit_size;
    }

    auto get_size() -> u64
    {
      return m_size;
    }

    auto get_unit_count() -> u64
    {
      return m_size / m_stride;
    }

protected:
    u64 m_size{};
    u64 m_stride{};
    u64 m_unit_size{};
    bool m_is_dynamic{};
    bool m_is_frame_bound{};
    VkBuffer m_handle{};
    VulkanDevice &m_device_ref;
    VmaAllocation m_allocation{};
    VmaAllocationInfo m_alloc_info{};
  };

  class VulkanDevice;

  struct VulkanShaderModule
  {
    VkShaderModule handle{};
    VkPipelineShaderStageCreateInfo stage_create_info{};

    static auto create(VulkanDevice &device, Span<const u32> spirv_code, VkShaderStageFlagBits stage)
        -> Result<VulkanShaderModule>;
    auto destroy(VulkanDevice &device) -> void;
  };

  struct VulkanBindingLayout
  {
    VkDescriptorSetLayout handle{};
    HashMap<u32, VkDescriptorType> binding_types;

    static auto create(VulkanDevice &device, Span<const BindingLayoutEntry> entries) -> Result<VulkanBindingLayout>;
    auto destroy(VulkanDevice &device) -> void;
  };

  struct VulkanPipelineLayout
  {
    VkPipelineLayout handle{};
    VkShaderStageFlags push_constant_stages{};

    static auto create(VulkanDevice &device, Span<const VulkanBindingLayout *> bindings,
                       Span<const VkPushConstantRange> push_constants) -> Result<VulkanPipelineLayout>;
    auto destroy(VulkanDevice &device) -> void;
  };

  struct VulkanDescriptorTable
  {
    u32 handle_count{0};
    VkDescriptorSet handles[NUM_FRAMES_BUFFERED]{};
    VulkanBindingLayout *layout{nullptr};

    static auto create(VulkanDevice &device, bool is_frame_bound, VulkanBindingLayout *layout)
        -> Result<VulkanDescriptorTable>;
    auto destroy(VulkanDevice &device) -> void;
  };

  class VulkanPipelineBase
  {
public:
    virtual ~VulkanPipelineBase() = default;
    virtual auto begin(VkCommandBuffer cmd) -> void = 0;
    virtual auto end(VkCommandBuffer cmd) -> void = 0;

    virtual auto get_handle() const -> VkPipeline = 0;
    virtual auto get_layout() const -> VkPipelineLayout = 0;
    virtual auto get_push_constant_stages() const -> VkShaderStageFlags = 0;
    virtual auto get_device() const -> VulkanDevice * = 0;
    virtual auto get_bind_point() const -> VkPipelineBindPoint = 0;
  };

  class VulkanGraphicsPipeline : public VulkanPipelineBase
  {
public:
    static auto create(VulkanDevice &device, const GraphicsPipelineDesc &desc) -> Result<VulkanGraphicsPipeline *>;
    auto destroy(VulkanDevice &device) -> void;

    auto begin(VkCommandBuffer cmd) -> void override;
    auto end(VkCommandBuffer cmd) -> void override;

    auto get_handle() const -> VkPipeline override
    {
      return m_handle;
    }

    auto get_layout() const -> VkPipelineLayout override
    {
      return m_layout.handle;
    }

    auto get_push_constant_stages() const -> VkShaderStageFlags override
    {
      return m_layout.push_constant_stages;
    }

    auto get_device() const -> VulkanDevice * override
    {
      return m_device;
    }

    auto get_bind_point() const -> VkPipelineBindPoint override
    {
      return VK_PIPELINE_BIND_POINT_GRAPHICS;
    }

private:
    VulkanDevice *m_device{};
    VkPipeline m_handle{};
    VulkanPipelineLayout m_layout{};
  };

  class VulkanComputePipeline : public VulkanPipelineBase
  {
public:
    static auto create(VulkanDevice &device, const ComputePipelineDesc &desc) -> Result<VulkanComputePipeline *>;
    auto destroy(VulkanDevice &device) -> void;

    auto begin(VkCommandBuffer cmd) -> void override;
    auto end(VkCommandBuffer cmd) -> void override;

    auto get_handle() const -> VkPipeline override
    {
      return m_handle;
    }

    auto get_layout() const -> VkPipelineLayout override
    {
      return m_layout.handle;
    }

    auto get_push_constant_stages() const -> VkShaderStageFlags override
    {
      return m_layout.push_constant_stages;
    }

    auto get_device() const -> VulkanDevice * override
    {
      return m_device;
    }

    auto get_bind_point() const -> VkPipelineBindPoint override
    {
      return VK_PIPELINE_BIND_POINT_COMPUTE;
    }

private:
    VulkanDevice *m_device{};
    VkPipeline m_handle{};
    VulkanPipelineLayout m_layout{};
  };

  template<typename BackendT>
  concept IAGHI_BACKEND = requires() {
    { BackendT::create_device(std::declval<const InitInfo &>()) } -> std::same_as<Result<Device>>;
    { BackendT::destroy_device(std::declval<Device>()) } -> std::same_as<void>;

    {
      BackendT::create_buffers(std::declval<Device>(), std::declval<Span<const BufferDesc>>(),
                               std::declval<Span<Buffer *const>>())
    } -> std::same_as<Result<void>>;
    { BackendT::destroy_buffers(std::declval<Device>(), std::declval<Span<const Buffer>>()) } -> std::same_as<void>;
    { BackendT::map_frame_bound_buffer(std::declval<Device>(), std::declval<Buffer>()) } -> std::same_as<void *>;
    { BackendT::map_buffer(std::declval<Device>(), std::declval<Buffer>()) } -> std::same_as<void *>;
    { BackendT::unmap_buffer(std::declval<Device>(), std::declval<Buffer>()) } -> std::same_as<void>;
    { BackendT::invalidate_buffer(std::declval<Device>(), std::declval<Buffer>()) } -> std::same_as<void>;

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
      BackendT::update_descriptor_tables(std::declval<Device>(), std::declval<Span<const DescriptorUpdate>>())
    } -> std::same_as<void>;

    {
      BackendT::create_shader(std::declval<Device>(), std::declval<const void *>(), std::declval<usize>(),
                              std::declval<EShaderStage>())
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
    { BackendT::get_swapchain_format(std::declval<Device>()) } -> std::same_as<EFormat>;
    {
      BackendT::get_swapchain_extent(std::declval<Device>(), std::declval<u32 &>(), std::declval<u32 &>())
    } -> std::same_as<void>;
    { BackendT::get_swapchain_image_count(std::declval<Device>()) } -> std::same_as<u32>;

    { BackendT::begin_frame(std::declval<Device>()) } -> std::same_as<CommandBuffer>;
    { BackendT::end_frame(std::declval<Device>()) } -> std::same_as<void>;
    { BackendT::get_active_frame_index(std::declval<Device>()) } -> std::same_as<u32>;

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

  static_assert(IAGHI_BACKEND<VulkanBackend>, "Each backend must satisfy the IAGHI_BACKEND concept");
} // namespace ghi
