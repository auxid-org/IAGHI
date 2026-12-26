// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

#include "../../common/window.hpp"

#include <auxid/macros.hpp>

#include <cstddef>
#include <utility>

import auxid;
import iamath;
import iaghi;
import iaghi.utils;

using namespace au;
using namespace iaghi;
using namespace iamath;

namespace
{
  constexpr const char *VERTEX_SHADER = R"(
#version 460
layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;

layout(location = 0) out vec3 vColor;

layout(set = 0, binding = 0) uniform GlobalDataUBO_T {
    mat4 proj_view;
} global_data;

layout(push_constant, std430) uniform PushConstants {
    mat4 model;
} pc;

void main()
{
    gl_Position = global_data.proj_view * pc.model * vec4(inPosition, 1.0);
    vColor = inColor;
}
)";

  constexpr const char *FRAGMENT_SHADER = R"(
#version 460
layout(location = 0) in vec3 vColor;
layout(location = 0) out vec4 outColor;

void main()
{
    outColor = vec4(vColor, 1.0);
}
)";

  struct Vertex
  {
    vec3 position;
    vec3 color;
  };

  auto camera_matrix(Size size) -> mat4
  {
    const f32 aspect = static_cast<f32>(size.width) / static_cast<f32>(size.height);
    mat4 projection =
        perspective(Angle::from_degrees(45.0f), aspect, 0.1f, 100.0f, DepthRange::ZeroToOne).value_or(mat4{});
    projection.y.y *= -1; // In Vulkan, y goes down.
    return projection *
           look_at(vec3(0.0f, 2.0f, 2.5f), vec3(0.0f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f)).value_or(mat4{});
  }

  auto model_matrix(f32 rotation) -> mat4
  {
    return to_mat4(rotation_around(vec3(0.5f, 1.0f, 0.0f), Angle::from_radians(rotation)).value_or(quat{}));
  }

  auto run() -> Result<void>
  {
    Window window("Rotating cube");
    if (window.handle() == nullptr)
      return fail("no window: {}", Window::last_error());

    // SAFETY: the window was made before the device, so it is gone after it.
    AU_UNSAFE const SurfaceOptions surface{.create = Window::create_surface, .user_data = window.handle()};
    auto device = AU_TRY(Device::create({
        .app_name = "Rotating cube",
        .has_validation = true,
        .width = Window::WIDTH,
        .height = Window::HEIGHT,
        .surface = surface,
    }));

    // The camera is in a buffer with a copy for each frame, so that the GPU can still read the last one.
    const BindingLayoutEntry camera_entries[] = {
        {.binding = 0, .stages = ShaderStage::Vertex, .type = BindingType::UniformBuffer}};
    const auto camera_layout = AU_TRY(device.create_binding_layout(camera_entries));
    const auto camera_table = AU_TRY(device.create_descriptor_table(camera_layout, {.is_frame_bound = true}));
    const auto camera_buffer = AU_TRY(device.create_buffer({
        .size = sizeof(mat4),
        .usage = BufferUsage::FrameBoundUniform,
        .is_cpu_visible = true,
        .name = "camera",
    }));
    const DescriptorUpdate camera_updates[] = {{.binding = 0, .buffer = camera_buffer}};
    AU_TRY_DISCARD(device.update_descriptor_table(camera_table, camera_updates));

    const BindingLayout camera_layouts[] = {camera_layout};
    const PushConstantRange model_range[] = {{.offset = 0, .size = sizeof(mat4), .stages = ShaderStage::Vertex}};
    const VertexBinding vertex_bindings[] = {{.binding = 0, .stride = sizeof(Vertex)}};
    // SAFETY: offsetof only asks where a member is.
    AU_UNSAFE const VertexAttribute vertex_attributes[] = {
        {.location = 0, .binding = 0, .format = Format::R32G32B32Float, .offset = offsetof(Vertex, position)},
        {.location = 1, .binding = 0, .format = Format::R32G32B32Float, .offset = offsetof(Vertex, color)},
    };

    const auto vertex_shader = AU_TRY(utils::create_shader_from_glsl(device, VERTEX_SHADER, ShaderStage::Vertex));
    const auto fragment_shader = AU_TRY(utils::create_shader_from_glsl(device, FRAGMENT_SHADER, ShaderStage::Fragment));
    const auto pipeline = AU_TRY(device.create_graphics_pipeline({
        .vertex_shader = vertex_shader,
        .fragment_shader = fragment_shader,
        .binding_layouts = camera_layouts,
        .vertex_bindings = vertex_bindings,
        .vertex_attributes = vertex_attributes,
        .push_constant_ranges = model_range,
    }));

    const Vertex vertices[] = {
        {{-0.5f, -0.5f, -0.5f}, {0.0f, 0.0f, 0.0f}}, {{0.5f, -0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}},
        {{0.5f, 0.5f, -0.5f}, {1.0f, 1.0f, 0.0f}},   {{-0.5f, 0.5f, -0.5f}, {0.0f, 1.0f, 0.0f}},
        {{-0.5f, -0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}},  {{0.5f, -0.5f, 0.5f}, {1.0f, 0.0f, 1.0f}},
        {{0.5f, 0.5f, 0.5f}, {1.0f, 1.0f, 1.0f}},    {{-0.5f, 0.5f, 0.5f}, {0.0f, 1.0f, 1.0f}},
    };
    const u16 indices[] = {
        0, 2, 1, 2, 0, 3, // front
        1, 6, 5, 6, 1, 2, // right
        5, 7, 4, 7, 5, 6, // back
        4, 3, 0, 3, 4, 7, // left
        3, 6, 2, 6, 3, 7, // top
        4, 1, 5, 1, 4, 0, // bottom
    };
    const auto vertex_buffer = AU_TRY(device.create_buffer({
        .size = sizeof(vertices),
        .usage = BufferUsage::Vertex,
        .data = bytes_of(vertices),
        .name = "vertices",
    }));
    const auto index_buffer = AU_TRY(device.create_buffer({
        .size = sizeof(indices),
        .usage = BufferUsage::Index,
        .data = bytes_of(indices),
        .name = "indices",
    }));

    f32 rotation = 0.0f;
    while (window.handle_events())
    {
      if (int width = 0, height = 0; window.take_new_size(width, height))
        AU_TRY_DISCARD(device.resize(static_cast<u32>(width), static_cast<u32>(height)));

      auto frame = AU_TRY(device.begin_frame());
      if (!frame.has_value())
        continue;
      rotation += 0.01f;
      AU_TRY_DISCARD(device.write_buffer(camera_buffer, bytes_of(camera_matrix(device.screen_size()))));

      const ColorAttachment screen[] = {{}};
      frame->begin_render_pass({.colors = screen, .depth = DepthAttachment{}});
      frame->bind_pipeline(pipeline);
      frame->bind_descriptor_table(0, camera_table);
      frame->bind_vertex_buffer(0, vertex_buffer);
      frame->bind_index_buffer(index_buffer, IndexType::U16);
      frame->push_constants(model_matrix(rotation));
      frame->draw_indexed(36);
      frame->end_render_pass();
      AU_TRY_DISCARD(std::move(*frame).end());
    }
    return {};
  }
} // namespace

auto main() -> int
{
  const auxid::MainThreadGuard guard;

  if (const auto result = run(); result.is_err())
  {
    auxid::get_thread_logger().error("{}", result.unwrap_err().describe());
    return 1;
  }
  return 0;
}
