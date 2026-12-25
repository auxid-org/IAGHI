// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

#define GLM_FORCE_DEPTH_ZERO_TO_ONE

#include <cstddef>
#include <cstring>

#include <auxid/macros.hpp>

#include <emscripten.h>
#include <webgpu/webgpu.h>

import auxid;
import iamath;
import iaghi;
import iaghi.utils;

namespace ghi
{
  using namespace iamath;

  constexpr const char *CUBE_SHADER_WGSL = R"wgsl(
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
    vec3 pos;
    vec3 color;
    vec2 uv;
  };

  struct AppState
  {
    Device device{nullptr};
    Pipeline pipeline{nullptr};
    BindingLayout binding_layout{nullptr};
    DescriptorTable descriptor_table{nullptr};
    Buffer ubo_buffer{nullptr};
    Buffer vertex_buffer{nullptr};
    Buffer index_buffer{nullptr};
    f32 rotation{0.0f};
    bool ready{false};
  };

  AppState g_app{};

  auto create_canvas_surface(void *instance_handle, void *user_data) -> void *
  {
    const auto *selector = static_cast<const char *>(user_data);
    WGPUEmscriptenSurfaceSourceCanvasHTMLSelector canvas_src = WGPU_EMSCRIPTEN_SURFACE_SOURCE_CANVAS_HTML_SELECTOR_INIT;
    canvas_src.selector = WGPUStringView{selector, selector ? WGPU_STRLEN : 0u};

    WGPUSurfaceDescriptor desc = WGPU_SURFACE_DESCRIPTOR_INIT;
    desc.nextInChain = &canvas_src.chain;
    return wgpuInstanceCreateSurface(static_cast<WGPUInstance>(instance_handle), &desc);
  }

  auto setup_resources(Device device) -> Result<void>
  {
    g_app.device = device;
    AU_TRY_DISCARD(utils::initialize(device));

    AU_TRY_VAR(const vs, create_shader_from_wgsl(device, CUBE_SHADER_WGSL, EShaderStage::Vertex, "vs_main"));
    AU_TRY_VAR(const fs, create_shader_from_wgsl(device, CUBE_SHADER_WGSL, EShaderStage::Fragment, "fs_main"));

    const BindingLayoutEntry layout_entries[3] = {
        {
            .binding = 0,
            .count = 1,
            .visibility = EShaderStage::Vertex,
            .type = EDescriptorType::UniformBuffer,
        },
        {
            .binding = 1,
            .count = 1,
            .visibility = EShaderStage::Fragment,
            .type = EDescriptorType::SampledImage,
        },
        {
            .binding = 2,
            .count = 1,
            .visibility = EShaderStage::Fragment,
            .type = EDescriptorType::Sampler,
        },
    };

    AU_TRY_DISCARD(create_binding_layouts(device, span_from({Span<const BindingLayoutEntry>(layout_entries)}),
                                          span_from({&g_app.binding_layout})));

    const VertexInputBinding vertex_binding{
        .binding = 0,
        .stride = sizeof(Vertex),
        .input_rate = EInputRate::Vertex,
    };

    const VertexInputAttribute vertex_attributes[3] = {
        {.location = 0, .binding = 0, .format = EFormat::R32G32B32Float, .offset = offsetof(Vertex, pos)},
        {.location = 1, .binding = 0, .format = EFormat::R32G32B32Float, .offset = offsetof(Vertex, color)},
        {.location = 2, .binding = 0, .format = EFormat::R32G32Float, .offset = offsetof(Vertex, uv)},
    };

    const GraphicsPipelineDesc pipe_desc{
        .vertex_shader = vs,
        .fragment_shader = fs,
        .enable_depth_test = true,
        .cull_mode = ECullMode::Back,
        .blend_mode = EBlendMode::Opaque,
        .binding_layouts = Span<const BindingLayout>(&g_app.binding_layout, 1),
        .vertex_bindings = Span<const VertexInputBinding>(&vertex_binding, 1),
        .vertex_attributes = Span<const VertexInputAttribute>(vertex_attributes),
        .push_constant_ranges = {},
    };
    AU_TRY_VAR(const pipeline, create_graphics_pipeline(device, pipe_desc));
    g_app.pipeline = pipeline;

    destroy_shaders(device, span_from({vs, fs}));

    const BufferDesc ubo_desc{
        .size_bytes = sizeof(mat4),
        .usage = EBufferUsage::FrameBoundUniform,
        .cpu_visible = true,
        .debug_name = "mvp_ubo",
    };
    AU_TRY_DISCARD(create_buffers(device, span_from({ubo_desc}), span_from({&g_app.ubo_buffer})));

    AU_TRY_DISCARD(create_descriptor_tables(device, true, g_app.binding_layout, span_from({&g_app.descriptor_table})));

    const DescriptorUpdate updates[3] = {
        {.table = g_app.descriptor_table, .binding = 0, .array_element = 0, .buffer = g_app.ubo_buffer},
        {.table = g_app.descriptor_table,
         .binding = 1,
         .array_element = 0,
         .image = utils::get_default_image(g_app.device)},
        {.table = g_app.descriptor_table,
         .binding = 2,
         .array_element = 0,
         .sampler = utils::get_default_sampler(g_app.device)},
    };
    update_descriptor_tables(device, Span<const DescriptorUpdate>(updates));

    // 24 vertices (4 per face) so each face has proper UVs and outward CCW winding.
    const Vec<Vertex> vertices = {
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

    const Vec<u16> indices = {
        0,  1,  2,  2,  3,  0,  // Front
        4,  5,  6,  6,  7,  4,  // Back
        8,  9,  10, 10, 11, 8,  // Top
        12, 13, 14, 14, 15, 12, // Bottom
        16, 17, 18, 18, 19, 16, // Right
        20, 21, 22, 22, 23, 20, // Left
    };

    AU_TRY_VAR(vb, utils::create_device_local_buffer(device, EBufferUsage::Vertex, sizeof(Vertex) * vertices.size(),
                                                     vertices.data(), sizeof(Vertex) * vertices.size()));
    AU_TRY_VAR(ib, utils::create_device_local_buffer(device, EBufferUsage::Index, sizeof(u16) * indices.size(),
                                                     indices.data(), sizeof(u16) * indices.size()));
    g_app.vertex_buffer = vb;
    g_app.index_buffer = ib;
    g_app.ready = true;

    auxid::get_thread_logger().info("successfully initialized webgpu-rotating-cube");
    return {};
  }

  auto render_frame() -> void
  {
    if (!g_app.ready || !g_app.device)
      return;

    u32 width = 800;
    u32 height = 600;
    get_swapchain_extent(g_app.device, width, height);

    g_app.rotation += 0.015f;
    const mat4 proj = perspective(Angle::from_degrees(45.0f), static_cast<f32>(width) / static_cast<f32>(height), 0.1f,
                                  100.0f, DepthRange::ZeroToOne)
                          .value_or(mat4{});
    const mat4 view = look_at(vec3(0.0f, 1.6f, 2.8f), vec3(0.0f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f)).value_or(mat4{});
    const mat4 model =
        to_mat4(rotation_around(vec3(0.4f, 1.0f, 0.2f), Angle::from_radians(g_app.rotation)).value_or(quat{}));
    const mat4 mvp = proj * view * model;

    if (void *ptr = map_frame_bound_buffer(g_app.device, g_app.ubo_buffer))
    {
      std::memcpy(ptr, &mvp, sizeof(mat4));
      unmap_buffer(g_app.device, g_app.ubo_buffer);
    }

    const CommandBuffer cmd = begin_frame(g_app.device);
    if (!cmd)
      return;

    cmd_begin_pipeline(cmd, g_app.pipeline);

    const ColorAttachment color_att{
        .texture = nullptr,
        // The swapchain is sRGB, so clear colours are linear: this is the page background #0f141e.
        .clear_color = {0.0048f, 0.0070f, 0.0130f, 1.0f},
        .load_op_clear = true,
        .store_op_store = true,
    };

    const DepthAttachment depth_att{
        .texture = nullptr,
        .clear_depth = 1.0f,
        .load_op_clear = true,
        .store_op_store = true,
    };

    const RenderingInfo rendering_info{
        .width = width,
        .height = height,
        .color_attachments = Span<const ColorAttachment>(&color_att, 1),
        .depth_attachment = &depth_att,
    };

    cmd_begin_rendering(g_app.device, cmd, rendering_info);
    cmd_bind_frame_bound_descriptor_table(cmd, 0, g_app.pipeline, g_app.descriptor_table);
    cmd_set_viewport(cmd, 0.0f, 0.0f, static_cast<f32>(width), static_cast<f32>(height));
    cmd_set_scissor(cmd, 0, 0, static_cast<i32>(width), static_cast<i32>(height));
    cmd_bind_vertex_buffers(cmd, 0, span_from({g_app.vertex_buffer}), span_from({u64{0}}));
    cmd_bind_index_buffer(cmd, g_app.index_buffer, 0, false);
    cmd_draw_indexed(cmd, 36, 1, 0, 0, 0);
    cmd_end_rendering(cmd);
    cmd_end_pipeline(cmd, g_app.pipeline);

    end_frame(g_app.device);
  }
} // namespace ghi

extern "C"
{
  EMSCRIPTEN_KEEPALIVE auto iaghi_cube_resize(au::u32 width, au::u32 height) -> void
  {
    if (ghi::g_app.ready && ghi::g_app.device && width > 0 && height > 0)
    {
      (void) ghi::resize_swapchain(ghi::g_app.device, width, height);
    }
  }
}

int main()
{
  au::auxid::initialize_main_thread();

  const ghi::InitInfo init_info{
      .app_name = "IAGHI WebGPU Rotating Cube",
      .validation_enabled = true,
      .surface_width = 800,
      .surface_height = 600,
      .surface_creation_callback = ghi::create_canvas_surface,
      .surface_creation_callback_user_data = const_cast<char *>("#canvas"),
  };

  ghi::create_device_async(init_info, [](au::Result<ghi::Device> dev_res) {
    auto &logger = au::auxid::get_thread_logger();
    if (!dev_res)
    {
      logger.error("Failed to create WebGPU device: {}", dev_res.error().describe());
      return;
    }

    if (const auto res = ghi::setup_resources(dev_res.unwrap()); !res)
    {
      logger.error("Failed to initialize resources: {}", res.error().describe());
      return;
    }

    emscripten_set_main_loop(ghi::render_frame, 0, 0);
  });

  return 0;
}
