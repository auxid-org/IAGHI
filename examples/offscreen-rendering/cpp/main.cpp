// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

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

  // Writes a PPM file, which has no transparency.
  auto save(StringView path, Size size, Span<const u8> pixels) -> Result<void>
  {
    String text = String::format("P6\n{} {}\n255\n", size.width, size.height);
    for (usize i = 0; i < pixels.size(); ++i)
    {
      if (i % 4 != 3)
        text.push_back(static_cast<char>(pixels[i]));
    }
    return filesystem::write_file(path, text);
  }

  auto run() -> Result<void>
  {
    // Without a surface, there is no window.
    auto device = AU_TRY(Device::create({
        .app_name = "Offscreen rendering",
        .has_validation = true,
        .width = 800,
        .height = 600,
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

    auto frame = AU_TRY(device.begin_frame());
    if (!frame.has_value())
      return fail("there is no frame");

    const ColorAttachment screen[] = {{}};
    frame->begin_render_pass({.colors = screen});
    frame->bind_pipeline(pipeline);
    frame->bind_vertex_buffer(0, vertex_buffer);
    frame->draw(3);
    frame->end_render_pass();
    AU_TRY_DISCARD(std::move(*frame).end());

    // Off-screen, the format is always R8G8B8A8.
    const Size size = device.screen_size();
    Vec<u8> pixels(static_cast<usize>(size.width) * size.height * 4);
    AU_TRY_DISCARD(device.read_screen_into(pixels));
    AU_TRY_DISCARD(save("output.ppm", size, pixels));
    auxid::get_thread_logger().info("the picture is in output.ppm");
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
