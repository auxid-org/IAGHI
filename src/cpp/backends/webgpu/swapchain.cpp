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

AU_PROFILE(trusted, "it calls the C functions of WebGPU, and only Device and Commands use it, which check first");

namespace iaghi::backend
{
  using namespace au;

  auto WebGPUSwapchain::create(WebGPUDevice &device, u32 width, u32 height) -> Result<WebGPUSwapchain>
  {
    WebGPUSwapchain result{};
    const auto srgb_view_of = [](WGPUTextureFormat format) -> WGPUTextureFormat {
      switch (format)
      {
      case WGPUTextureFormat_BGRA8Unorm:
        return WGPUTextureFormat_BGRA8UnormSrgb;
      case WGPUTextureFormat_RGBA8Unorm:
        return WGPUTextureFormat_RGBA8UnormSrgb;
      default:
        return format;
      }
    };
    result.m_width = std::max(1u, width);
    result.m_height = std::max(1u, height);
    result.m_depth_format = WGPUTextureFormat_Depth32Float;
    result.m_buffer_count = WEBGPU_NUM_FRAMES_BUFFERED;

    if (device.m_surface)
    {
      WGPUSurfaceCapabilities caps = WGPU_SURFACE_CAPABILITIES_INIT;
      if (wgpuSurfaceGetCapabilities(device.m_surface, device.m_adapter, &caps) == WGPUStatus_Success)
      {
        if (caps.formatCount > 0 && caps.formats)
          result.m_format = caps.formats[0];
        else
          result.m_format = WGPUTextureFormat_BGRA8Unorm;

        result.m_surface_usage = WGPUTextureUsage_RenderAttachment;
        if (caps.usages & WGPUTextureUsage_CopySrc)
          result.m_surface_usage |= WGPUTextureUsage_CopySrc;

        wgpuSurfaceCapabilitiesFreeMembers(caps);
      }
      else
      {
        result.m_format = WGPUTextureFormat_BGRA8Unorm;
        result.m_surface_usage = WGPUTextureUsage_RenderAttachment;
      }

      result.m_surface_format = result.m_format;
      result.m_format = srgb_view_of(result.m_surface_format);
    }
    else
    {
      result.m_format = WGPUTextureFormat_RGBA8Unorm;
      result.m_surface_format = result.m_format;
      result.m_surface_usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc;
    }

    AU_TRY_DISCARD(result.recreate(device, result.m_width, result.m_height));
    return result;
  }

  auto WebGPUSwapchain::release_acquired_texture() -> void
  {
    if (m_current_surface_view)
    {
      wgpuTextureViewRelease(m_current_surface_view);
      m_current_surface_view = nullptr;
    }
    if (m_has_acquired_texture && m_current_surface_texture.texture)
    {
      wgpuTextureRelease(m_current_surface_texture.texture);
      m_current_surface_texture.texture = nullptr;
    }
    m_has_acquired_texture = false;
  }

  auto WebGPUSwapchain::destroy(WebGPUDevice &device) -> void
  {
    release_acquired_texture();
    m_depth_image.destroy();
    m_offscreen_color_image.destroy();

    if (device.m_surface)
      wgpuSurfaceUnconfigure(device.m_surface);
  }

  auto WebGPUSwapchain::recreate(WebGPUDevice &device, u32 width, u32 height) -> Result<void>
  {
    m_width = std::max(1u, width);
    m_height = std::max(1u, height);

    release_acquired_texture();
    m_depth_image.destroy();
    m_offscreen_color_image.destroy();

    if (device.m_surface)
    {
      WGPUSurfaceConfiguration cfg = WGPU_SURFACE_CONFIGURATION_INIT;
      cfg.device = device.m_device;
      cfg.format = m_surface_format;
      if (m_format != m_surface_format)
      {
        cfg.viewFormatCount = 1;
        cfg.viewFormats = &m_format;
      }
      cfg.usage = m_surface_usage;
      cfg.width = m_width;
      cfg.height = m_height;
      cfg.alphaMode = WGPUCompositeAlphaMode_Opaque;
      cfg.presentMode = WGPUPresentMode_Fifo;
      wgpuSurfaceConfigure(device.m_surface, &cfg);
    }
    else
    {
      AU_TRY_VAR(color_img, WebGPUImage::create(device.m_device, m_format, {m_width, m_height, 1},
                                                WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc,
                                                ImageType::Image2D, 1, 1, "iaghi_offscreen_color"));
      m_offscreen_color_image = std::move(color_img);
    }

    AU_TRY_VAR(depth_img, WebGPUImage::create(device.m_device, m_depth_format, {m_width, m_height, 1},
                                              WGPUTextureUsage_RenderAttachment, ImageType::Image2D, 1, 1,
                                              "iaghi_swapchain_depth"));
    m_depth_image = std::move(depth_img);

    auto &logger = auxid::get_thread_logger();
    logger.info("configured WebGPU swapchain ({}x{})", m_width, m_height);
    return {};
  }

  auto WebGPUSwapchain::acquire_next(WebGPUDevice &device) -> Result<bool>
  {
    release_acquired_texture();

    if (!device.m_surface)
      return true;

    m_current_surface_texture = WGPU_SURFACE_TEXTURE_INIT;
    wgpuSurfaceGetCurrentTexture(device.m_surface, &m_current_surface_texture);

    if (m_current_surface_texture.status == WGPUSurfaceGetCurrentTextureStatus_Outdated ||
        m_current_surface_texture.status == WGPUSurfaceGetCurrentTextureStatus_Lost)
    {
      if (m_current_surface_texture.texture)
      {
        wgpuTextureRelease(m_current_surface_texture.texture);
        m_current_surface_texture.texture = nullptr;
      }
      AU_TRY_DISCARD(recreate(device, m_width, m_height));
      return false;
    }

    if ((m_current_surface_texture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
         m_current_surface_texture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) ||
        !m_current_surface_texture.texture)
    {
      if (m_current_surface_texture.texture)
      {
        wgpuTextureRelease(m_current_surface_texture.texture);
        m_current_surface_texture.texture = nullptr;
      }
      return false;
    }

    m_has_acquired_texture = true;
    WGPUTextureViewDescriptor view_desc = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    view_desc.format = m_format;
    view_desc.dimension = WGPUTextureViewDimension_2D;
    view_desc.mipLevelCount = 1;
    view_desc.arrayLayerCount = 1;
    m_current_surface_view = wgpuTextureCreateView(m_current_surface_texture.texture, &view_desc);
    return m_current_surface_view != nullptr;
  }

  auto WebGPUSwapchain::present(WebGPUDevice &device) -> void
  {
    if (device.m_surface)
    {
#if !defined(__EMSCRIPTEN__)
      wgpuSurfacePresent(device.m_surface);
#endif
      release_acquired_texture();
    }

    m_current_frame_index = (m_current_frame_index + 1) % m_buffer_count;
  }

  auto WebGPUSwapchain::get_backbuffer_view() const -> WGPUTextureView
  {
    if (m_has_acquired_texture)
      return m_current_surface_view;
    return m_offscreen_color_image.get_view();
  }

  auto WebGPUSwapchain::get_backbuffer_texture() const -> WGPUTexture
  {
    if (m_has_acquired_texture)
      return m_current_surface_texture.texture;
    return m_offscreen_color_image.get_handle();
  }
} // namespace iaghi::backend
