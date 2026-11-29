// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

module;

#include <concepts>
#include <functional>
#include <utility>

export module iaghi.backend;

import auxid;
export import iaghi.definitions;

export namespace ghi
{
  using namespace au;

  template<typename BackendT>
  concept IAGHI_BACKEND = requires() {
    { BackendT::create_device(std::declval<const InitInfo &>()) } -> std::same_as<Result<Device>>;
    {
      BackendT::create_device_async(std::declval<const InitInfo &>(),
                                    std::declval<std::function<void(Result<Device>)>>())
    } -> std::same_as<void>;
    { BackendT::destroy_device(std::declval<Device>()) } -> std::same_as<void>;

    {
      BackendT::create_buffers(std::declval<Device>(), std::declval<Span<const BufferDesc>>(),
                               std::declval<Span<Buffer *const>>())
    } -> std::same_as<Result<void>>;
    { BackendT::destroy_buffers(std::declval<Device>(), std::declval<Span<const Buffer>>()) } -> std::same_as<void>;
    { BackendT::map_frame_bound_buffer(std::declval<Device>(), std::declval<Buffer>()) } -> std::same_as<void *>;
    { BackendT::map_buffer(std::declval<Device>(), std::declval<Buffer>()) } -> std::same_as<void *>;
    { BackendT::unmap_buffer(std::declval<Device>(), std::declval<Buffer>()) } -> std::same_as<void>;
    { BackendT::invalidate_buffer(std::declval<Device>(), std::declval<Buffer>()) } -> std::same_as<void>;

    {
      BackendT::create_images(std::declval<Device>(), std::declval<Span<const ImageDesc>>(),
                              std::declval<Span<Image *const>>())
    } -> std::same_as<Result<void>>;
    { BackendT::destroy_images(std::declval<Device>(), std::declval<Span<const Image>>()) } -> std::same_as<void>;
    {
      BackendT::upload_image_data(std::declval<Device>(), std::declval<Span<const Image>>(),
                                  std::declval<Span<const u8 *const>>(), std::declval<bool>())
    } -> std::same_as<Result<void>>;

    {
      BackendT::create_samplers(std::declval<Device>(), std::declval<Span<const SamplerDesc>>(),
                                std::declval<Span<Sampler *const>>())
    } -> std::same_as<Result<void>>;
    { BackendT::destroy_samplers(std::declval<Device>(), std::declval<Span<const Sampler>>()) } -> std::same_as<void>;

    {
      BackendT::create_binding_layouts(std::declval<Device>(),
                                       std::declval<Span<const Span<const BindingLayoutEntry>>>(),
                                       std::declval<Span<BindingLayout *const>>())
    } -> std::same_as<Result<void>>;
    {
      BackendT::destroy_binding_layouts(std::declval<Device>(), std::declval<Span<const BindingLayout>>())
    } -> std::same_as<void>;

    {
      BackendT::create_descriptor_tables(std::declval<Device>(), std::declval<bool>(), std::declval<BindingLayout>(),
                                         std::declval<Span<DescriptorTable *const>>())
    } -> std::same_as<Result<void>>;
    {
      BackendT::update_descriptor_tables(std::declval<Device>(), std::declval<Span<const DescriptorUpdate>>())
    } -> std::same_as<void>;

    {
      BackendT::create_shader(std::declval<Device>(), std::declval<const void *>(), std::declval<usize>(),
                              std::declval<EShaderStage>())
    } -> std::same_as<Result<Shader>>;
    {
      BackendT::create_shader_from_wgsl(std::declval<Device>(), std::declval<StringView>(),
                                        std::declval<EShaderStage>(), std::declval<const char *>())
    } -> std::same_as<Result<Shader>>;
    { BackendT::destroy_shaders(std::declval<Device>(), std::declval<Span<const Shader>>()) } -> std::same_as<void>;

    {
      BackendT::create_graphics_pipeline(std::declval<Device>(), std::declval<const GraphicsPipelineDesc &>())
    } -> std::same_as<Result<Pipeline>>;

    {
      BackendT::create_compute_pipeline(std::declval<Device>(), std::declval<const ComputePipelineDesc &>())
    } -> std::same_as<Result<Pipeline>>;

    { BackendT::destroy_pipeline(std::declval<Device>(), std::declval<Pipeline>()) } -> std::same_as<void>;

    {
      BackendT::resize_swapchain(std::declval<Device>(), std::declval<u32>(), std::declval<u32>())
    } -> std::same_as<Result<void>>;
    { BackendT::get_swapchain_format(std::declval<Device>()) } -> std::same_as<EFormat>;
    {
      BackendT::get_swapchain_extent(std::declval<Device>(), std::declval<u32 &>(), std::declval<u32 &>())
    } -> std::same_as<void>;
    { BackendT::get_swapchain_image_count(std::declval<Device>()) } -> std::same_as<u32>;

    { BackendT::begin_frame(std::declval<Device>()) } -> std::same_as<CommandBuffer>;
    { BackendT::end_frame(std::declval<Device>()) } -> std::same_as<void>;
    { BackendT::get_active_frame_index(std::declval<Device>()) } -> std::same_as<u32>;

    { BackendT::copy_backbuffer_to_cpu(std::declval<Device>(), std::declval<Span<u8>>()) } -> std::same_as<Result<void>>;

    { BackendT::wait_idle(std::declval<Device>()) } -> std::same_as<void>;

    {
      BackendT::execute_single_time_commands(std::declval<Device>(),
                                             std::declval<const std::function<void(CommandBuffer)> &>())
    } -> std::same_as<Result<void>>;

    {
      BackendT::cmd_copy_buffer(std::declval<CommandBuffer>(), std::declval<Buffer>(), std::declval<Buffer>(),
                                std::declval<u64>(), std::declval<u64>(), std::declval<u64>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_bind_vertex_buffers(std::declval<CommandBuffer>(), std::declval<u32>(),
                                        std::declval<Span<const Buffer>>(), std::declval<Span<const u64>>())
    } -> std::same_as<void>;
    {
      BackendT::cmd_bind_index_buffer(std::declval<CommandBuffer>(), std::declval<Buffer>(), std::declval<u64>(),
                                      std::declval<bool>())
    } -> std::same_as<void>;

    { BackendT::cmd_begin_pipeline(std::declval<CommandBuffer>(), std::declval<Pipeline>()) } -> std::same_as<void>;
    { BackendT::cmd_end_pipeline(std::declval<CommandBuffer>(), std::declval<Pipeline>()) } -> std::same_as<void>;

    {
      BackendT::cmd_begin_rendering(std::declval<Device>(), std::declval<CommandBuffer>(),
                                    std::declval<const RenderingInfo &>())
    } -> std::same_as<void>;
    { BackendT::cmd_end_rendering(std::declval<CommandBuffer>()) } -> std::same_as<void>;

    {
      BackendT::cmd_push_constants(std::declval<CommandBuffer>(), std::declval<Pipeline>(), std::declval<u32>(),
                                   std::declval<u32>(), std::declval<const void *>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_bind_frame_bound_descriptor_table(std::declval<CommandBuffer>(), std::declval<u32>(),
                                                      std::declval<Pipeline>(), std::declval<DescriptorTable>())
    } -> std::same_as<void>;
    {
      BackendT::cmd_bind_descriptor_table(std::declval<CommandBuffer>(), std::declval<u32>(), std::declval<Pipeline>(),
                                          std::declval<DescriptorTable>(), std::declval<Span<const u32>>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_set_viewport(std::declval<CommandBuffer>(), std::declval<f32>(), std::declval<f32>(),
                                 std::declval<f32>(), std::declval<f32>())
    } -> std::same_as<void>;
    {
      BackendT::cmd_set_scissor(std::declval<CommandBuffer>(), std::declval<i32>(), std::declval<i32>(),
                                std::declval<i32>(), std::declval<i32>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_draw(std::declval<CommandBuffer>(), std::declval<u32>(), std::declval<u32>(), std::declval<u32>(),
                         std::declval<u32>())
    } -> std::same_as<void>;
    {
      BackendT::cmd_draw_indexed(std::declval<CommandBuffer>(), std::declval<u32>(), std::declval<u32>(),
                                 std::declval<u32>(), std::declval<u32>(), std::declval<u32>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_draw_indirect(std::declval<CommandBuffer>(), std::declval<Buffer>(), std::declval<u64>(),
                                  std::declval<u32>(), std::declval<u32>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_draw_indexed_indirect(std::declval<CommandBuffer>(), std::declval<Buffer>(), std::declval<u64>(),
                                          std::declval<u32>(), std::declval<u32>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_dispatch(std::declval<CommandBuffer>(), std::declval<u32>(), std::declval<u32>(),
                             std::declval<u32>())
    } -> std::same_as<void>;

    {
      BackendT::cmd_pipeline_barrier(std::declval<CommandBuffer>(), std::declval<Span<const BufferBarrier>>(),
                                     std::declval<Span<const ImageBarrier>>())
    } -> std::same_as<void>;
  };
} // namespace ghi
