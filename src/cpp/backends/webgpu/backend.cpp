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
#include <cstring>
#include <functional>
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

  auto WebGPUCommandBuffer::reset(WebGPUDevice *dev, WGPUCommandEncoder enc) -> void
  {
    ensure_render_pass_ended();
    ensure_compute_pass_ended();
    if (encoder)
    {
      wgpuCommandEncoderRelease(encoder);
      encoder = nullptr;
    }
    device = dev;
    encoder = enc;
    pending_graphics_pipeline = nullptr;
    active_pipeline = nullptr;
  }

  auto WebGPUCommandBuffer::ensure_compute_pass_ended() -> void
  {
    if (compute_pass)
    {
      wgpuComputePassEncoderEnd(compute_pass);
      wgpuComputePassEncoderRelease(compute_pass);
      compute_pass = nullptr;
    }
  }

  auto WebGPUCommandBuffer::ensure_render_pass_ended() -> void
  {
    if (render_pass)
    {
      wgpuRenderPassEncoderEnd(render_pass);
      wgpuRenderPassEncoderRelease(render_pass);
      render_pass = nullptr;
    }
  }

  auto WebGPUCommandBuffer::finish_and_release() -> WGPUCommandBuffer
  {
    ensure_render_pass_ended();
    ensure_compute_pass_ended();
    pending_graphics_pipeline = nullptr;
    active_pipeline = nullptr;

    if (!encoder)
      return nullptr;

    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuCommandEncoderRelease(encoder);
    encoder = nullptr;
    return cmd;
  }

  auto WebGPUBackend::is_wgpu_depth_format(WGPUTextureFormat format) -> bool
  {
    return format == WGPUTextureFormat_Depth16Unorm || format == WGPUTextureFormat_Depth24Plus ||
           format == WGPUTextureFormat_Depth24PlusStencil8 || format == WGPUTextureFormat_Depth32Float ||
           format == WGPUTextureFormat_Depth32FloatStencil8;
  }

  auto WebGPUBackend::is_wgpu_depth_stencil_format(WGPUTextureFormat format) -> bool
  {
    return format == WGPUTextureFormat_Depth24PlusStencil8 || format == WGPUTextureFormat_Depth32FloatStencil8;
  }

  auto WebGPUBackend::map_format_enum_to_wgpu(Format format) -> WGPUTextureFormat
  {
    switch (format)
    {
    case Format::Undefined:
      return WGPUTextureFormat_Undefined;

    case Format::R8Unorm:
      return WGPUTextureFormat_R8Unorm;

    case Format::R8G8B8A8Unorm:
      return WGPUTextureFormat_RGBA8Unorm;
    case Format::R8G8B8A8Srgb:
      return WGPUTextureFormat_RGBA8UnormSrgb;
    case Format::B8G8R8A8Srgb:
      return WGPUTextureFormat_BGRA8UnormSrgb;
    case Format::B8G8R8A8Unorm:
      return WGPUTextureFormat_BGRA8Unorm;

    case Format::R32Uint:
      return WGPUTextureFormat_R32Uint;
    case Format::R32Float:
      return WGPUTextureFormat_R32Float;
    case Format::R32G32Float:
      return WGPUTextureFormat_RG32Float;
    case Format::R32G32B32Float:
      return WGPUTextureFormat_Undefined; // Not a valid WebGPU texture format (vertex-only)
    case Format::R32G32B32A32Float:
      return WGPUTextureFormat_RGBA32Float;

    case Format::D16Unorm:
      return WGPUTextureFormat_Depth16Unorm;
    case Format::D16UnormS8Uint:
    case Format::D24UnormS8Uint:
      return WGPUTextureFormat_Depth24PlusStencil8;
    case Format::D32Sfloat:
      return WGPUTextureFormat_Depth32Float;
    case Format::D32SfloatS8Uint:
      return WGPUTextureFormat_Depth32FloatStencil8;

    case Format::Bc1RgbUnormBlock:
    case Format::Bc1RgbaUnormBlock:
      return WGPUTextureFormat_BC1RGBAUnorm;
    case Format::Bc1RgbSrgbBlock:
    case Format::Bc1RgbaSrgbBlock:
      return WGPUTextureFormat_BC1RGBAUnormSrgb;
    case Format::Bc2UnormBlock:
      return WGPUTextureFormat_BC2RGBAUnorm;
    case Format::Bc2SrgbBlock:
      return WGPUTextureFormat_BC2RGBAUnormSrgb;
    case Format::Bc3UnormBlock:
      return WGPUTextureFormat_BC3RGBAUnorm;
    case Format::Bc3SrgbBlock:
      return WGPUTextureFormat_BC3RGBAUnormSrgb;
    case Format::Bc5UnormBlock:
      return WGPUTextureFormat_BC5RGUnorm;
    case Format::Bc5SnormBlock:
      return WGPUTextureFormat_BC5RGSnorm;

    default:
      return WGPUTextureFormat_Undefined;
    }
  }

  auto WebGPUBackend::map_wgpu_to_format_enum(WGPUTextureFormat format) -> Format
  {
    switch (format)
    {
    case WGPUTextureFormat_Undefined:
      return Format::Undefined;

    case WGPUTextureFormat_R8Unorm:
      return Format::R8Unorm;

    case WGPUTextureFormat_RGBA8Unorm:
      return Format::R8G8B8A8Unorm;
    case WGPUTextureFormat_RGBA8UnormSrgb:
      return Format::R8G8B8A8Srgb;
    case WGPUTextureFormat_BGRA8UnormSrgb:
      return Format::B8G8R8A8Srgb;
    case WGPUTextureFormat_BGRA8Unorm:
      return Format::B8G8R8A8Unorm;

    case WGPUTextureFormat_R32Uint:
      return Format::R32Uint;
    case WGPUTextureFormat_R32Float:
      return Format::R32Float;
    case WGPUTextureFormat_RG32Float:
      return Format::R32G32Float;
    case WGPUTextureFormat_RGBA32Float:
      return Format::R32G32B32A32Float;

    case WGPUTextureFormat_Depth16Unorm:
      return Format::D16Unorm;
    case WGPUTextureFormat_Depth24PlusStencil8:
      return Format::D24UnormS8Uint;
    case WGPUTextureFormat_Depth32Float:
      return Format::D32Sfloat;
    case WGPUTextureFormat_Depth32FloatStencil8:
      return Format::D32SfloatS8Uint;

    case WGPUTextureFormat_BC1RGBAUnorm:
      return Format::Bc1RgbaUnormBlock;
    case WGPUTextureFormat_BC1RGBAUnormSrgb:
      return Format::Bc1RgbaSrgbBlock;
    case WGPUTextureFormat_BC2RGBAUnorm:
      return Format::Bc2UnormBlock;
    case WGPUTextureFormat_BC2RGBAUnormSrgb:
      return Format::Bc2SrgbBlock;
    case WGPUTextureFormat_BC3RGBAUnorm:
      return Format::Bc3UnormBlock;
    case WGPUTextureFormat_BC3RGBAUnormSrgb:
      return Format::Bc3SrgbBlock;
    case WGPUTextureFormat_BC5RGUnorm:
      return Format::Bc5UnormBlock;
    case WGPUTextureFormat_BC5RGSnorm:
      return Format::Bc5SnormBlock;

    default:
      return Format::Undefined;
    }
  }

  auto WebGPUBackend::map_vertex_format_enum_to_wgpu(Format format) -> WGPUVertexFormat
  {
    switch (format)
    {
    case Format::R32Uint:
      return WGPUVertexFormat_Uint32;
    case Format::R32Float:
      return WGPUVertexFormat_Float32;
    case Format::R32G32Float:
      return WGPUVertexFormat_Float32x2;
    case Format::R32G32B32Float:
      return WGPUVertexFormat_Float32x3;
    case Format::R32G32B32A32Float:
      return WGPUVertexFormat_Float32x4;
    case Format::R8G8B8A8Unorm:
      return WGPUVertexFormat_Unorm8x4;
    default:
      return WGPUVertexFormat_Force32;
    }
  }

  auto WebGPUBackend::map_shader_stage_enum_to_wgpu(ShaderStage stage) -> WGPUShaderStage
  {
    WGPUShaderStage flags = WGPUShaderStage_None;
    const u32 bits = static_cast<u32>(stage);

    if (bits & static_cast<u32>(ShaderStage::Vertex))
      flags |= WGPUShaderStage_Vertex;
    if (bits & static_cast<u32>(ShaderStage::Fragment))
      flags |= WGPUShaderStage_Fragment;
    if (bits & static_cast<u32>(ShaderStage::Compute))
      flags |= WGPUShaderStage_Compute;

    return flags;
  }

  auto WebGPUBackend::map_buffer_usage_enum_to_wgpu(u32 usage_flags) -> WGPUBufferUsage
  {
    WGPUBufferUsage result = WGPUBufferUsage_None;

    if (usage_flags & static_cast<u32>(BufferUsage::Vertex))
      result |= WGPUBufferUsage_Vertex;
    if (usage_flags & static_cast<u32>(BufferUsage::Index))
      result |= WGPUBufferUsage_Index;

    if ((usage_flags & static_cast<u32>(BufferUsage::StaticUniform)) ||
        (usage_flags & static_cast<u32>(BufferUsage::FrameBoundUniform)) ||
        (usage_flags & static_cast<u32>(BufferUsage::DynamicOffsetUniform)))
    {
      result |= WGPUBufferUsage_Uniform;
    }

    if ((usage_flags & static_cast<u32>(BufferUsage::StaticStorage)) ||
        (usage_flags & static_cast<u32>(BufferUsage::FrameBoundStorage)) ||
        (usage_flags & static_cast<u32>(BufferUsage::DynamicOffsetStorage)))
    {
      result |= WGPUBufferUsage_Storage;
    }

    if (usage_flags & static_cast<u32>(BufferUsage::TransferSrc))
      result |= WGPUBufferUsage_CopySrc;
    if (usage_flags & static_cast<u32>(BufferUsage::TransferDst))
      result |= WGPUBufferUsage_CopyDst;
    if (usage_flags & static_cast<u32>(BufferUsage::Indirect))
      result |= WGPUBufferUsage_Indirect;

    return result;
  }

  auto WebGPUBackend::map_input_rate_enum_to_wgpu(InputRate rate) -> WGPUVertexStepMode
  {
    switch (rate)
    {
    case InputRate::Instance:
      return WGPUVertexStepMode_Instance;
    case InputRate::Vertex:
    default:
      return WGPUVertexStepMode_Vertex;
    }
  }

  auto WebGPUBackend::map_cull_mode_to_wgpu(CullMode mode) -> WGPUCullMode
  {
    switch (mode)
    {
    case CullMode::Back:
      return WGPUCullMode_Back;
    case CullMode::Front:
      return WGPUCullMode_Front;
    case CullMode::None:
    default:
      return WGPUCullMode_None;
    }
  }

  auto WebGPUBackend::map_primitive_type_to_wgpu(PrimitiveType type) -> WGPUPrimitiveTopology
  {
    switch (type)
    {
    case PrimitiveType::PointList:
      return WGPUPrimitiveTopology_PointList;
    case PrimitiveType::LineList:
      return WGPUPrimitiveTopology_LineList;
    case PrimitiveType::LineStrip:
      return WGPUPrimitiveTopology_LineStrip;
    case PrimitiveType::TriangleStrip:
      return WGPUPrimitiveTopology_TriangleStrip;
    case PrimitiveType::TriangleList:
    default:
      return WGPUPrimitiveTopology_TriangleList;
    }
  }

  auto WebGPUBackend::map_blend_mode_to_wgpu(BlendMode mode, WGPUBlendState &out_state) -> bool
  {
    out_state = WGPU_BLEND_STATE_INIT;

    switch (mode)
    {
    case BlendMode::Opaque:
      return false;

    case BlendMode::Alpha:
      out_state.color.srcFactor = WGPUBlendFactor_SrcAlpha;
      out_state.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
      out_state.color.operation = WGPUBlendOperation_Add;
      out_state.alpha.srcFactor = WGPUBlendFactor_One;
      out_state.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
      out_state.alpha.operation = WGPUBlendOperation_Add;
      return true;

    case BlendMode::Premultiplied:
      out_state.color.srcFactor = WGPUBlendFactor_One;
      out_state.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
      out_state.color.operation = WGPUBlendOperation_Add;
      out_state.alpha.srcFactor = WGPUBlendFactor_One;
      out_state.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
      out_state.alpha.operation = WGPUBlendOperation_Add;
      return true;

    case BlendMode::Additive:
      out_state.color.srcFactor = WGPUBlendFactor_One;
      out_state.color.dstFactor = WGPUBlendFactor_One;
      out_state.color.operation = WGPUBlendOperation_Add;
      out_state.alpha.srcFactor = WGPUBlendFactor_One;
      out_state.alpha.dstFactor = WGPUBlendFactor_One;
      out_state.alpha.operation = WGPUBlendOperation_Add;
      return true;

    case BlendMode::Multiply:
      out_state.color.srcFactor = WGPUBlendFactor_Dst;
      out_state.color.dstFactor = WGPUBlendFactor_Zero;
      out_state.color.operation = WGPUBlendOperation_Add;
      out_state.alpha.srcFactor = WGPUBlendFactor_DstAlpha;
      out_state.alpha.dstFactor = WGPUBlendFactor_Zero;
      out_state.alpha.operation = WGPUBlendOperation_Add;
      return true;

    case BlendMode::Modulate:
      out_state.color.srcFactor = WGPUBlendFactor_Zero;
      out_state.color.dstFactor = WGPUBlendFactor_Src;
      out_state.color.operation = WGPUBlendOperation_Add;
      out_state.alpha.srcFactor = WGPUBlendFactor_Zero;
      out_state.alpha.dstFactor = WGPUBlendFactor_SrcAlpha;
      out_state.alpha.operation = WGPUBlendOperation_Add;
      return true;

    default:
      return false;
    }
  }
} // namespace iaghi::backend

namespace iaghi::backend
{
  auto WebGPUBackend::create_device(const InitInfo &init_info) -> Result<Device>
  {
    AU_TRY_VAR(dev, WebGPUDevice::create(init_info));
    return to_handle<Device>(dev);
  }

  auto WebGPUBackend::create_device_async(const InitInfo &init_info, std::function<void(Result<Device>)> on_complete)
      -> void
  {
    WebGPUDevice::create_async(init_info, std::move(on_complete));
  }

  auto WebGPUBackend::destroy_device(Device device) -> void
  {
    if (is_null(device))
      return;
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    dev->destroy();
    drop(dev);
  }

  auto WebGPUBackend::resize_swapchain(Device device, u32 width, u32 height) -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    return dev->m_swapchain.recreate(*dev, width, height);
  }

  auto WebGPUBackend::get_swapchain_format(Device device) -> Format
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    return map_wgpu_to_format_enum(dev->m_swapchain.get_color_format());
  }

  auto WebGPUBackend::get_swapchain_depth_format(Device device) -> Format
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    return map_wgpu_to_format_enum(dev->m_swapchain.get_depth_format());
  }

  auto WebGPUBackend::get_swapchain_extent(Device device, u32 &width, u32 &height) -> void
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    width = dev->m_swapchain.get_width();
    height = dev->m_swapchain.get_height();
  }

  auto WebGPUBackend::get_swapchain_image_count(Device device) -> u32
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    return dev->m_swapchain.get_backbuffer_image_count();
  }

  auto WebGPUBackend::begin_frame(Device device) -> Result<CommandBuffer>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);

    const bool has_image = AU_TRY(dev->m_swapchain.acquire_next(*dev));
    if (!has_image)
      return CommandBuffer{};

    WGPUCommandEncoderDescriptor enc_desc = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(dev->m_device, &enc_desc);
    if (!encoder)
      return fail("Failed to create WebGPU command encoder");

    dev->m_frame_cmd.reset(dev, encoder);
    return to_handle<CommandBuffer>(&dev->m_frame_cmd);
  }

  auto WebGPUBackend::end_frame(Device device) -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);

    WGPUCommandBuffer cmd = dev->m_frame_cmd.finish_and_release();
    if (cmd)
    {
      wgpuQueueSubmit(dev->m_queue, 1, &cmd);
      wgpuCommandBufferRelease(cmd);
    }

    dev->m_swapchain.present(*dev);
    if (!cmd)
      return fail("Failed to finish the WebGPU commands of a frame");
    return {};
  }

  auto WebGPUBackend::get_active_frame_index(Device device) -> u32
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    return dev->m_swapchain.get_current_frame_index();
  }

  auto WebGPUBackend::copy_backbuffer_to_cpu(Device device, Span<u8> out_data) -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    if (!dev->supports_timed_wait())
    {
      return fail("WebGPU copy_backbuffer_to_cpu requires TimedWaitAny (-sASYNCIFY or -sJSPI on Emscripten)");
    }

    WGPUTexture backbuffer = dev->m_swapchain.get_backbuffer_texture();
    if (!backbuffer)
      return fail("No backbuffer texture available for CPU readback (use offscreen mode)");

    const u32 width = dev->m_swapchain.get_width();
    const u32 height = dev->m_swapchain.get_height();
    const u32 bpp = iaghi::get_format_byte_size(map_wgpu_to_format_enum(dev->m_swapchain.get_color_format()));
    const u32 unaligned_row = width * bpp;
    const u64 expected_size = static_cast<u64>(unaligned_row) * height;

    if (out_data.size() < expected_size)
      return fail("Output buffer is too small for backbuffer copy");

    // WebGPU requires CopyTextureToBuffer bytesPerRow to be a multiple of 256.
    const u32 aligned_row = (unaligned_row + 255u) & ~255u;
    const u64 staging_size = static_cast<u64>(aligned_row) * height;

    WGPUBufferDescriptor buf_desc = WGPU_BUFFER_DESCRIPTOR_INIT;
    buf_desc.label = wgpu_sv("iaghi_backbuffer_readback");
    buf_desc.size = staging_size;
    buf_desc.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
    buf_desc.mappedAtCreation = WGPU_FALSE;

    WGPUBuffer staging = wgpuDeviceCreateBuffer(dev->m_device, &buf_desc);
    if (!staging)
      return fail("Failed to create WebGPU readback staging buffer");

    WGPUCommandEncoderDescriptor enc_desc = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(dev->m_device, &enc_desc);

    WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    src.texture = backbuffer;
    src.mipLevel = 0;
    src.origin = WGPUOrigin3D{0, 0, 0};
    src.aspect = WGPUTextureAspect_All;

    WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    dst.buffer = staging;
    dst.layout.offset = 0;
    dst.layout.bytesPerRow = aligned_row;
    dst.layout.rowsPerImage = height;

    const WGPUExtent3D extent{width, height, 1u};
    wgpuCommandEncoderCopyTextureToBuffer(encoder, &src, &dst, &extent);

    WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuQueueSubmit(dev->m_queue, 1, &cmd);
    wgpuCommandBufferRelease(cmd);
    wgpuCommandEncoderRelease(encoder);

    WGPUMapAsyncStatus map_status = WGPUMapAsyncStatus_Error;
    WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_WaitAnyOnly;
    cb.userdata1 = &map_status;
    cb.callback = [](WGPUMapAsyncStatus status, WGPUStringView, void *userdata1, void *) {
      *static_cast<WGPUMapAsyncStatus *>(userdata1) = status;
    };

    WGPUFuture future = wgpuBufferMapAsync(staging, WGPUMapMode_Read, 0, static_cast<usize>(staging_size), cb);
    WGPUFutureWaitInfo wait_info{future, WGPU_FALSE};
    const WGPUWaitStatus ws = wgpuInstanceWaitAny(dev->m_instance, 1, &wait_info, UINT64_MAX);
    if (ws != WGPUWaitStatus_Success || map_status != WGPUMapAsyncStatus_Success)
    {
      wgpuBufferDestroy(staging);
      wgpuBufferRelease(staging);
      return fail("Failed to map WebGPU backbuffer readback staging buffer");
    }

    const auto *mapped = static_cast<const u8 *>(wgpuBufferGetConstMappedRange(staging, 0, static_cast<usize>(staging_size)));
    if (mapped)
    {
      if (aligned_row == unaligned_row)
      {
        std::memcpy(out_data.data(), mapped, static_cast<usize>(expected_size));
      }
      else
      {
        for (u32 y = 0; y < height; ++y)
          std::memcpy(out_data.data() + static_cast<usize>(y) * unaligned_row,
                      mapped + static_cast<usize>(y) * aligned_row, unaligned_row);
      }
    }

    wgpuBufferUnmap(staging);
    wgpuBufferDestroy(staging);
    wgpuBufferRelease(staging);
    return {};
  }

  auto WebGPUBackend::wait_idle(Device device) -> void
  {
    reinterpret_cast<WebGPUDevice *>(device)->wait_idle();
  }

  auto WebGPUBackend::execute_single_time_commands(Device device,
                                                   const std::function<void(CommandBuffer)> &commands_callback)
      -> Result<void>
  {
    return reinterpret_cast<WebGPUDevice *>(device)->execute_single_time_commands(commands_callback);
  }
} // namespace iaghi::backend

namespace iaghi::backend
{
  auto WebGPUBackend::cmd_copy_buffer(CommandBuffer cmd, Buffer src, Buffer dst, u64 size, u64 src_offset,
                                      u64 dst_offset) -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    auto *src_buf = reinterpret_cast<WebGPUBuffer *>(src);
    auto *dst_buf = reinterpret_cast<WebGPUBuffer *>(dst);
    if (!cb || !cb->encoder || !src_buf || !dst_buf)
      return;

    cb->ensure_render_pass_ended();
    cb->ensure_compute_pass_ended();

    const u64 aligned_size = (size + 3u) & ~3ULL;
    wgpuCommandEncoderCopyBufferToBuffer(cb->encoder, src_buf->get_handle(), src_offset, dst_buf->get_handle(),
                                         dst_offset, aligned_size);
  }

  auto WebGPUBackend::cmd_bind_vertex_buffers(CommandBuffer cmd, u32 first_binding, Span<const Buffer> buffers,
                                              Span<const u64> offsets) -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    if (!cb || !cb->render_pass)
      return;

    for (u32 i = 0; i < buffers.size(); ++i)
    {
      const auto *buf = reinterpret_cast<const WebGPUBuffer *>(buffers[i]);
      wgpuRenderPassEncoderSetVertexBuffer(cb->render_pass, first_binding + i, buf->get_handle(), offsets[i],
                                           WGPU_WHOLE_SIZE);
    }
  }

  auto WebGPUBackend::cmd_bind_index_buffer(CommandBuffer cmd, Buffer buffer, u64 offset, bool use_32_bit_indices)
      -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    if (!cb || !cb->render_pass || is_null(buffer))
      return;

    const auto *buf = reinterpret_cast<const WebGPUBuffer *>(buffer);
    const WGPUIndexFormat fmt = use_32_bit_indices ? WGPUIndexFormat_Uint32 : WGPUIndexFormat_Uint16;
    wgpuRenderPassEncoderSetIndexBuffer(cb->render_pass, buf->get_handle(), fmt, offset, WGPU_WHOLE_SIZE);
  }

  auto WebGPUBackend::cmd_begin_pipeline(CommandBuffer cmd, Pipeline pipeline) -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    auto *pipe = reinterpret_cast<WebGPUPipelineBase *>(pipeline);
    if (!cb || !pipe)
      return;

    if (pipe->is_compute())
    {
      cb->ensure_render_pass_ended();
      if (!cb->compute_pass)
      {
        WGPUComputePassDescriptor cp_desc = WGPU_COMPUTE_PASS_DESCRIPTOR_INIT;
        cb->compute_pass = wgpuCommandEncoderBeginComputePass(cb->encoder, &cp_desc);
      }
      auto *comp = static_cast<WebGPUComputePipeline *>(pipe);
      wgpuComputePassEncoderSetPipeline(cb->compute_pass, comp->get_handle());
      cb->active_pipeline = pipe;
    }
    else
    {
      cb->ensure_compute_pass_ended();
      cb->pending_graphics_pipeline = pipe;
      if (cb->render_pass)
      {
        auto *gfx = static_cast<WebGPUGraphicsPipeline *>(pipe);
        wgpuRenderPassEncoderSetPipeline(cb->render_pass, gfx->get_handle());
        cb->active_pipeline = pipe;
      }
    }
  }

  auto WebGPUBackend::cmd_end_pipeline(CommandBuffer cmd, Pipeline pipeline) -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    auto *pipe = reinterpret_cast<WebGPUPipelineBase *>(pipeline);
    if (!cb || !pipe)
      return;

    if (pipe->is_compute())
    {
      cb->ensure_compute_pass_ended();
      if (cb->active_pipeline == pipe)
        cb->active_pipeline = nullptr;
    }
    else
    {
      if (cb->pending_graphics_pipeline == pipe)
        cb->pending_graphics_pipeline = nullptr;
      if (cb->active_pipeline == pipe)
        cb->active_pipeline = nullptr;
    }
  }

  auto WebGPUBackend::cmd_begin_rendering(Device device, CommandBuffer cmd, const RenderingInfo &info) -> void
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    if (!dev || !cb || !cb->encoder)
      return;

    cb->ensure_compute_pass_ended();
    cb->ensure_render_pass_ended();

    Vec<WGPURenderPassColorAttachment> color_attachments;
    color_attachments.reserve(info.color_attachments.size());

    for (const auto &att : info.color_attachments)
    {
      WGPUTextureView view = !is_null(att.texture) ? reinterpret_cast<WebGPUImage *>(att.texture)->get_view()
                                         : dev->m_swapchain.get_backbuffer_view();

      WGPUTextureView resolve_view =
          !is_null(att.resolve_target) ? reinterpret_cast<WebGPUImage *>(att.resolve_target)->get_view() : nullptr;

      WGPURenderPassColorAttachment ca = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
      ca.view = view;
      ca.resolveTarget = resolve_view;
      ca.loadOp = att.load_op_clear ? WGPULoadOp_Clear : WGPULoadOp_Load;
      ca.storeOp = att.store_op_store ? WGPUStoreOp_Store : WGPUStoreOp_Discard;
      ca.clearValue = WGPUColor{
          static_cast<f64>(att.clear_color[0]),
          static_cast<f64>(att.clear_color[1]),
          static_cast<f64>(att.clear_color[2]),
          static_cast<f64>(att.clear_color[3]),
      };
      color_attachments.push_back(ca);
    }

    WGPURenderPassDepthStencilAttachment depth_att = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
    if (info.depth_attachment)
    {
      WGPUTextureView depth_view = nullptr;
      WGPUTextureFormat depth_fmt = dev->m_swapchain.get_depth_format();
      if (!is_null(info.depth_attachment->texture))
      {
        auto *dimg = reinterpret_cast<WebGPUImage *>(info.depth_attachment->texture);
        depth_view = dimg->get_view();
        depth_fmt = dimg->get_format();
      }
      else
      {
        depth_view = dev->m_swapchain.get_depth_view();
      }

      depth_att.view = depth_view;
      depth_att.depthLoadOp = info.depth_attachment->load_op_clear ? WGPULoadOp_Clear : WGPULoadOp_Load;
      depth_att.depthStoreOp = info.depth_attachment->store_op_store ? WGPUStoreOp_Store : WGPUStoreOp_Discard;
      depth_att.depthClearValue = info.depth_attachment->clear_depth;
      depth_att.depthReadOnly = WGPU_FALSE;

      if (is_wgpu_depth_stencil_format(depth_fmt))
      {
        depth_att.stencilLoadOp = info.depth_attachment->load_op_clear ? WGPULoadOp_Clear : WGPULoadOp_Load;
        depth_att.stencilStoreOp = info.depth_attachment->store_op_store ? WGPUStoreOp_Store : WGPUStoreOp_Discard;
        depth_att.stencilClearValue = 0;
        depth_att.stencilReadOnly = WGPU_FALSE;
      }
    }

    WGPURenderPassDescriptor rp_desc = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rp_desc.colorAttachmentCount = color_attachments.size();
    rp_desc.colorAttachments = color_attachments.empty() ? nullptr : color_attachments.data();
    rp_desc.depthStencilAttachment = info.depth_attachment ? &depth_att : nullptr;

    cb->render_pass = wgpuCommandEncoderBeginRenderPass(cb->encoder, &rp_desc);

    if (cb->render_pass && cb->pending_graphics_pipeline && !cb->pending_graphics_pipeline->is_compute())
    {
      auto *gfx = static_cast<WebGPUGraphicsPipeline *>(cb->pending_graphics_pipeline);
      wgpuRenderPassEncoderSetPipeline(cb->render_pass, gfx->get_handle());
      cb->active_pipeline = cb->pending_graphics_pipeline;
    }
  }

  auto WebGPUBackend::cmd_end_rendering(CommandBuffer cmd) -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    if (!cb)
      return;
    cb->ensure_render_pass_ended();
  }

  auto WebGPUBackend::cmd_push_constants(CommandBuffer cmd, Pipeline pipeline, u32 offset, u32 size, const void *data)
      -> void
  {
    AU_UNUSED(cmd);
    AU_UNUSED(pipeline);
    AU_UNUSED(offset);
    AU_UNUSED(size);
    AU_UNUSED(data);
    static bool s_reported = false;
    if (!s_reported)
    {
      s_reported = true;
      auto &logger = auxid::get_thread_logger();
      logger.error("WebGPU backend does not support cmd_push_constants; use a uniform buffer instead");
    }
  }

  auto WebGPUBackend::cmd_bind_frame_bound_descriptor_table(CommandBuffer cmd, u32 set_index, Pipeline pipeline,
                                                            DescriptorTable table) -> void
  {
    cmd_bind_descriptor_table(cmd, set_index, pipeline, table, Span<const u32>{});
  }

  auto WebGPUBackend::cmd_bind_descriptor_table(CommandBuffer cmd, u32 set_index, Pipeline pipeline,
                                                DescriptorTable table, Span<const u32> offsets) -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    auto *pipe = reinterpret_cast<WebGPUPipelineBase *>(pipeline);
    auto *tbl = reinterpret_cast<WebGPUDescriptorTable *>(table);
    if (!cb || !pipe || !tbl)
      return;

    WebGPUDevice *dev = pipe->get_device();
    const u32 frame_idx = dev->get_swapchain().get_current_frame_index();
    WGPUBindGroup bg = tbl->ensure_bind_group(*dev, frame_idx);
    if (!bg)
      return;

    if (pipe->is_compute())
    {
      if (cb->compute_pass)
      {
        wgpuComputePassEncoderSetBindGroup(cb->compute_pass, set_index, bg, offsets.size(),
                                           offsets.empty() ? nullptr : offsets.data());
      }
    }
    else
    {
      if (cb->render_pass)
      {
        wgpuRenderPassEncoderSetBindGroup(cb->render_pass, set_index, bg, offsets.size(),
                                          offsets.empty() ? nullptr : offsets.data());
      }
    }
  }

  auto WebGPUBackend::cmd_set_viewport(CommandBuffer cmd, f32 x, f32 y, f32 w, f32 h) -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    if (!cb || !cb->render_pass)
      return;

    wgpuRenderPassEncoderSetViewport(cb->render_pass, x, y, std::max(0.0f, w), std::max(0.0f, h), 0.0f, 1.0f);
  }

  auto WebGPUBackend::cmd_set_scissor(CommandBuffer cmd, i32 x, i32 y, i32 w, i32 h) -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    if (!cb || !cb->render_pass)
      return;

    const u32 sx = static_cast<u32>(std::max(0, x));
    const u32 sy = static_cast<u32>(std::max(0, y));
    const u32 sw = static_cast<u32>(std::max(0, w));
    const u32 sh = static_cast<u32>(std::max(0, h));
    wgpuRenderPassEncoderSetScissorRect(cb->render_pass, sx, sy, sw, sh);
  }

  auto WebGPUBackend::cmd_draw(CommandBuffer cmd, u32 vertex_count, u32 instance_count, u32 first_vertex,
                               u32 first_instance) -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    if (!cb || !cb->render_pass)
      return;

    wgpuRenderPassEncoderDraw(cb->render_pass, vertex_count, instance_count, first_vertex, first_instance);
  }

  auto WebGPUBackend::cmd_draw_indexed(CommandBuffer cmd, u32 index_count, u32 instance_count, u32 first_index,
                                       u32 first_vertex, u32 first_instance) -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    if (!cb || !cb->render_pass)
      return;

    wgpuRenderPassEncoderDrawIndexed(cb->render_pass, index_count, instance_count, first_index,
                                     static_cast<i32>(first_vertex), first_instance);
  }

  auto WebGPUBackend::cmd_draw_indirect(CommandBuffer cmd, Buffer indirect_buffer, u64 offset, u32 draw_count,
                                        u32 stride) -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    if (!cb || !cb->render_pass || is_null(indirect_buffer))
      return;

    const auto *buf = reinterpret_cast<const WebGPUBuffer *>(indirect_buffer);
    for (u32 i = 0; i < draw_count; ++i)
      wgpuRenderPassEncoderDrawIndirect(cb->render_pass, buf->get_handle(), offset + static_cast<u64>(i) * stride);
  }

  auto WebGPUBackend::cmd_draw_indexed_indirect(CommandBuffer cmd, Buffer indirect_buffer, u64 offset, u32 draw_count,
                                                u32 stride) -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    if (!cb || !cb->render_pass || is_null(indirect_buffer))
      return;

    const auto *buf = reinterpret_cast<const WebGPUBuffer *>(indirect_buffer);
    for (u32 i = 0; i < draw_count; ++i)
    {
      wgpuRenderPassEncoderDrawIndexedIndirect(cb->render_pass, buf->get_handle(),
                                               offset + static_cast<u64>(i) * stride);
    }
  }

  auto WebGPUBackend::cmd_dispatch(CommandBuffer cmd, u32 group_count_x, u32 group_count_y, u32 group_count_z) -> void
  {
    auto *cb = reinterpret_cast<WebGPUCommandBuffer *>(cmd);
    if (!cb || !cb->compute_pass)
      return;

    wgpuComputePassEncoderDispatchWorkgroups(cb->compute_pass, group_count_x, group_count_y, group_count_z);
  }

  auto WebGPUBackend::cmd_pipeline_barrier(CommandBuffer cmd, Span<const BufferBarrier> buffer_barriers,
                                           Span<const ImageBarrier> image_barriers) -> void
  {
    // WebGPU synchronises resource use itself: each dispatch is its own usage scope, so writes from
    // one dispatch are visible to the next one in the same compute pass, and passes are ordered.
    // There is nothing to record. (Splitting the compute pass here would also drop every bind group
    // set on it, breaking the next dispatch.)
    AU_UNUSED(cmd);
    AU_UNUSED(buffer_barriers);
    AU_UNUSED(image_barriers);
  }
} // namespace iaghi::backend
