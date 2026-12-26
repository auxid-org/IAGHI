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
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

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

  namespace
  {
    auto on_uncaptured_error(WGPUDevice const *, WGPUErrorType type, WGPUStringView message, void *, void *) -> void
    {
      auto &logger = auxid::get_thread_logger();
      logger.error("[WebGPU Error (type {})]: {}", static_cast<u32>(type), wgpu_sv_to_au(message));
    }

    auto on_device_lost(WGPUDevice const *, WGPUDeviceLostReason reason, WGPUStringView message, void *, void *) -> void
    {
      if (reason == WGPUDeviceLostReason_Destroyed)
        return;

      auto &logger = auxid::get_thread_logger();
      logger.warn("[WebGPU Device Lost (reason {})]: {}", static_cast<u32>(reason), wgpu_sv_to_au(message));
    }

    auto build_device_descriptor(WGPUAdapter adapter, const char *label, WGPULimits &out_limits,
                                 Vec<WGPUFeatureName> &out_features, bool &out_has_bc) -> WGPUDeviceDescriptor
    {
      WGPULimits supported = WGPU_LIMITS_INIT;
      wgpuAdapterGetLimits(adapter, &supported);

      out_limits = WGPU_LIMITS_INIT;
      if (supported.maxBufferSize != WGPU_LIMIT_U64_UNDEFINED)
        out_limits.maxBufferSize = std::min<u64>(supported.maxBufferSize, 512ULL * 1024ULL * 1024ULL);
      if (supported.maxStorageBufferBindingSize != WGPU_LIMIT_U64_UNDEFINED)
        out_limits.maxStorageBufferBindingSize =
            std::min<u64>(supported.maxStorageBufferBindingSize, 256ULL * 1024ULL * 1024ULL);
      if (supported.maxUniformBufferBindingSize != WGPU_LIMIT_U64_UNDEFINED)
        out_limits.maxUniformBufferBindingSize = std::min<u64>(supported.maxUniformBufferBindingSize, 65536ULL);

      out_has_bc = wgpuAdapterHasFeature(adapter, WGPUFeatureName_TextureCompressionBC) != 0;
      out_features.clear();
      if (out_has_bc)
        out_features.push_back(WGPUFeatureName_TextureCompressionBC);

      WGPUDeviceDescriptor desc = WGPU_DEVICE_DESCRIPTOR_INIT;
      desc.label = wgpu_sv(label ? label : "IAGHI WebGPU Device");
      desc.requiredFeatureCount = out_features.size();
      desc.requiredFeatures = out_features.empty() ? nullptr : out_features.data();
      desc.requiredLimits = &out_limits;
      desc.deviceLostCallbackInfo.mode = WGPUCallbackMode_AllowSpontaneous;
      desc.deviceLostCallbackInfo.callback = on_device_lost;
      desc.uncapturedErrorCallbackInfo.callback = on_uncaptured_error;
      return desc;
    }

    auto create_wgpu_instance(bool &out_supports_timed_wait) -> WGPUInstance
    {
      out_supports_timed_wait = wgpuHasInstanceFeature(WGPUInstanceFeatureName_TimedWaitAny) != 0;

      WGPUInstanceDescriptor inst_desc = WGPU_INSTANCE_DESCRIPTOR_INIT;
      WGPUInstanceFeatureName timed_wait_feature = WGPUInstanceFeatureName_TimedWaitAny;
      if (out_supports_timed_wait)
      {
        inst_desc.requiredFeatureCount = 1;
        inst_desc.requiredFeatures = &timed_wait_feature;
      }
      return wgpuCreateInstance(&inst_desc);
    }

    auto log_adapter_info(WGPUAdapter adapter) -> void
    {
      WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
      if (wgpuAdapterGetInfo(adapter, &info) == WGPUStatus_Success)
      {
        auto &logger = auxid::get_thread_logger();
        const StringView name = info.device.length > 0 ? wgpu_sv_to_au(info.device) : wgpu_sv_to_au(info.description);
        logger.info("using WebGPU adapter '{}'", name);
        wgpuAdapterInfoFreeMembers(info);
      }
    }

  } // namespace

  struct WebGPUAsyncInitContext
  {
    WebGPUDevice *dev{nullptr};
    String app_name{};
    u32 width{1};
    u32 height{1};
    WGPULimits requested_limits{};
    Vec<WGPUFeatureName> requested_features{};
    std::function<void(Result<Device>)> on_complete{};

    static auto on_device_ready(WGPURequestDeviceStatus status, WGPUDevice wgpu_device, WGPUStringView message,
                                void *userdata1, void *) -> void
    {
      auto *ctx = static_cast<WebGPUAsyncInitContext *>(userdata1);
      auto callback = std::move(ctx->on_complete);
      WebGPUDevice *dev = ctx->dev;
      const u32 width = ctx->width;
      const u32 height = ctx->height;
      drop(ctx);

      if (status != WGPURequestDeviceStatus_Success || !wgpu_device)
      {
        dev->destroy();
        drop(dev);
        if (callback)
          callback(fail("WebGPU device request failed: {}", wgpu_sv_to_au(message)));
        return;
      }

      if (auto res = dev->finalize_device(wgpu_device, width, height); !res)
      {
        dev->destroy();
        drop(dev);
        if (callback)
          callback(fail(res.error()));
        return;
      }

      if (callback)
        callback(to_handle<Device>(dev));
    }

    static auto on_adapter_ready(WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView message,
                                 void *userdata1, void *) -> void
    {
      auto *ctx = static_cast<WebGPUAsyncInitContext *>(userdata1);
      if (status != WGPURequestAdapterStatus_Success || !adapter)
      {
        auto callback = std::move(ctx->on_complete);
        ctx->dev->destroy();
        drop(ctx->dev);
        drop(ctx);
        if (callback)
          callback(fail("WebGPU adapter request failed: {}", wgpu_sv_to_au(message)));
        return;
      }

      ctx->dev->m_adapter = adapter;
      log_adapter_info(adapter);

      WGPUDeviceDescriptor dev_desc = build_device_descriptor(
          adapter, ctx->app_name.c_str(), ctx->requested_limits, ctx->requested_features, ctx->dev->m_has_bc_compression);

      WGPURequestDeviceCallbackInfo cb = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
      cb.mode = WGPUCallbackMode_AllowSpontaneous;
      cb.callback = on_device_ready;
      cb.userdata1 = ctx;

      wgpuAdapterRequestDevice(adapter, &dev_desc, cb);
    }
  };

  namespace
  {

    constexpr const char *MIPMAP_BLIT_WGSL = R"wgsl(
@group(0) @binding(0) var src_tex: texture_2d<f32>;
@group(0) @binding(1) var src_samp: sampler;

struct VsOut {
  @builtin(position) pos: vec4<f32>,
  @location(0) uv: vec2<f32>,
};

@vertex
fn vs_main(@builtin(vertex_index) vid: u32) -> VsOut {
  var pos = array<vec2<f32>, 3>(
    vec2<f32>(-1.0, -1.0),
    vec2<f32>(3.0, -1.0),
    vec2<f32>(-1.0, 3.0)
  );
  var uv = array<vec2<f32>, 3>(
    vec2<f32>(0.0, 1.0),
    vec2<f32>(2.0, 1.0),
    vec2<f32>(0.0, -1.0)
  );
  var out: VsOut;
  out.pos = vec4<f32>(pos[vid], 0.0, 1.0);
  out.uv = uv[vid];
  return out;
}

@fragment
fn fs_main(in: VsOut) -> @location(0) vec4<f32> {
  return textureSample(src_tex, src_samp, in.uv);
}
)wgsl";
  } // namespace

  auto WebGPUDevice::finalize_device(WGPUDevice device, u32 width, u32 height) -> Result<void>
  {
    m_device = device;
    m_queue = wgpuDeviceGetQueue(device);

    m_limits = WGPU_LIMITS_INIT;
    wgpuDeviceGetLimits(m_device, &m_limits);

    AU_TRY_VAR(swapchain, WebGPUSwapchain::create(*this, std::max(1u, width), std::max(1u, height)));
    m_swapchain = std::move(swapchain);
    return {};
  }

  auto WebGPUDevice::create(const InitInfo &init_info) -> Result<WebGPUDevice *>
  {
    auto *dev = make_box<WebGPUDevice>().release();
    dev->m_validation_enabled = init_info.validation_enabled != 0;
    dev->m_instance = create_wgpu_instance(dev->m_supports_timed_wait);
    if (!dev->m_instance)
    {
      drop(dev);
      return fail("Failed to create WebGPU instance");
    }

    if (!dev->m_supports_timed_wait)
    {
      dev->destroy();
      drop(dev);
      return fail("Synchronous WebGPU create_device requires TimedWaitAny (link with -sASYNCIFY or -sJSPI on "
                  "Emscripten), or use create_device_async()");
    }

    if (init_info.surface_creation_callback)
    {
      dev->m_surface = static_cast<WGPUSurface>(
          init_info.surface_creation_callback(dev->m_instance, init_info.surface_creation_callback_user_data));
      if (!dev->m_surface)
      {
        dev->destroy();
        drop(dev);
        return fail("Failed to create WebGPU surface");
      }
    }

    // 1. Request adapter synchronously via WaitAny
    struct AdapterWaitResult
    {
      WGPURequestAdapterStatus status{WGPURequestAdapterStatus_Error};
      WGPUAdapter adapter{nullptr};
      String error_msg{};
    } adapter_res{};

    WGPURequestAdapterOptions adapter_opts = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    adapter_opts.compatibleSurface = dev->m_surface;
    adapter_opts.powerPreference = WGPUPowerPreference_HighPerformance;

    WGPURequestAdapterCallbackInfo adapter_cb = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    adapter_cb.mode = WGPUCallbackMode_WaitAnyOnly;
    adapter_cb.userdata1 = &adapter_res;
    adapter_cb.callback = [](WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView message,
                             void *userdata1, void *) {
      auto *out = static_cast<AdapterWaitResult *>(userdata1);
      out->status = status;
      out->adapter = adapter;
      if (message.data && message.length > 0)
        out->error_msg.assign(wgpu_sv_to_au(message));
    };

    WGPUFuture adapter_future = wgpuInstanceRequestAdapter(dev->m_instance, &adapter_opts, adapter_cb);
    WGPUFutureWaitInfo adapter_wait{adapter_future, WGPU_FALSE};
    const WGPUWaitStatus adapter_wait_status = wgpuInstanceWaitAny(dev->m_instance, 1, &adapter_wait, UINT64_MAX);
    if (adapter_wait_status != WGPUWaitStatus_Success || adapter_res.status != WGPURequestAdapterStatus_Success ||
        !adapter_res.adapter)
    {
      dev->destroy();
      drop(dev);
      return fail("WebGPU adapter request failed: {}", adapter_res.error_msg);
    }

    dev->m_adapter = adapter_res.adapter;
    log_adapter_info(dev->m_adapter);

    // 2. Request device synchronously via WaitAny
    WGPULimits req_limits = WGPU_LIMITS_INIT;
    Vec<WGPUFeatureName> req_features;
    WGPUDeviceDescriptor dev_desc =
        build_device_descriptor(dev->m_adapter, init_info.app_name, req_limits, req_features, dev->m_has_bc_compression);

    struct DeviceWaitResult
    {
      WGPURequestDeviceStatus status{WGPURequestDeviceStatus_Error};
      WGPUDevice device{nullptr};
      String error_msg{};
    } device_res{};

    WGPURequestDeviceCallbackInfo device_cb = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    device_cb.mode = WGPUCallbackMode_WaitAnyOnly;
    device_cb.userdata1 = &device_res;
    device_cb.callback = [](WGPURequestDeviceStatus status, WGPUDevice device, WGPUStringView message, void *userdata1,
                            void *) {
      auto *out = static_cast<DeviceWaitResult *>(userdata1);
      out->status = status;
      out->device = device;
      if (message.data && message.length > 0)
        out->error_msg.assign(wgpu_sv_to_au(message));
    };

    WGPUFuture device_future = wgpuAdapterRequestDevice(dev->m_adapter, &dev_desc, device_cb);
    WGPUFutureWaitInfo device_wait{device_future, WGPU_FALSE};
    const WGPUWaitStatus device_wait_status = wgpuInstanceWaitAny(dev->m_instance, 1, &device_wait, UINT64_MAX);
    if (device_wait_status != WGPUWaitStatus_Success || device_res.status != WGPURequestDeviceStatus_Success ||
        !device_res.device)
    {
      dev->destroy();
      drop(dev);
      return fail("WebGPU device request failed: {}", device_res.error_msg);
    }

    if (auto res = dev->finalize_device(device_res.device, init_info.surface_width, init_info.surface_height); !res)
    {
      dev->destroy();
      drop(dev);
      return fail(res.error());
    }

    return dev;
  }

  auto WebGPUDevice::create_async(const InitInfo &init_info, std::function<void(Result<Device>)> on_complete) -> void
  {
    auto *dev = make_box<WebGPUDevice>().release();
    dev->m_validation_enabled = init_info.validation_enabled != 0;
    dev->m_instance = create_wgpu_instance(dev->m_supports_timed_wait);
    if (!dev->m_instance)
    {
      drop(dev);
      if (on_complete)
        on_complete(fail("Failed to create WebGPU instance"));
      return;
    }

    if (init_info.surface_creation_callback)
    {
      dev->m_surface = static_cast<WGPUSurface>(
          init_info.surface_creation_callback(dev->m_instance, init_info.surface_creation_callback_user_data));
      if (!dev->m_surface)
      {
        dev->destroy();
        drop(dev);
        if (on_complete)
          on_complete(fail("Failed to create WebGPU surface"));
        return;
      }
    }

    auto *ctx = make_box<WebGPUAsyncInitContext>().release();
    ctx->dev = dev;
    ctx->app_name = init_info.app_name ? String(init_info.app_name) : String("IAGHI WebGPU Device");
    ctx->width = std::max(1u, init_info.surface_width);
    ctx->height = std::max(1u, init_info.surface_height);
    ctx->on_complete = std::move(on_complete);

    WGPURequestAdapterOptions adapter_opts = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    adapter_opts.compatibleSurface = dev->m_surface;
    adapter_opts.powerPreference = WGPUPowerPreference_HighPerformance;

    WGPURequestAdapterCallbackInfo adapter_cb = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    adapter_cb.mode = WGPUCallbackMode_AllowSpontaneous;
    adapter_cb.callback = WebGPUAsyncInitContext::on_adapter_ready;
    adapter_cb.userdata1 = ctx;

    wgpuInstanceRequestAdapter(dev->m_instance, &adapter_opts, adapter_cb);
  }

  auto WebGPUDevice::destroy() -> void
  {
    if (m_device)
      wait_idle();

    for (auto *table : m_descriptor_tables)
    {
      if (table)
      {
        table->destroy();
        drop(table);
      }
    }
    m_descriptor_tables.clear();

    for (auto &[fmt, pipe] : m_mipmap_pipelines)
    {
      if (pipe)
        wgpuRenderPipelineRelease(pipe);
    }
    m_mipmap_pipelines.clear();

    if (m_mipmap_bgl)
    {
      wgpuBindGroupLayoutRelease(m_mipmap_bgl);
      m_mipmap_bgl = nullptr;
    }
    if (m_mipmap_sampler)
    {
      wgpuSamplerRelease(m_mipmap_sampler);
      m_mipmap_sampler = nullptr;
    }
    if (m_mipmap_shader)
    {
      wgpuShaderModuleRelease(m_mipmap_shader);
      m_mipmap_shader = nullptr;
    }

    m_swapchain.destroy(*this);

    if (m_queue)
    {
      wgpuQueueRelease(m_queue);
      m_queue = nullptr;
    }
    if (m_device)
    {
      wgpuDeviceDestroy(m_device);
      wgpuDeviceRelease(m_device);
      m_device = nullptr;
    }
    if (m_adapter)
    {
      wgpuAdapterRelease(m_adapter);
      m_adapter = nullptr;
    }
    if (m_surface)
    {
      wgpuSurfaceRelease(m_surface);
      m_surface = nullptr;
    }
    if (m_instance)
    {
      wgpuInstanceRelease(m_instance);
      m_instance = nullptr;
    }
  }

  auto WebGPUDevice::wait_idle() -> void
  {
    if (!m_queue || !m_instance)
      return;

    if (!m_supports_timed_wait)
    {
      wgpuInstanceProcessEvents(m_instance);
      return;
    }

    WGPUQueueWorkDoneCallbackInfo cb = WGPU_QUEUE_WORK_DONE_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_WaitAnyOnly;
    cb.callback = [](WGPUQueueWorkDoneStatus, WGPUStringView, void *, void *) {};

    WGPUFuture future = wgpuQueueOnSubmittedWorkDone(m_queue, cb);
    WGPUFutureWaitInfo wait_info{future, WGPU_FALSE};
    wgpuInstanceWaitAny(m_instance, 1, &wait_info, UINT64_MAX);
  }

  auto WebGPUDevice::execute_single_time_commands(const std::function<void(CommandBuffer)> &commands) -> Result<void>
  {
    if (!m_device || !m_queue)
      return fail("WebGPU device is not initialized");

    WGPUCommandEncoderDescriptor enc_desc = WGPU_COMMAND_ENCODER_DESCRIPTOR_INIT;
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(m_device, &enc_desc);
    if (!encoder)
      return fail("Failed to create WebGPU command encoder");

    WebGPUCommandBuffer cmd_buf{};
    cmd_buf.reset(this, encoder);

    if (commands)
      commands(to_handle<CommandBuffer>(&cmd_buf));

    WGPUCommandBuffer finished = cmd_buf.finish_and_release();
    if (!finished)
      return fail("Failed to finish WebGPU single-time command buffer");

    wgpuQueueSubmit(m_queue, 1, &finished);
    wgpuCommandBufferRelease(finished);

    if (m_supports_timed_wait)
      wait_idle();

    return {};
  }

  auto WebGPUDevice::track_descriptor_table(WebGPUDescriptorTable *table) -> void
  {
    m_descriptor_tables.push_back(table);
  }

  auto WebGPUDevice::untrack_descriptor_table(WebGPUDescriptorTable *table) -> void
  {
    std::erase(m_descriptor_tables, table);
  }

  auto WebGPUDevice::push_error_scope() -> void
  {
    if (m_device && m_supports_timed_wait)
      wgpuDevicePushErrorScope(m_device, WGPUErrorFilter_Validation);
  }

  auto WebGPUDevice::pop_error_scope(const char *what) -> Result<void>
  {
    if (!m_device || !m_supports_timed_wait)
      return {};

    struct PopResult
    {
      WGPUPopErrorScopeStatus status{WGPUPopErrorScopeStatus_Error};
      WGPUErrorType type{WGPUErrorType_NoError};
      String message{};
    } pop_res{};

    WGPUPopErrorScopeCallbackInfo cb = WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
    cb.mode = WGPUCallbackMode_WaitAnyOnly;
    cb.userdata1 = &pop_res;
    cb.callback = [](WGPUPopErrorScopeStatus status, WGPUErrorType type, WGPUStringView message, void *userdata1,
                     void *) {
      auto *out = static_cast<PopResult *>(userdata1);
      out->status = status;
      out->type = type;
      if (message.data && message.length > 0)
        out->message.assign(wgpu_sv_to_au(message));
    };

    WGPUFuture future = wgpuDevicePopErrorScope(m_device, cb);
    WGPUFutureWaitInfo wait_info{future, WGPU_FALSE};
    if (wgpuInstanceWaitAny(m_instance, 1, &wait_info, UINT64_MAX) != WGPUWaitStatus_Success)
      return fail("{}: could not wait for the WebGPU error scope", what);

    if (pop_res.status == WGPUPopErrorScopeStatus_Success && pop_res.type != WGPUErrorType_NoError)
      return fail("{}: {}", what, pop_res.message);
    return {};
  }

  auto WebGPUDevice::get_or_create_mipmap_pipeline(WGPUTextureFormat format) -> Result<WGPURenderPipeline>
  {
    const u32 key = static_cast<u32>(format);
    if (auto *existing = m_mipmap_pipelines.find(key))
      return *existing;

    if (!m_mipmap_shader)
    {
      WGPUShaderSourceWGSL wgsl = WGPU_SHADER_SOURCE_WGSL_INIT;
      wgsl.code = wgpu_sv(MIPMAP_BLIT_WGSL);

      WGPUShaderModuleDescriptor sm_desc = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
      sm_desc.nextInChain = &wgsl.chain;
      sm_desc.label = wgpu_sv("iaghi_mipmap_blit");
      m_mipmap_shader = wgpuDeviceCreateShaderModule(m_device, &sm_desc);
      if (!m_mipmap_shader)
        return fail("Failed to create mipmap shader module");
    }

    if (!m_mipmap_sampler)
    {
      WGPUSamplerDescriptor samp_desc = WGPU_SAMPLER_DESCRIPTOR_INIT;
      samp_desc.addressModeU = WGPUAddressMode_ClampToEdge;
      samp_desc.addressModeV = WGPUAddressMode_ClampToEdge;
      samp_desc.addressModeW = WGPUAddressMode_ClampToEdge;
      samp_desc.magFilter = WGPUFilterMode_Linear;
      samp_desc.minFilter = WGPUFilterMode_Linear;
      samp_desc.mipmapFilter = WGPUMipmapFilterMode_Nearest;
      samp_desc.maxAnisotropy = 1;
      m_mipmap_sampler = wgpuDeviceCreateSampler(m_device, &samp_desc);
      if (!m_mipmap_sampler)
        return fail("Failed to create mipmap sampler");
    }

    if (!m_mipmap_bgl)
    {
      WGPUBindGroupLayoutEntry entries[2] = {WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT, WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT};
      entries[0].binding = 0;
      entries[0].visibility = WGPUShaderStage_Fragment;
      entries[0].texture.sampleType = WGPUTextureSampleType_Float;
      entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;

      entries[1].binding = 1;
      entries[1].visibility = WGPUShaderStage_Fragment;
      entries[1].sampler.type = WGPUSamplerBindingType_Filtering;

      WGPUBindGroupLayoutDescriptor bgl_desc = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
      bgl_desc.entryCount = 2;
      bgl_desc.entries = entries;
      m_mipmap_bgl = wgpuDeviceCreateBindGroupLayout(m_device, &bgl_desc);
      if (!m_mipmap_bgl)
        return fail("Failed to create mipmap bind group layout");
    }

    WGPUPipelineLayoutDescriptor pl_desc = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pl_desc.bindGroupLayoutCount = 1;
    pl_desc.bindGroupLayouts = &m_mipmap_bgl;
    WGPUPipelineLayout pl = wgpuDeviceCreatePipelineLayout(m_device, &pl_desc);
    if (!pl)
      return fail("Failed to create mipmap pipeline layout");

    WGPUColorTargetState color_target = WGPU_COLOR_TARGET_STATE_INIT;
    color_target.format = format;
    color_target.writeMask = WGPUColorWriteMask_All;

    WGPUFragmentState frag = WGPU_FRAGMENT_STATE_INIT;
    frag.module = m_mipmap_shader;
    frag.entryPoint = wgpu_sv("fs_main");
    frag.targetCount = 1;
    frag.targets = &color_target;

    WGPURenderPipelineDescriptor rp_desc = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rp_desc.label = wgpu_sv("iaghi_mipmap_blit_pipeline");
    rp_desc.layout = pl;
    rp_desc.vertex.module = m_mipmap_shader;
    rp_desc.vertex.entryPoint = wgpu_sv("vs_main");
    rp_desc.primitive.topology = WGPUPrimitiveTopology_TriangleList;
    rp_desc.primitive.cullMode = WGPUCullMode_None;
    rp_desc.multisample.count = 1;
    rp_desc.multisample.mask = 0xFFFFFFFFu;
    rp_desc.fragment = &frag;

    WGPURenderPipeline pipe = wgpuDeviceCreateRenderPipeline(m_device, &rp_desc);
    wgpuPipelineLayoutRelease(pl);
    if (!pipe)
      return fail("Failed to create mipmap render pipeline");

    m_mipmap_pipelines[key] = pipe;
    return pipe;
  }

  auto WebGPUDevice::generate_mipmaps(WGPUCommandEncoder encoder, WebGPUImage &image) -> Result<void>
  {
    if (image.get_mip_level_count() <= 1)
      return {};
    if (image.get_type() == ImageType::Image3D)
      return fail(Status::Unsupported, "the WebGPU backend cannot make the smaller levels of a 3D image");

    AU_TRY_VAR(pipeline, get_or_create_mipmap_pipeline(image.get_format()));

    for (u32 layer = 0; layer < image.get_layer_count(); ++layer)
    {
      for (u32 mip = 1; mip < image.get_mip_level_count(); ++mip)
      {
        WGPUTextureViewDescriptor src_desc = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
        src_desc.format = image.get_format();
        src_desc.dimension = WGPUTextureViewDimension_2D;
        src_desc.baseMipLevel = mip - 1;
        src_desc.mipLevelCount = 1;
        src_desc.baseArrayLayer = layer;
        src_desc.arrayLayerCount = 1;
        src_desc.aspect = WGPUTextureAspect_All;
        WGPUTextureView src_view = wgpuTextureCreateView(image.get_handle(), &src_desc);

        WGPUTextureViewDescriptor dst_desc = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
        dst_desc.format = image.get_format();
        dst_desc.dimension = WGPUTextureViewDimension_2D;
        dst_desc.baseMipLevel = mip;
        dst_desc.mipLevelCount = 1;
        dst_desc.baseArrayLayer = layer;
        dst_desc.arrayLayerCount = 1;
        dst_desc.aspect = WGPUTextureAspect_All;
        WGPUTextureView dst_view = wgpuTextureCreateView(image.get_handle(), &dst_desc);

        WGPUBindGroupEntry bg_entries[2] = {WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT};
        bg_entries[0].binding = 0;
        bg_entries[0].textureView = src_view;
        bg_entries[1].binding = 1;
        bg_entries[1].sampler = m_mipmap_sampler;

        WGPUBindGroupDescriptor bg_desc = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        bg_desc.layout = m_mipmap_bgl;
        bg_desc.entryCount = 2;
        bg_desc.entries = bg_entries;
        WGPUBindGroup bg = wgpuDeviceCreateBindGroup(m_device, &bg_desc);

        WGPURenderPassColorAttachment color_att = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        color_att.view = dst_view;
        color_att.loadOp = WGPULoadOp_Clear;
        color_att.storeOp = WGPUStoreOp_Store;
        color_att.clearValue = WGPUColor{0.0, 0.0, 0.0, 0.0};

        WGPURenderPassDescriptor rp_desc = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rp_desc.colorAttachmentCount = 1;
        rp_desc.colorAttachments = &color_att;

        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(encoder, &rp_desc);
        wgpuRenderPassEncoderSetPipeline(rp, pipeline);
        wgpuRenderPassEncoderSetBindGroup(rp, 0, bg, 0, nullptr);
        wgpuRenderPassEncoderDraw(rp, 3, 1, 0, 0);
        wgpuRenderPassEncoderEnd(rp);
        wgpuRenderPassEncoderRelease(rp);

        wgpuBindGroupRelease(bg);
        wgpuTextureViewRelease(dst_view);
        wgpuTextureViewRelease(src_view);
      }
    }

    return {};
  }
} // namespace iaghi::backend
