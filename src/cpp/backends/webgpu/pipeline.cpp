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

  auto WebGPUShaderModule::create_wgsl(WebGPUDevice &device, StringView wgsl_code, ShaderStage stage,
                                       const char *entry_point) -> Result<WebGPUShaderModule>
  {
    if (wgsl_code.empty())
      return fail("WGSL shader source is empty");

    WGPUShaderSourceWGSL wgsl_source = WGPU_SHADER_SOURCE_WGSL_INIT;
    wgsl_source.code = wgpu_sv(wgsl_code);

    WGPUShaderModuleDescriptor desc = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    desc.nextInChain = &wgsl_source.chain;

    device.push_error_scope();
    WGPUShaderModule mod = wgpuDeviceCreateShaderModule(device.get_handle(), &desc);
    if (auto scope = device.pop_error_scope("WGSL shader module"); !scope || !mod)
    {
      if (mod)
        wgpuShaderModuleRelease(mod);
      if (!scope)
        return fail(scope.error());
      return fail("Failed to create WebGPU shader module from WGSL");
    }

    WebGPUShaderModule result{};
    result.handle = mod;
    result.stage = stage;
    result.entry_point = entry_point ? String(entry_point) : String("main");
    return result;
  }

  auto WebGPUShaderModule::destroy() -> void
  {
    if (handle)
    {
      wgpuShaderModuleRelease(handle);
      handle = nullptr;
    }
  }

  auto WebGPUBindingLayout::create(WebGPUDevice &device, Span<const BindingLayoutEntry> entries)
      -> Result<WebGPUBindingLayout>
  {
    Vec<WGPUBindGroupLayoutEntry> wgpu_entries;
    wgpu_entries.reserve(entries.size());

    WebGPUBindingLayout result{};
    result.entries.reserve(entries.size());

    for (const auto &entry : entries)
    {
      if (entry.is_bindless || entry.count != 1)
      {
        return fail("WebGPU backend does not support bindless or descriptor arrays (binding {}, count {}, is_bindless={})",
                    entry.binding, entry.count, entry.is_bindless);
      }

      if (entry.type == BindingType::CombinedImageSampler)
      {
        return fail("WebGPU backend does not support BindingType::CombinedImageSampler (binding {}); use separate "
                    "BindingType::SampledImage and BindingType::Sampler bindings",
                    entry.binding);
      }

      WGPUBindGroupLayoutEntry b = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
      b.binding = entry.binding;
      b.visibility = WebGPUBackend::map_shader_stage_enum_to_wgpu(entry.stages);

      const bool has_vertex_visibility =
          (static_cast<u32>(entry.stages) & static_cast<u32>(ShaderStage::Vertex)) != 0;

      switch (entry.type)
      {
      case BindingType::UniformBuffer:
        b.buffer.type = WGPUBufferBindingType_Uniform;
        b.buffer.hasDynamicOffset = WGPU_FALSE;
        break;
      case BindingType::DynamicUniformBuffer:
        b.buffer.type = WGPUBufferBindingType_Uniform;
        b.buffer.hasDynamicOffset = WGPU_TRUE;
        break;
      case BindingType::StorageBuffer:
        b.buffer.type = (entry.is_read_only || has_vertex_visibility) ? WGPUBufferBindingType_ReadOnlyStorage
                                                                   : WGPUBufferBindingType_Storage;
        b.buffer.hasDynamicOffset = WGPU_FALSE;
        break;
      case BindingType::DynamicStorageBuffer:
        b.buffer.type = (entry.is_read_only || has_vertex_visibility) ? WGPUBufferBindingType_ReadOnlyStorage
                                                                   : WGPUBufferBindingType_Storage;
        b.buffer.hasDynamicOffset = WGPU_TRUE;
        break;
      case BindingType::SampledImage:
        b.texture.sampleType = entry.is_depth_image ? WGPUTextureSampleType_Depth : WGPUTextureSampleType_Float;
        b.texture.viewDimension = WGPUTextureViewDimension_2D;
        b.texture.multisampled = WGPU_FALSE;
        break;
      case BindingType::StorageImage:
        b.storageTexture.access =
            entry.is_read_only ? WGPUStorageTextureAccess_ReadOnly : WGPUStorageTextureAccess_WriteOnly;
        b.storageTexture.format = WGPUTextureFormat_RGBA8Unorm;
        b.storageTexture.viewDimension = WGPUTextureViewDimension_2D;
        break;
      case BindingType::Sampler:
        b.sampler.type = WGPUSamplerBindingType_Filtering;
        break;
      case BindingType::CombinedImageSampler:
      default:
        return fail("Unsupported descriptor type in WebGPU binding layout");
      }

      wgpu_entries.push_back(b);
      result.entries.push_back(entry);
      result.binding_map[entry.binding] = entry;
    }

    WGPUBindGroupLayoutDescriptor desc = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    desc.entryCount = wgpu_entries.size();
    desc.entries = wgpu_entries.empty() ? nullptr : wgpu_entries.data();

    device.push_error_scope();
    result.handle = wgpuDeviceCreateBindGroupLayout(device.get_handle(), &desc);
    if (auto scope = device.pop_error_scope("WebGPU bind group layout"); !scope || !result.handle)
    {
      result.destroy();
      if (!scope)
        return fail(scope.error());
      return fail("Failed to create WebGPU bind group layout");
    }

    return result;
  }

  auto WebGPUBindingLayout::destroy() -> void
  {
    if (handle)
    {
      wgpuBindGroupLayoutRelease(handle);
      handle = nullptr;
    }
  }

  auto WebGPUDescriptorTable::create(WebGPUDevice &device, bool is_frame_bound, WebGPUBindingLayout *layout)
      -> Result<WebGPUDescriptorTable>
  {
    if (!layout)
      return fail("WebGPU descriptor table requires a valid binding layout");

    WebGPUDescriptorTable result{};
    result.handle_count = is_frame_bound ? device.get_swapchain().get_backbuffer_image_count() : 1u;
    result.layout = layout;
    for (u32 i = 0; i < WEBGPU_NUM_FRAMES_BUFFERED; ++i)
    {
      result.handles[i] = nullptr;
      result.dirty[i] = true;
    }
    return result;
  }

  auto WebGPUDescriptorTable::destroy() -> void
  {
    for (u32 i = 0; i < WEBGPU_NUM_FRAMES_BUFFERED; ++i)
    {
      if (handles[i])
      {
        wgpuBindGroupRelease(handles[i]);
        handles[i] = nullptr;
      }
      dirty[i] = true;
    }
  }

  auto WebGPUDescriptorTable::ensure_bind_group(WebGPUDevice &device, u32 frame_index) -> WGPUBindGroup
  {
    const u32 slot = (handle_count == 1u) ? 0u : (frame_index % handle_count);
    if (!dirty[slot] && handles[slot])
      return handles[slot];

    if (handles[slot])
    {
      wgpuBindGroupRelease(handles[slot]);
      handles[slot] = nullptr;
    }

    Vec<WGPUBindGroupEntry> entries;
    entries.reserve(layout->entries.size());

    auto &logger = auxid::get_thread_logger();
    for (const auto &layout_entry : layout->entries)
    {
      auto *bound = bound_entries.find(layout_entry.binding);
      if (!bound)
      {
        logger.error("WebGPUDescriptorTable: Binding {} has not been populated before bind", layout_entry.binding);
        return nullptr;
      }

      WGPUBindGroupEntry e = WGPU_BIND_GROUP_ENTRY_INIT;
      e.binding = layout_entry.binding;

      switch (layout_entry.type)
      {
      case BindingType::UniformBuffer:
      case BindingType::DynamicUniformBuffer:
      case BindingType::StorageBuffer:
      case BindingType::DynamicStorageBuffer:
        if (!bound->buffer)
        {
          logger.error("WebGPUDescriptorTable: Buffer binding {} is null", layout_entry.binding);
          return nullptr;
        }
        e.buffer = bound->buffer->get_handle();
        if (bound->buffer->is_frame_bound())
        {
          e.offset = bound->buffer->get_stride() * slot;
          e.size = bound->buffer->get_unit_size();
        }
        else
        {
          e.offset = bound->buffer_offset;
          e.size = (bound->buffer_range == 0) ? WGPU_WHOLE_SIZE : bound->buffer_range;
        }
        break;

      case BindingType::SampledImage:
      case BindingType::StorageImage:
        if (!bound->image)
        {
          logger.error("WebGPUDescriptorTable: Image binding {} is null", layout_entry.binding);
          return nullptr;
        }
        e.textureView = bound->image->get_view();
        break;

      case BindingType::Sampler:
        if (!bound->sampler)
        {
          logger.error("WebGPUDescriptorTable: Sampler binding {} is null", layout_entry.binding);
          return nullptr;
        }
        e.sampler = bound->sampler;
        break;

      default:
        return nullptr;
      }

      entries.push_back(e);
    }

    WGPUBindGroupDescriptor bg_desc = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    bg_desc.layout = layout->handle;
    bg_desc.entryCount = entries.size();
    bg_desc.entries = entries.empty() ? nullptr : entries.data();

    handles[slot] = wgpuDeviceCreateBindGroup(device.get_handle(), &bg_desc);
    dirty[slot] = false;
    return handles[slot];
  }

  auto WebGPUGraphicsPipeline::create(WebGPUDevice &device, const GraphicsPipelineDesc &desc)
      -> Result<WebGPUGraphicsPipeline *>
  {
    if (!desc.push_constant_ranges.empty())
      return fail("WebGPU backend does not support push constants; use FrameBoundUniform or DynamicUniformBuffer");

    if (desc.polygon_mode != PolygonMode::Fill)
      return fail("WebGPU backend only supports PolygonMode::Fill");

    if (is_null(desc.vertex_shader))
      return fail("WebGPU graphics pipeline requires a vertex shader");

    Vec<WGPUBindGroupLayout> bgls;
    bgls.reserve(desc.binding_layouts.size());
    for (u32 i = 0; i < desc.binding_layouts.size(); ++i)
      bgls.push_back(reinterpret_cast<WebGPUBindingLayout *>(desc.binding_layouts[i])->handle);

    WGPUPipelineLayoutDescriptor pl_desc = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pl_desc.bindGroupLayoutCount = bgls.size();
    pl_desc.bindGroupLayouts = bgls.empty() ? nullptr : bgls.data();

    WGPUPipelineLayout layout = wgpuDeviceCreatePipelineLayout(device.get_handle(), &pl_desc);
    if (!layout)
      return fail("Failed to create WebGPU graphics pipeline layout");

    // Group vertex attributes per binding slot into WGPUVertexBufferLayout entries.
    u32 max_binding = 0;
    bool has_vertex_buffers = !desc.vertex_bindings.empty();
    for (const auto &vb : desc.vertex_bindings)
      max_binding = std::max(max_binding, vb.binding);

    Vec<Vec<WGPUVertexAttribute>> per_binding_attrs;
    Vec<WGPUVertexBufferLayout> vertex_layouts;
    if (has_vertex_buffers)
    {
      const u32 slot_count = max_binding + 1;
      per_binding_attrs.resize(slot_count);
      vertex_layouts.resize(slot_count);
      for (u32 s = 0; s < slot_count; ++s)
      {
        vertex_layouts[s] = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
        vertex_layouts[s].stepMode = WGPUVertexStepMode_Undefined;
        vertex_layouts[s].arrayStride = 0;
        vertex_layouts[s].attributeCount = 0;
        vertex_layouts[s].attributes = nullptr;
      }

      for (const auto &attr : desc.vertex_attributes)
      {
        if (attr.binding >= slot_count)
          continue;
        const WGPUVertexFormat fmt = WebGPUBackend::map_vertex_format_enum_to_wgpu(attr.format);
        if (fmt == WGPUVertexFormat_Force32)
        {
          wgpuPipelineLayoutRelease(layout);
          return fail("Unsupported vertex attribute format for WebGPU");
        }
        WGPUVertexAttribute wa = WGPU_VERTEX_ATTRIBUTE_INIT;
        wa.format = fmt;
        wa.offset = attr.offset;
        wa.shaderLocation = attr.location;
        per_binding_attrs[attr.binding].push_back(wa);
      }

      for (const auto &vb : desc.vertex_bindings)
      {
        vertex_layouts[vb.binding].stepMode = WebGPUBackend::map_input_rate_enum_to_wgpu(vb.input_rate);
        vertex_layouts[vb.binding].arrayStride = vb.stride;
        vertex_layouts[vb.binding].attributeCount = per_binding_attrs[vb.binding].size();
        vertex_layouts[vb.binding].attributes =
            per_binding_attrs[vb.binding].empty() ? nullptr : per_binding_attrs[vb.binding].data();
      }
    }

    // Color target formats & blend states
    Vec<WGPUTextureFormat> color_formats;
    WGPUTextureFormat depth_format = WGPUTextureFormat_Undefined;

    if (desc.color_target_formats.empty())
    {
      color_formats.push_back(device.get_swapchain().get_color_format());
      if (desc.enable_depth_test)
      {
        depth_format = (desc.depth_target_format != Format::Undefined)
                           ? WebGPUBackend::map_format_enum_to_wgpu(desc.depth_target_format)
                           : device.get_swapchain().get_depth_format();
      }
    }
    else
    {
      for (const auto fmt : desc.color_target_formats)
        color_formats.push_back(WebGPUBackend::map_format_enum_to_wgpu(fmt));
      if (desc.depth_target_format != Format::Undefined)
        depth_format = WebGPUBackend::map_format_enum_to_wgpu(desc.depth_target_format);
    }

    WGPUBlendState blend_state = WGPU_BLEND_STATE_INIT;
    const bool blend_enabled = WebGPUBackend::map_blend_mode_to_wgpu(desc.blend_mode, blend_state);

    Vec<WGPUColorTargetState> color_targets;
    color_targets.reserve(color_formats.size());
    for (const auto fmt : color_formats)
    {
      WGPUColorTargetState ct = WGPU_COLOR_TARGET_STATE_INIT;
      ct.format = fmt;
      ct.blend = blend_enabled ? &blend_state : nullptr;
      ct.writeMask = WGPUColorWriteMask_All;
      color_targets.push_back(ct);
    }

    const auto *vs = reinterpret_cast<const WebGPUShaderModule *>(desc.vertex_shader);
    const auto *fs = reinterpret_cast<const WebGPUShaderModule *>(desc.fragment_shader);

    WGPUFragmentState frag = WGPU_FRAGMENT_STATE_INIT;
    if (fs)
    {
      frag.module = fs->handle;
      frag.entryPoint = wgpu_sv(fs->entry_point.c_str());
      frag.targetCount = color_targets.size();
      frag.targets = color_targets.empty() ? nullptr : color_targets.data();
    }

    WGPUDepthStencilState depth_stencil = WGPU_DEPTH_STENCIL_STATE_INIT;
    if (depth_format != WGPUTextureFormat_Undefined)
    {
      depth_stencil.format = depth_format;
      depth_stencil.depthWriteEnabled = desc.enable_depth_test ? WGPUOptionalBool_True : WGPUOptionalBool_False;
      depth_stencil.depthCompare = desc.enable_depth_test ? WGPUCompareFunction_LessEqual : WGPUCompareFunction_Always;
    }

    WGPURenderPipelineDescriptor rpd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    rpd.layout = layout;
    rpd.vertex.module = vs->handle;
    rpd.vertex.entryPoint = wgpu_sv(vs->entry_point.c_str());
    rpd.vertex.bufferCount = vertex_layouts.size();
    rpd.vertex.buffers = vertex_layouts.empty() ? nullptr : vertex_layouts.data();
    rpd.primitive.topology = WebGPUBackend::map_primitive_type_to_wgpu(desc.primitive_type);
    rpd.primitive.frontFace = WGPUFrontFace_CCW;
    rpd.primitive.cullMode = WebGPUBackend::map_cull_mode_to_wgpu(desc.cull_mode);
    rpd.multisample.count = 1;
    rpd.multisample.mask = 0xFFFFFFFFu;
    rpd.fragment = fs ? &frag : nullptr;
    rpd.depthStencil = (depth_format != WGPUTextureFormat_Undefined) ? &depth_stencil : nullptr;

    device.push_error_scope();
    WGPURenderPipeline pipe = wgpuDeviceCreateRenderPipeline(device.get_handle(), &rpd);
    if (auto scope = device.pop_error_scope("WebGPU render pipeline"); !scope || !pipe)
    {
      if (pipe)
        wgpuRenderPipelineRelease(pipe);
      wgpuPipelineLayoutRelease(layout);
      if (!scope)
        return fail(scope.error());
      return fail("Failed to create WebGPU render pipeline");
    }

    auto *result = make_box<WebGPUGraphicsPipeline>().release();
    result->m_device = &device;
    result->m_handle = pipe;
    result->m_layout = layout;
    return result;
  }

  auto WebGPUGraphicsPipeline::destroy() -> void
  {
    if (m_handle)
    {
      wgpuRenderPipelineRelease(m_handle);
      m_handle = nullptr;
    }
    if (m_layout)
    {
      wgpuPipelineLayoutRelease(m_layout);
      m_layout = nullptr;
    }
  }

  auto WebGPUComputePipeline::create(WebGPUDevice &device, const ComputePipelineDesc &desc)
      -> Result<WebGPUComputePipeline *>
  {
    if (!desc.push_constant_ranges.empty())
      return fail("WebGPU backend does not support push constants; use FrameBoundUniform or DynamicUniformBuffer");

    if (is_null(desc.compute_shader))
      return fail("WebGPU compute pipeline requires a compute shader");

    Vec<WGPUBindGroupLayout> bgls;
    bgls.reserve(desc.binding_layouts.size());
    for (u32 i = 0; i < desc.binding_layouts.size(); ++i)
      bgls.push_back(reinterpret_cast<WebGPUBindingLayout *>(desc.binding_layouts[i])->handle);

    WGPUPipelineLayoutDescriptor pl_desc = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pl_desc.bindGroupLayoutCount = bgls.size();
    pl_desc.bindGroupLayouts = bgls.empty() ? nullptr : bgls.data();

    WGPUPipelineLayout layout = wgpuDeviceCreatePipelineLayout(device.get_handle(), &pl_desc);
    if (!layout)
      return fail("Failed to create WebGPU compute pipeline layout");

    const auto *cs = reinterpret_cast<const WebGPUShaderModule *>(desc.compute_shader);

    WGPUComputePipelineDescriptor cpd = WGPU_COMPUTE_PIPELINE_DESCRIPTOR_INIT;
    cpd.layout = layout;
    cpd.compute.module = cs->handle;
    cpd.compute.entryPoint = wgpu_sv(cs->entry_point.c_str());

    device.push_error_scope();
    WGPUComputePipeline pipe = wgpuDeviceCreateComputePipeline(device.get_handle(), &cpd);
    if (auto scope = device.pop_error_scope("WebGPU compute pipeline"); !scope || !pipe)
    {
      if (pipe)
        wgpuComputePipelineRelease(pipe);
      wgpuPipelineLayoutRelease(layout);
      if (!scope)
        return fail(scope.error());
      return fail("Failed to create WebGPU compute pipeline");
    }

    auto *result = make_box<WebGPUComputePipeline>().release();
    result->m_device = &device;
    result->m_handle = pipe;
    result->m_layout = layout;
    return result;
  }

  auto WebGPUComputePipeline::destroy() -> void
  {
    if (m_handle)
    {
      wgpuComputePipelineRelease(m_handle);
      m_handle = nullptr;
    }
    if (m_layout)
    {
      wgpuPipelineLayoutRelease(m_layout);
      m_layout = nullptr;
    }
  }

  auto WebGPUBackend::create_binding_layouts(Device device, Span<const Span<const BindingLayoutEntry>> entry_sets,
                                             Span<BindingLayout *const> out_layouts) -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);

    u32 i{0};
    for (const auto &entries : entry_sets)
    {
      auto layout_res = WebGPUBindingLayout::create(*dev, entries);
      if (!layout_res.has_value())
      {
        for (u32 j = 0; j < i; ++j)
        {
          auto *layout_impl = reinterpret_cast<WebGPUBindingLayout *>(*out_layouts[j]);
          layout_impl->destroy();
          drop(layout_impl);
          *out_layouts[j] = {};
        }
        return au::fail(layout_res.error());
      }
      *out_layouts[i++] = to_handle<BindingLayout>(keep(std::move(layout_res.unwrap())));
    }

    return {};
  }

  auto WebGPUBackend::destroy_binding_layouts(Device device, Span<const BindingLayout> layouts) -> void
  {
    AU_UNUSED(device);

    for (const auto layout : layouts)
    {
      if (is_null(layout))
        continue;
      auto *layout_impl = reinterpret_cast<WebGPUBindingLayout *>(layout);
      layout_impl->destroy();
      drop(layout_impl);
    }
  }

  auto WebGPUBackend::create_descriptor_tables(Device device, bool is_frame_bound, BindingLayout layout,
                                               Span<DescriptorTable *const> out_tables) -> Result<void>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    auto *layout_impl = reinterpret_cast<WebGPUBindingLayout *>(layout);

    for (u32 i = 0; i < out_tables.size(); ++i)
    {
      auto table_res = WebGPUDescriptorTable::create(*dev, is_frame_bound, layout_impl);
      if (!table_res.has_value())
      {
        for (u32 j = 0; j < i; ++j)
        {
          auto *table_impl = reinterpret_cast<WebGPUDescriptorTable *>(*out_tables[j]);
          table_impl->destroy();
          *out_tables[j] = {};
        }
        return au::fail(table_res.error());
      }
      auto *allocated = keep(std::move(table_res.unwrap()));
      dev->track_descriptor_table(allocated);
      *out_tables[i] = to_handle<DescriptorTable>(allocated);
    }

    return {};
  }

  auto WebGPUBackend::destroy_descriptor_table(Device device, DescriptorTable table) -> void
  {
    if (is_null(table))
      return;
    auto *const table_impl = reinterpret_cast<WebGPUDescriptorTable *>(table);
    reinterpret_cast<WebGPUDevice *>(device)->untrack_descriptor_table(table_impl);
    table_impl->destroy();
    drop(table_impl);
  }

  auto WebGPUBackend::update_descriptor_tables(Device device, Span<const DescriptorUpdate> updates) -> void
  {
    AU_UNUSED(device);
    auto &logger = auxid::get_thread_logger();

    for (const auto &update : updates)
    {
      auto *table = reinterpret_cast<WebGPUDescriptorTable *>(update.table);
      if (!table || !table->layout)
        continue;

      const auto *target_entry = table->layout->binding_map.find(update.binding);
      if (!target_entry)
      {
        logger.error("update_descriptor_tables: Binding {} not found in WebGPU layout", update.binding);
        continue;
      }

      WebGPUDescriptorTable::BoundEntry bound{};
      bound.buffer = reinterpret_cast<WebGPUBuffer *>(update.buffer);
      bound.buffer_offset = update.buffer_offset;
      bound.buffer_range = update.buffer_range;
      bound.image = reinterpret_cast<WebGPUImage *>(update.image);
      bound.sampler = reinterpret_cast<WGPUSampler>(update.sampler);

      table->bound_entries[update.binding] = bound;
      for (u32 f = 0; f < table->handle_count; ++f)
        table->dirty[f] = true;
    }
  }

  auto WebGPUBackend::create_shader(Device device, const void *spirv_code, usize size, ShaderStage stage)
      -> Result<Shader>
  {
    AU_UNUSED(device);
    AU_UNUSED(spirv_code);
    AU_UNUSED(size);
    AU_UNUSED(stage);
    return fail("WebGPU backend requires WGSL source; use create_shader_from_wgsl()");
  }

  auto WebGPUBackend::create_shader_from_wgsl(Device device, StringView wgsl_code, ShaderStage stage,
                                              const char *entry_point) -> Result<Shader>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    AU_TRY_VAR(shader, WebGPUShaderModule::create_wgsl(*dev, wgsl_code, stage, entry_point));
    return to_handle<Shader>(keep(std::move(shader)));
  }

  auto WebGPUBackend::destroy_shaders(Device device, Span<const Shader> shaders) -> void
  {
    AU_UNUSED(device);

    for (const auto shader : shaders)
    {
      if (is_null(shader))
        continue;
      auto *shader_impl = reinterpret_cast<WebGPUShaderModule *>(shader);
      shader_impl->destroy();
      drop(shader_impl);
    }
  }

  auto WebGPUBackend::create_graphics_pipeline(Device device, const GraphicsPipelineDesc &desc) -> Result<Pipeline>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    AU_TRY_VAR(pipeline, WebGPUGraphicsPipeline::create(*dev, desc));
    return to_handle<Pipeline>(static_cast<WebGPUPipelineBase *>(pipeline));
  }

  auto WebGPUBackend::create_compute_pipeline(Device device, const ComputePipelineDesc &desc) -> Result<Pipeline>
  {
    auto *dev = reinterpret_cast<WebGPUDevice *>(device);
    AU_TRY_VAR(pipeline, WebGPUComputePipeline::create(*dev, desc));
    return to_handle<Pipeline>(static_cast<WebGPUPipelineBase *>(pipeline));
  }

  auto WebGPUBackend::destroy_pipeline(Device device, Pipeline pipeline) -> void
  {
    AU_UNUSED(device);
    if (is_null(pipeline))
      return;

    auto *base = reinterpret_cast<WebGPUPipelineBase *>(pipeline);
    base->destroy();
    // With its real type, because the size matters.
    if (base->is_compute())
      drop(static_cast<WebGPUComputePipeline *>(base));
    else
      drop(static_cast<WebGPUGraphicsPipeline *>(base));
  }
} // namespace iaghi::backend
