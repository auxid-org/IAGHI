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
  constexpr const char *CUBE_VERTEX_SHADER = R"(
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

  constexpr const char *CUBE_FRAGMENT_SHADER = R"(
#version 460
layout(location = 0) in vec3 vColor;
layout(location = 0) out vec4 outColor;

void main()
{
    outColor = vec4(vColor, 1.0);
}
)";

  constexpr const char *EFFECT_VERTEX_SHADER = R"(
#version 460
layout(location = 0) out vec2 vUV;

void main()
{
    vec2 uv = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    gl_Position = vec4(uv * 2.0f - 1.0f, 0.0f, 1.0f);
    vUV = uv;
}
)";

  constexpr const char *EFFECT_FRAGMENT_SHADER = R"(
#version 460
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D texSampler;

void main()
{
    vec2 tex_offset = 1.0 / textureSize(texSampler, 0); // gets size of single texel
    vec3 result = vec3(0.0);

    // Simple 5x5 box blur
    float blur_size = 3.0; // Increase for wider blur
    for(int x = -2; x <= 2; ++x)
    {
        for(int y = -2; y <= 2; ++y)
        {
            vec2 offset = vec2(float(x), float(y)) * tex_offset * blur_size;
            result += texture(texSampler, vUV + offset).rgb;
        }
    }
    result /= 25.0;

    // Chromatic aberration
    float r = texture(texSampler, vUV + vec2(0.01, 0.0)).r;
    float b = texture(texSampler, vUV - vec2(0.01, 0.0)).b;
    result.r = result.r * 0.5 + r * 0.5;
    result.b = result.b * 0.5 + b * 0.5;

    // Scanlines
    float scanline = sin(vUV.y * 800.0) * 0.1 + 0.9;

    outColor = vec4(result * scanline, 1.0);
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

  // What the cube is drawn on before the effect. It is as large as the window.
  struct Targets
  {
    Image color{};
    Image depth{};
    Size size{};
  };

  constexpr Format COLOR_FORMAT = Format::R8G8B8A8Unorm;
  constexpr Format DEPTH_FORMAT = Format::D32Sfloat;

  auto create_targets(Device &device, Size size) -> Result<Targets>
  {
    const auto color = AU_TRY(device.create_image({
        .width = size.width,
        .height = size.height,
        .format = COLOR_FORMAT,
        .usage = ImageUsage::ColorTarget | ImageUsage::Sampled,
        .name = "color",
    }));
    const auto depth = AU_TRY(device.create_image({
        .width = size.width,
        .height = size.height,
        .format = DEPTH_FORMAT,
        .usage = ImageUsage::DepthTarget,
        .name = "depth",
    }));
    return Targets{color, depth, size};
  }

  auto run() -> Result<void>
  {
    Window window("Render to texture");
    if (window.handle() == nullptr)
      return fail("no window: {}", Window::last_error());

    // SAFETY: the window was made before the device, so it is gone after it.
    AU_UNSAFE const SurfaceOptions surface{.create = Window::create_surface, .user_data = window.handle()};
    auto device = AU_TRY(Device::create({
        .app_name = "Render to texture",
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

    const auto cube_vertex_shader =
        AU_TRY(utils::create_shader_from_glsl(device, CUBE_VERTEX_SHADER, ShaderStage::Vertex));
    const auto cube_fragment_shader =
        AU_TRY(utils::create_shader_from_glsl(device, CUBE_FRAGMENT_SHADER, ShaderStage::Fragment));
    const Format color_formats[] = {COLOR_FORMAT};
    const auto cube_pipeline = AU_TRY(device.create_graphics_pipeline({
        .vertex_shader = cube_vertex_shader,
        .fragment_shader = cube_fragment_shader,
        .color_formats = color_formats,
        .depth_format = DEPTH_FORMAT,
        .binding_layouts = camera_layouts,
        .vertex_bindings = vertex_bindings,
        .vertex_attributes = vertex_attributes,
        .push_constant_ranges = model_range,
    }));

    // The effect reads the picture of the cube, and draws one triangle that covers the window.
    const BindingLayoutEntry effect_entries[] = {
        {.binding = 0, .stages = ShaderStage::Fragment, .type = BindingType::CombinedImageSampler}};
    const auto effect_layout = AU_TRY(device.create_binding_layout(effect_entries));
    const auto effect_table = AU_TRY(device.create_descriptor_table(effect_layout));
    const auto sampler = AU_TRY(device.create_sampler({.is_repeating = false}));
    const auto effect_vertex_shader =
        AU_TRY(utils::create_shader_from_glsl(device, EFFECT_VERTEX_SHADER, ShaderStage::Vertex));
    const auto effect_fragment_shader =
        AU_TRY(utils::create_shader_from_glsl(device, EFFECT_FRAGMENT_SHADER, ShaderStage::Fragment));
    const BindingLayout effect_layouts[] = {effect_layout};
    const auto effect_pipeline = AU_TRY(device.create_graphics_pipeline({
        .vertex_shader = effect_vertex_shader,
        .fragment_shader = effect_fragment_shader,
        .has_depth_test = false,
        .cull_mode = CullMode::None,
        .binding_layouts = effect_layouts,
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

    Targets targets{};
    f32 rotation = 0.0f;
    while (window.handle_events())
    {
      if (int width = 0, height = 0; window.take_new_size(width, height))
        AU_TRY_DISCARD(device.resize(static_cast<u32>(width), static_cast<u32>(height)));

      if (const Size size = device.screen_size(); size != targets.size)
      {
        // A frame may still use the table, which cannot be changed then.
        device.wait_idle();
        device.destroy_image(targets.color);
        device.destroy_image(targets.depth);
        targets = AU_TRY(create_targets(device, size));
        const DescriptorUpdate updates[] = {{.binding = 0, .image = targets.color, .sampler = sampler}};
        AU_TRY_DISCARD(device.update_descriptor_table(effect_table, updates));
      }

      auto frame = AU_TRY(device.begin_frame());
      if (!frame.has_value())
        continue;
      rotation += 0.01f;
      AU_TRY_DISCARD(device.write_buffer(camera_buffer, bytes_of(camera_matrix(targets.size))));

      const ImageBarrier to_targets[] = {
          {.image = targets.color, .before = ResourceState::Undefined, .after = ResourceState::ColorTarget},
          {.image = targets.depth, .before = ResourceState::Undefined, .after = ResourceState::DepthTarget},
      };
      frame->barrier(to_targets);
      const ColorAttachment colors[] = {{.image = targets.color, .clear_color = {0.1f, 0.1f, 0.2f, 1.0f}}};
      frame->begin_render_pass({
          .width = targets.size.width,
          .height = targets.size.height,
          .colors = colors,
          .depth = DepthAttachment{.image = targets.depth},
      });
      frame->bind_pipeline(cube_pipeline);
      frame->bind_descriptor_table(0, camera_table);
      frame->bind_vertex_buffer(0, vertex_buffer);
      frame->bind_index_buffer(index_buffer, IndexType::U16);
      frame->push_constants(model_matrix(rotation));
      frame->draw_indexed(36);
      frame->end_render_pass();

      const ImageBarrier to_shader[] = {
          {.image = targets.color, .before = ResourceState::ColorTarget, .after = ResourceState::GeneralRead}};
      frame->barrier(to_shader);
      const ColorAttachment screen[] = {{}};
      frame->begin_render_pass({.colors = screen});
      frame->bind_pipeline(effect_pipeline);
      frame->bind_descriptor_table(0, effect_table);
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
