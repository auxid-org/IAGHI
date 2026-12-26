// IAGHI: Vulkan backend (library-internal module).
module;

#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 0

#include <functional>

#include <volk.h>
#include <vk_mem_alloc.h>

#include <auxid/macros.hpp>
#include <auxid/validator.hpp>

import auxid;
export import iaghi.types;

#include "../internal/vulkan_macros.hpp"

export module iaghi.vulkan;

import iaghi.backend;

AU_PROFILE(trusted, "it calls the C functions of Vulkan, and only Device and Commands use it, which check first");

export namespace iaghi::backend
{
  inline constexpr u32 NUM_FRAMES_BUFFERED = 3;

  inline constexpr u32 VULKAN_API_VERSION = VK_MAKE_VERSION(1, 3, 0);

  class VulkanBackend
  {
public:
    static constexpr bool HAS_PUSH_CONSTANTS = true;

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
    static auto is_vk_depth_format(VkFormat format) -> bool;
    static auto is_vk_depth_stencil_format(VkFormat format) -> bool;
    static auto map_format_enum_to_vk(Format format) -> VkFormat;
    static auto map_vk_to_format_enum(VkFormat format) -> Format;
    static auto map_shader_stage_enum_to_vk(ShaderStage stage) -> VkShaderStageFlags;
    static auto map_buffer_usage_enum_to_vk(u32 usage_flags) -> VkBufferUsageFlags;
    static auto map_descriptor_type_enum_to_vk(BindingType type) -> VkDescriptorType;
    static auto map_input_rate_enum_to_vk(InputRate rate) -> VkVertexInputRate;
    static auto map_polygon_mode_to_vk(PolygonMode mode) -> VkPolygonMode;
    static auto map_cull_mode_to_vk(CullMode mode) -> VkCullModeFlags;
    static auto map_primitive_type_to_vk(PrimitiveType type) -> VkPrimitiveTopology;
    static auto map_blend_mode_to_vk(BlendMode mode) -> VkPipelineColorBlendAttachmentState;
  };

  class AU_TRUSTED("it owns what it points to, or belongs to the device") VulkanImage
  {
public:
    AU_NEEDS_TRUSTED("the device and the allocator are there")
    static auto create(VkDevice device, VmaAllocator allocator, VkFormat format, VkExtent3D extent,
                       VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                       VkImageUsageFlags aspect_flags = VK_IMAGE_ASPECT_COLOR_BIT, u32 layer_count = 1,
                       u32 mip_level_count = 1, ImageType type = ImageType::Image2D) -> Result<VulkanImage>;
    AU_NEEDS_TRUSTED("they are those that made it")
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

    [[nodiscard]] auto get_format_enum() const -> Format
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
    Format m_format_enum{};
  };

  class VulkanDevice;

  class AU_TRUSTED("it owns what it points to, or belongs to the device") VulkanSwapchain
  {
public:
    struct AU_TRUSTED("it owns what it points to, or belongs to the device") Frame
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

    auto advance_frame(VulkanDevice &device) -> Result<bool>;

    auto present(VulkanDevice &device) -> void;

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

  // The functions of extensions, for one device. They are null if the extension is off.
  struct ExtensionFunctions
  {
    PFN_vkCreateDebugUtilsMessengerEXT vkCreateDebugUtilsMessengerEXT{};
    PFN_vkDestroyDebugUtilsMessengerEXT vkDestroyDebugUtilsMessengerEXT{};
    PFN_vkDestroySurfaceKHR vkDestroySurfaceKHR{};
    PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR vkGetPhysicalDeviceSurfaceCapabilitiesKHR{};
    PFN_vkGetPhysicalDeviceSurfaceFormatsKHR vkGetPhysicalDeviceSurfaceFormatsKHR{};
    PFN_vkGetPhysicalDeviceSurfaceSupportKHR vkGetPhysicalDeviceSurfaceSupportKHR{};
    PFN_vkAcquireNextImageKHR vkAcquireNextImageKHR{};
    PFN_vkCreateSwapchainKHR vkCreateSwapchainKHR{};
    PFN_vkDestroySwapchainKHR vkDestroySwapchainKHR{};
    PFN_vkGetSwapchainImagesKHR vkGetSwapchainImagesKHR{};
    PFN_vkQueuePresentKHR vkQueuePresentKHR{};
  };

  class AU_TRUSTED("it owns what it points to, or belongs to the device") VulkanDevice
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
    auto load_instance_functions() -> void;
    auto load_device_functions() -> void;

    ExtensionFunctions m_functions{};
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

  class AU_TRUSTED("it owns what it points to, or belongs to the device") VulkanBuffer
  {
public:
    explicit VulkanBuffer(VulkanDevice &device_ref) : m_device_ref(device_ref)
    {
    }

    static auto create(VulkanDevice &device, u64 size, VkBufferUsageFlags usage, bool is_dynamic, bool is_frame_bound,
                       bool host_visible, AU_NULL_TERMINATED const char *debug_name) -> Result<VulkanBuffer>;

    auto destroy() -> void;

    auto write(u32 frame_index, u64 offset, Span<const u8> bytes) -> Result<bool>;
    auto read(u64 offset, Span<u8> out) -> Result<void>;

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

  struct AU_TRUSTED("it owns what it points to, or belongs to the device") VulkanShaderModule
  {
    VkShaderModule handle{};
    VkPipelineShaderStageCreateInfo stage_create_info{.stage = VK_SHADER_STAGE_VERTEX_BIT};

    static auto create(VulkanDevice &device, Span<const u32> spirv_code, VkShaderStageFlagBits stage)
        -> Result<VulkanShaderModule>;
    auto destroy(VulkanDevice &device) -> void;
  };

  struct AU_TRUSTED("it owns what it points to, or belongs to the device") VulkanBindingLayout
  {
    VkDescriptorSetLayout handle{};
    HashMap<u32, VkDescriptorType> binding_types;

    static auto create(VulkanDevice &device, Span<const BindingLayoutEntry> entries) -> Result<VulkanBindingLayout>;
    auto destroy(VulkanDevice &device) -> void;
  };

  struct AU_TRUSTED("it owns what it points to, or belongs to the device") VulkanPipelineLayout
  {
    VkPipelineLayout handle{};
    VkShaderStageFlags push_constant_stages{};

    static auto create(VulkanDevice &device, Span<const VulkanBindingLayout *> bindings,
                       Span<const VkPushConstantRange> push_constants) -> Result<VulkanPipelineLayout>;
    auto destroy(VulkanDevice &device) -> void;
  };

  struct AU_TRUSTED("it owns what it points to, or belongs to the device") VulkanDescriptorTable
  {
    u32 handle_count{0};
    VkDescriptorSet handles[NUM_FRAMES_BUFFERED]{};
    VulkanBindingLayout *layout{nullptr};

    AU_NEEDS_TRUSTED("the layout outlives the table")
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

  class AU_TRUSTED("it owns what it points to, or belongs to the device") VulkanGraphicsPipeline : public VulkanPipelineBase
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

  class AU_TRUSTED("it owns what it points to, or belongs to the device") VulkanComputePipeline : public VulkanPipelineBase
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

  static_assert(IAGHI_BACKEND<VulkanBackend>, "Each backend must satisfy the IAGHI_BACKEND concept");
} // namespace iaghi::backend
