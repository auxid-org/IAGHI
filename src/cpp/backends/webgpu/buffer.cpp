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
#include <auxid/validator.hpp>

module iaghi.webgpu;

import auxid;
import iaghi.types;
import iaghi.backend;

#include "../../../internal/webgpu_macros.hpp"

AU_PROFILE(trusted, "it calls the C functions of WebGPU, and only Device and Commands use it, which check first");

namespace iaghi::backend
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
  }

  auto WebGPUBuffer::write(u32 frame_index, u64 offset, Span<const u8> bytes) -> Result<bool>
  {
    const u64 start = (m_is_frame_bound ? frame_index * m_stride : 0u) + offset;
    if (m_host_visible)
    {
      // The queue takes only whole groups of 4 bytes. The bytes around come from the copy that the CPU keeps.
      std::memcpy(m_cpu_shadow.data() + start, bytes.data(), bytes.size());
      const u64 first = start & ~3ULL;
      const u64 last = std::min<u64>((start + bytes.size() + 3u) & ~3ULL, m_alloc_size);
      wgpuQueueWriteBuffer(m_device_ref.get_queue(), m_handle, first, m_cpu_shadow.data() + first,
                           static_cast<usize>(last - first));
      return true;
    }

    const usize whole = bytes.size() & ~usize{3};
    if ((start & 3u) != 0 || (whole != bytes.size() && start + bytes.size() != m_size))
      return fail(Status::InvalidArgument,
                  "on the web, offset and size must be multiples of 4 for a buffer that the CPU cannot see");
    if (whole > 0)
      wgpuQueueWriteBuffer(m_device_ref.get_queue(), m_handle, start, bytes.data(), whole);
    if (whole != bytes.size())
    {
      u8 rest[4]{};
      std::memcpy(rest, bytes.data() + whole, bytes.size() - whole);
      wgpuQueueWriteBuffer(m_device_ref.get_queue(), m_handle, start + whole, rest, sizeof(rest));
    }
    return true;
  }

  auto WebGPUBuffer::read(u64 offset, Span<u8> out) -> Result<void>
  {
    if (!m_host_visible)
      return fail(Status::Unsupported, "the CPU cannot see this buffer");
    if (!m_device_ref.supports_timed_wait())
      return fail(Status::Unsupported, "reading a buffer needs -sASYNCIFY or -sJSPI on the web");

    WGPUBufferDescriptor staging_desc = WGPU_BUFFER_DESCRIPTOR_INIT;
    staging_desc.label = wgpu_sv("iaghi_readback_staging");
    staging_desc.size = m_alloc_size;
    staging_desc.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
    staging_desc.mappedAtCreation = WGPU_FALSE;

    WGPUBuffer staging = wgpuDeviceCreateBuffer(m_device_ref.get_handle(), &staging_desc);
    if (!staging)
      return fail(Status::OutOfMemory, "no memory for reading a buffer");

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
    const bool is_mapped =
        wgpuInstanceWaitAny(m_device_ref.get_instance(), 1, &wait_info, UINT64_MAX) == WGPUWaitStatus_Success &&
        map_status == WGPUMapAsyncStatus_Success;
    if (is_mapped)
    {
      const void *mapped = wgpuBufferGetConstMappedRange(staging, 0, static_cast<usize>(m_alloc_size));
      if (mapped)
        std::memcpy(m_cpu_shadow.data(), mapped, static_cast<usize>(m_alloc_size));
      wgpuBufferUnmap(staging);
    }

    wgpuBufferDestroy(staging);
    wgpuBufferRelease(staging);
    if (!is_mapped)
      return fail(Status::IoError, "the GPU did not give the contents of a buffer");
    std::memcpy(out.data(), m_cpu_shadow.data() + offset, out.size());
    return {};
  }

  auto WebGPUBackend::create_buffers(Device device, Span<const BufferDesc> descs, Span<Buffer *const> out_handles)
      -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);

    u32 i{0};
    for (const auto &desc : descs)
    {
      const bool is_dynamic =
          (static_cast<u32>(desc.usage) & static_cast<u32>(BufferUsage::DynamicOffsetUniform)) != 0 ||
          (static_cast<u32>(desc.usage) & static_cast<u32>(BufferUsage::DynamicOffsetStorage)) != 0;

      const bool is_frame_bound =
          (static_cast<u32>(desc.usage) & static_cast<u32>(BufferUsage::FrameBoundUniform)) != 0 ||
          (static_cast<u32>(desc.usage) & static_cast<u32>(BufferUsage::FrameBoundStorage)) != 0;

      auto buffer_res =
          WebGPUBuffer::create(*dev, desc.size_bytes, map_buffer_usage_enum_to_wgpu(static_cast<u32>(desc.usage)),
                               is_dynamic, is_frame_bound, desc.cpu_visible != 0, desc.debug_name);
      if (!buffer_res.has_value())
      {
        for (u32 j = 0; j < i; ++j)
        {
          auto *buf = reinterpret_cast<WebGPUBuffer *>(*out_handles[j]);
          buf->destroy();
          drop(buf);
          *out_handles[j] = {};
        }
        return au::fail(buffer_res.error());
      }
      *out_handles[i++] = to_handle<Buffer>(keep(std::move(buffer_res.unwrap())));
    }

    return {};
  }

  auto WebGPUBackend::destroy_buffers(Device device, Span<const Buffer> handles) -> void
  {
    AU_UNUSED(device);

    for (const auto handle : handles)
    {
      if (is_null(handle))
        continue;
      auto *buf = reinterpret_cast<WebGPUBuffer *>(handle);
      buf->destroy();
      drop(buf);
    }
  }

  auto WebGPUBackend::write_buffer(Device device, Buffer buffer, u64 offset, Span<const u8> bytes) -> Result<bool>
  {
    return reinterpret_cast<WebGPUBuffer *>(buffer)->write(
        reinterpret_cast<WebGPUDevice *>(device)->get_swapchain().get_current_frame_index(), offset, bytes);
  }

  auto WebGPUBackend::read_buffer(Device device, Buffer buffer, u64 offset, Span<u8> out) -> Result<void>
  {
    AU_UNUSED(device);
    return reinterpret_cast<WebGPUBuffer *>(buffer)->read(offset, out);
  }
} // namespace iaghi::backend
