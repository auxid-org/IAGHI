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
#include <auxid/validator.hpp>

module iaghi;

import auxid;
import iaghi.backend;
#if defined(IAGHI_BACKEND_WEBGPU)
import iaghi.webgpu;
#else
import iaghi.vulkan;
#endif

#include "../internal/gpu.hpp"

#include "../internal/device_state.hpp"

namespace iaghi
{
  namespace
  {
    constexpr u64 FIRST_STAGING_SIZE = 64 * 1024;

    template<typename Record> auto release(backend::Device device, const Record &record) -> void
    {
      gpu::destroy(device, record.handle);
    }

    auto release(backend::Device device, const decltype(Gone::thing) &gone) -> void
    {
      match(
          gone, [&](const BufferRecord &buffer) -> void { release(device, buffer); },
          [&](const ImageRecord &image) -> void { release(device, image); },
          [&](const SamplerRecord &sampler) -> void { release(device, sampler); },
          [&](const ShaderRecord &shader) -> void { release(device, shader); },
          [&](const TableRecord &table) -> void { release(device, table); },
          [&](const PipelineRecord &pipeline) -> void { release(device, pipeline); },
          // Its last owner destroys it.
          [](const SharedLayout &) -> void {});
    }

    template<typename Record> auto release_all(backend::Device device, SlotMap<Record> &records) -> void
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
    [[nodiscard]] auto upload_size_of(const ImageRecord &image) -> u64
    {
      const u64 texel_size = get_format_byte_size(image.format);
      if (!is_compressed_format(image.format))
        return texel_size * image.width * image.height * image.depth * image.layer_count;
      u64 size = 0;
      for (u32 level = 0; level < image.mip_level_count; ++level)
      {
        const u64 width = std::max(1u, image.width >> level);
        const u64 height = std::max(1u, image.height >> level);
        size += (width + 3) / 4 * ((height + 3) / 4) * get_compressed_format_block_size(image.format);
      }
      return size * image.layer_count;
    }

    [[nodiscard]] auto find_shader(const DeviceState &state, Shader shader, ShaderStage stage, StringView kind)
        -> Result<backend::Shader>
    {
      const auto record = copy_record(state.shaders, shader);
      if (!record.has_value())
        return no_such(kind, shader);
      if (record->stage != stage)
        return fail(Status::InvalidArgument, "the {} was made for another stage", kind);
      return record->handle;
    }

    [[nodiscard]] auto find_layouts(const DeviceState &state, Span<const BindingLayout> layouts)
        -> Result<Vec<backend::BindingLayout>>
    {
      Vec<backend::BindingLayout> handles;
      for (const BindingLayout layout : layouts)
      {
        const auto record = find_record(state.layouts, layout);
        if (!record.has_value())
          return no_such("binding layout", layout);
        handles.push_back(record->get()->handle);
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

    [[nodiscard]] auto check_update(const DeviceState &state, const TableRecord &table, const DescriptorUpdate &update)
        -> Result<void>
    {
      const auto entry = table.layout->find(update.binding);
      if (!entry.has_value())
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

      if (is_image && !find_record(state.images, update.image).has_value())
        return no_such("image", update.image);
      if (is_sampler && !find_record(state.samplers, update.sampler).has_value())
        return no_such("sampler", update.sampler);
      if (!is_buffer)
        return {};

      const auto buffer = copy_record(state.buffers, update.buffer);
      if (!buffer.has_value())
        return no_such("buffer", update.buffer);
      if (!is_inside(update.buffer_offset, update.buffer_range, buffer->size))
        return fail(Status::InvalidArgument, "{} bytes from {} are not inside a buffer of {}", update.buffer_range,
                    update.buffer_offset, buffer->size);
      if (buffer->is_frame_bound() && (!table.is_frame_bound || update.buffer_offset != 0 || update.buffer_range != 0))
        return fail(Status::InvalidArgument, "a frame-bound buffer needs a frame-bound table, and goes in as a whole");
      return {};
    }

    // Replaces what is in the same place.
    auto put_into(Vec<DescriptorUpdate> &contents, const DescriptorUpdate &update) -> void
    {
      for (DescriptorUpdate &there : contents)
      {
        if (there.binding == update.binding && there.array_element == update.array_element)
        {
          there = update;
          return;
        }
      }
      contents.push_back(update);
    }
  } // namespace

  // -----------------------------------------------------------------------------
  // DeviceState
  // -----------------------------------------------------------------------------

  DeviceState::~DeviceState()
  {
    ActiveBackend::wait_idle(device);
    free_gone(true);
    release_all(device, tables);
    release_all(device, pipelines);
    release_all(device, shaders);
    layouts.clear();
    release_all(device, samplers);
    release_all(device, images);
    release_all(device, buffers);
    gpu::destroy(device, staging_buffer);
    ActiveBackend::destroy_device(device);
  }

  auto DeviceState::free_gone(bool is_idle) -> void
  {
    const u64 frame_count = ActiveBackend::get_swapchain_image_count(device);
    Vec<Gone> still_there;
    for (Gone &old : gone)
    {
      const bool is_finished =
          is_idle ? !is_frame_open || old.frame_number < frame_number : old.frame_number + frame_count <= frame_number;
      if (is_finished)
        release(device, old.thing);
      else
        still_there.push_back(std::move(old));
    }
    gone = std::move(still_there);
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
    const auto device = AU_TRY(gpu::create_device(options));
    return Device(std::make_shared<DeviceState>(device));
  }

  auto Device::create_async(const DeviceOptions &options, Function<auto(Result<Device>)->void> on_done) -> void
  {
    if (auto checked = check_size(options.width, options.height); checked.is_err())
    {
      on_done(fail(std::move(checked).unwrap_err()));
      return;
    }
    gpu::create_device_async(options, [on_done = std::move(on_done)](Result<backend::Device> made) mutable {
      if (made.is_err())
        on_done(fail(std::move(made).unwrap_err()));
      else
        on_done(Device(std::make_shared<DeviceState>(made.unwrap())));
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

    DeviceState &state = use(m_state);
    record.handle = AU_TRY(gpu::create_buffer(state.device, options));
    const auto buffer = add_record<BufferKind>(state.buffers, record);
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
    DeviceState &state = use(m_state);
    auto record = take_out(state.buffers, buffer);
    return state.free_later(std::move(record));
  }

  auto Device::write_buffer(Buffer buffer, Span<const u8> bytes, u64 offset) -> Result<void>
  {
    DeviceState &state = use(m_state);
    const auto record = copy_record(state.buffers, buffer);
    if (!record.has_value())
      return no_such("buffer", buffer);
    if (!is_inside(offset, bytes.size(), record->size))
      return fail(Status::InvalidArgument, "{} bytes from {} are not inside a buffer of {}", bytes.size(), offset,
                  record->size);
    if (record->is_frame_bound() && !state.is_frame_open)
      return fail(Status::InvalidState, "a frame-bound buffer can only be written while a frame is open");
    if (bytes.empty())
      return {};

    const bool is_written = AU_TRY(ActiveBackend::write_buffer(state.device, record->handle, offset, bytes));
    if (is_written)
      return {};

    if (state.staging_size < bytes.size())
    {
      const u64 size = std::max<u64>(FIRST_STAGING_SIZE, bytes.size());
      const auto larger = AU_TRY(gpu::create_buffer(
          state.device, {.size = size, .usage = BufferUsage::TransferSrc, .is_cpu_visible = true, .name = "staging"}));
      // Nothing uses the old one, because each copy is waited for.
      gpu::destroy(state.device, state.staging_buffer);
      state.staging_buffer = larger;
      state.staging_size = size;
    }
    const backend::Buffer staging = state.staging_buffer;
    AU_TRY_DISCARD(ActiveBackend::write_buffer(state.device, staging, 0, bytes));
    return gpu::run_now(state.device, [&](backend::CommandBuffer recording) {
      ActiveBackend::cmd_copy_buffer(recording, staging, record->handle, bytes.size(), 0, offset);
    });
  }

  auto Device::read_buffer_into(Buffer buffer, Span<u8> out, u64 offset) -> Result<void>
  {
    DeviceState &state = use(m_state);
    const auto record = copy_record(state.buffers, buffer);
    if (!record.has_value())
      return no_such("buffer", buffer);
    if (!record->is_cpu_visible || record->is_frame_bound())
      return fail(Status::InvalidArgument, "only a cpu-visible buffer that is not frame-bound can be read");
    if (!is_inside(offset, out.size(), record->size))
      return fail(Status::InvalidArgument, "{} bytes from {} are not inside a buffer of {}", out.size(), offset,
                  record->size);
    if (out.empty())
      return {};
    return ActiveBackend::read_buffer(state.device, record->handle, offset, out);
  }

  auto Device::create_image(const ImageOptions &options) -> Result<Image>
  {
    AU_TRY_DISCARD(check_image(options));
    DeviceState &state = use(m_state);
    const auto handle = AU_TRY(gpu::create_image(state.device, options));
    return add_record<ImageKind>(state.images, ImageRecord{
                                                   .handle = handle,
                                                   .width = options.width,
                                                   .height = options.height,
                                                   .depth = options.depth,
                                                   .layer_count = options.layer_count,
                                                   .mip_level_count = options.mip_level_count,
                                                   .format = options.format,
                                                   .usage = options.usage,
                                               });
  }

  auto Device::destroy_image(Image image) -> bool
  {
    DeviceState &state = use(m_state);
    auto record = take_out(state.images, image);
    return state.free_later(std::move(record));
  }

  auto Device::upload_image(Image image, Span<const u8> texels, bool makes_mip_maps) -> Result<void>
  {
    DeviceState &state = use(m_state);
    const auto record = copy_record(state.images, image);
    if (!record.has_value())
      return no_such("image", image);
    const u64 size = upload_size_of(*record);
    if (texels.size() != size)
      return fail(Status::InvalidArgument, "this image takes {} bytes, and not {}", size, texels.size());
    if (!has_flag(record->usage, ImageUsage::TransferDst))
      return fail(Status::InvalidArgument, "the image was made without ImageUsage::TransferDst");
    if (makes_mip_maps && is_compressed_format(record->format))
      return fail(Status::Unsupported, "a format with blocks brings its own mip levels");
    if (makes_mip_maps && !has_flag(record->usage, ImageUsage::TransferSrc))
      return fail(Status::InvalidArgument, "making mip levels needs ImageUsage::TransferSrc");
    return gpu::upload_image(state.device, record->handle, texels, makes_mip_maps);
  }

  auto Device::create_sampler(const SamplerOptions &options) -> Result<Sampler>
  {
    DeviceState &state = use(m_state);
    const auto handle = AU_TRY(gpu::create_sampler(state.device, options));
    return add_record<SamplerKind>(state.samplers, SamplerRecord{handle});
  }

  auto Device::destroy_sampler(Sampler sampler) -> bool
  {
    DeviceState &state = use(m_state);
    auto record = take_out(state.samplers, sampler);
    return state.free_later(std::move(record));
  }

  auto Device::create_shader_from_spirv(Span<const u32> code, ShaderStage stage) -> Result<Shader>
  {
    DeviceState &state = use(m_state);
    const auto handle = AU_TRY(gpu::create_shader(state.device, code, stage));
    return add_record<ShaderKind>(state.shaders, ShaderRecord{handle, stage});
  }

  auto Device::create_shader_from_wgsl(StringView code, ShaderStage stage, StringView entry_point) -> Result<Shader>
  {
    DeviceState &state = use(m_state);
    const auto handle = AU_TRY(gpu::create_shader_from_wgsl(state.device, code, stage, entry_point));
    return add_record<ShaderKind>(state.shaders, ShaderRecord{handle, stage});
  }

  auto Device::destroy_shader(Shader shader) -> bool
  {
    DeviceState &state = use(m_state);
    auto record = take_out(state.shaders, shader);
    return state.free_later(std::move(record));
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
    DeviceState &state = use(m_state);
    const auto handle = AU_TRY(gpu::create_binding_layout(state.device, entries));
    Vec<BindingLayoutEntry> kept;
    kept.reserve(entries.size());
    for (const BindingLayoutEntry &entry : entries)
      kept.push_back(entry);
    return add_record<BindingLayoutKind>(state.layouts, make_arc<LayoutRecord>(state.device, handle, std::move(kept)));
  }

  auto Device::destroy_binding_layout(BindingLayout layout) -> bool
  {
    DeviceState &state = use(m_state);
    auto record = take_out(state.layouts, layout);
    return state.free_later(std::move(record));
  }

  auto Device::create_descriptor_table(BindingLayout layout, const DescriptorTableOptions &options)
      -> Result<DescriptorTable>
  {
    DeviceState &state = use(m_state);
    const auto record = copy_record(state.layouts, layout);
    if (!record.has_value())
      return no_such("binding layout", layout);
    const auto handle = AU_TRY(gpu::create_descriptor_table(state.device, (*record)->handle, options.is_frame_bound));
    return add_record<DescriptorTableKind>(
        state.tables, TableRecord{.handle = handle, .layout = *record, .is_frame_bound = options.is_frame_bound});
  }

  auto Device::destroy_descriptor_table(DescriptorTable table) -> bool
  {
    DeviceState &state = use(m_state);
    auto record = take_out(state.tables, table);
    return state.free_later(std::move(record));
  }

  auto Device::update_descriptor_table(DescriptorTable table, Span<const DescriptorUpdate> updates) -> Result<void>
  {
    DeviceState &state = use(m_state);
    const auto found = find_record(state.tables, table);
    if (!found.has_value())
      return no_such("descriptor table", table);
    const TableRecord &record = found->get();
    // All are checked first, so that a mistake changes nothing.
    for (const DescriptorUpdate &update : updates)
      AU_TRY_DISCARD(check_update(state, record, update));

    Vec<DescriptorUpdate> contents = record.contents;
    Vec<backend::DescriptorUpdate> changes;
    changes.reserve(updates.size());
    for (const DescriptorUpdate &update : updates)
    {
      const auto buffer = copy_record(state.buffers, update.buffer);
      const auto image = copy_record(state.images, update.image);
      const auto sampler = copy_record(state.samplers, update.sampler);
      changes.push_back(backend::DescriptorUpdate{
          .table = record.handle,
          .binding = update.binding,
          .array_element = update.array_element,
          .buffer = buffer.has_value() ? buffer->handle : backend::Buffer{},
          .buffer_offset = update.buffer_offset,
          .buffer_range = update.buffer_range,
          .image = image.has_value() ? image->handle : backend::Image{},
          .sampler = sampler.has_value() ? sampler->handle : backend::Sampler{},
      });

      const auto entry = record.layout->find(update.binding);
      if (entry.has_value() && !entry->is_bindless)
        put_into(contents, update);
    }
    if (auto changed = state.tables.get_mut(to_key<TableRecord>(table)))
    {
      changed->get().contents = std::move(contents);
      changed->get().checked_at = 0;
    }
    ActiveBackend::update_descriptor_tables(state.device, changes);
    return {};
  }

  auto Device::create_graphics_pipeline(const GraphicsPipelineOptions &options) -> Result<Pipeline>
  {
    DeviceState &state = use(m_state);
    const auto vertex = AU_TRY(find_shader(state, options.vertex_shader, ShaderStage::Vertex, "vertex shader"));
    const auto fragment = AU_TRY(find_shader(state, options.fragment_shader, ShaderStage::Fragment, "fragment shader"));
    const auto layouts = AU_TRY(find_layouts(state, options.binding_layouts));
    const u32 push_constant_size = AU_TRY(push_constant_size_of(options.push_constant_ranges));
    const auto handle = AU_TRY(gpu::create_graphics_pipeline(state.device, options, vertex, fragment, layouts));
    return add_record<PipelineKind>(state.pipelines, PipelineRecord{.handle = handle,
                                                                    .table_count = static_cast<u32>(layouts.size()),
                                                                    .push_constant_size = push_constant_size});
  }

  auto Device::create_compute_pipeline(const ComputePipelineOptions &options) -> Result<Pipeline>
  {
    DeviceState &state = use(m_state);
    const auto shader = AU_TRY(find_shader(state, options.compute_shader, ShaderStage::Compute, "compute shader"));
    const auto layouts = AU_TRY(find_layouts(state, options.binding_layouts));
    const u32 push_constant_size = AU_TRY(push_constant_size_of(options.push_constant_ranges));
    const auto handle = AU_TRY(gpu::create_compute_pipeline(state.device, options, shader, layouts));
    return add_record<PipelineKind>(state.pipelines, PipelineRecord{.handle = handle,
                                                                    .is_compute = true,
                                                                    .table_count = static_cast<u32>(layouts.size()),
                                                                    .push_constant_size = push_constant_size});
  }

  auto Device::destroy_pipeline(Pipeline pipeline) -> bool
  {
    DeviceState &state = use(m_state);
    auto record = take_out(state.pipelines, pipeline);
    return state.free_later(std::move(record));
  }

  auto Device::begin_frame() -> Result<Option<Frame>>
  {
    DeviceState &state = use(m_state);
    if (state.is_frame_open)
      return fail(Status::InvalidState, "the last frame has not ended");
    const auto recording = AU_TRY(ActiveBackend::begin_frame(state.device));
    if (is_null(recording))
      return Option<Frame>{};
    state.is_frame_open = true;
    ++state.frame_number;
    // The backend has waited for the frame that used the same copies.
    state.free_gone(false);
    return Option<Frame>(Frame(m_state, static_cast<u64>(recording)));
  }

  auto Device::execute_recorded(void *function, auto (*record)(void *function, Commands &commands)->void)
      -> Result<void>
  {
    Result<void> recorded;
    const auto run = [&](backend::CommandBuffer recording) {
      Commands commands(m_state, static_cast<u64>(recording));
      // SAFETY: the caller promises that they belong together.
      AU_UNSAFE record(function, commands);
      recorded = commands.close();
    };
    AU_TRY_DISCARD(gpu::run_now(look_at(m_state).device, run));
    return recorded;
  }

  auto Device::wait_idle() -> void
  {
    use(m_state).wait_idle();
  }

  auto Device::resize(u32 width, u32 height) -> Result<void>
  {
    AU_TRY_DISCARD(check_size(width, height));
    DeviceState &state = use(m_state);
    if (state.is_frame_open)
      return fail(Status::InvalidState, "the size cannot change while a frame is open");
    state.wait_idle();
    state.has_picture = false;
    return ActiveBackend::resize_swapchain(state.device, width, height);
  }

  auto Device::screen_size() const -> Size
  {
    Size size;
    ActiveBackend::get_swapchain_extent(look_at(m_state).device, size.width, size.height);
    return size;
  }

  auto Device::screen_format() const -> Format
  {
    return ActiveBackend::get_swapchain_format(look_at(m_state).device);
  }

  auto Device::screen_depth_format() const -> Format
  {
    return ActiveBackend::get_swapchain_depth_format(look_at(m_state).device);
  }

  auto Device::frame_count() const -> u32
  {
    return ActiveBackend::get_swapchain_image_count(look_at(m_state).device);
  }

  auto Device::read_screen_into(Span<u8> out) -> Result<void>
  {
    if (look_at(m_state).is_frame_open || !look_at(m_state).has_picture)
      return fail(Status::InvalidState, "there is no finished picture");
    return ActiveBackend::copy_backbuffer_to_cpu(look_at(m_state).device, out);
  }
} // namespace iaghi
