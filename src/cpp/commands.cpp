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
    // What a draw takes from an indirect buffer, in bytes.
    constexpr u32 INDIRECT_SIZE = 16;
    constexpr u32 INDEXED_INDIRECT_SIZE = 20;

    [[nodiscard]] auto to_commands(void *recording) -> backend::CommandBuffer
    {
      return static_cast<backend::CommandBuffer>(recording);
    }

    // Everything in a table must still be there. Destroying is rare, so this looks only after it has happened.
    [[nodiscard]] auto check_table(DeviceState &state, TableRecord &table) -> Result<void>
    {
      if (table.checked_at == state.destroy_count)
        return {};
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
          const bool is_there = (there.buffer.is_none() || find_record(state.buffers, there.buffer)) &&
                                (there.image.is_none() || find_record(state.images, there.image)) &&
                                (there.sampler.is_none() || find_record(state.samplers, there.sampler));
          if (!is_there)
            return fail(Status::NotFound, "what is in binding {} of the descriptor table was destroyed", entry.binding);
        }
        if (found != entry.count)
          return fail(Status::InvalidState, "binding {} of the descriptor table has {} of {} elements", entry.binding,
                      found, entry.count);
      }
      table.checked_at = state.destroy_count;
      return {};
    }
  } // namespace

  // -----------------------------------------------------------------------------
  // Commands
  // -----------------------------------------------------------------------------

  Commands::Commands(std::shared_ptr<DeviceState> state, void *recording)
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
    if (m_is_in_pass && m_bound_pipeline && !m_is_compute)
      return true;
    stop(fail(Status::InvalidState, "{} needs a render pass, and then a pipeline for drawing", what));
    return false;
  }

  auto Commands::unbind_pipeline() -> void
  {
    if (m_bound_pipeline)
      ActiveBackend::cmd_end_pipeline(to_commands(m_recording), static_cast<backend::Pipeline>(m_bound_pipeline));
    m_bound_pipeline = nullptr;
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
      return fail(std::move(*m_error));
    return {};
  }

  auto Commands::begin_render_pass(const RenderPassOptions &options) -> void
  {
    if (!is_outside_of_a_pass("begin_render_pass"))
      return;

    const auto find_target = [&](Image image, ImageUsage usage, StringView name, backend::Image &out) -> bool {
      if (image.is_none())
        return true;
      const ImageRecord *const record = find_record(m_state->images, image);
      if (!record)
        stop(no_such("image", image));
      else if (!has_flag(record->options.usage, usage))
        stop(fail(Status::InvalidArgument, "an image that is drawn on needs ImageUsage::{}", name));
      else
        out = record->handle;
      return out != nullptr;
    };

    Vec<backend::ColorAttachment> colors;
    colors.reserve(options.colors.size());
    for (const ColorAttachment &color : options.colors)
    {
      backend::ColorAttachment target{.load_op_clear = color.is_cleared, .store_op_store = color.is_stored};
      std::copy_n(color.clear_color, 4, target.clear_color);
      if (!find_target(color.image, ImageUsage::ColorTarget, "ColorTarget", target.texture))
        return;
      colors.push_back(target);
    }

    backend::DepthAttachment depth{};
    if (options.depth.has_value())
    {
      depth.clear_depth = options.depth->clear_depth;
      depth.load_op_clear = options.depth->is_cleared;
      depth.store_op_store = options.depth->is_stored;
      if (!find_target(options.depth->image, ImageUsage::DepthTarget, "DepthTarget", depth.texture))
        return;
    }

    u32 width = options.width;
    u32 height = options.height;
    if (width == 0 || height == 0)
      ActiveBackend::get_swapchain_extent(m_state->device, width, height);

    unbind_pipeline();
    const auto recording = to_commands(m_recording);
    ActiveBackend::cmd_begin_rendering(
        m_state->device, recording,
        backend::RenderingInfo{.width = width,
                               .height = height,
                               .color_attachments = Span<const backend::ColorAttachment>(colors.data(), colors.size()),
                               .depth_attachment = options.depth.has_value() ? &depth : nullptr});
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
    const PipelineRecord *const record = find_record(m_state->pipelines, pipeline);
    if (!record)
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
    m_bound_pipeline = record->handle;
    m_is_compute = record->is_compute;
    m_table_count = record->table_count;
    m_push_constant_size = record->push_constant_size;
  }

  auto Commands::bind_descriptor_table(u32 set_index, DescriptorTable table, Span<const u32> offsets) -> void
  {
    if (m_error.has_value())
      return;
    TableRecord *const record = find_record(m_state->tables, table);
    if (!record)
    {
      stop(no_such("descriptor table", table));
      return;
    }
    if (set_index >= m_table_count)
    {
      stop(fail(Status::InvalidArgument, "the pipeline takes {} descriptor tables, and has no set {}", m_table_count,
                set_index));
      return;
    }
    if (const u32 count = record->layout->dynamic_offset_count(); offsets.size() != count)
    {
      stop(fail(Status::InvalidArgument, "the descriptor table needs {} offsets, and got {}", count, offsets.size()));
      return;
    }
    if (record->is_frame_bound && !offsets.empty())
    {
      stop(fail(Status::Unsupported, "a frame-bound table cannot have dynamic offsets"));
      return;
    }
    if (auto checked = check_table(*m_state, *record); checked.is_err())
    {
      stop(fail(std::move(checked).unwrap_err()));
      return;
    }
    const auto pipeline = static_cast<backend::Pipeline>(m_bound_pipeline);
    if (record->is_frame_bound)
      ActiveBackend::cmd_bind_frame_bound_descriptor_table(to_commands(m_recording), set_index, pipeline,
                                                           record->handle);
    else
      ActiveBackend::cmd_bind_descriptor_table(to_commands(m_recording), set_index, pipeline, record->handle, offsets);
  }

  auto Commands::bind_vertex_buffer(u32 binding, Buffer buffer, u64 offset) -> void
  {
    if (!can_draw("bind_vertex_buffer"))
      return;
    const BufferRecord *const record = find_buffer(buffer, BufferUsage::Vertex, "Vertex");
    if (!record)
      return;
    if (offset >= record->size)
    {
      stop(fail(Status::InvalidArgument, "offset {} is not inside a buffer of {} bytes", offset, record->size));
      return;
    }
    ActiveBackend::cmd_bind_vertex_buffers(to_commands(m_recording), binding,
                                           Span<const backend::Buffer>(&record->handle, 1),
                                           Span<const u64>(&offset, 1));
  }

  auto Commands::bind_index_buffer(Buffer buffer, IndexType type, u64 offset) -> void
  {
    if (!can_draw("bind_index_buffer"))
      return;
    const BufferRecord *const record = find_buffer(buffer, BufferUsage::Index, "Index");
    if (!record)
      return;
    if (offset >= record->size || offset % (type == IndexType::U32 ? 4 : 2) != 0)
    {
      stop(fail(Status::InvalidArgument, "offset {} is not the start of an index in a buffer of {} bytes", offset,
                record->size));
      return;
    }
    ActiveBackend::cmd_bind_index_buffer(to_commands(m_recording), record->handle, offset, type == IndexType::U32);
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
    ActiveBackend::cmd_push_constants(to_commands(m_recording), static_cast<backend::Pipeline>(m_bound_pipeline),
                                      offset, static_cast<u32>(bytes.size()), bytes.data());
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
    const BufferRecord *const record = find_buffer(buffer, BufferUsage::Indirect, "Indirect");
    if (!record || draw_count == 0)
      return;
    const u32 size = is_indexed ? INDEXED_INDIRECT_SIZE : INDIRECT_SIZE;
    const u64 whole = static_cast<u64>(draw_count - 1) * stride + size;
    if (offset > record->size || whole > record->size - offset || offset % 4 != 0 || stride % 4 != 0 ||
        (draw_count > 1 && stride < size))
    {
      stop(fail(Status::InvalidArgument, "{} draws, {} bytes apart from {}, are not inside a buffer of {} bytes",
                draw_count, stride, offset, record->size));
      return;
    }
    if (is_indexed)
      ActiveBackend::cmd_draw_indexed_indirect(to_commands(m_recording), record->handle, offset, draw_count, stride);
    else
      ActiveBackend::cmd_draw_indirect(to_commands(m_recording), record->handle, offset, draw_count, stride);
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
    if (!m_bound_pipeline)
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
    const BufferRecord *const from = find_buffer(source, BufferUsage::TransferSrc, "TransferSrc");
    // Every buffer can be written by the GPU's own copies.
    const BufferRecord *const to = from ? find_buffer(destination, BufferUsage{}, "TransferDst") : nullptr;
    if (!from || !to)
      return;
    const auto is_inside = [size](u64 offset, u64 whole) { return offset <= whole && size <= whole - offset; };
    if (size == 0 || !is_inside(source_offset, from->size) || !is_inside(destination_offset, to->size))
    {
      stop(fail(Status::InvalidArgument, "cannot copy {} bytes from {} of {} to {} of {}", size, source_offset,
                from->size, destination_offset, to->size));
      return;
    }
    unbind_pipeline();
    ActiveBackend::cmd_copy_buffer(to_commands(m_recording), from->handle, to->handle, size, source_offset,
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
      const BufferRecord *const record = find_buffer(barrier.buffer, BufferUsage{}, "");
      if (!record)
        return;
      buffer_barriers.push_back({.buffer = record->handle, .old_state = barrier.before, .new_state = barrier.after});
    }
    Vec<backend::ImageBarrier> image_barriers;
    image_barriers.reserve(images.size());
    for (const ImageBarrier &barrier : images)
    {
      const ImageRecord *const record = find_record(m_state->images, barrier.image);
      if (!record)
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
    ActiveBackend::cmd_pipeline_barrier(
        to_commands(m_recording), Span<const backend::BufferBarrier>(buffer_barriers.data(), buffer_barriers.size()),
        Span<const backend::ImageBarrier>(image_barriers.data(), image_barriers.size()));
  }

  auto Commands::barrier(Span<const ImageBarrier> images) -> void
  {
    barrier(Span<const BufferBarrier>{}, images);
  }

  auto Commands::find_buffer(Buffer buffer, BufferUsage usage, StringView name) -> const BufferRecord *
  {
    const BufferRecord *const record = find_record(m_state->buffers, buffer);
    if (!record)
    {
      stop(no_such("buffer", buffer));
      return nullptr;
    }
    if ((record->usage & usage) != usage)
    {
      stop(fail(Status::InvalidArgument, "the buffer was made without BufferUsage::{}", name));
      return nullptr;
    }
    return record;
  }

  // -----------------------------------------------------------------------------
  // Frame
  // -----------------------------------------------------------------------------

  Frame::Frame(std::shared_ptr<DeviceState> state, void *recording) : Commands(std::move(state), recording)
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
    return ActiveBackend::get_active_frame_index(m_state->device);
  }

  auto Frame::end() && -> Result<void>
  {
    auto recorded = close();
    const auto state = std::move(m_state);
    // Also after a mistake, because the next frame waits for this one.
    auto shown = ActiveBackend::end_frame(state->device);
    state->is_frame_open = false;
    state->has_picture = shown.is_ok();
    return recorded.is_err() ? std::move(recorded) : std::move(shown);
  }
} // namespace iaghi
