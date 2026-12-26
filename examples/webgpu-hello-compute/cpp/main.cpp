// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

#include <auxid/macros.hpp>

#include <utility>

#include <emscripten.h>

import auxid;
import iaghi;

using namespace au;
using namespace iaghi;

namespace
{
  constexpr const char *SHADER = R"wgsl(
struct Params {
  num_elements: u32,
  scale: f32,
  _pad0: u32,
  _pad1: u32,
};

@group(0) @binding(0) var<uniform> params: Params;
@group(0) @binding(1) var<storage, read> input_buf: array<f32>;
@group(0) @binding(2) var<storage, read_write> output_buf: array<f32>;

@compute @workgroup_size(64)
fn cs_main(@builtin(global_invocation_id) gid: vec3<u32>) {
  let idx = gid.x;
  if (idx >= params.num_elements) {
    return;
  }
  output_buf[idx] = input_buf[idx] * params.scale;
}
)wgsl";

  // Like Params in the shader.
  struct Params
  {
    u32 count;
    f32 scale;
    u32 padding[2];
  };

  String g_status_text;

  auto run() -> Result<String>
  {
    // Waiting for the GPU works on the web when it is linked with -sASYNCIFY or -sJSPI.
    auto device = AU_TRY(Device::create({.app_name = "WebGPU hello compute", .has_validation = true}));

    constexpr Params PARAMS{.count = 1024, .scale = 2.0f, .padding = {}};
    Vec<f32> values(PARAMS.count);
    for (u32 i = 0; i < PARAMS.count; ++i)
      values[i] = static_cast<f32>(i);

    const auto params = AU_TRY(device.create_buffer({
        .size = sizeof(Params),
        .usage = BufferUsage::StaticUniform,
        .data = bytes_of(PARAMS),
        .name = "params",
    }));
    const auto source = AU_TRY(device.create_buffer({
        .size = PARAMS.count * sizeof(f32),
        .usage = BufferUsage::StaticStorage,
        .data = bytes_of(values),
        .name = "source",
    }));
    const auto result = AU_TRY(device.create_buffer({
        .size = PARAMS.count * sizeof(f32),
        .usage = BufferUsage::StaticStorage,
        .is_cpu_visible = true,
        .name = "result",
    }));

    const BindingLayoutEntry entries[] = {
        {.binding = 0, .stages = ShaderStage::Compute, .type = BindingType::UniformBuffer},
        {.binding = 1, .stages = ShaderStage::Compute, .type = BindingType::StorageBuffer, .is_read_only = true},
        {.binding = 2, .stages = ShaderStage::Compute, .type = BindingType::StorageBuffer},
    };
    const auto layout = AU_TRY(device.create_binding_layout(entries));
    const auto table = AU_TRY(device.create_descriptor_table(layout));
    const DescriptorUpdate updates[] = {
        {.binding = 0, .buffer = params},
        {.binding = 1, .buffer = source},
        {.binding = 2, .buffer = result},
    };
    AU_TRY_DISCARD(device.update_descriptor_table(table, updates));

    const auto shader = AU_TRY(device.create_shader_from_wgsl(SHADER, ShaderStage::Compute, "cs_main"));
    const BindingLayout layouts[] = {layout};
    const auto pipeline =
        AU_TRY(device.create_compute_pipeline({.compute_shader = shader, .binding_layouts = layouts}));

    AU_TRY_DISCARD(device.execute([&](Commands &commands) {
      commands.bind_pipeline(pipeline);
      commands.bind_descriptor_table(0, table);
      commands.dispatch((PARAMS.count + 63) / 64);
    }));

    Vec<f32> scaled(PARAMS.count);
    AU_TRY_DISCARD(device.read_buffer_into(result, writable_bytes_of(scaled)));
    for (u32 i = 0; i < PARAMS.count; ++i)
    {
      if (scaled[i] != values[i] * PARAMS.scale)
        return fail("{} * {} is not {}", values[i], PARAMS.scale, scaled[i]);
    }
    return String::format("PASS: {}/{} elements verified on WebGPU compute (the last is {})", PARAMS.count,
                          PARAMS.count, scaled[PARAMS.count - 1]);
  }
} // namespace

extern "C"
{
  EMSCRIPTEN_KEEPALIVE auto iaghi_compute_run() -> const char *
  {
    auto result = run();
    if (result.is_ok())
      g_status_text = std::move(result.unwrap());
    else
      g_status_text = String::format("ERROR: {}", result.unwrap_err().describe());
    auxid::get_thread_logger().info("{}", g_status_text);
    return g_status_text.c_str();
  }
}

auto main() -> int
{
  auxid::initialize_main_thread();
  return 0;
}
