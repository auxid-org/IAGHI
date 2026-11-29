// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

module;

#include <functional>
#include <utility>

module iaghi;

#if defined(IAGHI_BACKEND_WEBGPU)
import iaghi.webgpu;
#else
import iaghi.vulkan;
#endif

namespace ghi
{
#if defined(IAGHI_BACKEND_WEBGPU)
  using ActiveBackend = WebGPUBackend;
#else
  using ActiveBackend = VulkanBackend;
#endif

  auto create_device(const InitInfo &init_info) -> Result<Device>
  {
    return ActiveBackend::create_device(init_info);
  }

  auto create_device_async(const InitInfo &init_info, std::function<void(Result<Device>)> on_complete) -> void
  {
    ActiveBackend::create_device_async(init_info, std::move(on_complete));
  }

  auto destroy_device(Device device) -> void
  {
    ActiveBackend::destroy_device(device);
  }

  auto create_buffers(Device device, Span<const BufferDesc> descs, Span<Buffer *const> out_handles) -> Result<void>
  {
    return ActiveBackend::create_buffers(device, descs, out_handles);
  }

  auto destroy_buffers(Device device, Span<const Buffer> handles) -> void
  {
    ActiveBackend::destroy_buffers(device, handles);
  }

  auto map_frame_bound_buffer(Device device, Buffer buffer) -> void *
  {
    return ActiveBackend::map_frame_bound_buffer(device, buffer);
  }

  auto map_buffer(Device device, Buffer buffer) -> void *
  {
    return ActiveBackend::map_buffer(device, buffer);
  }

  auto unmap_buffer(Device device, Buffer buffer) -> void
  {
    ActiveBackend::unmap_buffer(device, buffer);
  }

  auto invalidate_buffer(Device device, Buffer buffer) -> void
  {
    ActiveBackend::invalidate_buffer(device, buffer);
  }

  auto create_images(Device device, Span<const ImageDesc> descs, Span<Image *const> out_handles) -> Result<void>
  {
    return ActiveBackend::create_images(device, descs, out_handles);
  }

  auto destroy_images(Device device, Span<const Image> handles) -> void
  {
    ActiveBackend::destroy_images(device, handles);
  }

  auto upload_image_data(Device device, Span<const Image> handles, Span<const u8 *const> image_data,
                         bool generate_mip_maps) -> Result<void>
  {
    return ActiveBackend::upload_image_data(device, handles, image_data, generate_mip_maps);
  }

  auto create_samplers(Device device, Span<const SamplerDesc> descs, Span<Sampler *const> out_handles) -> Result<void>
  {
    return ActiveBackend::create_samplers(device, descs, out_handles);
  }

  auto destroy_samplers(Device device, Span<const Sampler> handles) -> void
  {
    ActiveBackend::destroy_samplers(device, handles);
  }

  auto create_binding_layouts(Device device, Span<const Span<const BindingLayoutEntry>> entry_sets,
                              Span<BindingLayout *const> out_layouts) -> Result<void>
  {
    return ActiveBackend::create_binding_layouts(device, entry_sets, out_layouts);
  }

  auto destroy_binding_layouts(Device device, Span<const BindingLayout> layouts) -> void
  {
    ActiveBackend::destroy_binding_layouts(device, layouts);
  }

  auto create_descriptor_tables(Device device, bool is_frame_bound, BindingLayout layout,
                                Span<DescriptorTable *const> out_tables) -> Result<void>
  {
    return ActiveBackend::create_descriptor_tables(device, is_frame_bound, layout, out_tables);
  }

  auto update_descriptor_tables(Device device, Span<const DescriptorUpdate> updates) -> void
  {
    ActiveBackend::update_descriptor_tables(device, updates);
  }

  auto create_shader(Device device, const void *spirv_code, usize size, EShaderStage stage) -> Result<Shader>
  {
    return ActiveBackend::create_shader(device, spirv_code, size, stage);
  }

  auto create_shader_from_wgsl(Device device, StringView wgsl_code, EShaderStage stage, const char *entry_point)
      -> Result<Shader>
  {
    return ActiveBackend::create_shader_from_wgsl(device, wgsl_code, stage, entry_point);
  }

  auto destroy_shaders(Device device, Span<const Shader> shaders) -> void
  {
    ActiveBackend::destroy_shaders(device, shaders);
  }

  auto create_graphics_pipeline(Device device, const GraphicsPipelineDesc &desc) -> Result<Pipeline>
  {
    return ActiveBackend::create_graphics_pipeline(device, desc);
  }

  auto create_compute_pipeline(Device device, const ComputePipelineDesc &desc) -> Result<Pipeline>
  {
    return ActiveBackend::create_compute_pipeline(device, desc);
  }

  auto destroy_pipeline(Device device, Pipeline pipeline) -> void
  {
    ActiveBackend::destroy_pipeline(device, pipeline);
  }

  auto resize_swapchain(Device device, u32 width, u32 height) -> Result<void>
  {
    return ActiveBackend::resize_swapchain(device, width, height);
  }

  auto get_swapchain_format(Device device) -> EFormat
  {
    return ActiveBackend::get_swapchain_format(device);
  }

  auto get_swapchain_extent(Device device, u32 &width, u32 &height) -> void
  {
    ActiveBackend::get_swapchain_extent(device, width, height);
  }

  auto get_swapchain_image_count(Device device) -> u32
  {
    return ActiveBackend::get_swapchain_image_count(device);
  }

  auto begin_frame(Device device) -> CommandBuffer
  {
    return ActiveBackend::begin_frame(device);
  }

  auto end_frame(Device device) -> void
  {
    ActiveBackend::end_frame(device);
  }

  auto get_active_frame_index(Device device) -> u32
  {
    return ActiveBackend::get_active_frame_index(device);
  }

  auto copy_backbuffer_to_cpu(Device device, Span<u8> out_data) -> Result<void>
  {
    return ActiveBackend::copy_backbuffer_to_cpu(device, out_data);
  }

  auto wait_idle(Device device) -> void
  {
    ActiveBackend::wait_idle(device);
  }

  auto execute_single_time_commands(Device device, const std::function<void(CommandBuffer)> &commands_callback)
      -> Result<void>
  {
    return ActiveBackend::execute_single_time_commands(device, commands_callback);
  }
} // namespace ghi

namespace ghi
{
  auto cmd_copy_buffer(CommandBuffer cmd, Buffer src, Buffer dst, u64 size, u64 src_offset, u64 dst_offset) -> void
  {
    ActiveBackend::cmd_copy_buffer(cmd, src, dst, size, src_offset, dst_offset);
  }

  auto cmd_bind_vertex_buffers(CommandBuffer cmd, u32 first_binding, Span<const Buffer> buffers,
                               Span<const u64> offsets) -> void
  {
    ActiveBackend::cmd_bind_vertex_buffers(cmd, first_binding, buffers, offsets);
  }

  auto cmd_bind_index_buffer(CommandBuffer cmd, Buffer buffer, u64 offset, bool use_32_bit_indices) -> void
  {
    ActiveBackend::cmd_bind_index_buffer(cmd, buffer, offset, use_32_bit_indices);
  }

  auto cmd_begin_pipeline(CommandBuffer cmd, Pipeline pipeline) -> void
  {
    ActiveBackend::cmd_begin_pipeline(cmd, pipeline);
  }

  auto cmd_end_pipeline(CommandBuffer cmd, Pipeline pipeline) -> void
  {
    ActiveBackend::cmd_end_pipeline(cmd, pipeline);
  }

  auto cmd_begin_rendering(Device device, CommandBuffer cmd, const RenderingInfo &info) -> void
  {
    ActiveBackend::cmd_begin_rendering(device, cmd, info);
  }

  auto cmd_end_rendering(CommandBuffer cmd) -> void
  {
    ActiveBackend::cmd_end_rendering(cmd);
  }

  auto cmd_push_constants(CommandBuffer cmd, Pipeline pipeline, u32 offset, u32 size, const void *data) -> void
  {
    ActiveBackend::cmd_push_constants(cmd, pipeline, offset, size, data);
  }

  auto cmd_bind_frame_bound_descriptor_table(CommandBuffer cmd, u32 set_index, Pipeline pipeline, DescriptorTable table)
      -> void
  {
    ActiveBackend::cmd_bind_frame_bound_descriptor_table(cmd, set_index, pipeline, table);
  }

  auto cmd_bind_descriptor_table(CommandBuffer cmd, u32 set_index, Pipeline pipeline, DescriptorTable table,
                                 Span<const u32> offsets) -> void
  {
    ActiveBackend::cmd_bind_descriptor_table(cmd, set_index, pipeline, table, offsets);
  }

  auto cmd_set_viewport(CommandBuffer cmd, f32 x, f32 y, f32 w, f32 h) -> void
  {
    ActiveBackend::cmd_set_viewport(cmd, x, y, w, h);
  }

  auto cmd_set_scissor(CommandBuffer cmd, i32 x, i32 y, i32 w, i32 h) -> void
  {
    ActiveBackend::cmd_set_scissor(cmd, x, y, w, h);
  }

  auto cmd_draw(CommandBuffer cmd, u32 vertex_count, u32 instance_count, u32 first_vertex, u32 first_instance) -> void
  {
    ActiveBackend::cmd_draw(cmd, vertex_count, instance_count, first_vertex, first_instance);
  }

  auto cmd_draw_indexed(CommandBuffer cmd, u32 index_count, u32 instance_count, u32 first_index, u32 first_vertex,
                        u32 first_instance) -> void
  {
    ActiveBackend::cmd_draw_indexed(cmd, index_count, instance_count, first_index, first_vertex, first_instance);
  }

  auto cmd_draw_indirect(CommandBuffer cmd, Buffer indirect_buffer, u64 offset, u32 draw_count, u32 stride) -> void
  {
    ActiveBackend::cmd_draw_indirect(cmd, indirect_buffer, offset, draw_count, stride);
  }

  auto cmd_draw_indexed_indirect(CommandBuffer cmd, Buffer indirect_buffer, u64 offset, u32 draw_count, u32 stride)
      -> void
  {
    ActiveBackend::cmd_draw_indexed_indirect(cmd, indirect_buffer, offset, draw_count, stride);
  }

  auto cmd_dispatch(CommandBuffer cmd, u32 group_count_x, u32 group_count_y, u32 group_count_z) -> void
  {
    ActiveBackend::cmd_dispatch(cmd, group_count_x, group_count_y, group_count_z);
  }

  auto cmd_pipeline_barrier(CommandBuffer cmd, Span<const BufferBarrier> buffer_barriers,
                            Span<const ImageBarrier> image_barriers) -> void
  {
    ActiveBackend::cmd_pipeline_barrier(cmd, buffer_barriers, image_barriers);
  }
} // namespace ghi
