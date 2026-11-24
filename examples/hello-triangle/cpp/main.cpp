// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the PolyForm Noncommercial License 1.0.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://polyformproject.org/licenses/noncommercial/1.0.0>.

#include <cstddef>

#include <auxid/macros.hpp>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <glm/glm.hpp>

import auxid;
import iaghi;
import iaghi.utils;

namespace ghi
{
  const auto VERTEX_SHADER_SRC = R"(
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
    glm::vec2 pos;
    glm::vec3 color;
  };

  auto main() -> Result<void>
  {
    auto &logger = auxid::get_thread_logger();

    InitInfo init_info{
        .app_name = "IAGHI Hello Triangle",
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
        {.location = 0, .binding = 0, .format = EFormat::R32G32Float, .offset = offsetof(Vertex, pos)},
        {.location = 1, .binding = 0, .format = EFormat::R32G32B32Float, .offset = offsetof(Vertex, color)},
    };

    GraphicsPipelineDesc pipeline_desc{
        .vertex_shader = vertex_shader,
        .fragment_shader = fragment_shader,

        .cull_mode = ECullMode::None,

        .binding_layouts = {},
        .vertex_bindings = Span<const VertexInputBinding>(&vertex_input_binding, 1),
        .vertex_attributes = Span<const VertexInputAttribute>(vertex_input_attributes),
        .push_constant_ranges = {},
    };
    AU_TRY_VAR(const pipeline, create_graphics_pipeline(device, pipeline_desc));

    destroy_shaders(device, span_from({vertex_shader, fragment_shader}));

    au::Vec<Vertex> vertices = {
        {{0.0f, -0.5f}, {1.0f, 0.0f, 0.0f}},
        {{0.5f, 0.5f}, {0.0f, 1.0f, 0.0f}},
        {{-0.5f, 0.5f}, {0.0f, 0.0f, 1.0f}},
    };

    AU_TRY_VAR(vertex_buffer,
               utils::create_device_local_buffer(device, EBufferUsage::Vertex, sizeof(Vertex) * vertices.size(),
                                                 vertices.data(), sizeof(Vertex) * vertices.size()));

    SDL_ShowWindow(window);

    logger.info("successfully initialized hello-triangle");

    bool running = true;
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

      const auto cmd = begin_frame(device);

      cmd_begin_pipeline(cmd, pipeline);

      u32 width = 800, height = 600;
      get_swapchain_extent(device, width, height);

      ColorAttachment color_attachment{
          .texture = nullptr,
          .clear_color = {0.0f, 0.0f, 0.0f, 1.0f},
          .load_op_clear = true,
          .store_op_store = true,
      };

      RenderingInfo rendering_info{
          .width = width,
          .height = height,
          .color_attachments = Span<const ColorAttachment>(&color_attachment, 1),
          .depth_attachment = nullptr,
      };

      cmd_begin_rendering(device, cmd, rendering_info);

      cmd_set_viewport(cmd, 0, 0, (f32) width, (f32) height);
      cmd_set_scissor(cmd, 0, 0, width, height);

      cmd_bind_vertex_buffers(cmd, 0, span_from({vertex_buffer}), span_from({u64{0}}));

      cmd_draw(cmd, 3, 1, 0, 0);

      cmd_end_rendering(cmd);

      cmd_end_pipeline(cmd, pipeline);

      end_frame(device);
    }

    wait_idle(device);

    utils::shutdown(device);

    destroy_pipeline(device, pipeline);

    destroy_buffers(device, span_from({vertex_buffer}));

    destroy_device(device);

    logger.info("cleanly exited hello-triangle");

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
