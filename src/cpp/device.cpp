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
#include <functional>
#include <memory>
#include <utility>

#include <auxid/macros.hpp>

module iaghi;

import auxid;
import iaghi.backend;
#if defined(IAGHI_BACKEND_WEBGPU)
import iaghi.webgpu;
#else
import iaghi.vulkan;
#endif

#include "../internal/device_state.hpp"

namespace iaghi
{
  namespace
  {
    constexpr u64 FIRST_STAGING_SIZE = 64 * 1024;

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

    // Takes a record out, and frees what it has when the GPU is done with it.
    template<typename Kind, typename Record, typename Release>
    auto destroy_record(DeviceState &state, SlotMap<Record> &records, Id<Kind> id, Release release) -> bool
    {
      Record *const record = find_record(records, id);
      if (!record)
        return false;
      state.gone.push_back(
          Gone{.frame_number = state.frame_number,
               .release = [device = state.device, release, record = std::move(*record)] { release(device, record); }});
      const u64 packed = id.value - 1;
      records.erase({static_cast<u32>(packed), static_cast<u32>(packed >> 32)});
      ++state.destroy_count;
      return true;
    }

    auto release_buffer(backend::Device device, const BufferRecord &record) -> void
    {
      ActiveBackend::destroy_buffers(device, Span<const backend::Buffer>(&record.handle, 1));
    }

    auto release_image(backend::Device device, const ImageRecord &record) -> void
    {
      ActiveBackend::destroy_images(device, Span<const backend::Image>(&record.handle, 1));
    }

    auto release_sampler(backend::Device device, const SamplerRecord &record) -> void
    {
      ActiveBackend::destroy_samplers(device, Span<const backend::Sampler>(&record.handle, 1));
    }

    auto release_shader(backend::Device device, const ShaderRecord &record) -> void
    {
      ActiveBackend::destroy_shaders(device, Span<const backend::Shader>(&record.handle, 1));
    }

    auto release_table(backend::Device device, const TableRecord &record) -> void
    {
      ActiveBackend::destroy_descriptor_table(device, record.handle);
    }

    auto release_pipeline(backend::Device device, const PipelineRecord &record) -> void
    {
      ActiveBackend::destroy_pipeline(device, record.handle);
    }

    template<typename Record, typename Release>
    auto release_all(backend::Device device, SlotMap<Record> &records, Release release) -> void
    {
      for (const Record &record : records)
        release(device, record);
      records.clear();
    }

    // Whether `size` bytes from `offset` are inside, without an overflow.
    [[nodiscard]] constexpr auto is_inside(u64 offset, u64 size, u64 whole) -> bool
    {
      return offset <= whole && size <= whole - offset;
    }

    [[nodiscard]] auto to_init_info(const DeviceOptions &options, const String &app_name) -> backend::InitInfo
    {
      return backend::InitInfo{
          .app_name = app_name.c_str(),
          .validation_enabled = options.has_validation,
          .surface_width = options.width,
          .surface_height = options.height,
          .surface_creation_callback = options.create_surface,
          .surface_creation_callback_user_data = options.surface_user_data,
          .max_uniform_buffers = options.max_uniform_buffer_count,
          .max_storage_buffers = options.max_storage_buffer_count,
          .max_sampled_images = options.max_sampled_image_count,
          .max_storage_images = options.max_storage_image_count,
          .max_samplers = options.max_sampler_count,
      };
    }

    [[nodiscard]] auto check_size(u32 width, u32 height) -> Result<void>
    {
      if (width == 0 || height == 0)
        return fail(Status::InvalidArgument, "a screen of {} x {} has no pixels", width, height);
      return {};
    }

    [[nodiscard]] auto check_image(const ImageOptions &options) -> Result<void>
    {
      if (options.format == Format::Undefined)
        return fail(Status::InvalidArgument, "an image needs a format");
      if (options.width == 0 || options.height == 0 || options.depth == 0 || options.layer_count == 0)
        return fail(Status::InvalidArgument, "an image of {} x {} x {} with {} layers has no texels", options.width,
                    options.height, options.depth, options.layer_count);
      if (options.depth != 1 && options.type != ImageType::Image3D)
        return fail(Status::InvalidArgument, "only a 3D image has a depth");
      if (options.type == ImageType::Cube && (options.layer_count != 6 || options.width != options.height))
        return fail(Status::InvalidArgument, "a cube image has 6 square layers");
      if (options.layer_count != 1 && options.type != ImageType::Cube && options.type != ImageType::Array2D)
        return fail(Status::InvalidArgument, "only a cube or an array has more than one layer");
      const u32 most = mip_level_count_of(options.width, options.height, options.depth);
      if (options.mip_level_count == 0 || options.mip_level_count > most)
        return fail(Status::InvalidArgument, "an image of this size has 1 to {} mip levels, and not {}", most,
                    options.mip_level_count);
      return {};
    }

    // How many bytes upload_image() takes.
    [[nodiscard]] auto upload_size_of(const ImageOptions &options) -> u64
    {
      const u64 texel_size = get_format_byte_size(options.format);
      if (!is_compressed_format(options.format))
        return texel_size * options.width * options.height * options.depth * options.layer_count;
      u64 size = 0;
      for (u32 level = 0; level < options.mip_level_count; ++level)
      {
        const u64 width = std::max(1u, options.width >> level);
        const u64 height = std::max(1u, options.height >> level);
        size += (width + 3) / 4 * ((height + 3) / 4) * get_compressed_format_block_size(options.format);
      }
      return size * options.layer_count;
    }

    [[nodiscard]] auto find_shader(DeviceState &state, Shader shader, ShaderStage stage, StringView kind)
        -> Result<backend::Shader>
    {
      const ShaderRecord *const record = find_record(state.shaders, shader);
      if (!record)
        return no_such(kind, shader);
      if (record->stage != stage)
        return fail(Status::InvalidArgument, "the {} was made for another stage", kind);
      return record->handle;
    }

    [[nodiscard]] auto find_layouts(DeviceState &state, Span<const BindingLayout> layouts)
        -> Result<Vec<backend::BindingLayout>>
    {
      Vec<backend::BindingLayout> handles;
      for (const BindingLayout layout : layouts)
      {
        const SharedLayout *const record = find_record(state.layouts, layout);
        if (!record)
          return no_such("binding layout", layout);
        handles.push_back((*record)->handle);
      }
      return handles;
    }

    // Up to the last byte that a range has.
    [[nodiscard]] auto push_constant_size_of(Span<const PushConstantRange> ranges) -> Result<u32>
    {
      if (!ranges.empty() && !ActiveBackend::HAS_PUSH_CONSTANTS)
        return fail(Status::Unsupported, "the web has no push constants. Use a uniform buffer");
      u32 size = 0;
      for (const PushConstantRange &range : ranges)
        size = std::max(size, range.offset + range.size);
      return size;
    }

    [[nodiscard]] auto check_update(DeviceState &state, const TableRecord &table, const DescriptorUpdate &update)
        -> Result<void>
    {
      const BindingLayoutEntry *const entry = table.layout->find(update.binding);
      if (!entry)
        return fail(Status::InvalidArgument, "the layout has no binding {}", update.binding);
      if (update.array_element >= entry->count)
        return fail(Status::InvalidArgument, "binding {} has {} elements, and no element {}", update.binding,
                    entry->count, update.array_element);

      const bool is_image = entry->type == BindingType::SampledImage || entry->type == BindingType::StorageImage ||
                            entry->type == BindingType::CombinedImageSampler;
      const bool is_sampler = entry->type == BindingType::Sampler || entry->type == BindingType::CombinedImageSampler;
      const bool is_buffer = !is_image && !is_sampler;
      if (is_buffer == update.buffer.is_none() || is_image == update.image.is_none() ||
          is_sampler == update.sampler.is_none())
        return fail(Status::InvalidArgument, "binding {} needs {}, and nothing else", update.binding,
                    is_buffer ? "a buffer"
                              : (!is_sampler ? "an image" : (is_image ? "an image and a sampler" : "a sampler")));

      if (is_image && !find_record(state.images, update.image))
        return no_such("image", update.image);
      if (is_sampler && !find_record(state.samplers, update.sampler))
        return no_such("sampler", update.sampler);
      if (!is_buffer)
        return {};

      const BufferRecord *const buffer = find_record(state.buffers, update.buffer);
      if (!buffer)
        return no_such("buffer", update.buffer);
      if (!is_inside(update.buffer_offset, update.buffer_range, buffer->size))
        return fail(Status::InvalidArgument, "{} bytes from {} are not inside a buffer of {}", update.buffer_range,
                    update.buffer_offset, buffer->size);
      if (buffer->is_frame_bound() && (!table.is_frame_bound || update.buffer_offset != 0 || update.buffer_range != 0))
        return fail(Status::InvalidArgument, "a frame-bound buffer needs a frame-bound table, and goes in as a whole");
      return {};
    }
  } // namespace

  // -----------------------------------------------------------------------------
  // DeviceState
  // -----------------------------------------------------------------------------

  DeviceState::~DeviceState()
  {
    ActiveBackend::wait_idle(device);
    free_gone(true);
    release_all(device, tables, release_table);
    release_all(device, pipelines, release_pipeline);
    release_all(device, shaders, release_shader);
    layouts.clear();
    release_all(device, samplers, release_sampler);
    release_all(device, images, release_image);
    release_all(device, buffers, release_buffer);
    ActiveBackend::destroy_buffers(device, Span<const backend::Buffer>(&staging_buffer, 1));
    ActiveBackend::destroy_device(device);
  }

  auto DeviceState::free_gone(bool is_idle) -> void
  {
    const u64 frame_count = ActiveBackend::get_swapchain_image_count(device);
    const auto is_finished = [&](const Gone &thing) {
      if (is_idle)
        return !is_frame_open || thing.frame_number < frame_number;
      return thing.frame_number + frame_count <= frame_number;
    };
    // The oldest are first.
    usize count = 0;
    while (count < gone.size() && is_finished(gone[count]))
      gone[count++].release();
    gone.erase(gone.begin(), gone.begin() + count);
  }

  auto DeviceState::wait_idle() -> void
  {
    ActiveBackend::wait_idle(device);
    free_gone(true);
  }

  // -----------------------------------------------------------------------------
  // Device
  // -----------------------------------------------------------------------------

  Device::Device(std::shared_ptr<DeviceState> state) : m_state(std::move(state))
  {
  }

  Device::Device(Device &&) noexcept = default;
  auto Device::operator=(Device &&) noexcept -> Device & = default;
  Device::~Device() = default;

  auto Device::create(const DeviceOptions &options) -> Result<Device>
  {
    AU_TRY_DISCARD(check_size(options.width, options.height));
    const String app_name(options.app_name);
    const auto device = AU_TRY(ActiveBackend::create_device(to_init_info(options, app_name)));
    return Device(std::make_shared<DeviceState>(device));
  }

  auto Device::create_async(const DeviceOptions &options, Function<auto(Result<Device>)->void> on_done) -> void
  {
    if (auto checked = check_size(options.width, options.height); checked.is_err())
    {
      on_done(fail(std::move(checked).unwrap_err()));
      return;
    }
    // The backends copy their callback.
    const auto shared = std::make_shared<Function<auto(Result<Device>)->void>>(std::move(on_done));
    const String app_name(options.app_name);
    ActiveBackend::create_device_async(to_init_info(options, app_name), [shared](Result<backend::Device> made) {
      if (made.is_err())
        (*shared)(fail(std::move(made).unwrap_err()));
      else
        (*shared)(Device(std::make_shared<DeviceState>(made.unwrap())));
    });
  }

  auto Device::create_buffer(const BufferOptions &options) -> Result<Buffer>
  {
    if (options.size == 0)
      return fail(Status::InvalidArgument, "a buffer needs a size");
    if (options.data.size() > options.size)
      return fail(Status::InvalidArgument, "{} bytes do not fit into a buffer of {}", options.data.size(),
                  options.size);
    BufferRecord record{.size = options.size, .usage = options.usage, .is_cpu_visible = options.is_cpu_visible};
    if (record.is_frame_bound() && !options.is_cpu_visible)
      return fail(Status::InvalidArgument, "a frame-bound buffer must be cpu-visible");
    if (record.is_frame_bound() && !options.data.empty())
      return fail(Status::InvalidArgument, "a frame-bound buffer gets its data in each frame");

    const String name(options.name);
    const backend::BufferDesc desc{.size_bytes = options.size,
                                   .usage = options.usage,
                                   .cpu_visible = options.is_cpu_visible,
                                   .debug_name = name.c_str()};
    record.handle = AU_TRY(make_one<backend::Buffer>(&ActiveBackend::create_buffers, m_state->device, desc));
    const auto buffer = add_record<BufferKind>(m_state->buffers, record);
    if (options.data.empty())
      return buffer;
    if (auto written = write_buffer(buffer, options.data); written.is_err())
    {
      destroy_buffer(buffer);
      return fail(std::move(written).unwrap_err());
    }
    return buffer;
  }

  auto Device::destroy_buffer(Buffer buffer) -> bool
  {
    return destroy_record(*m_state, m_state->buffers, buffer, release_buffer);
  }

  auto Device::write_buffer(Buffer buffer, Span<const u8> bytes, u64 offset) -> Result<void>
  {
    const BufferRecord *const record = find_record(m_state->buffers, buffer);
    if (!record)
      return no_such("buffer", buffer);
    if (!is_inside(offset, bytes.size(), record->size))
      return fail(Status::InvalidArgument, "{} bytes from {} are not inside a buffer of {}", bytes.size(), offset,
                  record->size);
    if (record->is_frame_bound() && !m_state->is_frame_open)
      return fail(Status::InvalidState, "a frame-bound buffer can only be written while a frame is open");
    if (bytes.empty())
      return {};

    const bool is_written = AU_TRY(ActiveBackend::write_buffer(m_state->device, record->handle, offset, bytes));
    if (is_written)
      return {};

    if (m_state->staging_size < bytes.size())
    {
      const backend::BufferDesc desc{.size_bytes = std::max<u64>(FIRST_STAGING_SIZE, bytes.size()),
                                     .usage = BufferUsage::TransferSrc,
                                     .cpu_visible = true,
                                     .debug_name = "staging"};
      const auto larger = AU_TRY(make_one<backend::Buffer>(&ActiveBackend::create_buffers, m_state->device, desc));
      // Nothing uses the old one, because each copy is waited for.
      ActiveBackend::destroy_buffers(m_state->device, Span<const backend::Buffer>(&m_state->staging_buffer, 1));
      m_state->staging_buffer = larger;
      m_state->staging_size = desc.size_bytes;
    }
    const backend::Buffer staging = m_state->staging_buffer;
    AU_TRY_DISCARD(ActiveBackend::write_buffer(m_state->device, staging, 0, bytes));
    return ActiveBackend::execute_single_time_commands(m_state->device, [&](backend::CommandBuffer recording) {
      ActiveBackend::cmd_copy_buffer(recording, staging, record->handle, bytes.size(), 0, offset);
    });
  }

  auto Device::read_buffer_into(Buffer buffer, Span<u8> out, u64 offset) -> Result<void>
  {
    const BufferRecord *const record = find_record(m_state->buffers, buffer);
    if (!record)
      return no_such("buffer", buffer);
    if (!record->is_cpu_visible || record->is_frame_bound())
      return fail(Status::InvalidArgument, "only a cpu-visible buffer that is not frame-bound can be read");
    if (!is_inside(offset, out.size(), record->size))
      return fail(Status::InvalidArgument, "{} bytes from {} are not inside a buffer of {}", out.size(), offset,
                  record->size);
    if (out.empty())
      return {};
    return ActiveBackend::read_buffer(m_state->device, record->handle, offset, out);
  }

  auto Device::create_image(const ImageOptions &options) -> Result<Image>
  {
    AU_TRY_DISCARD(check_image(options));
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
    ImageRecord record{.options = options};
    record.options.name = {};
    record.handle = AU_TRY(make_one<backend::Image>(&ActiveBackend::create_images, m_state->device, desc));
    return add_record<ImageKind>(m_state->images, record);
  }

  auto Device::destroy_image(Image image) -> bool
  {
    return destroy_record(*m_state, m_state->images, image, release_image);
  }

  auto Device::upload_image(Image image, Span<const u8> texels, bool makes_mip_maps) -> Result<void>
  {
    const ImageRecord *const record = find_record(m_state->images, image);
    if (!record)
      return no_such("image", image);
    const u64 size = upload_size_of(record->options);
    if (texels.size() != size)
      return fail(Status::InvalidArgument, "this image takes {} bytes, and not {}", size, texels.size());
    if (!has_flag(record->options.usage, ImageUsage::TransferDst))
      return fail(Status::InvalidArgument, "the image was made without ImageUsage::TransferDst");
    if (makes_mip_maps && is_compressed_format(record->options.format))
      return fail(Status::Unsupported, "a format with blocks brings its own mip levels");
    if (makes_mip_maps && !has_flag(record->options.usage, ImageUsage::TransferSrc))
      return fail(Status::InvalidArgument, "making mip levels needs ImageUsage::TransferSrc");
    const u8 *const data = texels.data();
    return ActiveBackend::upload_image_data(m_state->device, Span<const backend::Image>(&record->handle, 1),
                                            Span<const u8 *const>(&data, 1), makes_mip_maps);
  }

  auto Device::create_sampler(const SamplerOptions &options) -> Result<Sampler>
  {
    const String name(options.name);
    const backend::SamplerDesc desc{
        .linear_filter = options.is_linear, .repeat_uv = options.is_repeating, .debug_name = name.c_str()};
    const auto handle = AU_TRY(make_one<backend::Sampler>(&ActiveBackend::create_samplers, m_state->device, desc));
    return add_record<SamplerKind>(m_state->samplers, SamplerRecord{handle});
  }

  auto Device::destroy_sampler(Sampler sampler) -> bool
  {
    return destroy_record(*m_state, m_state->samplers, sampler, release_sampler);
  }

  auto Device::create_shader_from_spirv(Span<const u32> code, ShaderStage stage) -> Result<Shader>
  {
    const auto handle =
        AU_TRY(ActiveBackend::create_shader(m_state->device, code.data(), code.size() * sizeof(u32), stage));
    return add_record<ShaderKind>(m_state->shaders, ShaderRecord{handle, stage});
  }

  auto Device::create_shader_from_wgsl(StringView code, ShaderStage stage, StringView entry_point) -> Result<Shader>
  {
    const String name(entry_point);
    const auto handle = AU_TRY(ActiveBackend::create_shader_from_wgsl(m_state->device, code, stage, name.c_str()));
    return add_record<ShaderKind>(m_state->shaders, ShaderRecord{handle, stage});
  }

  auto Device::destroy_shader(Shader shader) -> bool
  {
    return destroy_record(*m_state, m_state->shaders, shader, release_shader);
  }

  auto Device::create_binding_layout(Span<const BindingLayoutEntry> entries) -> Result<BindingLayout>
  {
    for (usize i = 0; i < entries.size(); ++i)
    {
      if (entries[i].count == 0)
        return fail(Status::InvalidArgument, "binding {} has no elements", entries[i].binding);
      for (usize j = 0; j < i; ++j)
      {
        if (entries[j].binding == entries[i].binding)
          return fail(Status::InvalidArgument, "binding {} is there twice", entries[i].binding);
      }
    }
    const auto handle =
        AU_TRY(make_one<backend::BindingLayout>(&ActiveBackend::create_binding_layouts, m_state->device, entries));
    return add_record<BindingLayoutKind>(
        m_state->layouts, SharedLayout(std::make_shared<LayoutRecord>(
                              m_state->device, handle, Vec<BindingLayoutEntry>(entries.begin(), entries.end()))));
  }

  auto Device::destroy_binding_layout(BindingLayout layout) -> bool
  {
    return destroy_record(*m_state, m_state->layouts, layout, [](backend::Device, const SharedLayout &) {});
  }

  auto Device::create_descriptor_table(BindingLayout layout, const DescriptorTableOptions &options)
      -> Result<DescriptorTable>
  {
    const SharedLayout *const record = find_record(m_state->layouts, layout);
    if (!record)
      return no_such("binding layout", layout);
    backend::DescriptorTable handle{};
    backend::DescriptorTable *const out = &handle;
    AU_TRY_DISCARD(ActiveBackend::create_descriptor_tables(m_state->device, options.is_frame_bound, (*record)->handle,
                                                           Span<backend::DescriptorTable *const>(&out, 1)));
    return add_record<DescriptorTableKind>(
        m_state->tables, TableRecord{.handle = handle, .layout = *record, .is_frame_bound = options.is_frame_bound});
  }

  auto Device::destroy_descriptor_table(DescriptorTable table) -> bool
  {
    return destroy_record(*m_state, m_state->tables, table, release_table);
  }

  auto Device::update_descriptor_table(DescriptorTable table, Span<const DescriptorUpdate> updates) -> Result<void>
  {
    TableRecord *const record = find_record(m_state->tables, table);
    if (!record)
      return no_such("descriptor table", table);
    // All are checked first, so that a mistake changes nothing.
    for (const DescriptorUpdate &update : updates)
      AU_TRY_DISCARD(check_update(*m_state, *record, update));

    Vec<backend::DescriptorUpdate> changes;
    changes.reserve(updates.size());
    for (const DescriptorUpdate &update : updates)
    {
      const BufferRecord *const buffer = find_record(m_state->buffers, update.buffer);
      const ImageRecord *const image = find_record(m_state->images, update.image);
      const SamplerRecord *const sampler = find_record(m_state->samplers, update.sampler);
      changes.push_back(backend::DescriptorUpdate{
          .table = record->handle,
          .binding = update.binding,
          .array_element = update.array_element,
          .buffer = buffer ? buffer->handle : nullptr,
          .buffer_offset = update.buffer_offset,
          .buffer_range = update.buffer_range,
          .image = image ? image->handle : nullptr,
          .sampler = sampler ? sampler->handle : nullptr,
      });

      if (record->layout->find(update.binding)->is_bindless)
        continue;
      const auto old =
          std::find_if(record->contents.begin(), record->contents.end(), [&](const DescriptorUpdate &there) {
            return there.binding == update.binding && there.array_element == update.array_element;
          });
      if (old != record->contents.end())
        *old = update;
      else
        record->contents.push_back(update);
    }
    record->checked_at = 0;
    ActiveBackend::update_descriptor_tables(m_state->device,
                                            Span<const backend::DescriptorUpdate>(changes.data(), changes.size()));
    return {};
  }

  auto Device::create_graphics_pipeline(const GraphicsPipelineOptions &options) -> Result<Pipeline>
  {
    const auto vertex = AU_TRY(find_shader(*m_state, options.vertex_shader, ShaderStage::Vertex, "vertex shader"));
    const auto fragment =
        AU_TRY(find_shader(*m_state, options.fragment_shader, ShaderStage::Fragment, "fragment shader"));
    const auto layouts = AU_TRY(find_layouts(*m_state, options.binding_layouts));
    const u32 push_constant_size = AU_TRY(push_constant_size_of(options.push_constant_ranges));
    const auto handle = AU_TRY(ActiveBackend::create_graphics_pipeline(
        m_state->device, backend::GraphicsPipelineDesc{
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
                         }));
    return add_record<PipelineKind>(m_state->pipelines, PipelineRecord{.handle = handle,
                                                                       .table_count = static_cast<u32>(layouts.size()),
                                                                       .push_constant_size = push_constant_size});
  }

  auto Device::create_compute_pipeline(const ComputePipelineOptions &options) -> Result<Pipeline>
  {
    const auto shader = AU_TRY(find_shader(*m_state, options.compute_shader, ShaderStage::Compute, "compute shader"));
    const auto layouts = AU_TRY(find_layouts(*m_state, options.binding_layouts));
    const u32 push_constant_size = AU_TRY(push_constant_size_of(options.push_constant_ranges));
    const auto handle = AU_TRY(ActiveBackend::create_compute_pipeline(
        m_state->device, backend::ComputePipelineDesc{
                             .compute_shader = shader,
                             .binding_layouts = Span<const backend::BindingLayout>(layouts.data(), layouts.size()),
                             .push_constant_ranges = options.push_constant_ranges,
                         }));
    return add_record<PipelineKind>(m_state->pipelines, PipelineRecord{.handle = handle,
                                                                       .is_compute = true,
                                                                       .table_count = static_cast<u32>(layouts.size()),
                                                                       .push_constant_size = push_constant_size});
  }

  auto Device::destroy_pipeline(Pipeline pipeline) -> bool
  {
    return destroy_record(*m_state, m_state->pipelines, pipeline, release_pipeline);
  }

  auto Device::begin_frame() -> Result<Option<Frame>>
  {
    if (m_state->is_frame_open)
      return fail(Status::InvalidState, "the last frame has not ended");
    const auto recording = AU_TRY(ActiveBackend::begin_frame(m_state->device));
    if (!recording)
      return Option<Frame>{};
    m_state->is_frame_open = true;
    ++m_state->frame_number;
    // The backend has waited for the frame that used the same copies.
    m_state->free_gone(false);
    return Option<Frame>(Frame(m_state, recording));
  }

  auto Device::execute_recorded(void *function, auto (*record)(void *function, Commands &commands)->void)
      -> Result<void>
  {
    Result<void> recorded;
    AU_TRY_DISCARD(ActiveBackend::execute_single_time_commands(m_state->device, [&](backend::CommandBuffer recording) {
      Commands commands(m_state, recording);
      record(function, commands);
      recorded = commands.close();
    }));
    return recorded;
  }

  auto Device::wait_idle() -> void
  {
    m_state->wait_idle();
  }

  auto Device::resize(u32 width, u32 height) -> Result<void>
  {
    AU_TRY_DISCARD(check_size(width, height));
    if (m_state->is_frame_open)
      return fail(Status::InvalidState, "the size cannot change while a frame is open");
    m_state->wait_idle();
    m_state->has_picture = false;
    return ActiveBackend::resize_swapchain(m_state->device, width, height);
  }

  auto Device::screen_size() const -> Size
  {
    Size size;
    ActiveBackend::get_swapchain_extent(m_state->device, size.width, size.height);
    return size;
  }

  auto Device::screen_format() const -> Format
  {
    return ActiveBackend::get_swapchain_format(m_state->device);
  }

  auto Device::frame_count() const -> u32
  {
    return ActiveBackend::get_swapchain_image_count(m_state->device);
  }

  auto Device::read_screen_into(Span<u8> out) -> Result<void>
  {
    if (m_state->is_frame_open || !m_state->has_picture)
      return fail(Status::InvalidState, "there is no finished picture");
    return ActiveBackend::copy_backbuffer_to_cpu(m_state->device, out);
  }
} // namespace iaghi
