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
layout(location = 0) in vec2 inPosition;
layout(location = 1) in vec3 inColor;

layout(location = 0) out vec3 vColor;

void main()
{
    gl_Position = vec4(inPosition, 0.0, 1.0);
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
    vec2 position;
    vec3 color;
  };

  auto run() -> Result<void>
  {
    Window window("Hello triangle");
    if (window.handle() == nullptr)
      return fail("no window: {}", Window::last_error());

    // SAFETY: the window was made before the device, so it is gone after it.
    AU_UNSAFE const SurfaceOptions surface{.create = Window::create_surface, .user_data = window.handle()};
    auto device = AU_TRY(Device::create({
        .app_name = "Hello triangle",
        .has_validation = true,
        .width = Window::WIDTH,
        .height = Window::HEIGHT,
        .surface = surface,
    }));

    const auto vertex_shader = AU_TRY(utils::create_shader_from_glsl(device, VERTEX_SHADER, ShaderStage::Vertex));
    const auto fragment_shader = AU_TRY(utils::create_shader_from_glsl(device, FRAGMENT_SHADER, ShaderStage::Fragment));

    const VertexBinding vertex_bindings[] = {{.binding = 0, .stride = sizeof(Vertex)}};
    // SAFETY: offsetof only asks where a member is.
    AU_UNSAFE const VertexAttribute vertex_attributes[] = {
        {.location = 0, .binding = 0, .format = Format::R32G32Float, .offset = offsetof(Vertex, position)},
        {.location = 1, .binding = 0, .format = Format::R32G32B32Float, .offset = offsetof(Vertex, color)},
    };
    const auto pipeline = AU_TRY(device.create_graphics_pipeline({
        .vertex_shader = vertex_shader,
        .fragment_shader = fragment_shader,
        .has_depth_test = false,
        .cull_mode = CullMode::None,
        .vertex_bindings = vertex_bindings,
        .vertex_attributes = vertex_attributes,
    }));

    const Vertex vertices[] = {
        {{0.0f, -0.5f}, {1.0f, 0.0f, 0.0f}},
        {{0.5f, 0.5f}, {0.0f, 1.0f, 0.0f}},
        {{-0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}},
    };
    const auto vertex_buffer = AU_TRY(device.create_buffer({
        .size = sizeof(vertices),
        .usage = BufferUsage::Vertex,
        .data = bytes_of(vertices),
        .name = "vertices",
    }));

    while (window.handle_events())
    {
      if (int width = 0, height = 0; window.take_new_size(width, height))
        AU_TRY_DISCARD(device.resize(static_cast<u32>(width), static_cast<u32>(height)));

      auto frame = AU_TRY(device.begin_frame());
      if (!frame.has_value())
        continue;

      const ColorAttachment screen[] = {{}};
      frame->begin_render_pass({.colors = screen});
      frame->bind_pipeline(pipeline);
      frame->bind_vertex_buffer(0, vertex_buffer);
      frame->draw(3);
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
