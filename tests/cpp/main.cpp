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
#include <auxid/validator.hpp>

import auxid;
import iaghi;
import iaghi.utils;

AU_PROFILE(trusted, "it calls the library in every wrong way, and runs with the sanitizers");

using namespace au;
using namespace iaghi;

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

  template<typename T> auto span_from(std::initializer_list<T> items) -> Span<const T>
  {
    return Span<const T>(items.begin(), items.size());
  }

  template<typename T> auto span_of(const T &item) -> Span<const T>
  {
    return Span<const T>(&item, 1);
  }

  // A device without a window, and what every test needs around it.
  class Screen
  {
public:
    static auto create() -> Result<Screen>
    {
      return Screen(
          AU_TRY(Device::create({.app_name = "IAGHI tests", .has_validation = true, .width = SIZE, .height = SIZE})));
    }

    [[nodiscard]] auto device() -> Device &
    {
      return m_device;
    }

    auto shader(const char *glsl, ShaderStage stage) -> Result<Shader>
    {
      return utils::create_shader_from_glsl(m_device, glsl, stage);
    }

    auto buffer(BufferUsage usage, u64 size, Span<const u8> data = {}) -> Result<Buffer>
    {
      return m_device.create_buffer(
          {.size = size, .usage = usage, .is_cpu_visible = true, .data = data, .name = "test"});
    }

    template<typename T> auto buffer_with(BufferUsage usage, const T &values) -> Result<Buffer>
    {
      const auto bytes = bytes_of(values);
      return buffer(usage, bytes.size(), bytes);
    }

    auto sampler(bool is_linear = false) -> Result<Sampler>
    {
      return m_device.create_sampler({.is_linear = is_linear, .is_repeating = false, .name = "test"});
    }

    auto table(BindingLayout layout, bool is_frame_bound = false) -> Result<DescriptorTable>
    {
      return m_device.create_descriptor_table(layout, {.is_frame_bound = is_frame_bound});
    }

    // The shaders are gone at once, and the pipeline goes on.
    auto pipeline(const char *vertex, const char *fragment, GraphicsPipelineOptions options) -> Result<Pipeline>
    {
      options.vertex_shader = AU_TRY(shader(vertex, ShaderStage::Vertex));
      options.fragment_shader = AU_TRY(shader(fragment, ShaderStage::Fragment));
      auto made = m_device.create_graphics_pipeline(options);
      m_device.destroy_shader(options.vertex_shader);
      m_device.destroy_shader(options.fragment_shader);
      return made;
    }

    auto compute(const char *glsl, ComputePipelineOptions options) -> Result<Pipeline>
    {
      options.compute_shader = AU_TRY(shader(glsl, ShaderStage::Compute));
      return m_device.create_compute_pipeline(options);
    }

    // Draws one frame. `before` records what must come before the pass.
    auto draw(const std::function<void(Commands &)> &record, bool with_depth = false,
              const std::function<void(Commands &)> &before = {}) -> Result<void>
    {
      auto frame = AU_TRY(m_device.begin_frame());
      AU_TRY_DISCARD(expect(frame.has_value(), "there is no frame"));
      if (before)
        before(*frame);
      const ColorAttachment color{};
      RenderPassOptions pass{.colors = span_of(color)};
      if (with_depth)
        pass.depth = DepthAttachment{};
      frame->begin_render_pass(pass);
      record(*frame);
      frame->end_render_pass();
      return std::move(*frame).end();
    }

    auto read() -> Result<void>
    {
      const Size size = m_device.screen_size();
      m_pixels.resize(static_cast<usize>(size.width) * size.height * 4);
      m_width = size.width;
      return m_device.read_screen_into(Span<u8>(m_pixels.data(), m_pixels.size()));
    }

    // Position from 0 to 1, from the top left.
    [[nodiscard]] auto at(f32 x, f32 y) const -> Pixel
    {
      const usize i = (static_cast<usize>(y * m_width) * m_width + static_cast<usize>(x * m_width)) * 4;
      return {m_pixels[i], m_pixels[i + 1], m_pixels[i + 2], m_pixels[i + 3]};
    }

private:
    explicit Screen(Device device) : m_device(std::move(device))
    {
    }

    Device m_device;
    Vec<u8> m_pixels;
    u32 m_width{SIZE};
  };

  auto plain() -> GraphicsPipelineOptions
  {
    return GraphicsPipelineOptions{
        .has_depth_test = false, .cull_mode = CullMode::None, .blend_mode = BlendMode::Opaque};
  }

  struct Vertex
  {
    f32 position[3];
    f32 color[4];
  };

  constexpr VertexBinding VERTEX_BINDING{.binding = 0, .stride = sizeof(Vertex), .input_rate = InputRate::Vertex};
  constexpr VertexAttribute VERTEX_ATTRIBUTES[] = {
      {.location = 0, .binding = 0, .format = Format::R32G32B32Float, .offset = offsetof(Vertex, position)},
      {.location = 1, .binding = 0, .format = Format::R32G32B32A32Float, .offset = offsetof(Vertex, color)},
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

  auto with_vertices(GraphicsPipelineOptions desc) -> GraphicsPipelineOptions
  {
    desc.vertex_bindings = Span<const VertexBinding>(&VERTEX_BINDING, 1);
    desc.vertex_attributes = Span<const VertexAttribute>(VERTEX_ATTRIBUTES);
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
                              .stages = ShaderStage::Fragment,
                              .type = BindingType::CombinedImageSampler,
                              .is_bindless = is_bindless};
  }

  // Draws everything with a fragment shader that reads one image.
  auto show_image(Screen &screen, Image image, const char *fragment) -> Result<void>
  {
    const auto entry = image_entry(0);
    const auto layout = AU_TRY(screen.device().create_binding_layout(span_of(entry)));
    const auto table = AU_TRY(screen.table(layout));
    const auto sampler = AU_TRY(screen.sampler());
    AU_TRY_DISCARD(screen.device().update_descriptor_table(
        table, span_from({DescriptorUpdate{.binding = 0, .image = image, .sampler = sampler}})));

    auto desc = plain();
    desc.binding_layouts = Span<const BindingLayout>(&layout, 1);
    const auto pipeline = AU_TRY(screen.pipeline(FULL_SCREEN, fragment, desc));
    AU_TRY_DISCARD(screen.draw([&](Commands &commands) {
      commands.bind_pipeline(pipeline);
      commands.bind_descriptor_table(0, table);
      commands.draw(3);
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
    AU_TRY_DISCARD(expect(get_format_byte_size(Format::R8Unorm) == 1, "R8Unorm"));
    AU_TRY_DISCARD(expect(get_format_byte_size(Format::R8G8B8A8Srgb) == 4, "R8G8B8A8Srgb"));
    AU_TRY_DISCARD(expect(get_format_byte_size(Format::R32G32B32A32Float) == 16, "R32G32B32A32Float"));
    AU_TRY_DISCARD(expect(get_format_byte_size(Format::Bc1RgbUnormBlock) == 0, "a block format has no texel size"));
    AU_TRY_DISCARD(expect(get_compressed_format_block_size(Format::Bc1RgbUnormBlock) == 8, "Bc1"));
    AU_TRY_DISCARD(expect(get_compressed_format_block_size(Format::Bc3UnormBlock) == 16, "Bc3"));
    AU_TRY_DISCARD(expect(get_compressed_format_block_size(Format::R8Unorm) == 0, "R8Unorm has no blocks"));
    AU_TRY_DISCARD(expect(is_depth_format(Format::D32Sfloat), "D32Sfloat"));
    return expect(!is_depth_format(Format::R32Float), "R32Float is no depth format");
  }

  auto test_device() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    AU_TRY_DISCARD(
        expect(screen.device().screen_size() == Size{SIZE, SIZE}, "the size is not the one that was asked for"));
    AU_TRY_DISCARD(expect(screen.device().screen_format() == Format::R8G8B8A8Unorm, "the format"));
    return expect(screen.device().frame_count() >= 2, "fewer than two images");
  }

  auto draw_plain(Screen &screen, const char *fragment) -> Result<void>
  {
    const auto pipeline = AU_TRY(screen.pipeline(FULL_SCREEN, fragment, plain()));
    AU_TRY_DISCARD(screen.draw([&](Commands &commands) {
      commands.bind_pipeline(pipeline);
      commands.draw(3);
    }));
    return screen.read();
  }

  // The middle of what a fragment shader makes.
  auto picture_of(Screen &screen, const char *fragment) -> Result<Pixel>
  {
    AU_TRY_DISCARD(draw_plain(screen, fragment));
    return screen.at(0.5f, 0.5f);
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
    Device &device = screen.device();
    const u32 values[] = {1, 2, 3, 4};
    const u32 zeros[4]{};
    const auto from = AU_TRY(screen.buffer_with(BufferUsage::TransferSrc, values));
    const auto to = AU_TRY(screen.buffer_with(BufferUsage::TransferDst, zeros));

    // The two in the middle move one place to the right.
    AU_TRY_DISCARD(device.execute([&](Commands &commands) { commands.copy_buffer(from, to, 8, 4, 8); }));

    u32 got[4]{};
    const auto out = writable_bytes_of(got);
    AU_TRY_DISCARD(device.read_buffer_into(to, out));
    AU_TRY_DISCARD(expect(got[0] == 0 && got[1] == 0 && got[2] == 2 && got[3] == 3, "the copy is wrong"));

    // A part of it.
    AU_TRY_DISCARD(device.write_buffer(to, bytes_of(u32{7}), 4));
    AU_TRY_DISCARD(device.read_buffer_into(to, out));
    AU_TRY_DISCARD(expect(got[0] == 0 && got[1] == 7 && got[2] == 2 && got[3] == 3, "the write is wrong"));

    u32 one = 0;
    AU_TRY_DISCARD(device.read_buffer_into(to, writable_bytes_of(one), 4));
    return expect(one == 7, "reading a single number is wrong");
  }

  auto test_clear() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    AU_TRY_DISCARD(screen.draw([](Commands &) {}));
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
    const auto buffer = AU_TRY(screen.buffer_with(BufferUsage::Vertex, vertices));
    const auto pipeline = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, with_vertices(plain())));
    AU_TRY_DISCARD(screen.draw([&](Commands &commands) {
      commands.bind_pipeline(pipeline);
      commands.bind_vertex_buffer(0, buffer);
      commands.draw(3);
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
    const auto vertex_buffer = AU_TRY(screen.buffer_with(BufferUsage::Vertex, vertices));
    const auto small_buffer = AU_TRY(screen.buffer_with(BufferUsage::Index, small));
    const auto large_buffer = AU_TRY(screen.buffer_with(BufferUsage::Index, large));
    const auto pipeline = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, with_vertices(plain())));

    for (const bool is_large : {false, true})
    {
      AU_TRY_DISCARD(screen.draw([&](Commands &commands) {
        commands.bind_pipeline(pipeline);
        commands.bind_vertex_buffer(0, vertex_buffer);
        commands.bind_index_buffer(is_large ? large_buffer : small_buffer, is_large ? IndexType::U32 : IndexType::U16,
                                   is_large ? 4 : 2);
        commands.draw_indexed(6, 1, 1, 4, 0);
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
    const PushConstantRange range{.offset = 0, .size = sizeof(f32), .stages = ShaderStage::Vertex};
    auto desc = plain();
    desc.primitive_type = PrimitiveType::TriangleStrip;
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
    AU_TRY_DISCARD(screen.draw([&](Commands &commands) {
      commands.bind_pipeline(pipeline);
      commands.push_constants(width);
      commands.draw(4, 2, 0, 1);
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
    const auto index_buffer = AU_TRY(screen.buffer_with(BufferUsage::Index, indices));
    const auto plain_buffer = AU_TRY(screen.buffer_with(BufferUsage::Indirect, plain_draw));
    const auto indexed_buffer = AU_TRY(screen.buffer_with(BufferUsage::Indirect, indexed_draw));

    for (const bool is_indexed : {false, true})
    {
      AU_TRY_DISCARD(screen.draw([&](Commands &commands) {
        commands.bind_pipeline(pipeline);
        commands.push_constants(width);
        if (is_indexed)
        {
          commands.bind_index_buffer(index_buffer, IndexType::U32);
          commands.draw_indexed_indirect(indexed_buffer, 0, 1, sizeof(indexed_draw));
        }
        else
          commands.draw_indirect(plain_buffer, 0, 1, sizeof(plain_draw));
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
    const auto near_buffer = AU_TRY(screen.buffer_with(BufferUsage::Vertex, near_quad));
    const auto far_buffer = AU_TRY(screen.buffer_with(BufferUsage::Vertex, far_quad));
    auto desc = with_vertices(plain());
    desc.has_depth_test = true;
    const auto pipeline = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, desc));

    for (const bool near_first : {false, true})
    {
      AU_TRY_DISCARD(screen.draw(
          [&](Commands &commands) {
            commands.bind_pipeline(pipeline);
            for (const auto buffer : {near_first ? near_buffer : far_buffer, near_first ? far_buffer : near_buffer})
            {
              commands.bind_vertex_buffer(0, buffer);
              commands.draw(6);
            }
          },
          true));
      AU_TRY_DISCARD(screen.read());
      AU_TRY_DISCARD(expect_pixel(screen.at(0.5f, 0.5f), GREEN, near_first ? "near one first" : "near one last"));
    }

    // One without a test draws over a near one in the same pass, and leaves the depth as it was.
    desc.has_depth_test = false;
    desc.depth_format = screen.device().screen_depth_format();
    const auto untested = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, desc));
    const auto middle_buffer = AU_TRY(screen.buffer_with(BufferUsage::Vertex, quad(0.5f, 0, 0, 1, 1)));
    for (const bool is_covered : {false, true})
    {
      AU_TRY_DISCARD(screen.draw(
          [&](Commands &commands) {
            const auto draw_quad = [&](Pipeline with, Buffer vertices) {
              commands.bind_pipeline(with);
              commands.bind_vertex_buffer(0, vertices);
              commands.draw(6);
            };
            draw_quad(pipeline, is_covered ? far_buffer : near_buffer);
            draw_quad(untested, is_covered ? near_buffer : far_buffer);
            if (is_covered)
              draw_quad(pipeline, middle_buffer);
          },
          true));
      AU_TRY_DISCARD(screen.read());
      AU_TRY_DISCARD(expect_pixel(screen.at(0.5f, 0.5f), is_covered ? BLUE : RED,
                                  is_covered ? "it wrote no depth" : "it was not tested"));
    }
    return {};
  }

  auto test_blend() -> Result<void>
  {
    struct Case
    {
      BlendMode mode;
      Pixel wanted;
    };

    // (0.5, 0, 0.25, 0.5) over (0.5, 0.5, 0, 1)
    const Case cases[] = {
        {BlendMode::Opaque, {128, 0, 64, 128}},         {BlendMode::Alpha, {128, 64, 32, 255}},
        {BlendMode::Premultiplied, {191, 64, 64, 255}}, {BlendMode::Additive, {255, 128, 64, 255}},
        {BlendMode::Multiply, {64, 0, 0, 128}},         {BlendMode::Modulate, {64, 0, 0, 128}},
    };
    auto screen = AU_TRY(Screen::create());
    const auto below = quad(0, 0.5f, 0.5f, 0, 1);
    const auto above = quad(0, 0.5f, 0, 0.25f, 0.5f);
    const auto below_buffer = AU_TRY(screen.buffer_with(BufferUsage::Vertex, below));
    const auto above_buffer = AU_TRY(screen.buffer_with(BufferUsage::Vertex, above));
    const auto base = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, with_vertices(plain())));
    for (const Case &c : cases)
    {
      auto desc = with_vertices(plain());
      desc.blend_mode = c.mode;
      const auto pipeline = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, desc));
      AU_TRY_DISCARD(screen.draw([&](Commands &commands) {
        commands.bind_pipeline(base);
        commands.bind_vertex_buffer(0, below_buffer);
        commands.draw(6);
        commands.bind_pipeline(pipeline);
        commands.bind_vertex_buffer(0, above_buffer);
        commands.draw(6);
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
    const auto image = AU_TRY(screen.device().create_image({.width = 2, .height = 2, .format = Format::R8G8B8A8Unorm}));
    const auto texels = layers_of({RED, GREEN, BLUE, WHITE}, 1);
    AU_TRY_DISCARD(screen.device().upload_image(image, bytes_of(texels)));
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
    const auto image = AU_TRY(
        utils::create_image_from_rgba(screen.device(), 4, 4, bytes_of(texels), {.format = Format::R8G8B8A8Unorm}));
    const auto shown = show_image(screen, image, R"(#version 460
layout(set = 0, binding = 0) uniform sampler2D image;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main() { result = textureLod(image, uv, uv.x < 0.5 ? 0.0 : 2.0); })");
    screen.device().destroy_image(image);
    AU_TRY_DISCARD(shown);
    AU_TRY_DISCARD(expect_pixel(screen.at(0.2f, 0.2f), RED, "level 0"));
    return expect_pixel(screen.at(0.8f, 0.2f), {128, 0, 128, 255}, "level 2");
  }

  auto test_cube_image() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    const auto image =
        AU_TRY(screen.device().create_image({.width = 2, .height = 2, .layer_count = 6, .type = ImageType::Cube}));
    const auto texels = layers_of({RED, GREEN, BLUE, WHITE, BLACK, RED}, 4);
    AU_TRY_DISCARD(screen.device().upload_image(image, bytes_of(texels)));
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
    const auto image =
        AU_TRY(screen.device().create_image({.width = 2, .height = 2, .layer_count = 6, .type = ImageType::Array2D}));
    const auto texels = layers_of({RED, GREEN, BLUE, WHITE, BLACK, RED}, 4);
    AU_TRY_DISCARD(screen.device().upload_image(image, bytes_of(texels)));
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
    const auto image = AU_TRY(screen.device().create_image(
        {.width = 2, .height = 2, .depth = 2, .format = Format::R8G8B8A8Unorm, .type = ImageType::Image3D}));
    const auto texels = layers_of({RED, BLUE}, 4);
    AU_TRY_DISCARD(screen.device().upload_image(image, bytes_of(texels)));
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
    return screen.device().create_image({.width = SIZE,
                                         .height = SIZE,
                                         .format = Format::R8G8B8A8Unorm,
                                         .usage = ImageUsage::ColorTarget | ImageUsage::Sampled});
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
    const auto layout = AU_TRY(screen.device().create_binding_layout(span_from(entries)));
    const auto table = AU_TRY(screen.table(layout));
    const auto sampler = AU_TRY(screen.sampler());
    AU_TRY_DISCARD(screen.device().update_descriptor_table(
        table, span_from({DescriptorUpdate{.binding = 0, .image = left, .sampler = sampler},
                          DescriptorUpdate{.binding = 1, .image = right, .sampler = sampler}})));

    const Format formats[] = {Format::R8G8B8A8Unorm, Format::R8G8B8A8Unorm};
    auto write_desc = plain();
    write_desc.color_formats = Span<const Format>(formats);
    const auto write = AU_TRY(screen.pipeline(FULL_SCREEN, R"(#version 460
layout(location = 0) out vec4 first;
layout(location = 1) out vec4 second;
void main() { first = vec4(1, 0, 0, 1); second = vec4(0, 1, 0, 1); })",
                                              write_desc));
    auto show_desc = plain();
    show_desc.binding_layouts = Span<const BindingLayout>(&layout, 1);
    const auto show = AU_TRY(screen.pipeline(FULL_SCREEN, SHOW_TWO, show_desc));

    AU_TRY_DISCARD(screen.draw(
        [&](Commands &commands) {
          commands.bind_pipeline(show);
          commands.bind_descriptor_table(0, table);
          commands.draw(3);
        },
        false,
        [&](Commands &commands) {
          const auto move = [&](ResourceState from, ResourceState to) {
            commands.barrier(span_from({ImageBarrier{.image = left, .before = from, .after = to},
                                        ImageBarrier{.image = right, .before = from, .after = to}}));
          };
          move(ResourceState::Undefined, ResourceState::ColorTarget);
          const ColorAttachment targets[] = {ColorAttachment{.image = left, .is_cleared = true, .is_stored = true},
                                             ColorAttachment{.image = right, .is_cleared = true, .is_stored = true}};
          commands.begin_render_pass({.colors = Span<const ColorAttachment>(targets)});
          commands.bind_pipeline(write);
          commands.draw(3);
          commands.end_render_pass();
          move(ResourceState::ColorTarget, ResourceState::GeneralRead);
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
    const auto depth = AU_TRY(screen.device().create_image(
        {.width = SIZE, .height = SIZE, .format = Format::D32Sfloat, .usage = ImageUsage::DepthTarget}));
    const auto near_quad = quad(0.2f, 0, 0, 1, 1);
    const auto far_quad = quad(0.8f, 1, 0, 0, 1);
    const auto near_buffer = AU_TRY(screen.buffer_with(BufferUsage::Vertex, near_quad));
    const auto far_buffer = AU_TRY(screen.buffer_with(BufferUsage::Vertex, far_quad));

    const Format format = Format::R8G8B8A8Unorm;
    auto desc = with_vertices(plain());
    desc.has_depth_test = true;
    desc.color_formats = Span<const Format>(&format, 1);
    desc.depth_format = Format::D32Sfloat;
    const auto pipeline = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, desc));

    AU_TRY_DISCARD(screen.device().execute([&](Commands &commands) {
      commands.barrier(span_from(
          {ImageBarrier{.image = color, .before = ResourceState::Undefined, .after = ResourceState::ColorTarget},
           ImageBarrier{.image = depth, .before = ResourceState::Undefined, .after = ResourceState::DepthTarget}}));
      const DepthAttachment depth_attachment{.image = depth, .clear_depth = 1.0f, .is_cleared = true};
      const ColorAttachment targets[] = {ColorAttachment{.image = color, .is_cleared = true, .is_stored = true}};
      commands.begin_render_pass({.colors = Span<const ColorAttachment>(targets), .depth = depth_attachment});
      commands.bind_pipeline(pipeline);
      for (const auto buffer : {near_buffer, far_buffer})
      {
        commands.bind_vertex_buffer(0, buffer);
        commands.draw(6);
      }
      commands.end_render_pass();
      const ImageBarrier to_shader{
          .image = color, .before = ResourceState::ColorTarget, .after = ResourceState::GeneralRead};
      commands.barrier(span_of(to_shader));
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
    const auto buffer = AU_TRY(screen.buffer(BufferUsage::FrameBoundUniform, 16));
    const BindingLayoutEntry entry{
        .binding = 0, .count = 1, .stages = ShaderStage::Fragment, .type = BindingType::UniformBuffer};
    const auto layout = AU_TRY(screen.device().create_binding_layout(span_of(entry)));
    const auto table = AU_TRY(screen.table(layout, true));
    AU_TRY_DISCARD(
        screen.device().update_descriptor_table(table, span_from({DescriptorUpdate{.binding = 0, .buffer = buffer}})));
    auto desc = plain();
    desc.binding_layouts = Span<const BindingLayout>(&layout, 1);
    const auto pipeline = AU_TRY(screen.pipeline(FULL_SCREEN, SHOW_UNIFORM, desc));

    for (u32 i = 0; i < 7; ++i)
    {
      const f32 color[] = {static_cast<f32>(i) / 8, 0, 1, 1};
      Result<void> written;
      AU_TRY_DISCARD(screen.draw([&](Commands &commands) {
        written = screen.device().write_buffer(buffer, bytes_of(color));
        commands.bind_pipeline(pipeline);
        commands.bind_descriptor_table(0, table);
        commands.draw(3);
      }));
      AU_TRY_DISCARD(written);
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
    const auto buffer = AU_TRY(screen.buffer_with(BufferUsage::DynamicOffsetUniform, values));
    const BindingLayoutEntry entry{
        .binding = 0, .count = 1, .stages = ShaderStage::Fragment, .type = BindingType::DynamicUniformBuffer};
    const auto layout = AU_TRY(screen.device().create_binding_layout(span_of(entry)));
    const auto table = AU_TRY(screen.table(layout));
    AU_TRY_DISCARD(screen.device().update_descriptor_table(
        table, span_from({DescriptorUpdate{.binding = 0, .buffer = buffer, .buffer_range = 16}})));
    auto desc = plain();
    desc.binding_layouts = Span<const BindingLayout>(&layout, 1);
    const auto pipeline = AU_TRY(screen.pipeline(FULL_SCREEN, SHOW_UNIFORM, desc));
    AU_TRY_DISCARD(screen.draw([&](Commands &commands) {
      commands.bind_pipeline(pipeline);
      commands.bind_descriptor_table(0, table, span_from({0u}));
      commands.draw(3);
      commands.bind_descriptor_table(0, table, span_from({256u}));
      commands.set_scissor(SIZE / 2, 0, SIZE / 2, SIZE);
      commands.draw(3);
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
    const auto layout = AU_TRY(screen.device().create_binding_layout(span_of(entry)));
    const auto table = AU_TRY(screen.table(layout));
    const auto sampler = AU_TRY(screen.sampler());
    const auto put = [&](u32 index, const Pixel &color) -> Result<void> {
      const auto image =
          AU_TRY(screen.device().create_image({.width = 1, .height = 1, .format = Format::R8G8B8A8Unorm}));
      AU_TRY_DISCARD(screen.device().upload_image(image, bytes_of(color)));
      AU_TRY_DISCARD(screen.device().update_descriptor_table(
          table,
          span_from({DescriptorUpdate{.binding = 0, .array_element = index, .image = image, .sampler = sampler}})));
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
    AU_TRY_DISCARD(screen.draw([&](Commands &commands) {
      commands.bind_pipeline(pipeline);
      commands.bind_descriptor_table(0, table);
      added = put(40, GREEN);
      commands.draw(3);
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
    const auto buffer = AU_TRY(screen.buffer_with(BufferUsage::StaticStorage, values));
    const BindingLayoutEntry entry{
        .binding = 0, .count = 1, .stages = ShaderStage::Compute, .type = BindingType::StorageBuffer};
    const auto layout = AU_TRY(screen.device().create_binding_layout(span_of(entry)));
    const auto table = AU_TRY(screen.table(layout));
    AU_TRY_DISCARD(
        screen.device().update_descriptor_table(table, span_from({DescriptorUpdate{.binding = 0, .buffer = buffer}})));
    const PushConstantRange range{.offset = 0, .size = 8, .stages = ShaderStage::Compute};
    const auto pipeline = AU_TRY(
        screen.compute(R"(#version 460
layout(local_size_x = 64) in;
layout(set = 0, binding = 0) buffer Values { uint values[]; };
layout(push_constant) uniform Push { uint count; uint factor; };
void main()
{
  if (gl_GlobalInvocationID.x < count)
    values[gl_GlobalInvocationID.x] = values[gl_GlobalInvocationID.x] * factor + 1;
})",
                       ComputePipelineOptions{.binding_layouts = Span<const BindingLayout>(&layout, 1),
                                              .push_constant_ranges = Span<const PushConstantRange>(&range, 1)}));
    const u32 push[] = {COUNT, 3};
    AU_TRY_DISCARD(screen.device().execute([&](Commands &commands) {
      commands.bind_pipeline(pipeline);
      commands.bind_descriptor_table(0, table);
      commands.push_constants(bytes_of(push));
      commands.dispatch((COUNT + 63) / 64, 1, 1);
      // The second run must see what the first one wrote.
      commands.barrier(span_from({BufferBarrier{
          .buffer = buffer, .before = ResourceState::GeneralWrite, .after = ResourceState::GeneralWrite}}));
      commands.dispatch((COUNT + 63) / 64, 1, 1);
    }));
    AU_TRY_DISCARD(screen.device().read_buffer_into(buffer, writable_bytes_of(values)));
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
      AU_TRY_DISCARD(screen.device().resize(size, size));
      AU_TRY_DISCARD(expect(screen.device().screen_size() == Size{size, size}, "the new size is not there"));
      AU_TRY_DISCARD(screen.draw([&](Commands &commands) {
        commands.bind_pipeline(pipeline);
        commands.draw(3);
      }));
      AU_TRY_DISCARD(screen.read());
      AU_TRY_DISCARD(expect_pixel(screen.at(0.99f, 0.99f), GREEN, String::format("the last pixel at size {}", size)));
    }
    return {};
  }

  // Each of these must fail with the right status, and leave the device usable.
  auto test_errors() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    Device &device = screen.device();
    const auto expect_error = [](const auto &result, Status status, StringView what) -> Result<void> {
      if (result.is_ok())
        return fail("{}: there was no error", what);
      if (result.unwrap_err().status() != status)
        return fail("{}: the error is {}", what, result.unwrap_err().describe());
      return {};
    };

    AU_TRY_DISCARD(expect_error(Device::create({.width = 0}), Status::InvalidArgument, "a screen without a width"));
    Vec<u8> picture(static_cast<usize>(SIZE) * SIZE * 4);
    AU_TRY_DISCARD(expect_error(device.read_screen_into(Span<u8>(picture.data(), picture.size())), Status::InvalidState,
                                "a picture before the first frame"));
    AU_TRY_DISCARD(screen.draw([](Commands &) {}));
    AU_TRY_DISCARD(expect(device.read_screen_into(Span<u8>(picture.data(), 16)).is_err(), "a picture in 16 bytes"));

    AU_TRY_DISCARD(expect_error(utils::create_shader_from_glsl(device, "nonsense", ShaderStage::Vertex),
                                Status::ParseError, "nonsense as a shader"));
    AU_TRY_DISCARD(expect(device.create_shader_from_wgsl("", ShaderStage::Vertex).is_err(), "Vulkan took WGSL"));
    AU_TRY_DISCARD(
        expect_error(utils::load_image(device, "/no/such/file.png"), Status::IoError, "a file that is not there"));

    AU_TRY_DISCARD(expect_error(device.create_image({.layer_count = 5, .type = ImageType::Cube}),
                                Status::InvalidArgument, "a cube with five sides"));
    AU_TRY_DISCARD(
        expect_error(device.create_image({.layer_count = 2}), Status::InvalidArgument, "a 2D image with two layers"));
    AU_TRY_DISCARD(expect_error(device.create_image({.width = 4, .height = 4, .mip_level_count = 4}),
                                Status::InvalidArgument, "more mip levels than there are"));
    const auto image = AU_TRY(device.create_image({.width = 2, .height = 2}));
    AU_TRY_DISCARD(expect_error(device.upload_image(image, Span<const u8>(picture.data(), 15)), Status::InvalidArgument,
                                "an upload that is too short"));

    AU_TRY_DISCARD(expect_error(device.create_buffer({}), Status::InvalidArgument, "a buffer without a size"));
    const auto buffer = AU_TRY(screen.buffer(BufferUsage::Vertex, 16));
    AU_TRY_DISCARD(expect_error(device.write_buffer(buffer, bytes_of(u32{1}), 13), Status::InvalidArgument,
                                "a write over the end"));
    AU_TRY_DISCARD(expect_error(device.write_buffer(buffer, bytes_of(u32{1}), ~u64{0}), Status::InvalidArgument,
                                "a write far away"));
    const auto frame_bound = AU_TRY(screen.buffer(BufferUsage::FrameBoundUniform, 16));
    AU_TRY_DISCARD(expect_error(device.write_buffer(frame_bound, bytes_of(u32{1})), Status::InvalidState,
                                "a frame-bound write without a frame"));

    const BindingLayoutEntry entry{};
    const auto layout = AU_TRY(device.create_binding_layout(span_of(entry)));
    const auto table = AU_TRY(screen.table(layout));
    const auto update = [&](DescriptorUpdate change) { return device.update_descriptor_table(table, span_of(change)); };
    AU_TRY_DISCARD(expect_error(update({.binding = 1, .buffer = buffer}), Status::InvalidArgument, "no such binding"));
    AU_TRY_DISCARD(expect_error(update({.array_element = 1, .buffer = buffer}), Status::InvalidArgument, "no element"));
    AU_TRY_DISCARD(expect_error(update({.image = image}), Status::InvalidArgument, "an image for a buffer"));
    AU_TRY_DISCARD(expect_error(update({.buffer = frame_bound}), Status::InvalidArgument, "a frame-bound buffer"));
    AU_TRY_DISCARD(expect_error(device.create_graphics_pipeline({}), Status::InvalidArgument, "no shaders"));

    // One frame at a time, and no resize in it.
    {
      auto frame = AU_TRY(device.begin_frame());
      AU_TRY_DISCARD(expect_error(device.begin_frame(), Status::InvalidState, "two frames"));
      AU_TRY_DISCARD(expect_error(device.resize(8, 8), Status::InvalidState, "a resize in a frame"));
      AU_TRY_DISCARD(expect(frame.has_value(), "there is no frame"));
      AU_TRY_DISCARD(std::move(*frame).end());
    }
    const Pixel pixel = AU_TRY(picture_of(screen, ALL_RED));
    return expect_pixel(pixel, RED, "after all the errors");
  }

  // The first mistake comes out at the end, and the next frame is fine.
  auto test_recording_errors() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    Device &device = screen.device();
    const auto pipeline = AU_TRY(screen.pipeline(FULL_SCREEN, ALL_GREEN, plain()));
    const auto vertex_buffer = AU_TRY(screen.buffer(BufferUsage::Vertex, 16));
    const auto old_buffer = AU_TRY(screen.buffer(BufferUsage::Vertex, 16));
    device.destroy_buffer(old_buffer);

    struct AU_LIFETIME(a) Case
    {
      const char *AU_IN(a) name;
      Status status;
      std::function<void(Commands &)> record;
    };

    const Case cases[] = {
        {"no pipeline", Status::InvalidState, [](Commands &commands) { commands.draw(3); }},
        {"an old pipeline", Status::InvalidArgument, [](Commands &commands) { commands.bind_pipeline({}); }},
        {"an old buffer", Status::NotFound,
         [&](Commands &commands) {
           commands.bind_pipeline(pipeline);
           commands.bind_vertex_buffer(0, old_buffer);
           // Ignored, although it is right.
           commands.draw(3);
         }},
        {"the wrong usage", Status::InvalidArgument,
         [&](Commands &commands) {
           commands.bind_pipeline(pipeline);
           commands.bind_index_buffer(vertex_buffer, IndexType::U16);
         }},
        {"no index buffer", Status::InvalidState,
         [&](Commands &commands) {
           commands.bind_pipeline(pipeline);
           commands.draw_indexed(3);
         }},
        {"push constants", Status::InvalidArgument,
         [&](Commands &commands) {
           commands.bind_pipeline(pipeline);
           commands.push_constants(1.0f);
         }},
        {"no such set", Status::InvalidArgument,
         [&](Commands &commands) {
           const BindingLayoutEntry entry{};
           const auto layout = device.create_binding_layout(span_of(entry));
           const auto table = device.create_descriptor_table(layout.unwrap());
           commands.bind_pipeline(pipeline);
           commands.bind_descriptor_table(0, table.unwrap());
         }},
        {"a pass in a pass", Status::InvalidState, [](Commands &commands) { commands.begin_render_pass({}); }},
        {"a dispatch in a pass", Status::InvalidState, [](Commands &commands) { commands.dispatch(1); }},
        {"a copy in a pass", Status::InvalidState,
         [&](Commands &commands) { commands.copy_buffer(vertex_buffer, vertex_buffer, 4); }},
    };
    for (const Case &c : cases)
    {
      const auto drawn = screen.draw(c.record);
      if (drawn.is_ok())
        return fail("{}: there was no error", c.name);
      if (drawn.unwrap_err().status() != c.status)
        return fail("{}: the error is {}", c.name, drawn.unwrap_err().describe());
    }

    const auto nothing = device.execute([](Commands &commands) { commands.end_render_pass(); });
    AU_TRY_DISCARD(expect(nothing.is_err(), "a pass ended that never began"));
    // Without end(), a frame ends itself.
    {
      auto frame = AU_TRY(device.begin_frame());
      AU_TRY_DISCARD(expect(frame.has_value(), "there is no frame"));
    }
    const Pixel pixel = AU_TRY(picture_of(screen, ALL_RED));
    return expect_pixel(pixel, RED, "after all the errors");
  }

  // Things are destroyed while the GPU uses them, and their ids stay old when their places are used again.
  auto test_lifetimes() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    Device &device = screen.device();
    const auto green = quad(0, 0, 1, 0, 1);
    const auto pipeline = AU_TRY(screen.pipeline(VERTEX_COLOR, SHOW_COLOR, with_vertices(plain())));

    Vec<Buffer> old;
    for (u32 i = 0; i < 20; ++i)
    {
      const auto buffer = AU_TRY(screen.buffer_with(BufferUsage::Vertex, green));
      AU_TRY_DISCARD(screen.draw([&](Commands &commands) {
        commands.bind_pipeline(pipeline);
        commands.bind_vertex_buffer(0, buffer);
        commands.draw(6);
        device.destroy_buffer(buffer);
      }));
      for (const Buffer earlier : old)
        AU_TRY_DISCARD(expect(earlier != buffer, "an id was used twice"));
      old.push_back(buffer);
    }
    AU_TRY_DISCARD(screen.read());
    AU_TRY_DISCARD(expect_pixel(screen.at(0.5f, 0.5f), GREEN, "destroyed in the frame that draws it"));
    for (const Buffer buffer : old)
    {
      AU_TRY_DISCARD(expect(!device.destroy_buffer(buffer), "a buffer was destroyed twice"));
      AU_TRY_DISCARD(expect(device.write_buffer(buffer, bytes_of(u32{1})).is_err(), "an old buffer was written"));
    }
    AU_TRY_DISCARD(expect(!device.destroy_image({}), "no image was destroyed"));

    // A table still says what is missing, and works again after an update. Its layout can go before it.
    const BindingLayoutEntry entry{};
    const auto layout = AU_TRY(device.create_binding_layout(span_of(entry)));
    const auto table = AU_TRY(screen.table(layout));
    auto options = plain();
    options.binding_layouts = span_of(layout);
    const auto show = AU_TRY(screen.pipeline(FULL_SCREEN, SHOW_UNIFORM, options));
    device.destroy_binding_layout(layout);
    const auto show_table = [&] {
      return screen.draw([&](Commands &commands) {
        commands.bind_pipeline(show);
        commands.bind_descriptor_table(0, table);
        commands.draw(3);
      });
    };
    const auto put = [&](const Pixel &color) -> Result<Buffer> {
      const f32 values[] = {color[0] / 255.0f, color[1] / 255.0f, color[2] / 255.0f, 1};
      const auto buffer = AU_TRY(screen.buffer_with(BufferUsage::StaticUniform, values));
      const DescriptorUpdate update{.buffer = buffer};
      AU_TRY_DISCARD(device.update_descriptor_table(table, span_of(update)));
      return buffer;
    };
    AU_TRY_DISCARD(expect(show_table().is_err(), "an empty table was used"));
    const auto first = AU_TRY(put(RED));
    AU_TRY_DISCARD(show_table());
    device.destroy_buffer(first);
    AU_TRY_DISCARD(expect(show_table().is_err(), "a table with a destroyed buffer was used"));
    device.wait_idle();
    AU_TRY_DISCARD(put(BLUE));
    AU_TRY_DISCARD(show_table());
    AU_TRY_DISCARD(screen.read());
    AU_TRY_DISCARD(expect_pixel(screen.at(0.5f, 0.5f), BLUE, "the new buffer"));

    // A frame keeps the device that it came from.
    const auto begin_and_leave = []() -> Result<Option<Frame>> {
      auto other = AU_TRY(Device::create({.width = 8, .height = 8}));
      return other.begin_frame();
    };
    auto last = AU_TRY(begin_and_leave());
    AU_TRY_DISCARD(expect(last.has_value(), "there is no frame"));
    return std::move(*last).end();
  }

  auto test_utils() -> Result<void>
  {
    auto screen = AU_TRY(Screen::create());
    Device &device = screen.device();
    // The second is larger than the first staging buffer, so that it has to grow.
    for (const u32 count : {10u, 50'000u})
    {
      Vec<u32> values(count);
      for (u32 i = 0; i < count; ++i)
        values[i] = i;
      const u64 size = values.size() * sizeof(u32);
      const auto local =
          AU_TRY(device.create_buffer({.size = size, .usage = BufferUsage::TransferSrc, .data = bytes_of(values)}));
      const auto back = AU_TRY(screen.buffer(BufferUsage::TransferDst, size));
      AU_TRY_DISCARD(device.execute([&](Commands &commands) { commands.copy_buffer(local, back, size); }));
      Vec<u32> got(count);
      AU_TRY_DISCARD(device.read_buffer_into(back, writable_bytes_of(got)));
      AU_TRY_DISCARD(expect(got == values, "the data did not arrive"));
    }

    const auto checkerboard = AU_TRY(utils::create_checkerboard_image(device));
    AU_TRY_DISCARD(show_image(screen, checkerboard, R"(#version 460
layout(set = 0, binding = 0) uniform sampler2D image;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 result;
void main() { result = texture(image, uv); })"));
    AU_TRY_DISCARD(expect_pixel(screen.at(0.05f, 0.05f), {255, 0, 255, 255}, "first tile"));
    return expect_pixel(screen.at(0.15f, 0.05f), WHITE, "second tile");
  }

  struct AU_LIFETIME(a) Test
  {
    const char *AU_IN(a) name;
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
      {"recording-errors", test_recording_errors},
      {"lifetimes", test_lifetimes},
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
