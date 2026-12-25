// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

module;

#include <cassert>
#include <span>
#include <utility>

#include <volk.h>
#include <vk_mem_alloc.h>

#include <auxid/macros.hpp>

import auxid;

#include "../../../internal/vulkan_macros.hpp"

module iaghi.vulkan;

import auxid;
import iaghi.definitions;

namespace ghi
{
  using namespace au;
  auto VulkanBuffer::create(VulkanDevice &device, u64 size, VkBufferUsageFlags usage, bool is_dynamic,
                            bool is_frame_bound, bool host_visible, const char *debug_name) -> Result<VulkanBuffer>
  {
    const auto is_uniform_buffer = usage & VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    const auto is_storage_buffer = usage & VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;

    assert(!is_dynamic || is_uniform_buffer || is_storage_buffer);

    VulkanBuffer result{device};

    const auto allocator = device.get_allocator();

    result.m_size = size;
    result.m_unit_size = size;
    result.m_is_dynamic = is_dynamic;
    result.m_is_frame_bound = is_frame_bound;

    VkBufferCreateInfo buffer_info{
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,
        .size = size,
        .usage = usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
    };

    VmaAllocationCreateInfo alloc_create_info{
        .flags = host_visible ? static_cast<VmaAllocationCreateFlags>(VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                                                                      VMA_ALLOCATION_CREATE_MAPPED_BIT)
                              : static_cast<VmaAllocationCreateFlags>(0),
        .usage = host_visible ? VMA_MEMORY_USAGE_AUTO : VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE,
    };

    if (is_dynamic || is_frame_bound)
    {
      u64 min_alignment = 1;
      u64 max_range = ~0ULL;

      if (is_uniform_buffer)
      {
        min_alignment = device.get_min_uniform_buffer_offset_alignment();
        max_range = device.get_max_uniform_buffer_range();
      }
      else if (is_storage_buffer)
      {
        min_alignment = device.get_min_storage_buffer_offset_alignment();
        max_range = device.get_max_storage_buffer_range();
      }

      if (size > max_range)
      {
        return fail("Single element size exceeds maximum descriptor binding range");
      }

      u64 aligned_stride = size;
      if (min_alignment > 0)
      {
        aligned_stride = (aligned_stride + min_alignment - 1) & ~(min_alignment - 1);
      }

      result.m_stride = aligned_stride;

      if (is_frame_bound)
        result.m_size = buffer_info.size = aligned_stride * device.get_swapchain().get_backbuffer_image_count();
    }
    else
    {
      result.m_stride = size;
    }

    VK_CALL(vmaCreateBuffer(allocator, &buffer_info, &alloc_create_info, &result.m_handle, &result.m_allocation,
                            &result.m_alloc_info),
            "Creating buffer");
    vmaSetAllocationName(allocator, result.m_allocation, debug_name);

    return result;
  }

  auto VulkanBuffer::destroy() -> void
  {
    vmaDestroyBuffer(m_device_ref.get_allocator(), m_handle, m_allocation);
    m_handle = VK_NULL_HANDLE;
  }

  auto VulkanBuffer::map(u32 frame_index) -> void *
  {
    if (m_alloc_info.pMappedData != nullptr)
      return static_cast<u8 *>(m_alloc_info.pMappedData) + frame_index * m_stride;

    void *mapped_data = nullptr;
    if (vmaMapMemory(m_device_ref.get_allocator(), m_allocation, &mapped_data) != VK_SUCCESS)
      return nullptr;

    return static_cast<u8 *>(mapped_data) + frame_index * m_stride;
  }

  auto VulkanBuffer::unmap() -> void
  {
    if (m_alloc_info.pMappedData != nullptr)
      return;

    vmaUnmapMemory(m_device_ref.get_allocator(), m_allocation);
  }

  auto VulkanBuffer::flush(u64 offset, u64 size) -> void
  {
    vmaFlushAllocation(m_device_ref.get_allocator(), m_allocation, offset, size);
  }

  auto VulkanBuffer::invalidate(u64 offset, u64 size) -> void
  {
    vmaInvalidateAllocation(m_device_ref.get_allocator(), m_allocation, offset, size);
  }

  auto VulkanBackend::create_buffers(Device device, Span<const BufferDesc> descs, Span<Buffer *const> out_handles)
      -> Result<void>
  {
    const auto dev = reinterpret_cast<VulkanDevice *>(device);

    u32 i{0};
    for (const auto &desc : descs)
    {
      const auto is_dynamic = (static_cast<u32>(desc.usage) & static_cast<u32>(EBufferUsage::DynamicOffsetUniform)) ||
                              (static_cast<u32>(desc.usage) & static_cast<u32>(EBufferUsage::DynamicOffsetStorage));

      const auto is_frame_bound = (static_cast<u32>(desc.usage) & static_cast<u32>(EBufferUsage::FrameBoundUniform)) ||
                                  (static_cast<u32>(desc.usage) & static_cast<u32>(EBufferUsage::FrameBoundStorage));
      auto buffer_res =
          VulkanBuffer::create(*dev, desc.size_bytes, map_buffer_usage_enum_to_vk(static_cast<u32>(desc.usage)),
                               is_dynamic, is_frame_bound, desc.cpu_visible, desc.debug_name);
      if (!buffer_res.has_value())
      {
        for (u32 j = 0; j < i; ++j)
        {
          const auto buffer = reinterpret_cast<VulkanBuffer *>(*out_handles[j]);
          buffer->destroy();
          delete buffer;
          *out_handles[j] = nullptr;
        }
        return au::fail(buffer_res.error());
      }
      *out_handles[i++] = reinterpret_cast<Buffer>(new VulkanBuffer(std::move(buffer_res.unwrap())));
    }

    return {};
  }

  auto VulkanBackend::destroy_buffers(Device device, Span<const Buffer> handles) -> void
  {
    AU_UNUSED(device);

    for (const auto handle : handles)
    {
      if (!handle)
        continue;

      const auto buffer = reinterpret_cast<VulkanBuffer *>(handle);
      buffer->destroy();
      delete buffer;
    }
  }

  auto VulkanBackend::map_frame_bound_buffer(Device device, Buffer buffer) -> void *
  {
    return reinterpret_cast<VulkanBuffer *>(buffer)->map(
        reinterpret_cast<VulkanDevice *>(device)->get_swapchain().get_current_frame_index());
  }

  auto VulkanBackend::map_buffer(Device device, Buffer buffer) -> void *
  {
    return reinterpret_cast<VulkanBuffer *>(buffer)->map(0);
  }

  auto VulkanBackend::unmap_buffer(Device device, Buffer buffer) -> void
  {
    reinterpret_cast<VulkanBuffer *>(buffer)->unmap();
  }

  auto VulkanBackend::invalidate_buffer(Device device, Buffer buffer) -> void
  {
    reinterpret_cast<VulkanBuffer *>(buffer)->invalidate();
  }
} // namespace ghi