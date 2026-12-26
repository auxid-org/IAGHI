// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

module;

#define VMA_IMPLEMENTATION
#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 0

#include <functional>
#include <span>
#include <utility>

#include <volk.h>
#include <vk_mem_alloc.h>

#include <auxid/macros.hpp>
#include <auxid/validator.hpp>

import auxid;

#include "../../../internal/vulkan_macros.hpp"

module iaghi.vulkan;

import auxid;
import iaghi.types;
import iaghi.backend;

AU_PROFILE(trusted, "it calls the C functions of Vulkan, and only Device and Commands use it, which check first");

namespace iaghi::backend
{
  using namespace au;
  auto VulkanBackend::is_vk_depth_format(VkFormat format) -> bool
  {
    return (format == VK_FORMAT_D16_UNORM || format == VK_FORMAT_D16_UNORM_S8_UINT ||
            format == VK_FORMAT_D24_UNORM_S8_UINT || format == VK_FORMAT_D32_SFLOAT ||
            format == VK_FORMAT_D32_SFLOAT_S8_UINT);
  }

  auto VulkanBackend::is_vk_depth_stencil_format(VkFormat format) -> bool
  {
    return (format == VK_FORMAT_D16_UNORM_S8_UINT || format == VK_FORMAT_D24_UNORM_S8_UINT ||
            format == VK_FORMAT_D32_SFLOAT_S8_UINT);
  }

  auto VulkanBackend::map_format_enum_to_vk(Format format) -> VkFormat
  {
    switch (format)
    {
    case Format::Undefined:
      return VK_FORMAT_UNDEFINED;

    case Format::R8Unorm:
      return VK_FORMAT_R8_UNORM;

    case Format::R8G8B8A8Unorm:
      return VK_FORMAT_R8G8B8A8_UNORM;
    case Format::R8G8B8A8Srgb:
      return VK_FORMAT_R8G8B8A8_SRGB;
    case Format::B8G8R8A8Srgb:
      return VK_FORMAT_B8G8R8A8_SRGB;
    case Format::B8G8R8A8Unorm:
      return VK_FORMAT_B8G8R8A8_UNORM;

    case Format::R32Uint:
      return VK_FORMAT_R32_UINT;
    case Format::R32Float:
      return VK_FORMAT_R32_SFLOAT;
    case Format::R32G32Float:
      return VK_FORMAT_R32G32_SFLOAT;
    case Format::R32G32B32Float:
      return VK_FORMAT_R32G32B32_SFLOAT;
    case Format::R32G32B32A32Float:
      return VK_FORMAT_R32G32B32A32_SFLOAT;

    case Format::D16Unorm:
      return VK_FORMAT_D16_UNORM;
    case Format::D16UnormS8Uint:
      return VK_FORMAT_D16_UNORM_S8_UINT;
    case Format::D24UnormS8Uint:
      return VK_FORMAT_D24_UNORM_S8_UINT;
    case Format::D32Sfloat:
      return VK_FORMAT_D32_SFLOAT;
    case Format::D32SfloatS8Uint:
      return VK_FORMAT_D32_SFLOAT_S8_UINT;

    case Format::Bc1RgbUnormBlock:
      return VK_FORMAT_BC1_RGB_UNORM_BLOCK;
    case Format::Bc1RgbSrgbBlock:
      return VK_FORMAT_BC1_RGB_SRGB_BLOCK;
    case Format::Bc1RgbaUnormBlock:
      return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    case Format::Bc1RgbaSrgbBlock:
      return VK_FORMAT_BC1_RGBA_SRGB_BLOCK;
    case Format::Bc2UnormBlock:
      return VK_FORMAT_BC2_UNORM_BLOCK;
    case Format::Bc2SrgbBlock:
      return VK_FORMAT_BC2_SRGB_BLOCK;
    case Format::Bc3UnormBlock:
      return VK_FORMAT_BC3_UNORM_BLOCK;
    case Format::Bc3SrgbBlock:
      return VK_FORMAT_BC3_SRGB_BLOCK;
    case Format::Bc5UnormBlock:
      return VK_FORMAT_BC5_UNORM_BLOCK;
    case Format::Bc5SnormBlock:
      return VK_FORMAT_BC5_SNORM_BLOCK;

    default:
      return VK_FORMAT_UNDEFINED;
    }
  }

  auto VulkanBackend::map_vk_to_format_enum(VkFormat format) -> Format
  {
    switch (format)
    {
    case VK_FORMAT_UNDEFINED:
      return Format::Undefined;

    case VK_FORMAT_R8_UNORM:
      return Format::R8Unorm;

    case VK_FORMAT_R8G8B8A8_UNORM:
      return Format::R8G8B8A8Unorm;
    case VK_FORMAT_R8G8B8A8_SRGB:
      return Format::R8G8B8A8Srgb;
    case VK_FORMAT_B8G8R8A8_SRGB:
      return Format::B8G8R8A8Srgb;
    case VK_FORMAT_B8G8R8A8_UNORM:
      return Format::B8G8R8A8Unorm;

    case VK_FORMAT_R32_UINT:
      return Format::R32Uint;
    case VK_FORMAT_R32_SFLOAT:
      return Format::R32Float;
    case VK_FORMAT_R32G32_SFLOAT:
      return Format::R32G32Float;
    case VK_FORMAT_R32G32B32_SFLOAT:
      return Format::R32G32B32Float;
    case VK_FORMAT_R32G32B32A32_SFLOAT:
      return Format::R32G32B32A32Float;

    case VK_FORMAT_D16_UNORM:
      return Format::D16Unorm;
    case VK_FORMAT_D16_UNORM_S8_UINT:
      return Format::D16UnormS8Uint;
    case VK_FORMAT_D24_UNORM_S8_UINT:
      return Format::D24UnormS8Uint;
    case VK_FORMAT_D32_SFLOAT:
      return Format::D32Sfloat;
    case VK_FORMAT_D32_SFLOAT_S8_UINT:
      return Format::D32SfloatS8Uint;

    case VK_FORMAT_BC1_RGB_UNORM_BLOCK:
      return Format::Bc1RgbUnormBlock;
    case VK_FORMAT_BC1_RGB_SRGB_BLOCK:
      return Format::Bc1RgbSrgbBlock;
    case VK_FORMAT_BC1_RGBA_UNORM_BLOCK:
      return Format::Bc1RgbaUnormBlock;
    case VK_FORMAT_BC1_RGBA_SRGB_BLOCK:
      return Format::Bc1RgbaSrgbBlock;
    case VK_FORMAT_BC2_UNORM_BLOCK:
      return Format::Bc2UnormBlock;
    case VK_FORMAT_BC2_SRGB_BLOCK:
      return Format::Bc2SrgbBlock;
    case VK_FORMAT_BC3_UNORM_BLOCK:
      return Format::Bc3UnormBlock;
    case VK_FORMAT_BC3_SRGB_BLOCK:
      return Format::Bc3SrgbBlock;
    case VK_FORMAT_BC5_UNORM_BLOCK:
      return Format::Bc5UnormBlock;
    case VK_FORMAT_BC5_SNORM_BLOCK:
      return Format::Bc5SnormBlock;

    default:
      return Format::Undefined;
    }
  }

  auto VulkanBackend::map_shader_stage_enum_to_vk(ShaderStage stage) -> VkShaderStageFlags
  {
    VkShaderStageFlags vk_flags = 0;
    const u32 stage_bits = static_cast<u32>(stage);

    if (stage_bits & static_cast<u32>(ShaderStage::Vertex))
    {
      vk_flags |= VK_SHADER_STAGE_VERTEX_BIT;
    }
    if (stage_bits & static_cast<u32>(ShaderStage::Fragment))
    {
      vk_flags |= VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    if (stage_bits & static_cast<u32>(ShaderStage::Compute))
    {
      vk_flags |= VK_SHADER_STAGE_COMPUTE_BIT;
    }

    return vk_flags;
  }

  auto VulkanBackend::map_buffer_usage_enum_to_vk(u32 usage_flags) -> VkBufferUsageFlags
  {
    VkBufferUsageFlags result = 0;

    if (usage_flags & static_cast<u32>(BufferUsage::Vertex))
    {
      result |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    }

    if (usage_flags & static_cast<u32>(BufferUsage::Index))
    {
      result |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    }

    if ((usage_flags & static_cast<u32>(BufferUsage::StaticUniform)) ||
        (usage_flags & static_cast<u32>(BufferUsage::FrameBoundUniform)) ||
        (usage_flags & static_cast<u32>(BufferUsage::DynamicOffsetUniform)))
    {
      result |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    }

    if ((usage_flags & static_cast<u32>(BufferUsage::StaticStorage)) ||
        (usage_flags & static_cast<u32>(BufferUsage::FrameBoundStorage)) ||
        (usage_flags & static_cast<u32>(BufferUsage::DynamicOffsetStorage)))
    {
      result |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    }

    if (usage_flags & static_cast<u32>(BufferUsage::TransferSrc))
    {
      result |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    }

    if (usage_flags & static_cast<u32>(BufferUsage::TransferDst))
    {
      result |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    }

    if (usage_flags & static_cast<u32>(BufferUsage::Indirect))
    {
      result |= VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
    }

    return result;
  }

  auto VulkanBackend::map_descriptor_type_enum_to_vk(BindingType type) -> VkDescriptorType
  {
    switch (type)
    {
    case BindingType::UniformBuffer:
      return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    case BindingType::StorageBuffer:
      return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;

    case BindingType::DynamicUniformBuffer:
      return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
    case BindingType::DynamicStorageBuffer:
      return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC;

    case BindingType::SampledImage:
      return VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    case BindingType::StorageImage:
      return VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    case BindingType::Sampler:
      return VK_DESCRIPTOR_TYPE_SAMPLER;
    case BindingType::CombinedImageSampler:
      return VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;

    default:
      return VK_DESCRIPTOR_TYPE_MAX_ENUM;
    }
  }

  auto VulkanBackend::map_input_rate_enum_to_vk(InputRate rate) -> VkVertexInputRate
  {
    switch (rate)
    {
    case InputRate::Vertex:
      return VK_VERTEX_INPUT_RATE_VERTEX;
    case InputRate::Instance:
      return VK_VERTEX_INPUT_RATE_INSTANCE;
    default:
      return VK_VERTEX_INPUT_RATE_VERTEX;
    }
  }

  auto VulkanBackend::map_polygon_mode_to_vk(PolygonMode mode) -> VkPolygonMode
  {
    switch (mode)
    {
    case PolygonMode::Fill:
      return VK_POLYGON_MODE_FILL;
    case PolygonMode::Line:
      return VK_POLYGON_MODE_LINE;
    case PolygonMode::Point:
      return VK_POLYGON_MODE_POINT;
    default:
      return VK_POLYGON_MODE_FILL;
    }
  }

  auto VulkanBackend::map_cull_mode_to_vk(CullMode mode) -> VkCullModeFlags
  {
    switch (mode)
    {
    case CullMode::None:
      return VK_CULL_MODE_NONE;
    case CullMode::Back:
      return VK_CULL_MODE_BACK_BIT;
    case CullMode::Front:
      return VK_CULL_MODE_FRONT_BIT;
    default:
      return VK_CULL_MODE_NONE;
    }
  }

  auto VulkanBackend::map_primitive_type_to_vk(PrimitiveType type) -> VkPrimitiveTopology
  {
    switch (type)
    {
    case PrimitiveType::PointList:
      return VK_PRIMITIVE_TOPOLOGY_POINT_LIST;
    case PrimitiveType::LineList:
      return VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    case PrimitiveType::LineStrip:
      return VK_PRIMITIVE_TOPOLOGY_LINE_STRIP;
    case PrimitiveType::TriangleList:
      return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    case PrimitiveType::TriangleStrip:
      return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    default:
      return VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    }
  }

  auto VulkanBackend::map_blend_mode_to_vk(BlendMode mode) -> VkPipelineColorBlendAttachmentState
  {
    VkPipelineColorBlendAttachmentState state{};
    state.colorWriteMask =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    switch (mode)
    {
    case BlendMode::Opaque:
      state.blendEnable = VK_FALSE;
      break;

    case BlendMode::Alpha:
      state.blendEnable = VK_TRUE;
      state.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
      state.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
      state.colorBlendOp = VK_BLEND_OP_ADD;
      state.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
      state.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
      state.alphaBlendOp = VK_BLEND_OP_ADD;
      break;

    case BlendMode::Premultiplied:
      state.blendEnable = VK_TRUE;
      state.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
      state.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
      state.colorBlendOp = VK_BLEND_OP_ADD;
      state.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
      state.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
      state.alphaBlendOp = VK_BLEND_OP_ADD;
      break;

    case BlendMode::Additive:
      state.blendEnable = VK_TRUE;
      state.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
      state.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
      state.colorBlendOp = VK_BLEND_OP_ADD;
      state.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
      state.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
      state.alphaBlendOp = VK_BLEND_OP_ADD;
      break;

    case BlendMode::Multiply:
      state.blendEnable = VK_TRUE;
      state.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR;
      state.dstColorBlendFactor = VK_BLEND_FACTOR_ZERO;
      state.colorBlendOp = VK_BLEND_OP_ADD;
      state.srcAlphaBlendFactor = VK_BLEND_FACTOR_DST_ALPHA;
      state.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
      state.alphaBlendOp = VK_BLEND_OP_ADD;
      break;

    case BlendMode::Modulate:
      state.blendEnable = VK_TRUE;
      state.srcColorBlendFactor = VK_BLEND_FACTOR_ZERO;
      state.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_COLOR;
      state.colorBlendOp = VK_BLEND_OP_ADD;
      state.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
      state.dstAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
      state.alphaBlendOp = VK_BLEND_OP_ADD;
      break;

    default:
      state.blendEnable = VK_FALSE;
      break;
    }

    return state;
  }
} // namespace iaghi::backend

namespace iaghi::backend
{
  auto VulkanBackend::create_device(const InitInfo &init_info) -> Result<Device>
  {
    AU_TRY_VAR(device, VulkanDevice::create(init_info));
    return to_handle<Device>(keep(std::move(device)));
  }

  auto VulkanBackend::create_device_async(const InitInfo &init_info, std::function<void(Result<Device>)> on_complete)
      -> void
  {
    if (on_complete)
      on_complete(create_device(init_info));
  }

  auto VulkanBackend::destroy_device(Device device) -> void
  {
    const auto dev = reinterpret_cast<VulkanDevice *>(device);
    dev->destroy();
    drop(dev);
  }

  auto VulkanBackend::resize_swapchain(Device device, u32 width, u32 height) -> Result<void>
  {
    const auto dev = reinterpret_cast<VulkanDevice *>(device);
    AU_TRY_DISCARD(dev->m_swapchain.recreate(*dev, width, height));
    return {};
  }

  auto VulkanBackend::get_swapchain_format(Device device) -> Format
  {
    const auto dev = reinterpret_cast<VulkanDevice *>(device);
    return map_vk_to_format_enum(dev->m_swapchain.get_color_format());
  }

  auto VulkanBackend::get_swapchain_depth_format(Device device) -> Format
  {
    const auto dev = reinterpret_cast<VulkanDevice *>(device);
    return map_vk_to_format_enum(dev->m_swapchain.get_depth_format());
  }

  auto VulkanBackend::get_swapchain_extent(Device device, u32 &width, u32 &height) -> void
  {
    const auto dev = reinterpret_cast<VulkanDevice *>(device);
    const auto extent = dev->m_swapchain.get_extent();
    width = extent.width;
    height = extent.height;
  }

  auto VulkanBackend::get_swapchain_image_count(Device device) -> u32
  {
    const auto dev = reinterpret_cast<VulkanDevice *>(device);
    return dev->m_swapchain.get_backbuffer_image_count();
  }

  auto VulkanBackend::begin_frame(Device device) -> Result<CommandBuffer>
  {
    const auto dev = reinterpret_cast<VulkanDevice *>(device);

    const bool has_image = AU_TRY(dev->m_swapchain.advance_frame(*dev));
    if (!has_image)
    {
      AU_TRY_DISCARD(dev->m_swapchain.recreate(*dev));
      return CommandBuffer{};
    }

    const auto &frame = dev->m_swapchain.get_frame();

    const VkCommandBufferBeginInfo begin_info{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    VK_CALL(vkBeginCommandBuffer(frame.command_buffer, &begin_info), "Beginning a frame");

    VkImageMemoryBarrier2 image_barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .srcAccessMask = 0,
        .dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .image = dev->m_swapchain.m_frames[dev->m_swapchain.m_current_frame_index].swapchain_image,
        .subresourceRange =
            {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 1,
            },
    };
    const VkDependencyInfo dep_info = {
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .bufferMemoryBarrierCount = 0,
        .pBufferMemoryBarriers = nullptr,
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &image_barrier,
    };
    vkCmdPipelineBarrier2(frame.command_buffer, &dep_info);

    return to_handle<CommandBuffer>(frame.command_buffer);
  }

  auto VulkanBackend::end_frame(Device device) -> Result<void>
  {
    const auto dev = reinterpret_cast<VulkanDevice *>(device);

    const auto &frame = dev->m_swapchain.get_frame();

    VkImageMemoryBarrier2 image_barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
        .srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        .srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        .dstStageMask = dev->m_surface != VK_NULL_HANDLE ? VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT
                                                         : VK_PIPELINE_STAGE_2_TRANSFER_BIT,
        .dstAccessMask = 0,
        .oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        .newLayout =
            dev->m_surface != VK_NULL_HANDLE ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        .image = dev->m_swapchain.m_frames[dev->m_swapchain.m_current_frame_index].swapchain_image,
        .subresourceRange =
            {
                .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                .baseMipLevel = 0,
                .levelCount = 1,
                .baseArrayLayer = 0,
                .layerCount = 1,
            },
    };
    const VkDependencyInfo dep_info = {
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .bufferMemoryBarrierCount = 0,
        .pBufferMemoryBarriers = nullptr,
        .imageMemoryBarrierCount = 1,
        .pImageMemoryBarriers = &image_barrier,
    };
    vkCmdPipelineBarrier2(frame.command_buffer, &dep_info);

    VK_CALL(vkEndCommandBuffer(frame.command_buffer), "Ending a frame");

    if (!dev->submit_and_present(frame.command_buffer, frame.in_use_fence))
      return fail(Status::Failed, "the GPU did not take the frame");
    return {};
  }

  auto VulkanBackend::get_active_frame_index(Device device) -> u32
  {
    const auto dev = reinterpret_cast<VulkanDevice *>(device);
    return dev->get_swapchain().get_current_frame_index();
  }

  auto VulkanBackend::wait_idle(Device device) -> void
  {
    reinterpret_cast<VulkanDevice *>(device)->wait_idle();
  }

  auto VulkanBackend::copy_backbuffer_to_cpu(Device device, Span<u8> out_data) -> Result<void>
  {
    const auto dev = reinterpret_cast<VulkanDevice *>(device);
    dev->wait_idle();

    VkImage color_img;
    VkImage depth_img;
    dev->get_swapchain().get_backbuffer_images(color_img, depth_img);

    const auto extent = dev->get_swapchain().get_extent();
    const u32 format_size = iaghi::get_format_byte_size(map_vk_to_format_enum(dev->get_swapchain().get_color_format()));
    const u64 expected_size = static_cast<u64>(extent.width) * static_cast<u64>(extent.height) * format_size;

    if (out_data.size() < expected_size)
      return fail("Output buffer is too small for backbuffer copy");

    VkBufferCreateInfo buffer_info = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = expected_size,
        .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT,
    };
    VmaAllocationCreateInfo alloc_info = {
        .flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
                 VMA_ALLOCATION_CREATE_HOST_ACCESS_ALLOW_TRANSFER_INSTEAD_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT,
        .usage = VMA_MEMORY_USAGE_AUTO,
    };
    VkBuffer staging_buffer;
    VmaAllocation staging_allocation;
    VmaAllocationInfo staging_alloc_info;
    VK_CALL(vmaCreateBuffer(dev->get_allocator(), &buffer_info, &alloc_info, &staging_buffer, &staging_allocation,
                            &staging_alloc_info),
            "Creating staging buffer");

    AU_TRY_DISCARD(dev->execute_single_time_commands([&](VkCommandBuffer cmd) {
      VkImageMemoryBarrier2 barrier = {
          .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
          .srcStageMask = dev->m_surface != VK_NULL_HANDLE ? VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT
                                                           : VK_PIPELINE_STAGE_2_TRANSFER_BIT,
          .srcAccessMask = 0,
          .dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT,
          .dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT,
          .oldLayout =
              dev->m_surface != VK_NULL_HANDLE ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          .newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
          .image = color_img,
          .subresourceRange =
              {
                  .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                  .baseMipLevel = 0,
                  .levelCount = 1,
                  .baseArrayLayer = 0,
                  .layerCount = 1,
              },
      };

      VkDependencyInfo dep_info = {
          .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
          .imageMemoryBarrierCount = 1,
          .pImageMemoryBarriers = &barrier,
      };
      vkCmdPipelineBarrier2(cmd, &dep_info);

      VkBufferImageCopy copy_region = {
          .bufferOffset = 0,
          .bufferRowLength = 0,
          .bufferImageHeight = 0,
          .imageSubresource =
              {
                  .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                  .mipLevel = 0,
                  .baseArrayLayer = 0,
                  .layerCount = 1,
              },
          .imageOffset = {0, 0, 0},
          .imageExtent = {extent.width, extent.height, 1},
      };

      vkCmdCopyImageToBuffer(cmd, color_img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, staging_buffer, 1, &copy_region);

      barrier.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
      barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
      barrier.dstStageMask =
          dev->m_surface != VK_NULL_HANDLE ? VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT : VK_PIPELINE_STAGE_2_TRANSFER_BIT;
      barrier.dstAccessMask = 0;
      barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
      barrier.newLayout =
          dev->m_surface != VK_NULL_HANDLE ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;

      vkCmdPipelineBarrier2(cmd, &dep_info);
    }));

    if (staging_alloc_info.pMappedData)
    {
      memcpy(out_data.data(), staging_alloc_info.pMappedData, expected_size);
    }
    else
    {
      void *mapped_data;
      vmaMapMemory(dev->get_allocator(), staging_allocation, &mapped_data);
      memcpy(out_data.data(), mapped_data, expected_size);
      vmaUnmapMemory(dev->get_allocator(), staging_allocation);
    }

    vmaDestroyBuffer(dev->get_allocator(), staging_buffer, staging_allocation);

    return {};
  }

  auto VulkanBackend::execute_single_time_commands(Device device,
                                                   const std::function<void(CommandBuffer)> &commands_callback)
      -> Result<void>
  {
    const auto dev = reinterpret_cast<VulkanDevice *>(device);
    return dev->execute_single_time_commands(
        [=](VkCommandBuffer cmd) { commands_callback(to_handle<CommandBuffer>(cmd)); });
  }
} // namespace iaghi::backend

namespace iaghi::backend
{
  auto VulkanBackend::cmd_copy_buffer(CommandBuffer cmd, Buffer src, Buffer dst, u64 size, u64 src_offset,
                                      u64 dst_offset) -> void
  {
    const auto src_buf = reinterpret_cast<VulkanBuffer *>(src);
    const auto dst_buf = reinterpret_cast<VulkanBuffer *>(dst);

    const VkBufferCopy copy_region{
        .srcOffset = src_offset,
        .dstOffset = dst_offset,
        .size = size,
    };

    vkCmdCopyBuffer(reinterpret_cast<VkCommandBuffer>(cmd), src_buf->get_handle(), dst_buf->get_handle(), 1,
                    &copy_region);
  }

  auto VulkanBackend::cmd_bind_vertex_buffers(CommandBuffer cmd, u32 first_binding, Span<const Buffer> buffers,
                                              Span<const u64> offsets) -> void
  {
    Vec<VkBuffer> vk_buffers(buffers.size());
    Vec<VkDeviceSize> vk_offsets(buffers.size());

    for (u32 i = 0; i < buffers.size(); ++i)
    {
      const auto *impl = reinterpret_cast<VulkanBuffer *>(buffers[i]);
      vk_buffers[i] = impl->get_handle();
      vk_offsets[i] = offsets[i];
    }

    vkCmdBindVertexBuffers(reinterpret_cast<VkCommandBuffer>(cmd), first_binding, buffers.size(), vk_buffers.data(),
                           vk_offsets.data());
  }

  auto VulkanBackend::cmd_bind_index_buffer(CommandBuffer cmd, Buffer buffer, u64 offset, bool use_32_bit_indices)
      -> void
  {
    const auto *impl = reinterpret_cast<VulkanBuffer *>(buffer);
    const VkIndexType type = use_32_bit_indices ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16;
    vkCmdBindIndexBuffer(reinterpret_cast<VkCommandBuffer>(cmd), impl->get_handle(), offset, type);
  }

  auto VulkanBackend::cmd_begin_pipeline(CommandBuffer cmd, Pipeline pipeline) -> void
  {
    const auto p = reinterpret_cast<VulkanPipelineBase *>(pipeline);
    p->begin(reinterpret_cast<VkCommandBuffer>(cmd));
  }

  auto VulkanBackend::cmd_end_pipeline(CommandBuffer cmd, Pipeline pipeline) -> void
  {
    const auto p = reinterpret_cast<VulkanPipelineBase *>(pipeline);
    p->end(reinterpret_cast<VkCommandBuffer>(cmd));
  }

  auto VulkanBackend::cmd_begin_rendering(Device device, CommandBuffer cmd, const RenderingInfo &info) -> void
  {
    const auto dev = reinterpret_cast<VulkanDevice *>(device);
    const auto vk_cmd = reinterpret_cast<VkCommandBuffer>(cmd);

    Vec<VkRenderingAttachmentInfo> color_attachments;
    color_attachments.reserve(info.color_attachments.size());

    for (const auto &attachment : info.color_attachments)
    {
      VkImageView view = VK_NULL_HANDLE;
      if (!is_null(attachment.texture))
      {
        view = reinterpret_cast<VulkanImage *>(attachment.texture)->get_view();
      }
      else
      {
        VkImageView depth_view;
        dev->get_swapchain().get_backbuffer_views(view, depth_view);
      }

      color_attachments.push_back({
          .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
          .imageView = view,
          .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
          .loadOp = attachment.load_op_clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD,
          .storeOp = attachment.store_op_store ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE,
          .clearValue =
              {
                  .color = {attachment.clear_color[0], attachment.clear_color[1], attachment.clear_color[2],
                            attachment.clear_color[3]},
              },
      });
    }

    VkRenderingAttachmentInfo depth_attachment_info{
        .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
        .imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
    };

    if (info.depth_attachment)
    {
      VkImageView view = VK_NULL_HANDLE;
      if (!is_null(info.depth_attachment->texture))
      {
        view = reinterpret_cast<VulkanImage *>(info.depth_attachment->texture)->get_view();
      }
      else
      {
        VkImageView color_view;
        dev->get_swapchain().get_backbuffer_views(color_view, view);
      }

      depth_attachment_info.imageView = view;
      depth_attachment_info.loadOp =
          info.depth_attachment->load_op_clear ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
      depth_attachment_info.storeOp =
          info.depth_attachment->store_op_store ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
      depth_attachment_info.clearValue = {
          .depthStencil = {info.depth_attachment->clear_depth, 0},
      };
    }

    const VkRenderingInfo rendering_info{
        .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
        .renderArea =
            {
                .extent = {info.width, info.height},
            },
        .layerCount = 1,
        .colorAttachmentCount = static_cast<u32>(color_attachments.size()),
        .pColorAttachments = color_attachments.data(),
        .pDepthAttachment = info.depth_attachment ? &depth_attachment_info : nullptr,
    };

    vkCmdBeginRendering(vk_cmd, &rendering_info);
  }

  auto VulkanBackend::cmd_end_rendering(CommandBuffer cmd) -> void
  {
    vkCmdEndRendering(reinterpret_cast<VkCommandBuffer>(cmd));
  }

  auto VulkanBackend::cmd_push_constants(CommandBuffer cmd, Pipeline pipeline, u32 offset, u32 size, const void *data)
      -> void
  {
    const auto p = reinterpret_cast<VulkanPipelineBase *>(pipeline);
    vkCmdPushConstants(reinterpret_cast<VkCommandBuffer>(cmd), p->get_layout(), p->get_push_constant_stages(), offset,
                       size, data);
  }

  auto VulkanBackend::cmd_bind_frame_bound_descriptor_table(CommandBuffer cmd, u32 set_index, Pipeline pipeline,
                                                            DescriptorTable table) -> void
  {
    const auto p = reinterpret_cast<VulkanPipelineBase *>(pipeline);
    const auto *impl = reinterpret_cast<VulkanDescriptorTable *>(table);
    const auto frame_index = impl->handle_count == 1 ? 0 : p->get_device()->get_swapchain().get_current_frame_index();
    vkCmdBindDescriptorSets(reinterpret_cast<VkCommandBuffer>(cmd), p->get_bind_point(), p->get_layout(), set_index, 1,
                            &impl->handles[frame_index], 0, nullptr);
  }

  auto VulkanBackend::cmd_bind_descriptor_table(CommandBuffer cmd, u32 set_index, Pipeline pipeline,
                                                DescriptorTable table, Span<const u32> offsets) -> void
  {
    const auto p = reinterpret_cast<VulkanPipelineBase *>(pipeline);
    const auto *impl = reinterpret_cast<VulkanDescriptorTable *>(table);
    const auto frame_index = impl->handle_count == 1 ? 0 : p->get_device()->get_swapchain().get_current_frame_index();
    vkCmdBindDescriptorSets(reinterpret_cast<VkCommandBuffer>(cmd), p->get_bind_point(), p->get_layout(), set_index, 1,
                            &impl->handles[frame_index], offsets.size(), offsets.data());
  }

  auto VulkanBackend::cmd_set_viewport(CommandBuffer cmd, f32 x, f32 y, f32 w, f32 h) -> void
  {
    const VkViewport viewport{
        .x = x,
        .y = y,
        .width = w,
        .height = h,
        .minDepth = 0.0f,
        .maxDepth = 1.0f,
    };
    vkCmdSetViewport(reinterpret_cast<VkCommandBuffer>(cmd), 0, 1, &viewport);
  }

  auto VulkanBackend::cmd_set_scissor(CommandBuffer cmd, i32 x, i32 y, i32 w, i32 h) -> void
  {
    const VkRect2D scissor{
        .offset = {x, y},
        .extent = {static_cast<u32>(std::max(0, w)), static_cast<u32>(std::max(0, h))},
    };
    vkCmdSetScissor(reinterpret_cast<VkCommandBuffer>(cmd), 0, 1, &scissor);
  }

  auto VulkanBackend::cmd_draw(CommandBuffer cmd, u32 vertex_count, u32 instance_count, u32 first_vertex,
                               u32 first_instance) -> void
  {
    vkCmdDraw(reinterpret_cast<VkCommandBuffer>(cmd), vertex_count, instance_count, first_vertex, first_instance);
  }

  auto VulkanBackend::cmd_draw_indexed(CommandBuffer cmd, u32 index_count, u32 instance_count, u32 first_index,
                                       u32 first_vertex, u32 first_instance) -> void
  {
    vkCmdDrawIndexed(reinterpret_cast<VkCommandBuffer>(cmd), index_count, instance_count, first_index,
                     static_cast<i32>(first_vertex), first_instance);
  }

  auto VulkanBackend::cmd_draw_indirect(CommandBuffer cmd, Buffer indirect_buffer, u64 offset, u32 draw_count,
                                        u32 stride) -> void
  {
    if (is_null(indirect_buffer))
      return;

    const auto *impl = reinterpret_cast<VulkanBuffer *>(indirect_buffer);
    vkCmdDrawIndirect(reinterpret_cast<VkCommandBuffer>(cmd), impl->get_handle(), offset, draw_count, stride);
  }

  auto VulkanBackend::cmd_draw_indexed_indirect(CommandBuffer cmd, Buffer indirect_buffer, u64 offset, u32 draw_count,
                                                u32 stride) -> void
  {
    if (is_null(indirect_buffer))
      return;

    const auto *impl = reinterpret_cast<VulkanBuffer *>(indirect_buffer);
    vkCmdDrawIndexedIndirect(reinterpret_cast<VkCommandBuffer>(cmd), impl->get_handle(), offset, draw_count, stride);
  }

  auto VulkanBackend::cmd_dispatch(CommandBuffer cmd, u32 group_count_x, u32 group_count_y, u32 group_count_z) -> void
  {
    vkCmdDispatch(reinterpret_cast<VkCommandBuffer>(cmd), group_count_x, group_count_y, group_count_z);
  }

  auto VulkanBackend::cmd_pipeline_barrier(CommandBuffer cmd, Span<const BufferBarrier> buffer_barriers,
                                           Span<const ImageBarrier> image_barriers) -> void
  {
    struct VulkanResourceStateInfo
    {
      VkPipelineStageFlags2 stage;
      VkAccessFlags2 access;
      VkImageLayout layout;
    };

    auto GetStateInfo = [](ResourceState state) -> VulkanResourceStateInfo {
      switch (state)
      {
      case ResourceState::Undefined:
        return {VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0, VK_IMAGE_LAYOUT_UNDEFINED};

      case ResourceState::GeneralRead:
        return {VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};

      case ResourceState::GeneralWrite:
        return {VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_WRITE_BIT, VK_IMAGE_LAYOUT_GENERAL};

      case ResourceState::ColorTarget:
        return {VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};

      case ResourceState::DepthTarget:
        return {VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};

      case ResourceState::Present:
        return {VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, 0, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR};

      default:
        return {VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT,
                VK_IMAGE_LAYOUT_GENERAL};
      }
    };

    Vec<VkImageMemoryBarrier2> images;
    Vec<VkBufferMemoryBarrier2> buffers;
    images.reserve(image_barriers.size());
    buffers.reserve(buffer_barriers.size());

    for (const auto &desc : buffer_barriers)
    {
      auto *impl = reinterpret_cast<VulkanBuffer *>(desc.buffer);

      const auto src_info = GetStateInfo(desc.old_state);
      const auto dst_info = GetStateInfo(desc.new_state);

      VkBufferMemoryBarrier2 barrier = {
          .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2,
          .srcStageMask = src_info.stage,
          .srcAccessMask = src_info.access,
          .dstStageMask = dst_info.stage,
          .dstAccessMask = dst_info.access,
          .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
          .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
          .buffer = impl->get_handle(),
          .offset = desc.offset,
          .size = desc.size == ~0ull ? VK_WHOLE_SIZE : desc.size,
      };

      buffers.push_back(barrier);
    }

    for (const auto &desc : image_barriers)
    {
      const auto *impl = reinterpret_cast<VulkanImage *>(desc.image);

      const auto src_info = GetStateInfo(desc.old_state);
      const auto dst_info = GetStateInfo(desc.new_state);

      VkImageAspectFlags aspect_mask = VK_IMAGE_ASPECT_COLOR_BIT;
      if (is_vk_depth_format(impl->get_format()))
      {
        aspect_mask = VK_IMAGE_ASPECT_DEPTH_BIT;
        if (is_vk_depth_stencil_format(impl->get_format()))
          aspect_mask |= VK_IMAGE_ASPECT_STENCIL_BIT;
      }

      VkImageMemoryBarrier2 barrier = {
          .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
          .srcStageMask = src_info.stage,
          .srcAccessMask = src_info.access,
          .dstStageMask = dst_info.stage,
          .dstAccessMask = dst_info.access,
          .oldLayout = src_info.layout,
          .newLayout = dst_info.layout,
          .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
          .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
          .image = impl->get_handle(),
          .subresourceRange =
              {
                  .aspectMask = aspect_mask,
                  .baseMipLevel = desc.base_mip,
                  .levelCount = desc.mip_count == ~0u ? VK_REMAINING_MIP_LEVELS : desc.mip_count,
                  .baseArrayLayer = desc.base_layer,
                  .layerCount = desc.layer_count == ~0u ? VK_REMAINING_ARRAY_LAYERS : desc.layer_count,
              },
      };

      images.push_back(barrier);
    }

    const VkDependencyInfo dep_info = {
        .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
        .bufferMemoryBarrierCount = static_cast<u32>(buffers.size()),
        .pBufferMemoryBarriers = buffers.data(),
        .imageMemoryBarrierCount = static_cast<u32>(images.size()),
        .pImageMemoryBarriers = images.data(),
    };

    vkCmdPipelineBarrier2(reinterpret_cast<VkCommandBuffer>(cmd), &dep_info);
  }
} // namespace iaghi::backend