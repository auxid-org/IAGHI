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
#include <span>

#include <volk.h>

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

  auto VulkanSwapchain::create(VulkanDevice &device, u32 width, u32 height) -> Result<VulkanSwapchain>
  {
    VulkanSwapchain result{};

    VkFormat depth_formats[] = {VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D16_UNORM_S8_UINT,
                                VK_FORMAT_D32_SFLOAT};
    result.m_depth_format = VK_FORMAT_D32_SFLOAT_S8_UINT;
    for (auto format : depth_formats)
    {
      VkFormatProperties props;
      vkGetPhysicalDeviceFormatProperties(device.m_physical_device, format, &props);
      if (props.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)
      {
        result.m_depth_format = format;
        break;
      }
    }

    if (device.m_surface != VK_NULL_HANDLE)
    {
      VkSurfaceFormatKHR selected_surface_format{};
      Vec<VkSurfaceFormatKHR> surface_formats;
      VK_ENUM_CALL(device.m_functions.vkGetPhysicalDeviceSurfaceFormatsKHR, surface_formats, device.m_physical_device,
                   device.m_surface);
      for (const auto &format : surface_formats)
      {
        selected_surface_format = format;
        if (format.format == VK_FORMAT_B8G8R8A8_SRGB)
          break;
      }
      result.m_format = selected_surface_format.format;
      result.m_colorspace = selected_surface_format.colorSpace;

      VkSurfaceCapabilitiesKHR surface_capabilities;
      VK_CALL(device.m_functions.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device.m_physical_device, device.m_surface,
                                                                           &surface_capabilities),
              "Fetching surface capabilities");
      result.m_buffer_count = std::max(NUM_FRAMES_BUFFERED, surface_capabilities.minImageCount);
      if (surface_capabilities.maxImageCount > 0)
        result.m_buffer_count = std::min(result.m_buffer_count, surface_capabilities.maxImageCount);
      result.m_min_extent = surface_capabilities.minImageExtent;
      result.m_max_extent = surface_capabilities.maxImageExtent;
    }
    else
    {
      result.m_format = VK_FORMAT_R8G8B8A8_UNORM;
      result.m_colorspace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
      result.m_buffer_count = NUM_FRAMES_BUFFERED;
      result.m_min_extent = {1, 1};
      result.m_max_extent = {8192, 8192};
    }

    VkFenceCreateInfo fence_create_info{};
    fence_create_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_create_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    VkSemaphoreCreateInfo semaphore_create_info{};
    semaphore_create_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    VkCommandPoolCreateInfo command_pool_create_info{
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = device.m_graphics_queue_family_index,
    };

    VkCommandBufferAllocateInfo command_alloc_info{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };

    for (i32 i = 0; i < result.m_buffer_count; i++)
    {
      // Only presenting waits for it, so without a surface nobody would.
      if (device.m_surface != VK_NULL_HANDLE)
        VK_CALL(vkCreateSemaphore(device.m_handle, &semaphore_create_info, nullptr,
                                  &result.m_frames[i].render_finished_semaphore),
                "Creating frame render finished semaphore");
      VK_CALL(vkCreateFence(device.m_handle, &fence_create_info, nullptr, &result.m_frames[i].in_use_fence),
              "Creating frame inflight fence");
      VK_CALL(
          vkCreateCommandPool(device.m_handle, &command_pool_create_info, nullptr, &result.m_frames[i].command_pool),
          "Creating frame command pool");

      command_alloc_info.commandPool = result.m_frames[i].command_pool;
      VK_CALL(vkAllocateCommandBuffers(device.m_handle, &command_alloc_info, &result.m_frames[i].command_buffer),
              "Allocating frame command buffer");
    }

    result.m_handle = VK_NULL_HANDLE;

    result.m_extent = {width, height};

    AU_TRY_DISCARD(result.recreate(device));

    return result;
  }

  auto VulkanSwapchain::destroy(VulkanDevice &device) -> void
  {
    vkDeviceWaitIdle(device.m_handle);

    for (auto &frame : m_frames)
    {
      if (frame.depth_image.get_handle() != VK_NULL_HANDLE)
        frame.depth_image.destroy(device.m_handle, device.m_allocator);

      if (device.m_surface == VK_NULL_HANDLE && frame.offscreen_color_image.get_handle() != VK_NULL_HANDLE)
        frame.offscreen_color_image.destroy(device.m_handle, device.m_allocator);

      if (frame.render_finished_semaphore != VK_NULL_HANDLE)
        vkDestroySemaphore(device.m_handle, frame.render_finished_semaphore, nullptr);

      vkDestroyFence(device.m_handle, frame.in_use_fence, nullptr);
      vkDestroyCommandPool(device.m_handle, frame.command_pool, nullptr);

      if (device.m_surface != VK_NULL_HANDLE && frame.swapchain_image_view != VK_NULL_HANDLE)
        vkDestroyImageView(device.m_handle, frame.swapchain_image_view, nullptr);

      if (frame.image_available_semaphore != VK_NULL_HANDLE)
        vkDestroySemaphore(device.m_handle, frame.image_available_semaphore, nullptr);
    }

    if (m_handle != VK_NULL_HANDLE)
      device.m_functions.vkDestroySwapchainKHR(device.m_handle, m_handle, nullptr);
  }

  auto VulkanSwapchain::recreate(VulkanDevice &device) -> Result<void>
  {
    auto &logger = auxid::get_thread_logger();

    VK_CALL(vkDeviceWaitIdle(device.m_handle), "Waiting device idle");

    if (m_handle != VK_NULL_HANDLE)
    {
      for (i32 i = 0; i < m_buffer_count; i++)
      {
        if (m_frames[i].swapchain_image_view != VK_NULL_HANDLE)
          vkDestroyImageView(device.m_handle, m_frames[i].swapchain_image_view, nullptr);
        if (m_frames[i].image_available_semaphore != VK_NULL_HANDLE)
          vkDestroySemaphore(device.m_handle, m_frames[i].image_available_semaphore, nullptr);
        if (m_frames[i].depth_image.get_handle() != VK_NULL_HANDLE)
          m_frames[i].depth_image.destroy(device.m_handle, device.m_allocator);
      }
    }
    else if (device.m_surface == VK_NULL_HANDLE)
    {
      for (i32 i = 0; i < m_buffer_count; i++)
      {
        if (m_frames[i].image_available_semaphore != VK_NULL_HANDLE)
          vkDestroySemaphore(device.m_handle, m_frames[i].image_available_semaphore, nullptr);
        if (m_frames[i].depth_image.get_handle() != VK_NULL_HANDLE)
          m_frames[i].depth_image.destroy(device.m_handle, device.m_allocator);
        if (m_frames[i].offscreen_color_image.get_handle() != VK_NULL_HANDLE)
          m_frames[i].offscreen_color_image.destroy(device.m_handle, device.m_allocator);
      }
    }

    if (device.m_surface != VK_NULL_HANDLE)
    {
      VkSurfaceCapabilitiesKHR surface_capabilities;
      VK_CALL(device.m_functions.vkGetPhysicalDeviceSurfaceCapabilitiesKHR(device.m_physical_device, device.m_surface,
                                                                           &surface_capabilities),
              "Fetching surface capabilities");
      m_buffer_count = std::max(NUM_FRAMES_BUFFERED, surface_capabilities.minImageCount);
      if (surface_capabilities.maxImageCount > 0)
        m_buffer_count = std::min(m_buffer_count, surface_capabilities.maxImageCount);
      m_min_extent = surface_capabilities.minImageExtent;
      m_max_extent = surface_capabilities.maxImageExtent;
    }
    m_extent.width = std::min(std::max(m_extent.width, m_min_extent.width), m_max_extent.width);
    m_extent.height = std::min(std::max(m_extent.height, m_min_extent.height), m_max_extent.height);

    VkSwapchainCreateInfoKHR create_info{
        .preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR,
        .compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
    };
    if (device.m_surface != VK_NULL_HANDLE)
    {
      create_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
      create_info.oldSwapchain = m_handle;
      create_info.surface = device.m_surface;
      create_info.imageFormat = m_format;
      create_info.imageColorSpace = m_colorspace;
      create_info.imageArrayLayers = 1;
      create_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
      create_info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
      create_info.queueFamilyIndexCount = 1;
      create_info.pQueueFamilyIndices = &device.m_graphics_queue_family_index;
      create_info.minImageCount = m_buffer_count;
      create_info.imageExtent = m_extent;
      create_info.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
      create_info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;

      VK_CALL(device.m_functions.vkCreateSwapchainKHR(device.m_handle, &create_info, nullptr, &m_handle),
              "Creating swapchain");
      device.m_functions.vkDestroySwapchainKHR(device.m_handle, create_info.oldSwapchain, nullptr);

      Vec<VkImage> swapchain_images;
      VK_ENUM_CALL(device.m_functions.vkGetSwapchainImagesKHR, swapchain_images, device.m_handle, m_handle);
      i32 frame_index{0};
      for (const auto &img : swapchain_images)
      {
        VkImageView view{};

        VkImageViewCreateInfo view_create_info{};
        view_create_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view_create_info.image = img;
        view_create_info.format = m_format;
        view_create_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view_create_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        view_create_info.subresourceRange.baseArrayLayer = 0;
        view_create_info.subresourceRange.baseMipLevel = 0;
        view_create_info.subresourceRange.layerCount = 1;
        view_create_info.subresourceRange.levelCount = 1;
        VK_CALL(vkCreateImageView(device.m_handle, &view_create_info, nullptr, &view), "Creating swapchain image view");

        m_frames[frame_index].swapchain_image = img;
        m_frames[frame_index++].swapchain_image_view = view;
      }
    }
    else
    {
      for (u32 i = 0; i < m_buffer_count; ++i)
      {
        AU_TRY_VAR(color_image,
                   VulkanImage::create(device.m_handle, device.m_allocator, m_format,
                                       {.width = m_extent.width, .height = m_extent.height, .depth = 1},
                                       VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT));

        m_frames[i].offscreen_color_image = std::move(color_image);
        m_frames[i].swapchain_image = m_frames[i].offscreen_color_image.get_handle();
        m_frames[i].swapchain_image_view = m_frames[i].offscreen_color_image.get_view();
      }
    }

    VkSemaphoreCreateInfo semaphore_create_info{};
    semaphore_create_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    for (i32 i = 0; i < m_buffer_count; i++)
    {
      if (device.m_surface != VK_NULL_HANDLE)
      {
        VK_CALL(
            vkCreateSemaphore(device.m_handle, &semaphore_create_info, nullptr, &m_frames[i].image_available_semaphore),
            "Creating swapchain semaphore");
      }
      else
      {
        m_frames[i].image_available_semaphore = VK_NULL_HANDLE;
      }

      AU_TRY_VAR(depth_image, VulkanImage::create(device.m_handle, device.m_allocator, m_depth_format,
                                                  {.width = m_extent.width, .height = m_extent.height, .depth = 1},
                                                  VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                                                  VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT));
      m_frames[i].depth_image = std::move(depth_image);
    }

    Vec<ImageBarrier> depth_barriers;
    for (i32 i = 0; i < m_buffer_count; i++)
    {
      depth_barriers.push_back(ImageBarrier{
          .image = to_handle<Image>(&m_frames[i].depth_image),
          .old_state = ResourceState::Undefined,
          .new_state = ResourceState::DepthTarget,
      });
    }
    AU_TRY_DISCARD(device.execute_single_time_commands([&](VkCommandBuffer cmd) {
      VulkanBackend::cmd_pipeline_barrier(to_handle<CommandBuffer>(cmd), {}, depth_barriers);
    }));

    logger.info("recreated swapchain ({}x{}x{})", m_extent.width, m_extent.height, create_info.minImageCount);

    return {};
  }

  auto VulkanSwapchain::recreate(VulkanDevice &device, u32 width, u32 height) -> Result<void>
  {
    m_extent.width = width;
    m_extent.height = height;
    return recreate(device);
  }

  auto VulkanSwapchain::advance_frame(VulkanDevice &device) -> Result<bool>
  {
    const auto &frame = m_frames[m_current_sync_frame_index];

    vkWaitForFences(device.m_handle, 1, &frame.in_use_fence, VK_TRUE, UINT64_MAX);

    if (device.m_surface != VK_NULL_HANDLE)
    {
      u32 image_index{};
      const auto result = device.m_functions.vkAcquireNextImageKHR(
          device.m_handle, m_handle, UINT64_MAX, frame.image_available_semaphore, VK_NULL_HANDLE, &image_index);
      if (result == VK_ERROR_OUT_OF_DATE_KHR)
      {
        return false;
      }

      if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR)
        return fail("Failed to acquire next image");

      m_current_frame_index = image_index;
    }
    else
    {
      m_current_frame_index = (m_current_frame_index + 1) % m_buffer_count;
    }

    vkResetFences(device.m_handle, 1, &frame.in_use_fence);

    return true;
  }

  auto VulkanSwapchain::present(VulkanDevice &device) -> void
  {
    const auto &image_frame = m_frames[m_current_frame_index];

    if (device.m_surface != VK_NULL_HANDLE)
    {
      VkPresentInfoKHR present_info{};
      present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
      present_info.pImageIndices = &m_current_frame_index;
      present_info.swapchainCount = 1;
      present_info.pSwapchains = &m_handle;
      if (image_frame.render_finished_semaphore != VK_NULL_HANDLE)
      {
        present_info.waitSemaphoreCount = 1;
        present_info.pWaitSemaphores = &image_frame.render_finished_semaphore;
      }

      device.m_functions.vkQueuePresentKHR(device.m_graphics_queue, &present_info);
    }

    m_current_sync_frame_index = (m_current_sync_frame_index + 1) % m_buffer_count;
  }
} // namespace iaghi::backend