// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>

#include <auxid/macros.hpp>

import auxid;
import iaghi;
import iaghi.utils;

using namespace au;
using namespace ghi;

namespace
{
  constexpr u32 SIZE = 64;

  using Pixel = std::array<u8, 4>;

  constexpr Pixel BLACK{0, 0, 0, 255};
  constexpr Pixel RED{255, 0, 0, 255};
  constexpr Pixel GREEN{0, 255, 0, 255};
  constexpr Pixel BLUE{0, 0, 255, 255};
  constexpr Pixel WHITE{255, 255, 255, 255};

  // Three vertices that cover everything, with no vertex buffer. The depth is a push constant.
  constexpr const char *FULL_SCREEN = R"(#version 460
layout(location = 0) out vec2 uv;
void main()
{
  uv = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
  gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
})";

  auto expect(bool right, StringView what) -> Result<void>
  {
    if (!right)
      return fail("{}", what);
    return {};
  }

  auto expect_pixel(const Pixel &got, const Pixel &wanted, StringView what) -> Result<void>
  {
    for (usize i = 0; i < 4; ++i)
    {
      if (std::abs(static_cast<int>(got[i]) - static_cast<int>(wanted[i])) > 2)
        return fail("{}: expected ({}, {}, {}, {}), and got ({}, {}, {}, {})", what, wanted[0], wanted[1], wanted[2],
                    wanted[3], got[0], got[1], got[2], got[3]);
    }
    return {};
  }

  // A device without a window, and what every test needs around it.
  class Screen
  {
public:
    static auto create() -> Result<Screen>
    {
      Screen screen;
      screen.m_device = AU_TRY(create_device(InitInfo{
          .app_name = "IAGHI tests",
          .validation_enabled = true,
          .surface_width = SIZE,
          .surface_height = SIZE,
      }));
      AU_TRY_DISCARD(utils::initialize(screen.m_device));
      return screen;
    }

    Screen(const Screen &) = delete;
    auto operator=(const Screen &) -> Screen & = delete;
    auto operator=(Screen &&) -> Screen & = delete;

    Screen(Screen &&other) noexcept
        : m_device(std::exchange(other.m_device, nullptr)), m_undo(std::exchange(other.m_undo, {}))
    {
    }

    ~Screen()
    {
      if (!m_device)
        return;
      wait_idle(m_device);
      for (usize i = m_undo.size(); i > 0; --i)
        m_undo[i - 1]();
      utils::shutdown(m_device);
      destroy_device(m_device);
    }

    [[nodiscard]] auto device() const -> Device
    {
      return m_device;
    }

    auto shader(const char *glsl, EShaderStage stage) -> Result<Shader>
    {
      const Shader made = AU_TRY(utils::create_shader_from_glsl(m_device, glsl, stage));
      m_undo.push_back([device = m_device, made] { destroy_shaders(device, span_from({made})); });
      return made;
    }

    auto buffer(EBufferUsage usage, u64 size, const void *data = nullptr) -> Result<Buffer>
    {
      Buffer made{};
      const BufferDesc desc{.size_bytes = size, .usage = usage, .cpu_visible = true, .debug_name = "test"};
      AU_TRY_DISCARD(create_buffers(m_device, span_from({desc}), span_from({&made})));
      m_undo.push_back([device = m_device, made] { destroy_buffers(device, span_from({made})); });
      if (data)
      {
        std::memcpy(map_buffer(m_device, made), data, size);
        unmap_buffer(m_device, made);
      }
      return made;
    }

    auto image(const ImageDesc &desc) -> Result<Image>
    {
      Image made{};
      AU_TRY_DISCARD(create_images(m_device, span_from({desc}), span_from({&made})));
      m_undo.push_back([device = m_device, made] { destroy_images(device, span_from({made})); });
      return made;
    }

    auto sampler(bool linear = false) -> Result<Sampler>
    {
      Sampler made{};
      const SamplerDesc desc{.linear_filter = linear, .repeat_uv = false, .debug_name = "test"};
      AU_TRY_DISCARD(create_samplers(m_device, span_from({desc}), span_from({&made})));
      m_undo.push_back([device = m_device, made] { destroy_samplers(device, span_from({made})); });
      return made;
    }

    auto layout(Span<const BindingLayoutEntry> entries) -> Result<BindingLayout>
    {
      BindingLayout made{};
      AU_TRY_DISCARD(create_binding_layouts(m_device, span_from({entries}), span_from({&made})));
      m_undo.push_back([device = m_device, made] { destroy_binding_layouts(device, span_from({made})); });
      return made;
    }

    auto table(BindingLayout layout, bool is_frame_bound = false) -> Result<DescriptorTable>
    {
      DescriptorTable made{};
      AU_TRY_DISCARD(create_descriptor_tables(m_device, is_frame_bound, layout, span_from({&made})));
      return made;
    }

    // Culling, blending and the depth test are off unless the test turns them on.
    auto pipeline(const char *vertex, const char *fragment, GraphicsPipelineDesc desc) -> Result<Pipeline>
    {
      desc.vertex_shader = AU_TRY(shader(vertex, EShaderStage::Vertex));
      desc.fragment_shader = AU_TRY(shader(fragment, EShaderStage::Fragment));
      const Pipeline made = AU_TRY(create_graphics_pipeline(m_device, desc));
      m_undo.push_back([device = m_device, made] { destroy_pipeline(device, made); });
      return made;
    }

    auto compute(const char *glsl, ComputePipelineDesc desc) -> Result<Pipeline>
    {
      desc.compute_shader = AU_TRY(shader(glsl, EShaderStage::Compute));
      const Pipeline made = AU_TRY(create_compute_pipeline(m_device, desc));
      m_undo.push_back([device = m_device, made] { destroy_pipeline(device, made); });
      return made;
    }

    // Draws one frame. `before` records what must come before the pass.
    auto draw(const std::function<void(CommandBuffer)> &record, bool with_depth = false, u32 size = SIZE,
              const std::function<void(CommandBuffer)> &before = {}) -> Result<void>
    {
      const CommandBuffer cmd = begin_frame(m_device);
      AU_TRY_DISCARD(expect(cmd != nullptr, "begin_frame gave no command buffer"));
      if (before)
        before(cmd);
      const ColorAttachment color{.clear_color = {0, 0, 0, 1}, .load_op_clear = true, .store_op_store = true};
      const DepthAttachment depth{.clear_depth = 1.0f, .load_op_clear = true, .store_op_store = false};
      begin_pass(m_device, cmd, size, span_from({color}), with_depth ? &depth : nullptr);
      record(cmd);
      cmd_end_rendering(cmd);
      end_frame(m_device);
      return {};
    }

    static auto begin_pass(Device device, CommandBuffer cmd, u32 size, Span<const ColorAttachment> colors,
                           const DepthAttachment *depth = nullptr) -> void
    {
      cmd_begin_rendering(
          device, cmd,
          RenderingInfo{.width = size, .height = size, .color_attachments = colors, .depth_attachment = depth});
      cmd_set_viewport(cmd, 0, 0, static_cast<f32>(size), static_cast<f32>(size));
      cmd_set_scissor(cmd, 0, 0, static_cast<i32>(size), static_cast<i32>(size));
    }

    auto read(u32 size = SIZE) -> Result<void>
    {
      m_pixels.resize(static_cast<usize>(size) * size * 4);
      m_width = size;
      return copy_backbuffer_to_cpu(m_device, Span<u8>(m_pixels.data(), m_pixels.size()));
    }

    // Position from 0 to 1, from the top left.
    [[nodiscard]] auto at(f32 x, f32 y) const -> Pixel
    {
      const usize i = (static_cast<usize>(y * m_width) * m_width + static_cast<usize>(x * m_width)) * 4;
      return {m_pixels[i], m_pixels[i + 1], m_pixels[i + 2], m_pixels[i + 3]};
    }

private:
    Screen() = default;

    Device m_device{};
    Vec<std::function<void()>> m_undo;
    Vec<u8> m_pixels;
    u32 m_width{SIZE};
  };

  auto plain() -> GraphicsPipelineDesc
  {
    return GraphicsPipelineDesc{
        .enable_depth_test = false, .cull_mode = ECullMode::None, .blend_mode = EBlendMode::Opaque};
  }

  struct Vertex
  {
    f32 position[3];
    f32 color[4];
  };

  constexpr VertexInputBinding VERTEX_BINDING{.binding = 0, .stride = sizeof(Vertex), .input_rate = EInputRate::Vertex};
  constexpr VertexInputAttribute VERTEX_ATTRIBUTES[] = {
      {.location = 0, .binding = 0, .format = EFormat::R32G32B32Float, .offset = offsetof(Vertex, position)},
      {.location = 1, .binding = 0, .format = EFormat::R32G32B32A32Float, .offset = offsetof(Vertex, color)},
  };

  constexpr const char *VERTEX_COLOR = R"(#version 460
layout(location = 0) in vec3 position;
layout(location = 1) in vec4 color;
layout(location = 0) out vec4 out_color;
void main()
{
  out_color = color;
  gl_Position = vec4(position, 1.0);
})";

  constexpr const char *SHOW_COLOR = R"(#version 460
layout(location = 0) in vec4 color;
layout(location = 0) out vec4 result;
void main() { result = color; })";

  auto with_vertices(GraphicsPipelineDesc desc) -> GraphicsPipelineDesc
  {
    desc.vertex_bindings = Span<const VertexInputBinding>(&VERTEX_BINDING, 1);
    desc.vertex_attributes = Span<const VertexInputAttribute>(VERTEX_ATTRIBUTES);
    return desc;
  }

  // Two triangles that cover everything at one depth.
  auto quad(f32 depth, f32 r, f32 g, f32 b, f32 a) -> std::array<Vertex, 6>
  {
    const auto corner = [&](f32 x, f32 y) { return Vertex{{x, y, depth}, {r, g, b, a}}; };
    return {corner(-1, -1), corner(1, -1), corner(1, 1), corner(-1, -1), corner(1, 1), corner(-1, 1)};
  }

  auto image_entry(u32 binding, u32 count = 1, bool is_bindless = false) -> BindingLayoutEntry
  {
    return BindingLayoutEntry{.binding = binding,
                              .count = count,
                              .visibility = EShaderStage::Fragment,
                              .type = EDescriptorType::CombinedImageSampler,
                              .is_bindless = is_bindless};
  }

  // Draws everything with a fragment shader that reads one image.
  auto show_image(Screen &screen, Image image, const char *fragment) -> Result<void>
  {
    const auto entry = image_entry(0);
    const auto layout = AU_TRY(screen.layout(span_from({entry})));
    const auto table = AU_TRY(screen.table(layout));
    const auto sampler = AU_TRY(screen.sampler());
    update_descriptor_tables(
        screen.device(),
        span_from({DescriptorUpdate{.table = table, .binding = 0, .image = image, .sampler = sampler}}));

    auto desc = plain();
    desc.binding_layouts = Span<const BindingLayout>(&layout, 1);
    const auto pipeline = AU_TRY(screen.pipeline(FULL_SCREEN, fragment, desc));
    AU_TRY_DISCARD(screen.draw([&](CommandBuffer cmd) {
      cmd_begin_pipeline(cmd, pipeline);
      cmd_bind_descriptor_table(cmd, 0, pipeline, table, {});
      cmd_draw(cmd, 3, 1, 0, 0);
      cmd_end_pipeline(cmd, pipeline);
    }));
    return screen.read();
  }

  // Every texel of a layer (or slice) gets the same color.
  auto layers_of(std::initializer_list<Pixel> colors, u32 texels_per_layer) -> Vec<u8>
  {
    Vec<u8> bytes;
    for (const Pixel &color : colors)
    {
      for (u32 i = 0; i < texels_per_layer; ++i)
      {
        for (const u8 part : color)
          bytes.push_back(part);
      }
    }
    return bytes;
  }

  // ---------------------------------------------------------------------------------------------

  auto test_formats() -> Result<void>
  {
    AU_TRY_DISCARD(expect(get_format_byte_size(EFormat::R8Unorm) == 1, "R8Unorm"));
    AU_TRY_DISCARD(expect(get_format_byte_size(EFormat::R8G8B8A8Srgb) == 4, "R8G8B8A8Srgb"));
    AU_TRY_DISCARD(expect(get_format_byte_size(EFormat::R32G32B32A32Float) == 16, "R32G32B32A32Float"));
    AU_TRY_DISCARD(expect(get_format_byte_size(EFormat::Bc1RgbUnormBlock) == 0, "a block format has no texel size"));
    AU_TRY_DISCARD(expect(get_compressed_format_block_size(EFormat::Bc1RgbUnormBlock) == 8, "Bc1"));
    AU_TRY_DISCARD(expect(get_compressed_format_block_size(EFormat::Bc3UnormBlock) == 16, "Bc3"));
    AU_TRY_DISCARD(expect(get_compressed_format_block_size(EFormat::R8Unorm) == 0, "R8Unorm has no blocks"));
    AU_TRY_DISCARD(expect(is_depth_format(EFormat::D32Sfloat), "D32Sfloat"));
    return expect(!is_depth_format(EFormat::R32Float), "R32Float is no depth format");
  }

  auto test_device() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    u32 width = 0;
    u32 height = 0;
    get_swapchain_extent(screen.device(), width, height);
    AU_TRY_DISCARD(expect(width == SIZE && height == SIZE, "the size is not the one that was asked for"));
    AU_TRY_DISCARD(expect(get_swapchain_format(screen.device()) == EFormat::R8G8B8A8Unorm, "the format"));
    return expect(get_swapchain_image_count(screen.device()) >= 2, "fewer than two images");
  }

  auto draw_plain(Screen &screen, const char *fragment) -> Result<void>
  {
    const auto pipeline = AU_TRY(screen.pipeline(FULL_SCREEN, fragment, plain()));
    AU_TRY_DISCARD(screen.draw([&](CommandBuffer cmd) {
      cmd_begin_pipeline(cmd, pipeline);
      cmd_draw(cmd, 3, 1, 0, 0);
      cmd_end_pipeline(cmd, pipeline);
    }));
    return screen.read();
  }

  constexpr const char *ALL_RED = R"(#version 460
layout(location = 0) out vec4 result;
void main() { result = vec4(1, 0, 0, 1); })";
  constexpr const char *ALL_GREEN = R"(#version 460
layout(location = 0) out vec4 result;
void main() { result = vec4(0, 1, 0, 1); })";

  // Both at the same time, and the second still works when the first is gone.
  auto test_two_devices() -> Result<void>
  {
    auto second = AU_TRY(Screen::create());
    {
      auto first = AU_TRY(Screen::create());
      AU_TRY_DISCARD(draw_plain(first, ALL_RED));
      AU_TRY_DISCARD(draw_plain(second, ALL_GREEN));
      AU_TRY_DISCARD(expect_pixel(first.at(0.5f, 0.5f), RED, "first device"));
      AU_TRY_DISCARD(expect_pixel(second.at(0.5f, 0.5f), GREEN, "second device"));
    }
    AU_TRY_DISCARD(draw_plain(second, ALL_RED));
    return expect_pixel(second.at(0.5f, 0.5f), RED, "second device, alone");
  }

  auto test_buffers() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const u32 values[] = {1, 2, 3, 4};
    const auto from = AU_TRY(screen.buffer(EBufferUsage::TransferSrc, sizeof(values), values));
    const auto to = AU_TRY(screen.buffer(EBufferUsage::TransferDst, sizeof(values)));
    std::memset(map_buffer(screen.device(), to), 0, sizeof(values));
    unmap_buffer(screen.device(), to);

    // The two in the middle move one place to the right.
    AU_TRY_DISCARD(execute_single_time_commands(screen.device(),
                                                [&](CommandBuffer cmd) { cmd_copy_buffer(cmd, from, to, 8, 4, 8); }));

    invalidate_buffer(screen.device(), to);
    u32 got[4]{};
    std::memcpy(got, map_buffer(screen.device(), to), sizeof(got));
    unmap_buffer(screen.device(), to);
    return expect(got[0] == 0 && got[1] == 0 && got[2] == 2 && got[3] == 3, "the copy is wrong");
  }

  auto test_clear() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    AU_TRY_DISCARD(screen.draw([](CommandBuffer) {}));
    AU_TRY_DISCARD(screen.read());
    AU_TRY_DISCARD(expect_pixel(screen.at(0, 0), BLACK, "first pixel"));
    return expect_pixel(screen.at(0.99f, 0.99f), BLACK, "last pixel");
  }

  auto test_triangle() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const Vertex vertices[] = {
        {{-1, -1, 0}, {1, 0, 0, 1}},
        {{1, -1, 0}, {1, 0, 0, 1}},
        {{-1, 1, 0}, {1, 0, 0, 1}},
    };
    const auto buffer = AU_TRY(screen.buffer(EBufferUsage::Vertex, sizeof(vertices), vertices));
    const auto pipeline = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, with_vertices(plain())));
    AU_TRY_DISCARD(screen.draw([&](CommandBuffer cmd) {
      cmd_begin_pipeline(cmd, pipeline);
      cmd_bind_vertex_buffers(cmd, 0, span_from({buffer}), span_from({u64{0}}));
      cmd_draw(cmd, 3, 1, 0, 0);
      cmd_end_pipeline(cmd, pipeline);
    }));
    AU_TRY_DISCARD(screen.read());
    AU_TRY_DISCARD(expect_pixel(screen.at(0.1f, 0.1f), RED, "inside, at the top left"));
    return expect_pixel(screen.at(0.9f, 0.9f), BLACK, "outside, at the bottom right");
  }

  auto test_indexed() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    // The first four are never used: the draw starts at vertex 4.
    Vec<Vertex> vertices(4);
    for (const Vertex &v : quad(0, 0, 1, 0, 1))
      vertices.push_back(v);
    const u16 small[] = {9, 9, 0, 1, 2, 3, 4, 5};
    const u32 large[] = {9, 9, 0, 1, 2, 3, 4, 5};
    const auto vertex_buffer =
        AU_TRY(screen.buffer(EBufferUsage::Vertex, sizeof(Vertex) * vertices.size(), vertices.data()));
    const auto small_buffer = AU_TRY(screen.buffer(EBufferUsage::Index, sizeof(small), small));
    const auto large_buffer = AU_TRY(screen.buffer(EBufferUsage::Index, sizeof(large), large));
    const auto pipeline = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, with_vertices(plain())));

    for (const bool is_large : {false, true})
    {
      AU_TRY_DISCARD(screen.draw([&](CommandBuffer cmd) {
        cmd_begin_pipeline(cmd, pipeline);
        cmd_bind_vertex_buffers(cmd, 0, span_from({vertex_buffer}), span_from({u64{0}}));
        cmd_bind_index_buffer(cmd, is_large ? large_buffer : small_buffer, is_large ? 4 : 2, is_large);
        cmd_draw_indexed(cmd, 6, 1, 1, 4, 0);
        cmd_end_pipeline(cmd, pipeline);
      }));
      AU_TRY_DISCARD(screen.read());
      AU_TRY_DISCARD(expect_pixel(screen.at(0.1f, 0.9f), GREEN, is_large ? "32-bit indices" : "16-bit indices"));
      AU_TRY_DISCARD(expect_pixel(screen.at(0.9f, 0.1f), GREEN, "the second triangle"));
    }
    return {};
  }

  // Each instance is a stripe, and a push constant says how wide it is.
  constexpr const char *STRIPES = R"(#version 460
layout(push_constant) uniform Push { float width; } push;
layout(location = 0) out vec4 color;
void main()
{
  vec2 corner = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
  float x = (float(gl_InstanceIndex) + corner.x) * push.width;
  gl_Position = vec4(x * 2.0 - 1.0, corner.y * 2.0 - 1.0, 0.0, 1.0);
  color = gl_InstanceIndex == 1 ? vec4(0, 1, 0, 1) : vec4(0, 0, 1, 1);
})";

  auto stripes(Screen &screen) -> Result<Pipeline>
  {
    const PushConstantRange range{.offset = 0, .size = sizeof(f32), .stages = EShaderStage::Vertex};
    auto desc = plain();
    desc.primitive_type = EPrimitiveType::TriangleStrip;
    desc.push_constant_ranges = Span<const PushConstantRange>(&range, 1);
    return screen.pipeline(STRIPES, SHOW_COLOR, desc);
  }

  auto expect_stripes(const Screen &screen) -> Result<void>
  {
    AU_TRY_DISCARD(expect_pixel(screen.at(0.1f, 0.5f), BLACK, "instance 0 is not drawn"));
    AU_TRY_DISCARD(expect_pixel(screen.at(0.4f, 0.5f), GREEN, "instance 1"));
    AU_TRY_DISCARD(expect_pixel(screen.at(0.6f, 0.5f), BLUE, "instance 2"));
    return expect_pixel(screen.at(0.9f, 0.5f), BLACK, "instance 3 is not drawn");
  }

  auto test_instanced() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto pipeline = AU_TRY(stripes(screen));
    const f32 width = 0.25f;
    AU_TRY_DISCARD(screen.draw([&](CommandBuffer cmd) {
      cmd_begin_pipeline(cmd, pipeline);
      cmd_push_constants(cmd, pipeline, 0, sizeof(width), &width);
      cmd_draw(cmd, 4, 2, 0, 1);
      cmd_end_pipeline(cmd, pipeline);
    }));
    AU_TRY_DISCARD(screen.read());
    return expect_stripes(screen);
  }

  // The same picture, but the numbers of the draw come from a buffer.
  auto test_indirect() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto pipeline = AU_TRY(stripes(screen));
    const f32 width = 0.25f;
    const u32 indices[] = {0, 1, 2, 3};
    const u32 plain_draw[] = {4, 2, 0, 1};
    const u32 indexed_draw[] = {4, 2, 0, 0, 1};
    const auto index_buffer = AU_TRY(screen.buffer(EBufferUsage::Index, sizeof(indices), indices));
    const auto plain_buffer = AU_TRY(screen.buffer(EBufferUsage::Indirect, sizeof(plain_draw), plain_draw));
    const auto indexed_buffer = AU_TRY(screen.buffer(EBufferUsage::Indirect, sizeof(indexed_draw), indexed_draw));

    for (const bool is_indexed : {false, true})
    {
      AU_TRY_DISCARD(screen.draw([&](CommandBuffer cmd) {
        cmd_begin_pipeline(cmd, pipeline);
        cmd_push_constants(cmd, pipeline, 0, sizeof(width), &width);
        if (is_indexed)
        {
          cmd_bind_index_buffer(cmd, index_buffer, 0, true);
          cmd_draw_indexed_indirect(cmd, indexed_buffer, 0, 1, sizeof(indexed_draw));
        }
        else
          cmd_draw_indirect(cmd, plain_buffer, 0, 1, sizeof(plain_draw));
        cmd_end_pipeline(cmd, pipeline);
      }));
      AU_TRY_DISCARD(screen.read());
      AU_TRY_DISCARD(expect_stripes(screen));
    }
    return {};
  }

  // The near one wins, whether it is drawn first or last.
  auto test_depth() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto near_quad = quad(0.2f, 0, 1, 0, 1);
    const auto far_quad = quad(0.8f, 1, 0, 0, 1);
    const auto near_buffer = AU_TRY(screen.buffer(EBufferUsage::Vertex, sizeof(near_quad), near_quad.data()));
    const auto far_buffer = AU_TRY(screen.buffer(EBufferUsage::Vertex, sizeof(far_quad), far_quad.data()));
    auto desc = with_vertices(plain());
    desc.enable_depth_test = true;
    const auto pipeline = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, desc));

    for (const bool near_first : {false, true})
    {
      AU_TRY_DISCARD(screen.draw(
          [&](CommandBuffer cmd) {
            cmd_begin_pipeline(cmd, pipeline);
            for (const auto buffer : {near_first ? near_buffer : far_buffer, near_first ? far_buffer : near_buffer})
            {
              cmd_bind_vertex_buffers(cmd, 0, span_from({buffer}), span_from({u64{0}}));
              cmd_draw(cmd, 6, 1, 0, 0);
            }
            cmd_end_pipeline(cmd, pipeline);
          },
          true));
      AU_TRY_DISCARD(screen.read());
      AU_TRY_DISCARD(expect_pixel(screen.at(0.5f, 0.5f), GREEN, near_first ? "near one first" : "near one last"));
    }
    return {};
  }

  auto test_blend() -> Result<void>
  {
    struct Case
    {
      EBlendMode mode;
      Pixel wanted;
    };

    // (0.5, 0, 0.25, 0.5) over (0.5, 0.5, 0, 1)
    const Case cases[] = {
        {EBlendMode::Opaque, {128, 0, 64, 128}},         {EBlendMode::Alpha, {128, 64, 32, 255}},
        {EBlendMode::Premultiplied, {191, 64, 64, 255}}, {EBlendMode::Additive, {255, 128, 64, 255}},
        {EBlendMode::Multiply, {64, 0, 0, 128}},         {EBlendMode::Modulate, {64, 0, 0, 128}},
    };
    auto screen = AU_TRY(Screen::create());
    const auto below = quad(0, 0.5f, 0.5f, 0, 1);
    const auto above = quad(0, 0.5f, 0, 0.25f, 0.5f);
    const auto below_buffer = AU_TRY(screen.buffer(EBufferUsage::Vertex, sizeof(below), below.data()));
    const auto above_buffer = AU_TRY(screen.buffer(EBufferUsage::Vertex, sizeof(above), above.data()));
    const auto base = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, with_vertices(plain())));
    for (const Case &c : cases)
    {
      auto desc = with_vertices(plain());
      desc.blend_mode = c.mode;
      const auto pipeline = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, desc));
      AU_TRY_DISCARD(screen.draw([&](CommandBuffer cmd) {
        cmd_begin_pipeline(cmd, base);
        cmd_bind_vertex_buffers(cmd, 0, span_from({below_buffer}), span_from({u64{0}}));
        cmd_draw(cmd, 6, 1, 0, 0);
        cmd_end_pipeline(cmd, base);
        cmd_begin_pipeline(cmd, pipeline);
        cmd_bind_vertex_buffers(cmd, 0, span_from({above_buffer}), span_from({u64{0}}));
        cmd_draw(cmd, 6, 1, 0, 0);
        cmd_end_pipeline(cmd, pipeline);
      }));
      AU_TRY_DISCARD(screen.read());
      AU_TRY_DISCARD(
          expect_pixel(screen.at(0.5f, 0.5f), c.wanted, String::format("blend mode {}", static_cast<u32>(c.mode))));
    }
    return {};
  }

  auto test_texture() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto image = AU_TRY(screen.image({.width = 2, .height = 2, .format = EFormat::R8G8B8A8Unorm}));
    const auto texels = layers_of({RED, GREEN, BLUE, WHITE}, 1);
    AU_TRY_DISCARD(upload_image_data(screen.device(), span_from({image}), span_from({texels.data()}), false));
    AU_TRY_DISCARD(show_image(screen, image, R"(#version 460
layout(set = 0, binding = 0) uniform sampler2D image;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main() { result = texture(image, uv); })"));
    AU_TRY_DISCARD(expect_pixel(screen.at(0.2f, 0.2f), RED, "top left"));
    AU_TRY_DISCARD(expect_pixel(screen.at(0.8f, 0.2f), GREEN, "top right"));
    AU_TRY_DISCARD(expect_pixel(screen.at(0.2f, 0.8f), BLUE, "bottom left"));
    return expect_pixel(screen.at(0.8f, 0.8f), WHITE, "bottom right");
  }

  // Half red and half blue: the last level is their mean.
  auto test_mip_maps() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto texels = layers_of({RED, RED, BLUE, BLUE}, 4);
    const auto image =
        AU_TRY(utils::create_image_from_rgba(screen.device(), 4, 4, texels.data(), EFormat::R8G8B8A8Unorm, true));
    const auto shown = show_image(screen, image, R"(#version 460
layout(set = 0, binding = 0) uniform sampler2D image;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main() { result = textureLod(image, uv, uv.x < 0.5 ? 0.0 : 2.0); })");
    wait_idle(screen.device());
    destroy_images(screen.device(), span_from({image}));
    AU_TRY_DISCARD(shown);
    AU_TRY_DISCARD(expect_pixel(screen.at(0.2f, 0.2f), RED, "level 0"));
    return expect_pixel(screen.at(0.8f, 0.2f), {128, 0, 128, 255}, "level 2");
  }

  auto test_cube_image() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto image = AU_TRY(screen.image(
        {.width = 2, .height = 2, .format = EFormat::R8G8B8A8Unorm, .array_layers = 6, .type = ETextureType::Cube}));
    const auto texels = layers_of({RED, GREEN, BLUE, WHITE, BLACK, RED}, 4);
    AU_TRY_DISCARD(upload_image_data(screen.device(), span_from({image}), span_from({texels.data()}), false));
    AU_TRY_DISCARD(show_image(screen, image, R"(#version 460
layout(set = 0, binding = 0) uniform samplerCube image;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main() { result = texture(image, uv.x < 0.5 ? vec3(-1, 0, 0) : vec3(0, 1, 0)); })"));
    AU_TRY_DISCARD(expect_pixel(screen.at(0.2f, 0.5f), GREEN, "the side towards -x"));
    return expect_pixel(screen.at(0.8f, 0.5f), BLUE, "the side towards +y");
  }

  // Six layers too, so that nobody takes it for a cube.
  auto test_array_image() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto image = AU_TRY(screen.image({.width = 2,
                                            .height = 2,
                                            .format = EFormat::R8G8B8A8Unorm,
                                            .array_layers = 6,
                                            .type = ETextureType::_2DArray}));
    const auto texels = layers_of({RED, GREEN, BLUE, WHITE, BLACK, RED}, 4);
    AU_TRY_DISCARD(upload_image_data(screen.device(), span_from({image}), span_from({texels.data()}), false));
    AU_TRY_DISCARD(show_image(screen, image, R"(#version 460
layout(set = 0, binding = 0) uniform sampler2DArray image;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main() { result = texture(image, vec3(0.5, 0.5, uv.x < 0.5 ? 1 : 3)); })"));
    AU_TRY_DISCARD(expect_pixel(screen.at(0.2f, 0.5f), GREEN, "layer 1"));
    return expect_pixel(screen.at(0.8f, 0.5f), WHITE, "layer 3");
  }

  auto test_volume_image() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto image = AU_TRY(screen.image(
        {.width = 2, .height = 2, .depth = 2, .format = EFormat::R8G8B8A8Unorm, .type = ETextureType::_3D}));
    const auto texels = layers_of({RED, BLUE}, 4);
    AU_TRY_DISCARD(upload_image_data(screen.device(), span_from({image}), span_from({texels.data()}), false));
    AU_TRY_DISCARD(show_image(screen, image, R"(#version 460
layout(set = 0, binding = 0) uniform sampler3D image;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main() { result = texture(image, vec3(0.5, 0.5, uv.x)); })"));
    AU_TRY_DISCARD(expect_pixel(screen.at(0.2f, 0.5f), RED, "front slice"));
    return expect_pixel(screen.at(0.8f, 0.5f), BLUE, "back slice");
  }

  auto target(Screen &screen) -> Result<Image>
  {
    return screen.image({.width = SIZE,
                         .height = SIZE,
                         .format = EFormat::R8G8B8A8Unorm,
                         .usage = EImageUsage::ColorTarget | EImageUsage::Sampled});
  }

  constexpr const char *SHOW_TWO = R"(#version 460
layout(set = 0, binding = 0) uniform sampler2D left_image;
layout(set = 0, binding = 1) uniform sampler2D right_image;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main() { result = uv.x < 0.5 ? texture(left_image, uv) : texture(right_image, uv); })";

  // One pass writes red into one image and green into another, and the frame shows both.
  auto test_several_targets() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto left = AU_TRY(target(screen));
    const auto right = AU_TRY(target(screen));
    const auto entries = {image_entry(0), image_entry(1)};
    const auto layout = AU_TRY(screen.layout(span_from(entries)));
    const auto table = AU_TRY(screen.table(layout));
    const auto sampler = AU_TRY(screen.sampler());
    update_descriptor_tables(
        screen.device(),
        span_from({DescriptorUpdate{.table = table, .binding = 0, .image = left, .sampler = sampler},
                   DescriptorUpdate{.table = table, .binding = 1, .image = right, .sampler = sampler}}));

    const EFormat formats[] = {EFormat::R8G8B8A8Unorm, EFormat::R8G8B8A8Unorm};
    auto write_desc = plain();
    write_desc.color_target_formats = Span<const EFormat>(formats);
    const auto write = AU_TRY(screen.pipeline(FULL_SCREEN, R"(#version 460
layout(location = 0) out vec4 first;
layout(location = 1) out vec4 second;
void main() { first = vec4(1, 0, 0, 1); second = vec4(0, 1, 0, 1); })",
                                              write_desc));
    auto show_desc = plain();
    show_desc.binding_layouts = Span<const BindingLayout>(&layout, 1);
    const auto show = AU_TRY(screen.pipeline(FULL_SCREEN, SHOW_TWO, show_desc));

    AU_TRY_DISCARD(screen.draw(
        [&](CommandBuffer cmd) {
          cmd_begin_pipeline(cmd, show);
          cmd_bind_descriptor_table(cmd, 0, show, table, {});
          cmd_draw(cmd, 3, 1, 0, 0);
          cmd_end_pipeline(cmd, show);
        },
        false, SIZE,
        [&](CommandBuffer cmd) {
          const auto move = [&](EResourceState from, EResourceState to) {
            cmd_pipeline_barrier(cmd, {},
                                 span_from({ImageBarrier{.image = left, .old_state = from, .new_state = to},
                                            ImageBarrier{.image = right, .old_state = from, .new_state = to}}));
          };
          move(EResourceState::Undefined, EResourceState::ColorTarget);
          Screen::begin_pass(
              screen.device(), cmd, SIZE,
              span_from({ColorAttachment{.texture = left, .load_op_clear = true, .store_op_store = true},
                         ColorAttachment{.texture = right, .load_op_clear = true, .store_op_store = true}}));
          cmd_begin_pipeline(cmd, write);
          cmd_draw(cmd, 3, 1, 0, 0);
          cmd_end_pipeline(cmd, write);
          cmd_end_rendering(cmd);
          move(EResourceState::ColorTarget, EResourceState::GeneralRead);
        }));
    AU_TRY_DISCARD(screen.read());
    AU_TRY_DISCARD(expect_pixel(screen.at(0.2f, 0.5f), RED, "first target"));
    return expect_pixel(screen.at(0.8f, 0.5f), GREEN, "second target");
  }

  // With a depth image of its own.
  auto test_render_to_texture() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto color = AU_TRY(target(screen));
    const auto depth = AU_TRY(
        screen.image({.width = SIZE, .height = SIZE, .format = EFormat::D32Sfloat, .usage = EImageUsage::DepthTarget}));
    const auto near_quad = quad(0.2f, 0, 0, 1, 1);
    const auto far_quad = quad(0.8f, 1, 0, 0, 1);
    const auto near_buffer = AU_TRY(screen.buffer(EBufferUsage::Vertex, sizeof(near_quad), near_quad.data()));
    const auto far_buffer = AU_TRY(screen.buffer(EBufferUsage::Vertex, sizeof(far_quad), far_quad.data()));

    const EFormat format = EFormat::R8G8B8A8Unorm;
    auto desc = with_vertices(plain());
    desc.enable_depth_test = true;
    desc.color_target_formats = Span<const EFormat>(&format, 1);
    desc.depth_target_format = EFormat::D32Sfloat;
    const auto pipeline = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, desc));

    AU_TRY_DISCARD(execute_single_time_commands(screen.device(), [&](CommandBuffer cmd) {
      cmd_pipeline_barrier(cmd, {},
                           span_from({ImageBarrier{.image = color,
                                                   .old_state = EResourceState::Undefined,
                                                   .new_state = EResourceState::ColorTarget},
                                      ImageBarrier{.image = depth,
                                                   .old_state = EResourceState::Undefined,
                                                   .new_state = EResourceState::DepthTarget}}));
      const DepthAttachment depth_attachment{.texture = depth, .clear_depth = 1.0f, .load_op_clear = true};
      Screen::begin_pass(screen.device(), cmd, SIZE,
                         span_from({ColorAttachment{.texture = color, .load_op_clear = true, .store_op_store = true}}),
                         &depth_attachment);
      cmd_begin_pipeline(cmd, pipeline);
      for (const auto buffer : {near_buffer, far_buffer})
      {
        cmd_bind_vertex_buffers(cmd, 0, span_from({buffer}), span_from({u64{0}}));
        cmd_draw(cmd, 6, 1, 0, 0);
      }
      cmd_end_pipeline(cmd, pipeline);
      cmd_end_rendering(cmd);
      cmd_pipeline_barrier(
          cmd, {},
          span_from({ImageBarrier{
              .image = color, .old_state = EResourceState::ColorTarget, .new_state = EResourceState::GeneralRead}}));
    }));
    AU_TRY_DISCARD(show_image(screen, color, R"(#version 460
layout(set = 0, binding = 0) uniform sampler2D image;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main() { result = texture(image, uv); })"));
    return expect_pixel(screen.at(0.5f, 0.5f), BLUE, "the near one, drawn first");
  }

  constexpr const char *SHOW_UNIFORM = R"(#version 460
layout(set = 0, binding = 0) uniform Uniform { vec4 color; };
layout(location = 0) out vec4 result;
void main() { result = color; })";

  // More frames than copies of the buffer, each with a value of its own.
  auto test_frame_bound() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto buffer = AU_TRY(screen.buffer(EBufferUsage::FrameBoundUniform, 16));
    const BindingLayoutEntry entry{
        .binding = 0, .count = 1, .visibility = EShaderStage::Fragment, .type = EDescriptorType::UniformBuffer};
    const auto layout = AU_TRY(screen.layout(span_from({entry})));
    const auto table = AU_TRY(screen.table(layout, true));
    update_descriptor_tables(screen.device(),
                             span_from({DescriptorUpdate{.table = table, .binding = 0, .buffer = buffer}}));
    auto desc = plain();
    desc.binding_layouts = Span<const BindingLayout>(&layout, 1);
    const auto pipeline = AU_TRY(screen.pipeline(FULL_SCREEN, SHOW_UNIFORM, desc));

    for (u32 i = 0; i < 7; ++i)
    {
      const f32 color[] = {static_cast<f32>(i) / 8, 0, 1, 1};
      AU_TRY_DISCARD(screen.draw([&](CommandBuffer cmd) {
        std::memcpy(map_frame_bound_buffer(screen.device(), buffer), color, sizeof(color));
        unmap_buffer(screen.device(), buffer);
        cmd_begin_pipeline(cmd, pipeline);
        cmd_bind_frame_bound_descriptor_table(cmd, 0, pipeline, table);
        cmd_draw(cmd, 3, 1, 0, 0);
        cmd_end_pipeline(cmd, pipeline);
      }));
      AU_TRY_DISCARD(screen.read());
      AU_TRY_DISCARD(expect_pixel(screen.at(0.5f, 0.5f), {static_cast<u8>(i * 255 / 8), 0, 255, 255},
                                  String::format("frame {}", i)));
    }
    return {};
  }

  // One table and two offsets into the same buffer.
  auto test_dynamic_offsets() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    Vec<f32> values(128);
    values[0] = values[3] = 1;   // red at 0
    values[65] = values[67] = 1; // green at 256
    const auto buffer =
        AU_TRY(screen.buffer(EBufferUsage::DynamicOffsetUniform, values.size() * sizeof(f32), values.data()));
    const BindingLayoutEntry entry{
        .binding = 0, .count = 1, .visibility = EShaderStage::Fragment, .type = EDescriptorType::DynamicUniformBuffer};
    const auto layout = AU_TRY(screen.layout(span_from({entry})));
    const auto table = AU_TRY(screen.table(layout));
    update_descriptor_tables(
        screen.device(),
        span_from({DescriptorUpdate{.table = table, .binding = 0, .buffer = buffer, .buffer_range = 16}}));
    auto desc = plain();
    desc.binding_layouts = Span<const BindingLayout>(&layout, 1);
    const auto pipeline = AU_TRY(screen.pipeline(FULL_SCREEN, SHOW_UNIFORM, desc));
    AU_TRY_DISCARD(screen.draw([&](CommandBuffer cmd) {
      cmd_begin_pipeline(cmd, pipeline);
      cmd_bind_descriptor_table(cmd, 0, pipeline, table, span_from({0u}));
      cmd_draw(cmd, 3, 1, 0, 0);
      cmd_bind_descriptor_table(cmd, 0, pipeline, table, span_from({256u}));
      cmd_set_scissor(cmd, SIZE / 2, 0, SIZE / 2, SIZE);
      cmd_draw(cmd, 3, 1, 0, 0);
      cmd_end_pipeline(cmd, pipeline);
    }));
    AU_TRY_DISCARD(screen.read());
    AU_TRY_DISCARD(expect_pixel(screen.at(0.2f, 0.5f), RED, "offset 0"));
    return expect_pixel(screen.at(0.8f, 0.5f), GREEN, "offset 256");
  }

  // A large array of images of which two exist, and one is added after the table was bound.
  auto test_bindless_images() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto entry = image_entry(0, 64, true);
    const auto layout = AU_TRY(screen.layout(span_from({entry})));
    const auto table = AU_TRY(screen.table(layout));
    const auto sampler = AU_TRY(screen.sampler());
    const auto put = [&](u32 index, const Pixel &color) -> Result<void> {
      const auto image = AU_TRY(screen.image({.width = 1, .height = 1, .format = EFormat::R8G8B8A8Unorm}));
      AU_TRY_DISCARD(upload_image_data(screen.device(), span_from({image}), span_from({color.data()}), false));
      update_descriptor_tables(
          screen.device(),
          span_from({DescriptorUpdate{
              .table = table, .binding = 0, .array_element = index, .image = image, .sampler = sampler}}));
      return {};
    };
    AU_TRY_DISCARD(put(5, RED));

    auto desc = plain();
    desc.binding_layouts = Span<const BindingLayout>(&layout, 1);
    const auto pipeline = AU_TRY(screen.pipeline(FULL_SCREEN, R"(#version 460
#extension GL_EXT_nonuniform_qualifier : require
layout(set = 0, binding = 0) uniform sampler2D images[64];
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main() { result = texture(images[nonuniformEXT(uv.x < 0.5 ? 5 : 40)], uv); })",
                                                 desc));
    Result<void> added;
    AU_TRY_DISCARD(screen.draw([&](CommandBuffer cmd) {
      cmd_begin_pipeline(cmd, pipeline);
      cmd_bind_descriptor_table(cmd, 0, pipeline, table, {});
      added = put(40, GREEN);
      cmd_draw(cmd, 3, 1, 0, 0);
      cmd_end_pipeline(cmd, pipeline);
    }));
    AU_TRY_DISCARD(added);
    AU_TRY_DISCARD(screen.read());
    AU_TRY_DISCARD(expect_pixel(screen.at(0.2f, 0.5f), RED, "image 5"));
    return expect_pixel(screen.at(0.8f, 0.5f), GREEN, "image 40");
  }

  auto test_compute() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    constexpr u32 COUNT = 1000;
    Vec<u32> values(COUNT);
    for (u32 i = 0; i < COUNT; ++i)
      values[i] = i;
    const auto buffer = AU_TRY(screen.buffer(EBufferUsage::StaticStorage, COUNT * sizeof(u32), values.data()));
    const BindingLayoutEntry entry{
        .binding = 0, .count = 1, .visibility = EShaderStage::Compute, .type = EDescriptorType::StorageBuffer};
    const auto layout = AU_TRY(screen.layout(span_from({entry})));
    const auto table = AU_TRY(screen.table(layout));
    update_descriptor_tables(screen.device(),
                             span_from({DescriptorUpdate{.table = table, .binding = 0, .buffer = buffer}}));
    const PushConstantRange range{.offset = 0, .size = 8, .stages = EShaderStage::Compute};
    const auto pipeline =
        AU_TRY(screen.compute(R"(#version 460
layout(local_size_x = 64) in;
layout(set = 0, binding = 0) buffer Values { uint values[]; };
layout(push_constant) uniform Push { uint count; uint factor; };
void main()
{
  if (gl_GlobalInvocationID.x < count)
    values[gl_GlobalInvocationID.x] = values[gl_GlobalInvocationID.x] * factor + 1;
})",
                              ComputePipelineDesc{.binding_layouts = Span<const BindingLayout>(&layout, 1),
                                                  .push_constant_ranges = Span<const PushConstantRange>(&range, 1)}));
    const u32 push[] = {COUNT, 3};
    AU_TRY_DISCARD(execute_single_time_commands(screen.device(), [&](CommandBuffer cmd) {
      cmd_begin_pipeline(cmd, pipeline);
      cmd_bind_descriptor_table(cmd, 0, pipeline, table, {});
      cmd_push_constants(cmd, pipeline, 0, sizeof(push), push);
      cmd_dispatch(cmd, (COUNT + 63) / 64, 1, 1);
      // The second run must see what the first one wrote.
      cmd_pipeline_barrier(
          cmd,
          span_from({BufferBarrier{
              .buffer = buffer, .old_state = EResourceState::GeneralWrite, .new_state = EResourceState::GeneralWrite}}),
          {});
      cmd_dispatch(cmd, (COUNT + 63) / 64, 1, 1);
      cmd_end_pipeline(cmd, pipeline);
    }));
    invalidate_buffer(screen.device(), buffer);
    std::memcpy(values.data(), map_buffer(screen.device(), buffer), COUNT * sizeof(u32));
    unmap_buffer(screen.device(), buffer);
    for (u32 i = 0; i < COUNT; ++i)
    {
      if (values[i] != i * 9 + 4)
        return fail("value {} is {}, and should be {}", i, values[i], i * 9 + 4);
    }
    return {};
  }

  auto test_resize() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto pipeline = AU_TRY(screen.pipeline(FULL_SCREEN, ALL_GREEN, plain()));
    for (const u32 size : {128u, 16u, SIZE})
    {
      AU_TRY_DISCARD(resize_swapchain(screen.device(), size, size));
      u32 width = 0;
      u32 height = 0;
      get_swapchain_extent(screen.device(), width, height);
      AU_TRY_DISCARD(expect(width == size && height == size, "the new size is not there"));
      AU_TRY_DISCARD(screen.draw(
          [&](CommandBuffer cmd) {
            cmd_begin_pipeline(cmd, pipeline);
            cmd_draw(cmd, 3, 1, 0, 0);
            cmd_end_pipeline(cmd, pipeline);
          },
          false, size));
      AU_TRY_DISCARD(screen.read(size));
      AU_TRY_DISCARD(expect_pixel(screen.at(0.99f, 0.99f), GREEN, String::format("the last pixel at size {}", size)));
    }
    return {};
  }

  auto test_errors() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    u8 too_small[16]{};
    AU_TRY_DISCARD(screen.draw([](CommandBuffer) {}));
    AU_TRY_DISCARD(
        expect(copy_backbuffer_to_cpu(screen.device(), Span<u8>(too_small)).is_err(), "a picture went into 16 bytes"));
    AU_TRY_DISCARD(expect(utils::create_shader_from_glsl(screen.device(), "nonsense", EShaderStage::Vertex).is_err(),
                          "nonsense was compiled"));
    AU_TRY_DISCARD(
        expect(create_shader_from_wgsl(screen.device(), "", EShaderStage::Vertex).is_err(), "Vulkan took WGSL"));
    AU_TRY_DISCARD(expect(utils::create_image_from_file(screen.device(), "/no/such/file.png").is_err(),
                          "a file that is not there was loaded"));
    AU_TRY_DISCARD(expect(utils::initialize(screen.device()).is_err(), "the utils were initialized twice"));
    AU_TRY_DISCARD(
        expect(screen.image({.format = EFormat::R8G8B8A8Unorm, .array_layers = 5, .type = ETextureType::Cube}).is_err(),
               "a cube with five sides"));
    AU_TRY_DISCARD(expect(screen.image({.format = EFormat::R8G8B8A8Unorm, .array_layers = 2}).is_err(),
                          "a 2D image with two layers"));
    // Nothing happens to handles that are empty.
    destroy_buffers(screen.device(), span_from({Buffer{}}));
    destroy_images(screen.device(), span_from({Image{}}));
    destroy_pipeline(screen.device(), Pipeline{});
    return {};
  }

  auto test_utils() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    // Larger than the first staging buffer, so it has to grow.
    Vec<u32> values(50'000);
    for (u32 i = 0; i < values.size(); ++i)
      values[i] = i;
    const u64 size = values.size() * sizeof(u32);
    const auto local = AU_TRY(
        utils::create_device_local_buffer(screen.device(), EBufferUsage::TransferSrc, size, values.data(), size));
    const auto back = AU_TRY(screen.buffer(EBufferUsage::TransferDst, size));
    AU_TRY_DISCARD(execute_single_time_commands(screen.device(),
                                                [&](CommandBuffer cmd) { cmd_copy_buffer(cmd, local, back, size); }));
    destroy_buffers(screen.device(), span_from({local}));
    invalidate_buffer(screen.device(), back);
    const bool is_same = std::memcmp(map_buffer(screen.device(), back), values.data(), size) == 0;
    unmap_buffer(screen.device(), back);
    AU_TRY_DISCARD(expect(is_same, "the data did not arrive"));

    AU_TRY_DISCARD(show_image(screen, utils::get_default_image(screen.device()), R"(#version 460
layout(set = 0, binding = 0) uniform sampler2D image;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main() { result = texture(image, uv); })"));
    AU_TRY_DISCARD(expect_pixel(screen.at(0.05f, 0.05f), {255, 0, 255, 255}, "first tile"));
    return expect_pixel(screen.at(0.15f, 0.05f), WHITE, "second tile");
  }

  struct Test
  {
    const char *name;
    Result<void> (*run)();
  };

  constexpr Test TESTS[] = {
      {"formats", test_formats},
      {"device", test_device},
      {"two-devices", test_two_devices},
      {"buffers", test_buffers},
      {"clear", test_clear},
      {"triangle", test_triangle},
      {"indexed", test_indexed},
      {"instanced", test_instanced},
      {"indirect", test_indirect},
      {"depth", test_depth},
      {"blend", test_blend},
      {"texture", test_texture},
      {"mip-maps", test_mip_maps},
      {"cube-image", test_cube_image},
      {"array-image", test_array_image},
      {"volume-image", test_volume_image},
      {"several-targets", test_several_targets},
      {"render-to-texture", test_render_to_texture},
      {"frame-bound", test_frame_bound},
      {"dynamic-offsets", test_dynamic_offsets},
      {"bindless-images", test_bindless_images},
      {"compute", test_compute},
      {"resize", test_resize},
      {"errors", test_errors},
      {"utils", test_utils},
  };
} // namespace

// Runs the tests that are named, or all.
auto main(int argc, char **argv) -> int
{
  auxid::MainThreadGuard main_thread;
  int failed = 0;
  int ran = 0;
  for (const Test &test : TESTS)
  {
    bool is_wanted = argc < 2;
    for (int i = 1; i < argc; ++i)
      is_wanted = is_wanted || std::strcmp(argv[i], test.name) == 0;
    if (!is_wanted)
      continue;
    ++ran;
    const auto result = test.run();
    if (result.is_err())
      ++failed;
    std::printf("%s: %s\n", test.name, result.is_ok() ? "ok" : result.unwrap_err().describe().c_str());
  }
  return failed == 0 && ran > 0 ? 0 : 1;
}
