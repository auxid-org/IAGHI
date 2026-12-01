// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

module;

#include <algorithm>
#include <cassert>
#include <cstring>
#include <utility>

#include <webgpu/webgpu.h>

#include <auxid/macros.hpp>

module iaghi.webgpu;

import auxid;
import iaghi.definitions;

#include "../../../internal/webgpu_macros.hpp"

namespace ghi
{
  using namespace au;

  auto WebGPUBuffer::create(WebGPUDevice &device, u64 size, WGPUBufferUsage usage, bool is_dynamic, bool is_frame_bound,
                            bool host_visible, const char *debug_name) -> Result<WebGPUBuffer>
  {
    const bool is_uniform = (usage & WGPUBufferUsage_Uniform) != 0;
    const bool is_storage = (usage & WGPUBufferUsage_Storage) != 0;

    assert(!is_dynamic || is_uniform || is_storage);

    WebGPUBuffer result{device};
    result.m_size = size;
    result.m_unit_size = size;
    result.m_is_dynamic = is_dynamic;
    result.m_is_frame_bound = is_frame_bound;
    result.m_host_visible = host_visible;

    if (is_dynamic || is_frame_bound)
    {
      u64 min_alignment = 4;
      u64 max_range = ~0ULL;

      if (is_uniform)
      {
        min_alignment = device.get_min_uniform_buffer_offset_alignment();
        max_range = device.get_max_uniform_buffer_range();
      }
      else if (is_storage)
      {
        min_alignment = device.get_min_storage_buffer_offset_alignment();
        max_range = device.get_max_storage_buffer_range();
      }

      if (size > max_range)
        return fail("Single element size exceeds maximum WebGPU descriptor binding range");

      u64 aligned_stride = std::max<u64>(4u, size);
      if (min_alignment > 0)
        aligned_stride = (aligned_stride + min_alignment - 1) & ~(min_alignment - 1);

      result.m_stride = aligned_stride;

      if (is_frame_bound)
        result.m_size = aligned_stride * device.get_swapchain().get_backbuffer_image_count();
    }
    else
    {
      result.m_stride = size;
    }

    // WebGPU requires buffer sizes and queue writes to be 4-byte aligned (minimum 4 bytes).
    u64 alloc_size = std::max<u64>(4u, (result.m_size + 3u) & ~3ULL);
    if (is_uniform)
      alloc_size = std::max<u64>(16u, (alloc_size + 15u) & ~15ULL);
    result.m_alloc_size = alloc_size;

    // WebGPU buffers cannot combine MapWrite with GPU usages (Uniform/Storage/Vertex/Index).
    // CPU-visible buffers use a host shadow buffer flushed via wgpuQueueWriteBuffer on unmap,
    // and optional staging readback via CopySrc on invalidate.
    WGPUBufferUsage wgpu_usage = usage | WGPUBufferUsage_CopyDst;
    if (host_visible)
      wgpu_usage |= WGPUBufferUsage_CopySrc;

    WGPUBufferDescriptor desc = WGPU_BUFFER_DESCRIPTOR_INIT;
    desc.label = wgpu_sv(debug_name);
    desc.size = alloc_size;
    desc.usage = wgpu_usage;
    desc.mappedAtCreation = WGPU_FALSE;

    device.push_error_scope();
    result.m_handle = wgpuDeviceCreateBuffer(device.get_handle(), &desc);
    if (auto scope = device.pop_error_scope("WebGPU buffer"); !scope || !result.m_handle)
    {
      result.destroy();
      if (!scope)
        return fail(scope.error());
      return fail("Failed to create WebGPU buffer");
    }

    if (host_visible)
      result.m_cpu_shadow.resize(static_cast<usize>(alloc_size), 0u);

    return result;
  }

  auto WebGPUBuffer::destroy() -> void
  {
    if (m_handle)
    {
      wgpuBufferRelease(m_handle);
      m_handle = nullptr;
    }
    m_cpu_shadow.clear();
    m_is_mapped = false;
  }

  auto WebGPUBuffer::map(u32 frame_index) -> void *
  {
    if (!m_host_visible || m_cpu_shadow.empty())
      return nullptr;

    const u64 offset = m_is_frame_bound ? (static_cast<u64>(frame_index) * m_stride) : 0u;
    if (offset >= m_cpu_shadow.size())
      return nullptr;

    m_mapped_frame_index = frame_index;
    m_is_mapped = true;
    return m_cpu_shadow.data() + offset;
  }

  auto WebGPUBuffer::unmap() -> void
  {
    if (!m_host_visible || !m_is_mapped || !m_handle)
      return;

    const u64 offset = m_is_frame_bound ? (static_cast<u64>(m_mapped_frame_index) * m_stride) : 0u;
    const u64 slice_bytes = m_is_frame_bound ? m_unit_size : m_size;
    u64 copy_bytes = (slice_bytes + 3u) & ~3ULL;
    if (offset + copy_bytes > m_alloc_size)
      copy_bytes = m_alloc_size - offset;

    if (copy_bytes > 0)
    {
      wgpuQueueWriteBuffer(m_device_ref.get_queue(), m_handle, offset, m_cpu_shadow.data() + offset,
                           static_cast<usize>(copy_bytes));
    }

    m_is_mapped = false;
  }

  auto WebGPUBuffer::invalidate() -> void
  {
    if (!m_host_visible || !m_handle || m_alloc_size == 0)
      return;

    auto &logger = auxid::get_thread_logger();
    if (!m_device_ref.supports_timed_wait())
    {
      logger.warn("WebGPU invalidate_buffer requires TimedWaitAny (-sASYNCIFY or -sJSPI on Emscripten)");
      return;
    }

    WGPUBufferDescriptor staging_desc = WGPU_BUFFER_DESCRIPTOR_INIT;
    staging_desc.label = wgpu_sv("iaghi_readback_staging");
    staging_desc.size = m_alloc_size;
    staging_desc.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
    staging_desc.mappedAtCreation = WGPU_FALSE;

    WGPUBuffer staging = wgpuDeviceCreateBuffer(m_device_ref.get_handle(), &staging_desc);
    if (!staging)
      return;

    WGPUCommandEncoderDescriptor enc_desc = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(m_device_ref.get_handle(), &enc_desc);
    wgpuCommandEncoderCopyBufferToBuffer(encoder, m_handle, 0, staging, 0, m_alloc_size);
    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuQueueSubmit(m_device_ref.get_queue(), 1, &cmd);
    wgpuCommandBufferRelease(cmd);
    wgpuCommandEncoderRelease(encoder);

    WGPUMapAsyncStatus map_status = WGPUMapAsyncStatus_Error;
    WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_WaitAnyOnly;
    cb.userdata1 = &map_status;
    cb.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void *userdata1, void *) {
      *static_cast<WGPUMapAsyncStatus *>(userdata1) = status;
    };

    WGPUFuture map_future =
        wgpuBufferMapAsync(staging, WGPUMapMode_Read, 0, static_cast<usize>(m_alloc_size), cb);
    WGPUFutureWaitInfo wait_info{map_future, WGPU_FALSE};
    if (wgpuInstanceWaitAny(m_device_ref.get_instance(), 1, &wait_info, UINT64_MAX) == WGPUWaitStatus_Success &&
        map_status == WGPUMapAsyncStatus_Success)
    {
      const void *mapped = wgpuBufferGetConstMappedRange(staging, 0, static_cast<usize>(m_alloc_size));
      if (mapped)
        std::memcpy(m_cpu_shadow.data(), mapped, static_cast<usize>(m_alloc_size));
      wgpuBufferUnmap(staging);
    }

    wgpuBufferDestroy(staging);
    wgpuBufferRelease(staging);
  }

  auto WebGPUBackend::create_buffers(Device device, Span<const BufferDesc> descs, Span<Buffer *const> out_handles)
      -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);

    u32 i{0};
    for (const auto &desc : descs)
    {
      const bool is_dynamic =
          (static_cast<u32>(desc.usage) & static_cast<u32>(EBufferUsage::DynamicOffsetUniform)) != 0 ||
          (static_cast<u32>(desc.usage) & static_cast<u32>(EBufferUsage::DynamicOffsetStorage)) != 0;

      const bool is_frame_bound =
          (static_cast<u32>(desc.usage) & static_cast<u32>(EBufferUsage::FrameBoundUniform)) != 0 ||
          (static_cast<u32>(desc.usage) & static_cast<u32>(EBufferUsage::FrameBoundStorage)) != 0;

      auto buffer_res =
          WebGPUBuffer::create(*dev, desc.size_bytes, map_buffer_usage_enum_to_wgpu(static_cast<u32>(desc.usage)),
                               is_dynamic, is_frame_bound, desc.cpu_visible != 0, desc.debug_name);
      if (!buffer_res.has_value())
      {
        for (u32 j = 0; j < i; ++j)
        {
          auto *buf = reinterpret_cast<WebGPUBuffer *>(*out_handles[j]);
          buf->destroy();
          delete buf;
          *out_handles[j] = nullptr;
        }
        return au::fail(buffer_res.error());
      }
      *out_handles[i++] = reinterpret_cast<Buffer>(new WebGPUBuffer(std::move(buffer_res.unwrap())));
    }

    return {};
  }

  auto WebGPUBackend::destroy_buffers(Device device, Span<const Buffer> handles) -> void
  {
    AU_UNUSED(device);

    for (const auto handle : handles)
    {
      if (!handle)
        continue;
      auto *buf = reinterpret_cast<WebGPUBuffer *>(handle);
      buf->destroy();
      delete buf;
    }
  }

  auto WebGPUBackend::map_frame_bound_buffer(Device device, Buffer buffer) -> void *
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    return reinterpret_cast<WebGPUBuffer *>(buffer)->map(dev->get_swapchain().get_current_frame_index());
  }

  auto WebGPUBackend::map_buffer(Device device, Buffer buffer) -> void *
  {
    AU_UNUSED(device);
    return reinterpret_cast<WebGPUBuffer *>(buffer)->map(0);
  }

  auto WebGPUBackend::unmap_buffer(Device device, Buffer buffer) -> void
  {
    AU_UNUSED(device);
    reinterpret_cast<WebGPUBuffer *>(buffer)->unmap();
  }

  auto WebGPUBackend::invalidate_buffer(Device device, Buffer buffer) -> void
  {
    AU_UNUSED(device);
    reinterpret_cast<WebGPUBuffer *>(buffer)->invalidate();
  }
} // namespace ghi
