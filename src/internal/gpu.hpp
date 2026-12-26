// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.
#pragma once

// The calls of a backend that take addresses. The rest of iaghi has none, and calls the backend itself for everything
// else. Included after the imports of a module unit of iaghi.

AU_PROFILE(trusted, "every address here is of something that outlives the call, and the backends copy what they keep");

namespace iaghi
{
#if defined(IAGHI_BACKEND_WEBGPU)
  using ActiveBackend = backend::WebGPUBackend;
#else
  using ActiveBackend = backend::VulkanBackend;
#endif
  static_assert(backend::IAGHI_BACKEND<ActiveBackend>);
} // namespace iaghi

namespace iaghi::gpu
{
  // The backends take lists. This makes one thing with them.
  template<typename Handle, typename Desc>
  [[nodiscard]] auto make_one(auto (*create)(backend::Device, Span<const Desc>, Span<Handle *const>)->Result<void>,
                              backend::Device device, const Desc &desc) -> Result<Handle>
  {
    Handle handle{};
    Handle *const out = &handle;
    AU_TRY_DISCARD(create(device, Span<const Desc>(&desc, 1), Span<Handle *const>(&out, 1)));
    return handle;
  }

  [[nodiscard]] inline auto to_init_info(const DeviceOptions &options, const String &app_name) -> backend::InitInfo
  {
    return backend::InitInfo{
        .app_name = app_name.c_str(),
        .validation_enabled = options.has_validation,
        .surface_width = options.width,
        .surface_height = options.height,
        .surface_creation_callback = options.surface.create,
        .surface_creation_callback_user_data = options.surface.user_data,
        .max_uniform_buffers = options.max_uniform_buffer_count,
        .max_storage_buffers = options.max_storage_buffer_count,
        .max_sampled_images = options.max_sampled_image_count,
        .max_storage_images = options.max_storage_image_count,
        .max_samplers = options.max_sampler_count,
    };
  }

  [[nodiscard]] inline auto create_device(const DeviceOptions &options) -> Result<backend::Device>
  {
    const String app_name(options.app_name);
    return ActiveBackend::create_device(to_init_info(options, app_name));
  }

  inline auto create_device_async(const DeviceOptions &options, Function<auto(Result<backend::Device>)->void> on_done)
      -> void
  {
    // The backends copy their callback.
    const auto shared = std::make_shared<Function<auto(Result<backend::Device>)->void>>(std::move(on_done));
    const String app_name(options.app_name);
    ActiveBackend::create_device_async(to_init_info(options, app_name),
                                       [shared](Result<backend::Device> made) { (*shared)(std::move(made)); });
  }

  [[nodiscard]] inline auto create_buffer(backend::Device device, const BufferOptions &options)
      -> Result<backend::Buffer>
  {
    const String name(options.name);
    const backend::BufferDesc desc{.size_bytes = options.size,
                                   .usage = options.usage,
                                   .cpu_visible = options.is_cpu_visible,
                                   .debug_name = name.c_str()};
    return make_one<backend::Buffer>(&ActiveBackend::create_buffers, device, desc);
  }

  [[nodiscard]] inline auto create_image(backend::Device device, const ImageOptions &options) -> Result<backend::Image>
  {
    const String name(options.name);
    const backend::ImageDesc desc{
        .width = options.width,
        .height = options.height,
        .depth = options.depth,
        .mip_levels = options.mip_level_count,
        .format = options.format,
        .array_layers = options.layer_count,
        .type = options.type,
        .usage = options.usage,
        .debug_name = name.c_str(),
    };
    return make_one<backend::Image>(&ActiveBackend::create_images, device, desc);
  }

  [[nodiscard]] inline auto upload_image(backend::Device device, backend::Image image, Span<const u8> texels,
                                         bool makes_mip_maps) -> Result<void>
  {
    const u8 *const data = texels.data();
    return ActiveBackend::upload_image_data(device, Span<const backend::Image>(&image, 1),
                                            Span<const u8 *const>(&data, 1), makes_mip_maps);
  }

  [[nodiscard]] inline auto create_sampler(backend::Device device, const SamplerOptions &options)
      -> Result<backend::Sampler>
  {
    const String name(options.name);
    const backend::SamplerDesc desc{
        .linear_filter = options.is_linear, .repeat_uv = options.is_repeating, .debug_name = name.c_str()};
    return make_one<backend::Sampler>(&ActiveBackend::create_samplers, device, desc);
  }

  [[nodiscard]] inline auto create_shader(backend::Device device, Span<const u32> code, ShaderStage stage)
      -> Result<backend::Shader>
  {
    return ActiveBackend::create_shader(device, code.data(), code.size() * sizeof(u32), stage);
  }

  [[nodiscard]] inline auto create_shader_from_wgsl(backend::Device device, StringView code, ShaderStage stage,
                                                    StringView entry_point) -> Result<backend::Shader>
  {
    const String name(entry_point);
    return ActiveBackend::create_shader_from_wgsl(device, code, stage, name.c_str());
  }

  [[nodiscard]] inline auto create_binding_layout(backend::Device device, Span<const BindingLayoutEntry> entries)
      -> Result<backend::BindingLayout>
  {
    return make_one<backend::BindingLayout>(&ActiveBackend::create_binding_layouts, device, entries);
  }

  [[nodiscard]] inline auto create_descriptor_table(backend::Device device, backend::BindingLayout layout,
                                                    bool is_frame_bound) -> Result<backend::DescriptorTable>
  {
    backend::DescriptorTable handle{};
    backend::DescriptorTable *const out = &handle;
    AU_TRY_DISCARD(ActiveBackend::create_descriptor_tables(device, is_frame_bound, layout,
                                                           Span<backend::DescriptorTable *const>(&out, 1)));
    return handle;
  }

  [[nodiscard]] inline auto create_graphics_pipeline(backend::Device device, const GraphicsPipelineOptions &options,
                                                     backend::Shader vertex, backend::Shader fragment,
                                                     const Vec<backend::BindingLayout> &layouts)
      -> Result<backend::Pipeline>
  {
    return ActiveBackend::create_graphics_pipeline(
        device, backend::GraphicsPipelineDesc{
                    .vertex_shader = vertex,
                    .fragment_shader = fragment,
                    .depth_target_format = options.depth_format,
                    .color_target_formats = options.color_formats,
                    .enable_depth_test = options.has_depth_test,
                    .cull_mode = options.cull_mode,
                    .blend_mode = options.blend_mode,
                    .polygon_mode = options.polygon_mode,
                    .primitive_type = options.primitive_type,
                    .binding_layouts = Span<const backend::BindingLayout>(layouts.data(), layouts.size()),
                    .vertex_bindings = options.vertex_bindings,
                    .vertex_attributes = options.vertex_attributes,
                    .push_constant_ranges = options.push_constant_ranges,
                });
  }

  [[nodiscard]] inline auto create_compute_pipeline(backend::Device device, const ComputePipelineOptions &options,
                                                    backend::Shader shader, const Vec<backend::BindingLayout> &layouts)
      -> Result<backend::Pipeline>
  {
    return ActiveBackend::create_compute_pipeline(
        device, backend::ComputePipelineDesc{
                    .compute_shader = shader,
                    .binding_layouts = Span<const backend::BindingLayout>(layouts.data(), layouts.size()),
                    .push_constant_ranges = options.push_constant_ranges,
                });
  }

  inline auto destroy(backend::Device device, backend::Buffer buffer) -> void
  {
    ActiveBackend::destroy_buffers(device, Span<const backend::Buffer>(&buffer, 1));
  }

  inline auto destroy(backend::Device device, backend::Image image) -> void
  {
    ActiveBackend::destroy_images(device, Span<const backend::Image>(&image, 1));
  }

  inline auto destroy(backend::Device device, backend::Sampler sampler) -> void
  {
    ActiveBackend::destroy_samplers(device, Span<const backend::Sampler>(&sampler, 1));
  }

  inline auto destroy(backend::Device device, backend::Shader shader) -> void
  {
    ActiveBackend::destroy_shaders(device, Span<const backend::Shader>(&shader, 1));
  }

  inline auto destroy(backend::Device device, backend::BindingLayout layout) -> void
  {
    ActiveBackend::destroy_binding_layouts(device, Span<const backend::BindingLayout>(&layout, 1));
  }

  inline auto destroy(backend::Device device, backend::DescriptorTable table) -> void
  {
    ActiveBackend::destroy_descriptor_table(device, table);
  }

  inline auto destroy(backend::Device device, backend::Pipeline pipeline) -> void
  {
    ActiveBackend::destroy_pipeline(device, pipeline);
  }

  // Runs `record` with what it can record into, before this returns.
  template<typename F> [[nodiscard]] auto run_now(backend::Device device, F &&record) -> Result<void>
  {
    return ActiveBackend::execute_single_time_commands(
        device, [&record](backend::CommandBuffer recording) { record(recording); });
  }

  inline auto begin_rendering(backend::Device device, backend::CommandBuffer recording, u32 width, u32 height,
                              const Vec<backend::ColorAttachment> &colors,
                              const Option<backend::DepthAttachment> &depth) -> void
  {
    ActiveBackend::cmd_begin_rendering(
        device, recording,
        backend::RenderingInfo{.width = width,
                               .height = height,
                               .color_attachments = Span<const backend::ColorAttachment>(colors.data(), colors.size()),
                               .depth_attachment = depth.has_value() ? &*depth : nullptr});
  }

  inline auto bind_vertex_buffer(backend::CommandBuffer recording, u32 binding, backend::Buffer buffer, u64 offset)
      -> void
  {
    ActiveBackend::cmd_bind_vertex_buffers(recording, binding, Span<const backend::Buffer>(&buffer, 1),
                                           Span<const u64>(&offset, 1));
  }

  inline auto push_constants(backend::CommandBuffer recording, backend::Pipeline pipeline, u32 offset,
                             Span<const u8> bytes) -> void
  {
    ActiveBackend::cmd_push_constants(recording, pipeline, offset, static_cast<u32>(bytes.size()), bytes.data());
  }
} // namespace iaghi::gpu
