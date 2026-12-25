// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

#include <cstring>

#include <auxid/macros.hpp>
#include <cstddef>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

import auxid;
import iamath;
import iaghi;
import iaghi.utils;

namespace ghi
{
  using namespace iamath;

  const auto VERTEX_SHADER_SRC = R"(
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

  const auto FRAGMENT_SHADER_SRC = R"(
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
    vec3 pos;
    vec3 color;
  };

  auto main() -> Result<void>
  {
    auto &logger = auxid::get_thread_logger();

    InitInfo init_info{
        .app_name = "IAGHI Rotating Cube",
        .validation_enabled = true,
        .surface_width = 800,
        .surface_height = 600,
        .surface_creation_callback = [](void *instance_handle, void *user_data) -> void * {
          VkSurfaceKHR surface;
          const auto window = static_cast<SDL_Window *>(user_data);
          SDL_Vulkan_CreateSurface(window, static_cast<VkInstance>(instance_handle), nullptr, &surface);
          return surface;
        },
        .surface_creation_callback_user_data = nullptr,
    };

    SDL_Window *window{};

    if (!SDL_Init(SDL_INIT_VIDEO))
      return fail("failed to initialize SDL '{}'", SDL_GetError());

    window = SDL_CreateWindow(init_info.app_name, init_info.surface_width, init_info.surface_height,
                              SDL_WINDOW_RESIZABLE | SDL_WINDOW_VULKAN);

    if (!window)
      return fail("failed to create SDL window '{}'", SDL_GetError());

    init_info.surface_creation_callback_user_data = window;
    AU_TRY_VAR(const device, create_device(init_info));

    AU_TRY_DISCARD(utils::initialize(device));

    AU_TRY_VAR(const vertex_shader, utils::create_shader_from_glsl(device, VERTEX_SHADER_SRC, EShaderStage::Vertex));
    AU_TRY_VAR(const fragment_shader,
               utils::create_shader_from_glsl(device, FRAGMENT_SHADER_SRC, EShaderStage::Fragment));

    VertexInputBinding vertex_input_binding{
        .binding = 0,
        .stride = sizeof(Vertex),
        .input_rate = EInputRate::Vertex,
    };

    VertexInputAttribute vertex_input_attributes[2] = {
        {.location = 0, .binding = 0, .format = EFormat::R32G32B32Float, .offset = offsetof(Vertex, pos)},
        {.location = 1, .binding = 0, .format = EFormat::R32G32B32Float, .offset = offsetof(Vertex, color)},
    };

    BindingLayout global_data_binding_layout;
    AU_TRY_DISCARD(create_binding_layouts(device,
                                          span_from({span_from({BindingLayoutEntry{
                                              .binding = 0,
                                              .count = 1,
                                              .visibility = EShaderStage::Vertex,
                                              .type = EDescriptorType::UniformBuffer,
                                          }})}),
                                          span_from({&global_data_binding_layout})));

    const PushConstantRange push_constant_range{
        .offset = 0,
        .size = sizeof(mat4),
        .stages = static_cast<EShaderStage>(static_cast<u32>(EShaderStage::Vertex) |
                                            static_cast<u32>(EShaderStage::Fragment)),
    };

    GraphicsPipelineDesc pipeline_desc{
        .vertex_shader = vertex_shader,
        .fragment_shader = fragment_shader,

        .enable_depth_test = true,
        .cull_mode = ECullMode::Back,

        .binding_layouts = Span<const BindingLayout>(&global_data_binding_layout, 1),
        .vertex_bindings = Span<const VertexInputBinding>(&vertex_input_binding, 1),
        .vertex_attributes = Span<const VertexInputAttribute>(vertex_input_attributes),
        .push_constant_ranges = Span<const PushConstantRange>(&push_constant_range, 1),
    };
    AU_TRY_VAR(const pipeline, create_graphics_pipeline(device, pipeline_desc));

    Buffer ubo_global_data_buffer;
    AU_TRY_DISCARD(create_buffers(device,
                                  span_from({BufferDesc{
                                      .size_bytes = sizeof(mat4),
                                      .usage = EBufferUsage::FrameBoundUniform,
                                      .cpu_visible = true,
                                  }}),
                                  span_from({&ubo_global_data_buffer})));

    DescriptorTable global_data_descriptor_table;
    AU_TRY_DISCARD(
        create_descriptor_tables(device, true, global_data_binding_layout, span_from({&global_data_descriptor_table})));

    DescriptorUpdate descriptor_updates[1] = {
        {
            .table = global_data_descriptor_table,
            .binding = 0,
            .array_element = 0,
            .buffer = ubo_global_data_buffer,
        },
    };
    update_descriptor_tables(device, Span<const DescriptorUpdate>(descriptor_updates));

    destroy_shaders(device, span_from({vertex_shader, fragment_shader}));

    au::Vec<Vertex> vertices = {
        {{-0.5f, -0.5f, -0.5f}, {0.0f, 0.0f, 0.0f}}, {{0.5f, -0.5f, -0.5f}, {1.0f, 0.0f, 0.0f}},
        {{0.5f, 0.5f, -0.5f}, {1.0f, 1.0f, 0.0f}},   {{-0.5f, 0.5f, -0.5f}, {0.0f, 1.0f, 0.0f}},
        {{-0.5f, -0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}},  {{0.5f, -0.5f, 0.5f}, {1.0f, 0.0f, 1.0f}},
        {{0.5f, 0.5f, 0.5f}, {1.0f, 1.0f, 1.0f}},    {{-0.5f, 0.5f, 0.5f}, {0.0f, 1.0f, 1.0f}},
    };
    au::Vec<u16> indices = {
        0, 2, 1, 2, 0, 3, // front
        1, 6, 5, 6, 1, 2, // right
        5, 7, 4, 7, 5, 6, // back
        4, 3, 0, 3, 4, 7, // left
        3, 6, 2, 6, 3, 7, // top
        4, 1, 5, 1, 4, 0, // bottom
    };

    AU_TRY_VAR(vertex_buffer,
               utils::create_device_local_buffer(device, EBufferUsage::Vertex, sizeof(Vertex) * vertices.size(),
                                                 vertices.data(), sizeof(Vertex) * vertices.size()));
    AU_TRY_VAR(index_buffer,
               utils::create_device_local_buffer(device, EBufferUsage::Index, sizeof(u16) * indices.size(),
                                                 indices.data(), sizeof(u16) * indices.size()));

    SDL_ShowWindow(window);

    logger.info("successfully initialized rotating-cube");

    bool running = true;
    f32 rotation = 0.0f;
    while (running)
    {
      SDL_Event event;
      while (SDL_PollEvent(&event))
      {
        if ((event.type == SDL_EVENT_QUIT) ||
            ((event.type == SDL_EVENT_KEY_DOWN) && (event.key.scancode == SDL_SCANCODE_ESCAPE)))
          running = false;
        else if (event.type == SDL_EVENT_WINDOW_RESIZED)
        {
          AU_TRY_DISCARD(resize_swapchain(device, event.window.data1, event.window.data2));
        }
      }

      u32 width = 800, height = 600;
      get_swapchain_extent(device, width, height);

      mat4 proj =
          perspective(Angle::from_degrees(45.0f), (f32) width / (f32) height, 0.1f, 100.0f, DepthRange::ZeroToOne)
              .value_or(mat4{});
      mat4 view = look_at(vec3(0.0f, 2.0f, 2.5f), vec3(0.0f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f)).value_or(mat4{});

      // Vulkan specific adjustments
      proj.y.y *= -1;

      mat4 proj_view = proj * view;

      {
        const auto ptr = map_frame_bound_buffer(device, ubo_global_data_buffer);
        memcpy(ptr, &proj_view, sizeof(mat4));
        unmap_buffer(device, ubo_global_data_buffer);
      }

      const auto cmd = begin_frame(device);

      cmd_begin_pipeline(cmd, pipeline);

      ColorAttachment color_attachment{
          .texture = nullptr,
          .clear_color = {0.0f, 0.0f, 0.0f, 1.0f},
          .load_op_clear = true,
          .store_op_store = true,
      };

      DepthAttachment depth_attachment{
          .texture = nullptr,
          .clear_depth = 1.0f,
          .load_op_clear = true,
          .store_op_store = true,
      };

      RenderingInfo rendering_info{
          .width = width,
          .height = height,
          .color_attachments = Span<const ColorAttachment>(&color_attachment, 1),
          .depth_attachment = &depth_attachment,
      };

      cmd_begin_rendering(device, cmd, rendering_info);

      cmd_bind_frame_bound_descriptor_table(cmd, 0, pipeline, global_data_descriptor_table);

      cmd_set_viewport(cmd, 0, 0, (f32) width, (f32) height);
      cmd_set_scissor(cmd, 0, 0, width, height);

      cmd_bind_vertex_buffers(cmd, 0, span_from({vertex_buffer}), span_from({u64{0}}));
      cmd_bind_index_buffer(cmd, index_buffer, 0, false);

      rotation += 0.01f;
      mat4 model = to_mat4(rotation_around(vec3(0.5f, 1.0f, 0.0f), Angle::from_radians(rotation)).value_or(quat{}));

      cmd_push_constants(cmd, pipeline, 0, sizeof(mat4), &model);

      cmd_draw_indexed(cmd, 36, 1, 0, 0, 0);

      cmd_end_rendering(cmd);

      cmd_end_pipeline(cmd, pipeline);

      end_frame(device);
    }

    wait_idle(device);

    utils::shutdown(device);

    destroy_binding_layouts(device, span_from({global_data_binding_layout}));

    destroy_pipeline(device, pipeline);

    destroy_buffers(device, span_from({vertex_buffer, index_buffer, ubo_global_data_buffer}));

    destroy_device(device);

    logger.info("cleanly exited rotating-cube");

    SDL_DestroyWindow(window);
    SDL_Quit();

    return {};
  }
} // namespace ghi

int main()
{
  au::auxid::MainThreadGuard _thread_guard;

  if (const auto res = ghi::main(); !res)
  {
    au::auxid::get_thread_logger().error("{}", res.error().describe());
    return -1;
  }

  return 0;
}
