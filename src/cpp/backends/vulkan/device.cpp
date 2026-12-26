// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

module;

#include <cstring>
#include <functional>
#include <mutex>
#include <span>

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
  AU_NEEDS_TRUSTED("the driver gives it a message")
  VKAPI_ATTR auto VKAPI_CALL debug_callback(VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
                                                VkDebugUtilsMessageTypeFlagsEXT messageType,
                                                const VkDebugUtilsMessengerCallbackDataEXT *pCallbackData,
                                                void *pUserData) -> VkBool32;

  auto VulkanDevice::create(const InitInfo &init_info) -> Result<VulkanDevice>
  {
    VulkanDevice result{};

    bool is_offscreen = init_info.surface_creation_callback == nullptr;

    if (!is_offscreen)
    {
      result.m_instance_extensions.push_back(VK_KHR_SURFACE_EXTENSION_NAME);

#if AU_PLATFORM_WINDOWS
      result.m_instance_extensions.push_back("VK_KHR_win32_surface");
#elif AU_PLATFORM_ANDROID
      result.m_instance_extensions.push_back("VK_KHR_android_surface");
#elif AU_PLATFORM_LINUX
      result.m_instance_extensions.push_back("VK_KHR_xcb_surface");
      result.m_instance_extensions.push_back("VK_KHR_xlib_surface");
#endif

      result.m_device_extensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    }

    bool validation_enabled = init_info.validation_enabled;

    auto &logger = auxid::get_thread_logger();

    VK_CALL(volkInitialize(), "Initializing Vulkan loader");

    u32 instance_version{};
    VK_CALL(vkEnumerateInstanceVersion(&instance_version), "Enumerating Vulkan version");

    VkApplicationInfo application_info{};
    application_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    application_info.applicationVersion = 1;
    application_info.engineVersion = 1;
    application_info.apiVersion = VULKAN_API_VERSION;
    application_info.pApplicationName = application_info.pEngineName =
        init_info.app_name ? init_info.app_name : "IAGHI Application";

    static auto validation_layer_name = "VK_LAYER_KHRONOS_validation";

    if (validation_enabled)
    {
      bool validation_found = false;

      u32 layer_count{};
      vkEnumerateInstanceLayerProperties(&layer_count, nullptr);
      Vec<VkLayerProperties> available_layers(layer_count);
      vkEnumerateInstanceLayerProperties(&layer_count, available_layers.data());

      for (const auto &layer : available_layers)
      {
        if (strcmp(validation_layer_name, layer.layerName) == 0)
        {
          validation_found = true;
          break;
        }
      }

      if (!validation_found)
      {
        logger.warn("validation layer '{}' not found. Debugging will be disabled.", StringView{validation_layer_name});
        validation_enabled = false;
      }
    }

    VkInstanceCreateInfo instance_create_info{};
    instance_create_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instance_create_info.enabledLayerCount = 0;

    VkDebugUtilsMessengerCreateInfoEXT debug_create_info{};

    if (validation_enabled)
    {
      instance_create_info.enabledLayerCount = 1;
      instance_create_info.ppEnabledLayerNames = &validation_layer_name;

      debug_create_info.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
      debug_create_info.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
                                          VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                          VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
      debug_create_info.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                                      VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                                      VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
      debug_create_info.pfnUserCallback = debug_callback;

      instance_create_info.pNext = &debug_create_info;

      result.m_instance_extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    instance_create_info.enabledExtensionCount = result.m_instance_extensions.size();
    instance_create_info.ppEnabledExtensionNames = result.m_instance_extensions.data();
    instance_create_info.pApplicationInfo = &application_info;

    if (instance_version < application_info.apiVersion)
      return fail("IAGHI requires graphics hardware that supports at least Vulkan API version '{}'",
                  VULKAN_API_VERSION);

    VK_CALL(vkCreateInstance(&instance_create_info, nullptr, &result.m_instance), "Creating Vulkan instance");
    // The functions of Vulkan itself look at the handle that they get, so all devices share them. Those of extensions
    // are null in an instance without the extension, so each device has its own.
    static std::once_flag is_loaded;
    std::call_once(is_loaded, volkLoadInstance, result.m_instance);
    result.load_instance_functions();

    if (validation_enabled)
    {
      if (result.m_functions.vkCreateDebugUtilsMessengerEXT == nullptr ||
          result.m_functions.vkCreateDebugUtilsMessengerEXT(result.m_instance, &debug_create_info, nullptr,
                                                            &result.m_debug_messenger) != VK_SUCCESS)
        logger.warn("failed to set up debug messenger");
    }

    if (!is_offscreen)
    {
      result.m_surface = static_cast<VkSurfaceKHR>(
          init_info.surface_creation_callback(result.m_instance, init_info.surface_creation_callback_user_data));
      if (!result.m_surface)
        return fail("failed to create vulkan surface");
    }
    else
    {
      result.m_surface = VK_NULL_HANDLE;
    }

    AU_TRY_VAR(pd_data, result.select_physical_device());
    result.m_physical_device = pd_data.first;
    result.m_physical_device_properties = pd_data.second;

    Vec<VkDeviceQueueCreateInfo> device_queue_create_infos;

    Vec<VkQueueFamilyProperties> queue_family_props;
    VK_ENUM_CALL(vkGetPhysicalDeviceQueueFamilyProperties, queue_family_props, result.m_physical_device);

    for (u32 i = 0; i < queue_family_props.size(); i++)
    {
      const auto &props = queue_family_props[i];
      if (props.queueFlags & VK_QUEUE_COMPUTE_BIT)
      {
        if (result.m_compute_queue_family_index == UINT32_MAX)
          result.m_compute_queue_family_index = i;
        else if (result.m_graphics_queue_family_index != UINT32_MAX && i != result.m_graphics_queue_family_index)
        {
          result.m_compute_queue_family_index = i;
          break;
        }
      }
    }

    for (u32 i = 0; i < queue_family_props.size(); i++)
    {
      if (const auto &props = queue_family_props[i]; props.queueFlags & VK_QUEUE_TRANSFER_BIT)
      {
        if (result.m_transfer_queue_family_index == UINT32_MAX)
          result.m_transfer_queue_family_index = i;
        else if (i != result.m_graphics_queue_family_index && i != result.m_compute_queue_family_index)
        {
          result.m_transfer_queue_family_index = i;
          break;
        }
      }
    }

    HashMap<u32, u32> queue_family_index_map;

    if (result.m_graphics_queue_family_index != UINT32_MAX)
      queue_family_index_map[result.m_graphics_queue_family_index]++;
    if (result.m_compute_queue_family_index != UINT32_MAX)
      queue_family_index_map[result.m_compute_queue_family_index]++;
    if (result.m_transfer_queue_family_index != UINT32_MAX)
      queue_family_index_map[result.m_transfer_queue_family_index]++;

    Vec<Vec<f32>> priority_storage;
    priority_storage.reserve(queue_family_index_map.size());
    for (auto &[family_index, count] : queue_family_index_map)
    {
      VkDeviceQueueCreateInfo info{};
      info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
      info.queueFamilyIndex = family_index;

      info.queueCount = std::min(count, queue_family_props[family_index].queueCount);

      Vec<f32> priorities;
      priorities.resize(info.queueCount);
      for (u32 i = 0; i < info.queueCount; i++)
        priorities[i] = 1.0f;
      priority_storage.push_back(priorities);

      info.pQueuePriorities = priority_storage.back().data();
      device_queue_create_infos.push_back(info);
    }

    VkPhysicalDeviceExtendedDynamicStateFeaturesEXT enable_extended_dynamic_state_features = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTENDED_DYNAMIC_STATE_FEATURES_EXT,
        .pNext = nullptr,
        .extendedDynamicState = VK_TRUE,
    };

    VkPhysicalDeviceVulkan13Features enable_vulkan13_features = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
        .pNext = &enable_extended_dynamic_state_features,
        .synchronization2 = VK_TRUE,
        .dynamicRendering = VK_TRUE,
    };

    VkPhysicalDeviceVulkan12Features supported_vulkan12_features{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
    };
    VkPhysicalDeviceFeatures2 supported_features2{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
        .pNext = &supported_vulkan12_features,
    };
    vkGetPhysicalDeviceFeatures2(result.m_physical_device, &supported_features2);

    VkPhysicalDeviceVulkan12Features enable_vulkan12_features{};
    enable_vulkan12_features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    enable_vulkan12_features.pNext = &enable_vulkan13_features;
    enable_vulkan12_features.descriptorIndexing = VK_TRUE;
    enable_vulkan12_features.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
    enable_vulkan12_features.descriptorBindingStorageBufferUpdateAfterBind = VK_TRUE;
    // Bindless images and uniform buffers, where the driver has them.
    enable_vulkan12_features.descriptorBindingSampledImageUpdateAfterBind =
        supported_vulkan12_features.descriptorBindingSampledImageUpdateAfterBind;
    enable_vulkan12_features.descriptorBindingStorageImageUpdateAfterBind =
        supported_vulkan12_features.descriptorBindingStorageImageUpdateAfterBind;
    enable_vulkan12_features.descriptorBindingUniformBufferUpdateAfterBind =
        supported_vulkan12_features.descriptorBindingUniformBufferUpdateAfterBind;
    enable_vulkan12_features.descriptorBindingPartiallyBound = VK_TRUE;
    enable_vulkan12_features.runtimeDescriptorArray = VK_TRUE;

    VkPhysicalDeviceFeatures2 enable_device_features2{
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
        .pNext = &enable_vulkan12_features,
        .features =
            {
                .fillModeNonSolid = true,
            },
    };

    VkDeviceCreateInfo device_create_info{};
    device_create_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    device_create_info.enabledExtensionCount = result.m_device_extensions.size();
    device_create_info.ppEnabledExtensionNames = result.m_device_extensions.data();
    device_create_info.enabledLayerCount = 0;
    device_create_info.queueCreateInfoCount = device_queue_create_infos.size();
    device_create_info.pQueueCreateInfos = device_queue_create_infos.data();
    device_create_info.pNext = &enable_device_features2;

    VK_CALL(vkCreateDevice(result.m_physical_device, &device_create_info, nullptr, &result.m_handle),
            "Creating logical device");

    result.load_device_functions();

    HashMap<u32, u32> tmp_queue_family_index_map;
    if (result.m_graphics_queue_family_index != UINT32_MAX)
    {
      u32 q_index = tmp_queue_family_index_map[result.m_graphics_queue_family_index]++;
      if (q_index < queue_family_props[result.m_graphics_queue_family_index].queueCount)
        vkGetDeviceQueue(result.m_handle, result.m_graphics_queue_family_index, q_index, &result.m_graphics_queue);
    }
    if (result.m_compute_queue_family_index != UINT32_MAX)
    {
      u32 q_index = tmp_queue_family_index_map[result.m_compute_queue_family_index]++;
      if (q_index >= queue_family_props[result.m_compute_queue_family_index].queueCount)
        q_index = 0;

      vkGetDeviceQueue(result.m_handle, result.m_compute_queue_family_index, q_index, &result.m_compute_queue);
    }
    if (result.m_transfer_queue_family_index != UINT32_MAX)
    {
      u32 q_index = tmp_queue_family_index_map[result.m_transfer_queue_family_index]++;
      if (q_index >= queue_family_props[result.m_transfer_queue_family_index].queueCount)
        q_index = 0;

      vkGetDeviceQueue(result.m_handle, result.m_transfer_queue_family_index, q_index, &result.m_transfer_queue);
    }

    VmaAllocatorCreateInfo allocator_create_info{
        .physicalDevice = result.m_physical_device,
        .device = result.m_handle,
        .instance = result.m_instance,
        .vulkanApiVersion = VULKAN_API_VERSION,
    };
    VmaVulkanFunctions vma_vulkan_functions{};
    VK_CALL(vmaImportVulkanFunctionsFromVolk(&allocator_create_info, &vma_vulkan_functions), "Importing VMA functions");
    allocator_create_info.pVulkanFunctions = &vma_vulkan_functions;
    VK_CALL(vmaCreateAllocator(&allocator_create_info, &result.m_allocator), "Creating VMA allocator");

    const VkCommandPoolCreateInfo command_pool_create_info{
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
        .queueFamilyIndex = result.m_graphics_queue_family_index,
    };
    VK_CALL(
        vkCreateCommandPool(result.m_handle, &command_pool_create_info, nullptr, &result.m_single_time_command_pool),
        "Creating single time command pool");

    const VkFenceCreateInfo fence_create_info{
        .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,
    };
    VK_CALL(vkCreateFence(result.m_handle, &fence_create_info, nullptr, &result.m_single_time_command_fence),
            "Creating single time command fence");

    AU_TRY_VAR(swapchain, VulkanSwapchain::create(result, init_info.surface_width, init_info.surface_height));
    result.m_swapchain = swapchain;

    VkDescriptorPoolSize pool_sizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, init_info.max_uniform_buffers},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, init_info.max_storage_buffers},
                                         {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, init_info.max_uniform_buffers},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, init_info.max_storage_buffers},
                                         {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, init_info.max_sampled_images},
                                         {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, init_info.max_sampled_images},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, init_info.max_storage_images},
                                         {VK_DESCRIPTOR_TYPE_SAMPLER, init_info.max_samplers}};

    VkDescriptorPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.flags =
        VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT | VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    pool_info.poolSizeCount = static_cast<u32>(std::size(pool_sizes));
    pool_info.pPoolSizes = pool_sizes;
    pool_info.maxSets = 1000;

    VK_CALL(vkCreateDescriptorPool(result.m_handle, &pool_info, nullptr, &result.m_descriptor_pool),
            "create descriptor pool");

    return result;
  }

#define IAGHI_LOAD(get, handle, name) m_functions.name = reinterpret_cast<PFN_##name>(get(handle, #name))

  auto VulkanDevice::load_instance_functions() -> void
  {
    IAGHI_LOAD(vkGetInstanceProcAddr, m_instance, vkCreateDebugUtilsMessengerEXT);
    IAGHI_LOAD(vkGetInstanceProcAddr, m_instance, vkDestroyDebugUtilsMessengerEXT);
    IAGHI_LOAD(vkGetInstanceProcAddr, m_instance, vkDestroySurfaceKHR);
    IAGHI_LOAD(vkGetInstanceProcAddr, m_instance, vkGetPhysicalDeviceSurfaceCapabilitiesKHR);
    IAGHI_LOAD(vkGetInstanceProcAddr, m_instance, vkGetPhysicalDeviceSurfaceFormatsKHR);
    IAGHI_LOAD(vkGetInstanceProcAddr, m_instance, vkGetPhysicalDeviceSurfaceSupportKHR);
  }

  auto VulkanDevice::load_device_functions() -> void
  {
    IAGHI_LOAD(vkGetDeviceProcAddr, m_handle, vkAcquireNextImageKHR);
    IAGHI_LOAD(vkGetDeviceProcAddr, m_handle, vkCreateSwapchainKHR);
    IAGHI_LOAD(vkGetDeviceProcAddr, m_handle, vkDestroySwapchainKHR);
    IAGHI_LOAD(vkGetDeviceProcAddr, m_handle, vkGetSwapchainImagesKHR);
    IAGHI_LOAD(vkGetDeviceProcAddr, m_handle, vkQueuePresentKHR);
  }

#undef IAGHI_LOAD

  auto VulkanDevice::destroy() -> void
  {
    vkDeviceWaitIdle(m_handle);

    vkDestroyDescriptorPool(m_handle, m_descriptor_pool, nullptr);
    vkDestroyFence(m_handle, m_single_time_command_fence, nullptr);
    vkDestroyCommandPool(m_handle, m_single_time_command_pool, nullptr);

    m_swapchain.destroy(*this);

    vmaDestroyAllocator(m_allocator);

    if (m_surface != VK_NULL_HANDLE)
      m_functions.vkDestroySurfaceKHR(m_instance, m_surface, nullptr);
    vkDestroyDevice(m_handle, nullptr);

    if (m_debug_messenger != VK_NULL_HANDLE)
      m_functions.vkDestroyDebugUtilsMessengerEXT(m_instance, m_debug_messenger, nullptr);
    vkDestroyInstance(m_instance, nullptr);
  }

  auto VulkanDevice::submit_and_present(VkCommandBuffer cmd, VkFence fence) -> bool
  {
    const auto &sync_frame = m_swapchain.m_frames[m_swapchain.m_current_sync_frame_index];
    const auto &image_frame = m_swapchain.m_frames[m_swapchain.m_current_frame_index];

    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;

    VkSubmitInfo submit_info{
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &sync_frame.image_available_semaphore,
        .pWaitDstStageMask = &wait_stage,
        .commandBufferCount = 1,
        .pCommandBuffers = &cmd,
        .signalSemaphoreCount = 1,
        .pSignalSemaphores = &image_frame.render_finished_semaphore,
    };

    if (sync_frame.image_available_semaphore == VK_NULL_HANDLE)
    {
      submit_info.waitSemaphoreCount = 0;
      submit_info.pWaitSemaphores = nullptr;
    }

    if (image_frame.render_finished_semaphore == VK_NULL_HANDLE)
    {
      submit_info.signalSemaphoreCount = 0;
      submit_info.pSignalSemaphores = nullptr;
    }

    if (vkQueueSubmit(m_graphics_queue, 1, &submit_info, fence) != VK_SUCCESS)
      return false;

    m_swapchain.present(*this);

    return true;
  }

  auto VulkanDevice::wait_idle() -> void
  {
    vkDeviceWaitIdle(m_handle);
  }

  auto VulkanDevice::execute_single_time_commands(std::function<void(VkCommandBuffer)> commands) -> Result<void>
  {
    VkCommandBufferAllocateInfo command_alloc_info{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
        .commandPool = m_single_time_command_pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = 1,
    };
    VkCommandBuffer cmd;
    VK_CALL(vkAllocateCommandBuffers(m_handle, &command_alloc_info, &cmd), "Allocating general command buffer");

    const VkCommandBufferBeginInfo begin_info{
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    vkBeginCommandBuffer(cmd, &begin_info);

    commands(cmd);

    vkEndCommandBuffer(cmd);

    VkPipelineStageFlags wait_stage{VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT};
    const VkSubmitInfo submit_info{
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO,
        .waitSemaphoreCount = 0,
        .pWaitSemaphores = nullptr,
        .pWaitDstStageMask = &wait_stage,
        .commandBufferCount = 1,
        .pCommandBuffers = &cmd,
        .signalSemaphoreCount = 0,
        .pSignalSemaphores = nullptr,
    };
    if (vkResetFences(m_handle, 1, &m_single_time_command_fence) != VK_SUCCESS)
      return fail("Failed to reset single time command fence");

    if (vkQueueSubmit(m_graphics_queue, 1, &submit_info, m_single_time_command_fence) != VK_SUCCESS)
      return fail("Failed to submit single time commands");

    VK_CALL(vkWaitForFences(m_handle, 1, &m_single_time_command_fence, VK_TRUE, UINT64_MAX),
            "Waiting for single time command fence");

    VK_CALL(vkResetCommandPool(m_handle, m_single_time_command_pool, VK_COMMAND_POOL_RESET_RELEASE_RESOURCES_BIT),
            "Resetting single time command pool");

    return {};
  }

  auto VulkanDevice::select_physical_device() -> Result<Pair<VkPhysicalDevice, VkPhysicalDeviceProperties>>
  {
    bool found = false;
    VkPhysicalDevice physical_device = VK_NULL_HANDLE;

    auto &logger = auxid::get_thread_logger();

    VkPhysicalDeviceProperties props{};
    VkPhysicalDeviceFeatures features{};
    Vec<VkPhysicalDevice> physical_devices;
    VK_ENUM_CALL(vkEnumeratePhysicalDevices, physical_devices, m_instance);

    u32 best_score = 0;

    for (const auto &pd : physical_devices)
    {
      vkGetPhysicalDeviceProperties(pd, &props);
      vkGetPhysicalDeviceFeatures(pd, &features);

      u32 score = 0;
      if (props.deviceType == VkPhysicalDeviceType::VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)
        score += 1000;
      else if (props.deviceType == VkPhysicalDeviceType::VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU)
        score += 500;
      else if (props.deviceType == VkPhysicalDeviceType::VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU)
        score += 250;
      else
        score += 100;

      u32 queue_count = 0;
      vkGetPhysicalDeviceQueueFamilyProperties(pd, &queue_count, nullptr);
      Vec<VkQueueFamilyProperties> queues(queue_count);
      vkGetPhysicalDeviceQueueFamilyProperties(pd, &queue_count, queues.data());

      bool has_required_queues = false;
      u32 graphics_idx = UINT32_MAX;

      for (u32 i = 0; i < queue_count; i++)
      {
        VkBool32 supports_present = VK_FALSE;
        if (m_surface != VK_NULL_HANDLE)
          m_functions.vkGetPhysicalDeviceSurfaceSupportKHR(pd, i, m_surface, &supports_present);
        else
          supports_present = VK_TRUE;

        if ((queues[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && supports_present)
        {
          has_required_queues = true;
          graphics_idx = i;
        }
      }

      if (has_required_queues && score > best_score)
      {
        physical_device = pd;
        m_graphics_queue_family_index = graphics_idx;
        found = true;
        best_score = score;
      }
    }

    if (!found)
      return fail("failed to find suitable graphics hardware.");

    vkGetPhysicalDeviceProperties(physical_device, &props);
    logger.info("using the hardware device '{}'", StringView{props.deviceName});

    return Pair<VkPhysicalDevice, VkPhysicalDeviceProperties>{physical_device, props};
  }

  AU_NEEDS_TRUSTED("the driver gives it a message")
  VKAPI_ATTR auto VKAPI_CALL debug_callback(VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
                                                VkDebugUtilsMessageTypeFlagsEXT messageType,
                                                const VkDebugUtilsMessengerCallbackDataEXT *pCallbackData,
                                                void *pUserData) -> VkBool32
  {
    AU_UNUSED(pUserData);
    AU_UNUSED(messageType);

    auto &logger = auxid::get_thread_logger();

    if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
      logger.error("[Validation]: {}", StringView{pCallbackData->pMessage ? pCallbackData->pMessage : ""});
    else if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT)
      logger.warn("[Validation]: {}", StringView{pCallbackData->pMessage ? pCallbackData->pMessage : ""});

    return VK_FALSE;
  }
} // namespace iaghi::backend