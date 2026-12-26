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

  auto WebGPUImage::create(WGPUDevice device, WGPUTextureFormat format, WGPUExtent3D extent, WGPUTextureUsage usage,
                           ImageType type, u32 layer_count, u32 mip_level_count, const char *debug_name)
      -> Result<WebGPUImage>
  {
    if (format == WGPUTextureFormat_Undefined)
      return fail("Unsupported WebGPU texture format");

    WebGPUImage result{};
    result.m_format = format;
    result.m_format_enum = WebGPUBackend::map_wgpu_to_format_enum(format);
    result.m_extent = extent;
    result.m_layer_count = std::max(1u, layer_count);
    result.m_mip_level_count = std::max(1u, mip_level_count);
    result.m_type = type;

    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.label = wgpu_sv(debug_name);
    td.usage = usage;
    td.dimension = (type == ImageType::Image3D) ? WGPUTextureDimension_3D : WGPUTextureDimension_2D;
    td.size = WGPUExtent3D{
        std::max(1u, extent.width),
        std::max(1u, extent.height),
        (type == ImageType::Image3D) ? std::max(1u, extent.depthOrArrayLayers) : result.m_layer_count,
    };
    td.format = format;
    td.mipLevelCount = result.m_mip_level_count;
    td.sampleCount = 1;

    result.m_handle = wgpuDeviceCreateTexture(device, &td);
    if (!result.m_handle)
      return fail("Failed to create WebGPU texture");

    WGPUTextureViewDescriptor vd = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    vd.format = format;
    switch (type)
    {
    case ImageType::Image3D:
      vd.dimension = WGPUTextureViewDimension_3D;
      break;
    case ImageType::Cube:
      vd.dimension = WGPUTextureViewDimension_Cube;
      break;
    case ImageType::Array2D:
      vd.dimension = WGPUTextureViewDimension_2DArray;
      break;
    case ImageType::Image2D:
    default:
      vd.dimension = (result.m_layer_count == 6) ? WGPUTextureViewDimension_Cube : WGPUTextureViewDimension_2D;
      break;
    }
    vd.baseMipLevel = 0;
    vd.mipLevelCount = result.m_mip_level_count;
    vd.baseArrayLayer = 0;
    vd.arrayLayerCount = (type == ImageType::Image3D) ? 1u : result.m_layer_count;
    vd.aspect = WGPUTextureAspect_All;

    result.m_view = wgpuTextureCreateView(result.m_handle, &vd);
    if (!result.m_view)
    {
      wgpuTextureDestroy(result.m_handle);
      wgpuTextureRelease(result.m_handle);
      result.m_handle = nullptr;
      return fail("Failed to create WebGPU texture view");
    }

    return result;
  }

  auto WebGPUImage::destroy() -> void
  {
    if (m_view)
    {
      wgpuTextureViewRelease(m_view);
      m_view = nullptr;
    }
    if (m_handle)
    {
      wgpuTextureRelease(m_handle);
      m_handle = nullptr;
    }
  }

  auto WebGPUBackend::create_images(Device device, Span<const ImageDesc> descs, Span<Image *const> out_handles)
      -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);

    u32 i{0};
    for (const auto &desc : descs)
    {
      if (iaghi::is_compressed_format(desc.format) && !dev->has_bc_compression())
      {
        for (u32 j = 0; j < i; ++j)
        {
          auto *img = reinterpret_cast<WebGPUImage *>(*out_handles[j]);
          img->destroy();
          drop(img);
          *out_handles[j] = {};
        }
        return fail("WebGPU adapter does not support BC texture compression");
      }

      const WGPUTextureFormat wgpu_format = map_format_enum_to_wgpu(desc.format);
      if (wgpu_format == WGPUTextureFormat_Undefined)
      {
        for (u32 j = 0; j < i; ++j)
        {
          auto *img = reinterpret_cast<WebGPUImage *>(*out_handles[j]);
          img->destroy();
          drop(img);
          *out_handles[j] = {};
        }
        return fail("Unsupported WebGPU image format");
      }

      WGPUTextureUsage usage = WGPUTextureUsage_CopyDst | WGPUTextureUsage_CopySrc;
      if (static_cast<int>(desc.usage) & static_cast<int>(ImageUsage::Sampled))
        usage |= WGPUTextureUsage_TextureBinding;
      if (static_cast<int>(desc.usage) & static_cast<int>(ImageUsage::Storage))
        usage |= WGPUTextureUsage_StorageBinding;
      if (static_cast<int>(desc.usage) & static_cast<int>(ImageUsage::ColorTarget))
        usage |= WGPUTextureUsage_RenderAttachment;
      if (static_cast<int>(desc.usage) & static_cast<int>(ImageUsage::DepthTarget))
        usage |= WGPUTextureUsage_RenderAttachment;

      // Multi-mip uncompressed 2D textures need RenderAttachment for render-pass mipmap generation.
      if (desc.mip_levels > 1 && !iaghi::is_compressed_format(desc.format) && !is_wgpu_depth_format(wgpu_format) &&
          desc.type != ImageType::Image3D)
      {
        usage |= WGPUTextureUsage_RenderAttachment;
      }

      dev->push_error_scope();
      auto image_res = WebGPUImage::create(dev->get_handle(), wgpu_format, {desc.width, desc.height, desc.depth}, usage,
                                           desc.type, desc.array_layers, desc.mip_levels, desc.debug_name);
      if (auto scope = dev->pop_error_scope("WebGPU texture"); !scope && image_res.has_value())
      {
        image_res.unwrap().destroy();
        image_res = fail(scope.error());
      }
      if (!image_res.has_value())
      {
        for (u32 j = 0; j < i; ++j)
        {
          auto *img = reinterpret_cast<WebGPUImage *>(*out_handles[j]);
          img->destroy();
          drop(img);
          *out_handles[j] = {};
        }
        return au::fail(image_res.error());
      }

      *out_handles[i++] = to_handle<Image>(keep(std::move(image_res.unwrap())));
    }

    return {};
  }

  auto WebGPUBackend::destroy_images(Device device, Span<const Image> handles) -> void
  {
    AU_UNUSED(device);

    for (const auto handle : handles)
    {
      if (is_null(handle))
        continue;
      auto *img = reinterpret_cast<WebGPUImage *>(handle);
      img->destroy();
      drop(img);
    }
  }

  auto WebGPUBackend::upload_image_data(Device device, Span<const Image> handles, Span<const u8 *const> image_data,
                                        bool generate_mip_maps) -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    if (handles.size() == 0)
      return {};

    bool need_mipmap_gen = false;

    for (u32 i = 0; i < handles.size(); ++i)
    {
      auto *impl = reinterpret_cast<WebGPUImage *>(handles[i]);
      if (!impl || !image_data[i])
        continue;

      const u8 *src = image_data[i];

      if (iaghi::is_compressed_format(impl->get_format_enum()))
      {
        const u32 block_size = iaghi::get_compressed_format_block_size(impl->get_format_enum());
        usize offset = 0;

        for (u32 layer = 0; layer < impl->get_layer_count(); ++layer)
        {
          u32 mip_w = impl->get_extent().width;
          u32 mip_h = impl->get_extent().height;

          for (u32 mip = 0; mip < impl->get_mip_level_count(); ++mip)
          {
            const u32 blocks_x = (mip_w + 3u) / 4u;
            const u32 blocks_y = (mip_h + 3u) / 4u;
            const u32 bytes_per_row = blocks_x * block_size;
            const usize mip_bytes = static_cast<usize>(bytes_per_row) * blocks_y;

            WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
            dst.texture = impl->get_handle();
            dst.mipLevel = mip;
            dst.origin = WGPUOrigin3D{0, 0, layer};
            dst.aspect = WGPUTextureAspect_All;

            WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
            layout.offset = 0;
            layout.bytesPerRow = bytes_per_row;
            layout.rowsPerImage = blocks_y;

            // WebGPU requires compressed texture copy extents to be rounded up to block dimensions (4x4).
            const WGPUExtent3D write_extent{blocks_x * 4u, blocks_y * 4u, 1u};
            wgpuQueueWriteTexture(dev->get_queue(), &dst, src + offset, mip_bytes, &layout, &write_extent);

            offset += mip_bytes;
            mip_w = std::max(1u, mip_w / 2u);
            mip_h = std::max(1u, mip_h / 2u);
          }
        }
      }
      else
      {
        const u32 bpp = iaghi::get_format_byte_size(impl->get_format_enum());
        const u32 w = impl->get_extent().width;
        const u32 h = impl->get_extent().height;
        const u32 depth_or_layers = (impl->get_type() == ImageType::Image3D) ? impl->get_extent().depthOrArrayLayers
                                                                            : impl->get_layer_count();
        const u32 bytes_per_row = w * bpp;
        const usize total_bytes = static_cast<usize>(bytes_per_row) * h * depth_or_layers;

        WGPUTexelCopyTextureInfo dst = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
        dst.texture = impl->get_handle();
        dst.mipLevel = 0;
        dst.origin = WGPUOrigin3D{0, 0, 0};
        dst.aspect = WGPUTextureAspect_All;

        WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
        layout.offset = 0;
        layout.bytesPerRow = bytes_per_row;
        layout.rowsPerImage = h;

        const WGPUExtent3D write_extent{w, h, depth_or_layers};
        wgpuQueueWriteTexture(dev->get_queue(), &dst, src, total_bytes, &layout, &write_extent);

        if (generate_mip_maps && impl->get_mip_level_count() > 1)
          need_mipmap_gen = true;
      }
    }

    if (need_mipmap_gen)
    {
      WGPUCommandEncoderDescriptor enc_desc = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
      WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(dev->get_handle(), &enc_desc);
      if (!encoder)
        return fail("Failed to create WebGPU command encoder for mipmap generation");

      for (u32 i = 0; i < handles.size(); ++i)
      {
        auto *impl = reinterpret_cast<WebGPUImage *>(handles[i]);
        if (!impl || !image_data[i])
          continue;
        if (!iaghi::is_compressed_format(impl->get_format_enum()) && impl->get_mip_level_count() > 1)
        {
          if (auto res = dev->generate_mipmaps(encoder, *impl); !res)
          {
            wgpuCommandEncoderRelease(encoder);
            return res;
          }
        }
      }

      WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(encoder, nullptr);
      wgpuQueueSubmit(dev->get_queue(), 1, &cmd);
      wgpuCommandBufferRelease(cmd);
      wgpuCommandEncoderRelease(encoder);
    }

    return {};
  }

  auto WebGPUBackend::create_samplers(Device device, Span<const SamplerDesc> descs, Span<Sampler *const> out_handles)
      -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);

    for (u32 i = 0; i < descs.size(); ++i)
    {
      const auto &desc = descs[i];

      WGPUSamplerDescriptor info = WGPU_SAMPLER_DESCRIPTOR_INIT;
      info.label = wgpu_sv(desc.debug_name);

      const WGPUFilterMode filter = desc.linear_filter ? WGPUFilterMode_Linear : WGPUFilterMode_Nearest;
      const WGPUAddressMode address = desc.repeat_uv ? WGPUAddressMode_Repeat : WGPUAddressMode_ClampToEdge;

      info.magFilter = filter;
      info.minFilter = filter;
      info.mipmapFilter = desc.linear_filter ? WGPUMipmapFilterMode_Linear : WGPUMipmapFilterMode_Nearest;
      info.addressModeU = address;
      info.addressModeV = address;
      info.addressModeW = address;
      info.lodMinClamp = 0.0f;
      info.lodMaxClamp = 32.0f;
      info.maxAnisotropy = 1;

      WGPUSampler sampler = wgpuDeviceCreateSampler(dev->get_handle(), &info);
      if (!sampler)
      {
        for (u32 j = 0; j < i; ++j)
        {
          wgpuSamplerRelease(reinterpret_cast<WGPUSampler>(*out_handles[j]));
          *out_handles[j] = {};
        }
        return fail("Failed to create WebGPU sampler");
      }

      *out_handles[i] = to_handle<Sampler>(sampler);
    }

    return {};
  }

  auto WebGPUBackend::destroy_samplers(Device device, Span<const Sampler> handles) -> void
  {
    AU_UNUSED(device);

    for (u32 i = 0; i < handles.size(); ++i)
    {
      if (is_null(handles[i]))
        continue;
      wgpuSamplerRelease(reinterpret_cast<WGPUSampler>(handles[i]));
    }
  }
} // namespace iaghi::backend
