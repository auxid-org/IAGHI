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
#include <variant>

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
    // What a draw takes from an indirect buffer, in bytes.
    constexpr u32 INDIRECT_SIZE = 16;
    constexpr u32 INDEXED_INDIRECT_SIZE = 20;

    [[nodiscard]] auto to_commands(u64 recording) -> backend::CommandBuffer
    {
      return static_cast<backend::CommandBuffer>(recording);
    }

    [[nodiscard]] auto to_pipeline(u64 pipeline) -> backend::Pipeline
    {
      return static_cast<backend::Pipeline>(pipeline);
    }

    [[nodiscard]] auto find_buffer(const DeviceState &state, Buffer buffer) -> Result<BufferRecord>
    {
      const auto record = copy_record(state.buffers, buffer);
      if (!record.has_value())
        return no_such("buffer", buffer);
      return *record;
    }

    [[nodiscard]] auto find_buffer_for(const DeviceState &state, Buffer buffer, BufferUsage usage, StringView name)
        -> Result<BufferRecord>
    {
      const BufferRecord record = AU_TRY(find_buffer(state, buffer));
      if (!has_flag(record.usage, usage))
        return fail(Status::InvalidArgument, "the buffer was made without BufferUsage::{}", name);
      return record;
    }

    // None is the screen.
    [[nodiscard]] auto find_target(const DeviceState &state, Image image, ImageUsage usage, StringView name)
        -> Result<backend::Image>
    {
      if (image.is_none())
        return backend::Image{};
      const auto record = copy_record(state.images, image);
      if (!record.has_value())
        return no_such("image", image);
      if (!has_flag(record->usage, usage))
        return fail(Status::InvalidArgument, "an image that is drawn on needs ImageUsage::{}", name);
      return record->handle;
    }

    // Everything in a table must still be there.
    [[nodiscard]] auto check_contents(const DeviceState &state, const TableRecord &table) -> Result<void>
    {
      for (const BindingLayoutEntry &entry : table.layout->entries)
      {
        if (entry.is_bindless)
          continue;
        u32 found = 0;
        for (const DescriptorUpdate &there : table.contents)
        {
          if (there.binding != entry.binding)
            continue;
          ++found;
          const bool is_there = (there.buffer.is_none() || find_record(state.buffers, there.buffer).has_value()) &&
                                (there.image.is_none() || find_record(state.images, there.image).has_value()) &&
                                (there.sampler.is_none() || find_record(state.samplers, there.sampler).has_value());
          if (!is_there)
            return fail(Status::NotFound, "what is in binding {} of the descriptor table was destroyed", entry.binding);
        }
        if (found != entry.count)
          return fail(Status::InvalidState, "binding {} of the descriptor table has {} of {} elements", entry.binding,
                      found, entry.count);
      }
      return {};
    }

    struct BoundTable
    {
      backend::DescriptorTable handle{};
      bool is_frame_bound{false};
    };

    [[nodiscard]] auto find_table(DeviceState &state, DescriptorTable table, usize offset_count) -> Result<BoundTable>
    {
      const auto found = find_record(state.tables, table);
      if (!found.has_value())
        return no_such("descriptor table", table);
      const TableRecord &record = found->get();
      if (const u32 count = record.layout->dynamic_offset_count(); offset_count != count)
        return fail(Status::InvalidArgument, "the descriptor table needs {} offsets, and got {}", count, offset_count);
      if (record.is_frame_bound && offset_count != 0)
        return fail(Status::Unsupported, "a frame-bound table cannot have dynamic offsets");
      const BoundTable bound{record.handle, record.is_frame_bound};
      // Destroying is rare, so this looks only after it has happened.
      if (record.checked_at != state.destroy_count)
      {
        AU_TRY_DISCARD(check_contents(state, record));
        if (auto checked = state.tables.get_mut(to_key<TableRecord>(table)))
          checked->get().checked_at = state.destroy_count;
      }
      return bound;
    }
  } // namespace

  // -----------------------------------------------------------------------------
  // Commands
  // -----------------------------------------------------------------------------

  Commands::Commands(std::shared_ptr<DeviceState> state, u64 recording)
      : m_state(std::move(state)), m_recording(recording)
  {
  }

  Commands::Commands(Commands &&other) noexcept = default;
  Commands::~Commands() = default;

  auto Commands::stop(Unexpected<Error> error) -> void
  {
    if (!m_error.has_value())
      m_error = std::move(error).take();
  }

  auto Commands::stop(const Error &error) -> void
  {
    if (!m_error.has_value())
      m_error = error;
  }

  auto Commands::is_outside_of_a_pass(StringView what) -> bool
  {
    if (m_error.has_value())
      return false;
    if (m_is_in_pass)
      stop(fail(Status::InvalidState, "{} must be outside of a render pass", what));
    return !m_is_in_pass;
  }

  auto Commands::can_draw(StringView what) -> bool
  {
    if (m_error.has_value())
      return false;
    if (m_is_in_pass && m_bound_pipeline != 0 && !m_is_compute)
      return true;
    stop(fail(Status::InvalidState, "{} needs a render pass, and then a pipeline for drawing", what));
    return false;
  }

  auto Commands::unbind_pipeline() -> void
  {
    if (m_bound_pipeline != 0)
      ActiveBackend::cmd_end_pipeline(to_commands(m_recording), to_pipeline(m_bound_pipeline));
    m_bound_pipeline = 0;
    m_table_count = 0;
    m_push_constant_size = 0;
  }

  auto Commands::close() -> Result<void>
  {
    unbind_pipeline();
    if (m_is_in_pass)
    {
      stop(fail(Status::InvalidState, "a render pass has not ended"));
      ActiveBackend::cmd_end_rendering(to_commands(m_recording));
      m_is_in_pass = false;
    }
    if (m_error.has_value())
      return fail(*m_error);
    return {};
  }

  auto Commands::begin_render_pass(const RenderPassOptions &options) -> void
  {
    if (!is_outside_of_a_pass("begin_render_pass"))
      return;

    Vec<backend::ColorAttachment> colors;
    colors.reserve(options.colors.size());
    for (const ColorAttachment &color : options.colors)
    {
      const auto target = find_target(look_at(m_state), color.image, ImageUsage::ColorTarget, "ColorTarget");
      if (target.is_err())
      {
        stop(target.error());
        return;
      }
      colors.push_back(backend::ColorAttachment{
          .texture = target.unwrap(),
          .clear_color = {color.clear_color[0], color.clear_color[1], color.clear_color[2], color.clear_color[3]},
          .load_op_clear = color.is_cleared,
          .store_op_store = color.is_stored,
      });
    }

    Option<backend::DepthAttachment> depth;
    if (options.depth.has_value())
    {
      const auto target = find_target(look_at(m_state), options.depth->image, ImageUsage::DepthTarget, "DepthTarget");
      if (target.is_err())
      {
        stop(target.error());
        return;
      }
      depth = backend::DepthAttachment{
          .texture = target.unwrap(),
          .clear_depth = options.depth->clear_depth,
          .load_op_clear = options.depth->is_cleared,
          .store_op_store = options.depth->is_stored,
      };
    }

    const backend::Device device = look_at(m_state).device;
    u32 width = options.width;
    u32 height = options.height;
    if (width == 0 || height == 0)
      ActiveBackend::get_swapchain_extent(device, width, height);

    unbind_pipeline();
    const auto recording = to_commands(m_recording);
    gpu::begin_rendering(device, recording, width, height, colors, depth);
    ActiveBackend::cmd_set_viewport(recording, 0, 0, static_cast<f32>(width), static_cast<f32>(height));
    ActiveBackend::cmd_set_scissor(recording, 0, 0, static_cast<i32>(width), static_cast<i32>(height));
    m_is_in_pass = true;
    m_has_index_buffer = false;
  }

  auto Commands::end_render_pass() -> void
  {
    if (m_error.has_value())
      return;
    if (!m_is_in_pass)
    {
      stop(fail(Status::InvalidState, "there is no render pass to end"));
      return;
    }
    unbind_pipeline();
    ActiveBackend::cmd_end_rendering(to_commands(m_recording));
    m_is_in_pass = false;
  }

  auto Commands::bind_pipeline(Pipeline pipeline) -> void
  {
    if (m_error.has_value())
      return;
    const auto record = copy_record(look_at(m_state).pipelines, pipeline);
    if (!record.has_value())
    {
      stop(no_such("pipeline", pipeline));
      return;
    }
    if (record->is_compute == m_is_in_pass)
    {
      stop(fail(Status::InvalidState, "a pipeline for {} a render pass",
                record->is_compute ? "computing cannot be used in" : "drawing needs"));
      return;
    }
    unbind_pipeline();
    ActiveBackend::cmd_begin_pipeline(to_commands(m_recording), record->handle);
    m_bound_pipeline = static_cast<u64>(record->handle);
    m_is_compute = record->is_compute;
    m_table_count = record->table_count;
    m_push_constant_size = record->push_constant_size;
  }

  auto Commands::bind_descriptor_table(u32 set_index, DescriptorTable table, Span<const u32> offsets) -> void
  {
    if (m_error.has_value())
      return;
    if (set_index >= m_table_count)
    {
      stop(fail(Status::InvalidArgument, "the pipeline takes {} descriptor tables, and has no set {}", m_table_count,
                set_index));
      return;
    }
    const auto found = find_table(use(m_state), table, offsets.size());
    if (found.is_err())
    {
      stop(found.error());
      return;
    }
    const BoundTable bound = found.unwrap();
    const auto pipeline = to_pipeline(m_bound_pipeline);
    if (bound.is_frame_bound)
      ActiveBackend::cmd_bind_frame_bound_descriptor_table(to_commands(m_recording), set_index, pipeline, bound.handle);
    else
      ActiveBackend::cmd_bind_descriptor_table(to_commands(m_recording), set_index, pipeline, bound.handle, offsets);
  }

  auto Commands::bind_vertex_buffer(u32 binding, Buffer buffer, u64 offset) -> void
  {
    if (!can_draw("bind_vertex_buffer"))
      return;
    const auto found = find_buffer_for(look_at(m_state), buffer, BufferUsage::Vertex, "Vertex");
    if (found.is_err())
    {
      stop(found.error());
      return;
    }
    const BufferRecord record = found.unwrap();
    if (offset >= record.size)
    {
      stop(fail(Status::InvalidArgument, "offset {} is not inside a buffer of {} bytes", offset, record.size));
      return;
    }
    gpu::bind_vertex_buffer(to_commands(m_recording), binding, record.handle, offset);
  }

  auto Commands::bind_index_buffer(Buffer buffer, IndexType type, u64 offset) -> void
  {
    if (!can_draw("bind_index_buffer"))
      return;
    const auto found = find_buffer_for(look_at(m_state), buffer, BufferUsage::Index, "Index");
    if (found.is_err())
    {
      stop(found.error());
      return;
    }
    const BufferRecord record = found.unwrap();
    if (offset >= record.size || offset % (type == IndexType::U32 ? 4 : 2) != 0)
    {
      stop(fail(Status::InvalidArgument, "offset {} is not the start of an index in a buffer of {} bytes", offset,
                record.size));
      return;
    }
    ActiveBackend::cmd_bind_index_buffer(to_commands(m_recording), record.handle, offset, type == IndexType::U32);
    m_has_index_buffer = true;
  }

  auto Commands::push_constants(Span<const u8> bytes, u32 offset) -> void
  {
    if (m_error.has_value())
      return;
    if (offset > m_push_constant_size || bytes.size() > m_push_constant_size - offset)
    {
      stop(fail(Status::InvalidArgument, "{} bytes from {} are not inside the {} bytes of push constants", bytes.size(),
                offset, m_push_constant_size));
      return;
    }
    if (bytes.empty() || bytes.size() % 4 != 0 || offset % 4 != 0)
    {
      stop(fail(Status::InvalidArgument, "push constants come in groups of 4 bytes"));
      return;
    }
    gpu::push_constants(to_commands(m_recording), to_pipeline(m_bound_pipeline), offset, bytes);
  }

  auto Commands::set_viewport(f32 x, f32 y, f32 width, f32 height) -> void
  {
    if (m_error.has_value())
      return;
    if (!m_is_in_pass)
    {
      stop(fail(Status::InvalidState, "set_viewport needs a render pass"));
      return;
    }
    ActiveBackend::cmd_set_viewport(to_commands(m_recording), x, y, width, height);
  }

  auto Commands::set_scissor(i32 x, i32 y, i32 width, i32 height) -> void
  {
    if (m_error.has_value())
      return;
    if (!m_is_in_pass)
    {
      stop(fail(Status::InvalidState, "set_scissor needs a render pass"));
      return;
    }
    ActiveBackend::cmd_set_scissor(to_commands(m_recording), x, y, width, height);
  }

  auto Commands::draw(u32 vertex_count, u32 instance_count, u32 first_vertex, u32 first_instance) -> void
  {
    if (can_draw("draw"))
      ActiveBackend::cmd_draw(to_commands(m_recording), vertex_count, instance_count, first_vertex, first_instance);
  }

  auto Commands::draw_indexed(u32 index_count, u32 instance_count, u32 first_index, i32 base_vertex, u32 first_instance)
      -> void
  {
    if (can_draw("draw_indexed") && has_index_buffer())
      ActiveBackend::cmd_draw_indexed(to_commands(m_recording), index_count, instance_count, first_index,
                                      static_cast<u32>(base_vertex), first_instance);
  }

  auto Commands::draw_from(Buffer buffer, u64 offset, u32 draw_count, u32 stride, bool is_indexed) -> void
  {
    const auto found = find_buffer_for(look_at(m_state), buffer, BufferUsage::Indirect, "Indirect");
    if (found.is_err())
    {
      stop(found.error());
      return;
    }
    const BufferRecord record = found.unwrap();
    if (draw_count == 0)
      return;
    const u32 size = is_indexed ? INDEXED_INDIRECT_SIZE : INDIRECT_SIZE;
    const u64 whole = static_cast<u64>(draw_count - 1) * stride + size;
    if (offset > record.size || whole > record.size - offset || offset % 4 != 0 || stride % 4 != 0 ||
        (draw_count > 1 && stride < size))
    {
      stop(fail(Status::InvalidArgument, "{} draws, {} bytes apart from {}, are not inside a buffer of {} bytes",
                draw_count, stride, offset, record.size));
      return;
    }
    if (is_indexed)
      ActiveBackend::cmd_draw_indexed_indirect(to_commands(m_recording), record.handle, offset, draw_count, stride);
    else
      ActiveBackend::cmd_draw_indirect(to_commands(m_recording), record.handle, offset, draw_count, stride);
  }

  auto Commands::draw_indirect(Buffer buffer, u64 offset, u32 draw_count, u32 stride) -> void
  {
    if (can_draw("draw_indirect"))
      draw_from(buffer, offset, draw_count, stride, false);
  }

  auto Commands::draw_indexed_indirect(Buffer buffer, u64 offset, u32 draw_count, u32 stride) -> void
  {
    if (can_draw("draw_indexed_indirect") && has_index_buffer())
      draw_from(buffer, offset, draw_count, stride, true);
  }

  auto Commands::has_index_buffer() -> bool
  {
    if (!m_has_index_buffer)
      stop(fail(Status::InvalidState, "there is no index buffer"));
    return m_has_index_buffer;
  }

  auto Commands::dispatch(u32 group_count_x, u32 group_count_y, u32 group_count_z) -> void
  {
    if (!is_outside_of_a_pass("dispatch"))
      return;
    if (m_bound_pipeline == 0)
    {
      stop(fail(Status::InvalidState, "dispatch needs a pipeline for computing"));
      return;
    }
    ActiveBackend::cmd_dispatch(to_commands(m_recording), group_count_x, group_count_y, group_count_z);
  }

  auto Commands::copy_buffer(Buffer source, Buffer destination, u64 size, u64 source_offset, u64 destination_offset)
      -> void
  {
    if (!is_outside_of_a_pass("copy_buffer"))
      return;
    const auto source_found = find_buffer_for(look_at(m_state), source, BufferUsage::TransferSrc, "TransferSrc");
    // Every buffer can be written by the GPU's own copies.
    const auto destination_found = find_buffer(look_at(m_state), destination);
    if (source_found.is_err() || destination_found.is_err())
    {
      stop(source_found.is_err() ? source_found.error() : destination_found.error());
      return;
    }
    const BufferRecord from = source_found.unwrap();
    const BufferRecord to = destination_found.unwrap();
    const auto is_inside = [size](u64 offset, u64 whole) { return offset <= whole && size <= whole - offset; };
    if (size == 0 || !is_inside(source_offset, from.size) || !is_inside(destination_offset, to.size))
    {
      stop(fail(Status::InvalidArgument, "cannot copy {} bytes from {} of {} to {} of {}", size, source_offset,
                from.size, destination_offset, to.size));
      return;
    }
    unbind_pipeline();
    ActiveBackend::cmd_copy_buffer(to_commands(m_recording), from.handle, to.handle, size, source_offset,
                                   destination_offset);
  }

  auto Commands::barrier(Span<const BufferBarrier> buffers, Span<const ImageBarrier> images) -> void
  {
    if (!is_outside_of_a_pass("barrier"))
      return;
    Vec<backend::BufferBarrier> buffer_barriers;
    buffer_barriers.reserve(buffers.size());
    for (const BufferBarrier &barrier : buffers)
    {
      const auto record = find_buffer(look_at(m_state), barrier.buffer);
      if (record.is_err())
      {
        stop(record.error());
        return;
      }
      buffer_barriers.push_back(
          {.buffer = record.unwrap().handle, .old_state = barrier.before, .new_state = barrier.after});
    }
    Vec<backend::ImageBarrier> image_barriers;
    image_barriers.reserve(images.size());
    for (const ImageBarrier &barrier : images)
    {
      const auto record = copy_record(look_at(m_state).images, barrier.image);
      if (!record.has_value())
      {
        stop(no_such("image", barrier.image));
        return;
      }
      image_barriers.push_back({
          .image = record->handle,
          .old_state = barrier.before,
          .new_state = barrier.after,
          .base_mip = barrier.first_mip_level,
          .mip_count = barrier.mip_level_count,
          .base_layer = barrier.first_layer,
          .layer_count = barrier.layer_count,
      });
    }
    ActiveBackend::cmd_pipeline_barrier(to_commands(m_recording), buffer_barriers, image_barriers);
  }

  auto Commands::barrier(Span<const ImageBarrier> images) -> void
  {
    barrier(Span<const BufferBarrier>{}, images);
  }

  // -----------------------------------------------------------------------------
  // Frame
  // -----------------------------------------------------------------------------

  Frame::Frame(std::shared_ptr<DeviceState> state, u64 recording) : Commands(std::move(state), recording)
  {
  }

  Frame::~Frame()
  {
    if (!m_state)
      return;
    if (const auto ended = std::move(*this).end(); ended.is_err())
      auxid::get_thread_logger().error("a frame ended with an error: {}", ended.unwrap_err().describe());
  }

  auto Frame::index() const -> u32
  {
    return ActiveBackend::get_active_frame_index(look_at(m_state).device);
  }

  auto Frame::end() && -> Result<void>
  {
    auto recorded = close();
    auto shared = std::move(m_state);
    DeviceState &state = use(shared);
    // Also after a mistake, because the next frame waits for this one.
    auto shown = ActiveBackend::end_frame(state.device);
    state.is_frame_open = false;
    state.has_picture = shown.is_ok();
    return recorded.is_err() ? std::move(recorded) : std::move(shown);
  }
} // namespace iaghi
