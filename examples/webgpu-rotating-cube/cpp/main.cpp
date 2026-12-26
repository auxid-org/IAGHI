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

#include <emscripten.h>
#include <webgpu/webgpu.h>

import auxid;
import iamath;
import iaghi;
import iaghi.utils;

using namespace au;
using namespace iaghi;
using namespace iamath;

namespace
{
  constexpr const char *CUBE_SHADER = R"wgsl(
struct Uniforms {
  mvp: mat4x4<f32>,
};

@group(0) @binding(0) var<uniform> ubo: Uniforms;
@group(0) @binding(1) var tex: texture_2d<f32>;
@group(0) @binding(2) var samp: sampler;

struct VsIn {
  @location(0) pos: vec3<f32>,
  @location(1) color: vec3<f32>,
  @location(2) uv: vec2<f32>,
};

struct VsOut {
  @builtin(position) pos: vec4<f32>,
  @location(0) color: vec3<f32>,
  @location(1) uv: vec2<f32>,
};

@vertex
fn vs_main(in: VsIn) -> VsOut {
  var out: VsOut;
  out.pos = ubo.mvp * vec4<f32>(in.pos, 1.0);
  out.color = in.color;
  out.uv = in.uv;
  return out;
}

@fragment
fn fs_main(in: VsOut) -> @location(0) vec4<f32> {
  let tex_col = textureSample(tex, samp, in.uv);
  return vec4<f32>(mix(in.color, tex_col.rgb, 0.35), 1.0);
}
)wgsl";

  struct Vertex
  {
    vec3 position;
    vec3 color;
    vec2 uv;
  };

  // The browser calls a function for each picture, so what it needs must be global.
  struct App
  {
    Option<Device> device{};
    Pipeline pipeline{};
    DescriptorTable table{};
    Buffer matrix_buffer{};
    Buffer vertex_buffer{};
    Buffer index_buffer{};
    f32 rotation{0.0f};
  };

  App g_app{};

  auto create_canvas_surface(void *instance, void *selector) -> void *
  {
    WGPUEmscriptenSurfaceSourceCanvasHTMLSelector canvas = WGPU_EMSCRIPTEN_SURFACE_SOURCE_CANVAS_HTML_SELECTOR_INIT;
    canvas.selector = WGPUStringView{static_cast<const char *>(selector), WGPU_STRLEN};

    WGPUSurfaceDescriptor surface = WGPU_SURFACE_DESCRIPTOR_INIT;
    surface.nextInChain = &canvas.chain;
    return wgpuInstanceCreateSurface(static_cast<WGPUInstance>(instance), &surface);
  }

  auto set_up(Device device) -> Result<void>
  {
    // One text has both functions.
    const auto vertex_shader = AU_TRY(device.create_shader_from_wgsl(CUBE_SHADER, ShaderStage::Vertex, "vs_main"));
    const auto fragment_shader = AU_TRY(device.create_shader_from_wgsl(CUBE_SHADER, ShaderStage::Fragment, "fs_main"));

    // WebGPU has images and samplers apart.
    const BindingLayoutEntry entries[] = {
        {.binding = 0, .stages = ShaderStage::Vertex, .type = BindingType::UniformBuffer},
        {.binding = 1, .stages = ShaderStage::Fragment, .type = BindingType::SampledImage},
        {.binding = 2, .stages = ShaderStage::Fragment, .type = BindingType::Sampler},
    };
    const auto layout = AU_TRY(device.create_binding_layout(entries));

    const BindingLayout layouts[] = {layout};
    const VertexBinding vertex_bindings[] = {{.binding = 0, .stride = sizeof(Vertex)}};
    // SAFETY: offsetof only asks where a member is.
    AU_UNSAFE const VertexAttribute vertex_attributes[] = {
        {.location = 0, .binding = 0, .format = Format::R32G32B32Float, .offset = offsetof(Vertex, position)},
        {.location = 1, .binding = 0, .format = Format::R32G32B32Float, .offset = offsetof(Vertex, color)},
        {.location = 2, .binding = 0, .format = Format::R32G32Float, .offset = offsetof(Vertex, uv)},
    };
    g_app.pipeline = AU_TRY(device.create_graphics_pipeline({
        .vertex_shader = vertex_shader,
        .fragment_shader = fragment_shader,
        .blend_mode = BlendMode::Opaque,
        .binding_layouts = layouts,
        .vertex_bindings = vertex_bindings,
        .vertex_attributes = vertex_attributes,
    }));

    // The matrix has a copy for each frame, so that the GPU can still read the last one.
    g_app.matrix_buffer = AU_TRY(device.create_buffer({
        .size = sizeof(mat4),
        .usage = BufferUsage::FrameBoundUniform,
        .is_cpu_visible = true,
        .name = "matrix",
    }));
    const auto image = AU_TRY(utils::create_checkerboard_image(device));
    const auto sampler = AU_TRY(device.create_sampler());
    g_app.table = AU_TRY(device.create_descriptor_table(layout, {.is_frame_bound = true}));
    const DescriptorUpdate updates[] = {
        {.binding = 0, .buffer = g_app.matrix_buffer},
        {.binding = 1, .image = image},
        {.binding = 2, .sampler = sampler},
    };
    AU_TRY_DISCARD(device.update_descriptor_table(g_app.table, updates));

    // 24 vertices (4 per face) so each face has proper UVs and outward CCW winding.
    const Vertex vertices[] = {
        // Front (+Z)
        {{-0.5f, -0.5f, 0.5f}, {0.2f, 0.4f, 1.0f}, {0.0f, 1.0f}},
        {{0.5f, -0.5f, 0.5f}, {1.0f, 0.3f, 0.5f}, {1.0f, 1.0f}},
        {{0.5f, 0.5f, 0.5f}, {1.0f, 0.9f, 0.2f}, {1.0f, 0.0f}},
        {{-0.5f, 0.5f, 0.5f}, {0.2f, 1.0f, 0.6f}, {0.0f, 0.0f}},
        // Back (-Z)
        {{0.5f, -0.5f, -0.5f}, {1.0f, 0.2f, 0.2f}, {0.0f, 1.0f}},
        {{-0.5f, -0.5f, -0.5f}, {0.2f, 0.2f, 0.9f}, {1.0f, 1.0f}},
        {{-0.5f, 0.5f, -0.5f}, {0.2f, 0.9f, 0.3f}, {1.0f, 0.0f}},
        {{0.5f, 0.5f, -0.5f}, {0.9f, 0.9f, 0.2f}, {0.0f, 0.0f}},
        // Top (+Y)
        {{-0.5f, 0.5f, 0.5f}, {0.3f, 1.0f, 0.8f}, {0.0f, 1.0f}},
        {{0.5f, 0.5f, 0.5f}, {1.0f, 0.8f, 0.3f}, {1.0f, 1.0f}},
        {{0.5f, 0.5f, -0.5f}, {0.9f, 0.3f, 1.0f}, {1.0f, 0.0f}},
        {{-0.5f, 0.5f, -0.5f}, {0.3f, 0.6f, 1.0f}, {0.0f, 0.0f}},
        // Bottom (-Y)
        {{-0.5f, -0.5f, -0.5f}, {0.4f, 0.2f, 0.8f}, {0.0f, 1.0f}},
        {{0.5f, -0.5f, -0.5f}, {0.8f, 0.4f, 0.2f}, {1.0f, 1.0f}},
        {{0.5f, -0.5f, 0.5f}, {0.2f, 0.8f, 0.4f}, {1.0f, 0.0f}},
        {{-0.5f, -0.5f, 0.5f}, {0.8f, 0.2f, 0.6f}, {0.0f, 0.0f}},
        // Right (+X)
        {{0.5f, -0.5f, 0.5f}, {1.0f, 0.5f, 0.2f}, {0.0f, 1.0f}},
        {{0.5f, -0.5f, -0.5f}, {1.0f, 0.2f, 0.6f}, {1.0f, 1.0f}},
        {{0.5f, 0.5f, -0.5f}, {0.6f, 0.2f, 1.0f}, {1.0f, 0.0f}},
        {{0.5f, 0.5f, 0.5f}, {0.2f, 0.9f, 1.0f}, {0.0f, 0.0f}},
        // Left (-X)
        {{-0.5f, -0.5f, -0.5f}, {0.2f, 0.9f, 0.5f}, {0.0f, 1.0f}},
        {{-0.5f, -0.5f, 0.5f}, {0.2f, 0.5f, 1.0f}, {1.0f, 1.0f}},
        {{-0.5f, 0.5f, 0.5f}, {0.9f, 0.2f, 0.9f}, {1.0f, 0.0f}},
        {{-0.5f, 0.5f, -0.5f}, {1.0f, 0.9f, 0.2f}, {0.0f, 0.0f}},
    };

    const u16 indices[] = {
        0,  1,  2,  2,  3,  0,  // Front
        4,  5,  6,  6,  7,  4,  // Back
        8,  9,  10, 10, 11, 8,  // Top
        12, 13, 14, 14, 15, 12, // Bottom
        16, 17, 18, 18, 19, 16, // Right
        20, 21, 22, 22, 23, 20, // Left
    };
    g_app.vertex_buffer = AU_TRY(device.create_buffer({
        .size = sizeof(vertices),
        .usage = BufferUsage::Vertex,
        .data = bytes_of(vertices),
        .name = "vertices",
    }));
    g_app.index_buffer = AU_TRY(device.create_buffer({
        .size = sizeof(indices),
        .usage = BufferUsage::Index,
        .data = bytes_of(indices),
        .name = "indices",
    }));

    g_app.device = std::move(device);
    auxid::get_thread_logger().info("the cube is ready");
    return {};
  }

  auto draw_frame() -> Result<void>
  {
    Device &device = *g_app.device;
    auto frame = AU_TRY(device.begin_frame());
    if (!frame.has_value())
      return {};

    g_app.rotation += 0.015f;
    const Size size = device.screen_size();
    const f32 aspect = static_cast<f32>(size.width) / static_cast<f32>(size.height);
    const mat4 projection =
        perspective(Angle::from_degrees(45.0f), aspect, 0.1f, 100.0f, DepthRange::ZeroToOne).value_or(mat4{});
    const mat4 view = look_at(vec3(0.0f, 1.6f, 2.8f), vec3(0.0f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f)).value_or(mat4{});
    const mat4 model =
        to_mat4(rotation_around(vec3(0.4f, 1.0f, 0.2f), Angle::from_radians(g_app.rotation)).value_or(quat{}));
    AU_TRY_DISCARD(device.write_buffer(g_app.matrix_buffer, bytes_of(projection * view * model)));

    // The screen is sRGB, so the clear color is linear: this is #0f141e, the background of the page.
    const ColorAttachment screen[] = {{.clear_color = {0.0048f, 0.0070f, 0.0130f, 1.0f}}};
    frame->begin_render_pass({.colors = screen, .depth = DepthAttachment{}});
    frame->bind_pipeline(g_app.pipeline);
    frame->bind_descriptor_table(0, g_app.table);
    frame->bind_vertex_buffer(0, g_app.vertex_buffer);
    frame->bind_index_buffer(g_app.index_buffer, IndexType::U16);
    frame->draw_indexed(36);
    frame->end_render_pass();
    return std::move(*frame).end();
  }

  auto log_error(const Result<void> &result) -> bool
  {
    if (result.is_err())
      auxid::get_thread_logger().error("{}", result.unwrap_err().describe());
    return result.is_err();
  }
} // namespace

extern "C"
{
  EMSCRIPTEN_KEEPALIVE auto iaghi_cube_resize(u32 width, u32 height) -> void
  {
    if (g_app.device.has_value() && width > 0 && height > 0)
      log_error(g_app.device->resize(width, height));
  }
}

auto main() -> int
{
  auxid::initialize_main_thread();

  const DeviceOptions options{
      .app_name = "WebGPU rotating cube",
      .has_validation = true,
      .width = 800,
      .height = 600,
      .surface = {.create = create_canvas_surface, .user_data = const_cast<char *>("#canvas")},
  };
  Device::create_async(options, [](Result<Device> device) {
    if (device.is_err())
    {
      auxid::get_thread_logger().error("{}", device.unwrap_err().describe());
      return;
    }
    if (log_error(set_up(std::move(device.unwrap()))))
      return;
    const auto draw = [] {
      if (log_error(draw_frame()))
        emscripten_cancel_main_loop();
    };
    emscripten_set_main_loop(draw, 0, false);
  });
  return 0;
}
