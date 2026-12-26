// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

#include <auxid/macros.hpp>

import auxid;
import iaghi;
import iaghi.utils;

using namespace au;
using namespace iaghi;

namespace
{
  constexpr const char *SHADER = R"(
#version 460
layout(local_size_x = 256) in;

layout(set = 0, binding = 0) readonly buffer Input { float data[]; } source;
layout(set = 0, binding = 1) writeonly buffer Output { float data[]; } result;

layout(push_constant) uniform Constants { uint count; };

void main()
{
    uint index = gl_GlobalInvocationID.x;
    if (index < count)
        result.data[index] = source.data[index] * 2.0;
}
)";

  auto run() -> Result<void>
  {
    auto device = AU_TRY(Device::create({.app_name = "Hello compute", .has_validation = true}));

    constexpr u32 COUNT = 1024;
    Vec<f32> values(COUNT);
    for (u32 i = 0; i < COUNT; ++i)
      values[i] = static_cast<f32>(i);

    const auto source = AU_TRY(device.create_buffer({
        .size = COUNT * sizeof(f32),
        .usage = BufferUsage::StaticStorage,
        .data = bytes_of(values),
        .name = "source",
    }));
    const auto result = AU_TRY(device.create_buffer({
        .size = COUNT * sizeof(f32),
        .usage = BufferUsage::StaticStorage,
        .is_cpu_visible = true,
        .name = "result",
    }));

    const BindingLayoutEntry entries[] = {
        {.binding = 0, .stages = ShaderStage::Compute, .type = BindingType::StorageBuffer},
        {.binding = 1, .stages = ShaderStage::Compute, .type = BindingType::StorageBuffer},
    };
    const auto layout = AU_TRY(device.create_binding_layout(entries));
    const auto table = AU_TRY(device.create_descriptor_table(layout));
    const DescriptorUpdate updates[] = {{.binding = 0, .buffer = source}, {.binding = 1, .buffer = result}};
    AU_TRY_DISCARD(device.update_descriptor_table(table, updates));

    const auto shader = AU_TRY(utils::create_shader_from_glsl(device, SHADER, ShaderStage::Compute));
    const BindingLayout layouts[] = {layout};
    const PushConstantRange count_range[] = {{.offset = 0, .size = sizeof(COUNT), .stages = ShaderStage::Compute}};
    const auto pipeline = AU_TRY(device.create_compute_pipeline({
        .compute_shader = shader,
        .binding_layouts = layouts,
        .push_constant_ranges = count_range,
    }));

    // Waits until the GPU has finished.
    AU_TRY_DISCARD(device.execute([&](Commands &commands) {
      commands.bind_pipeline(pipeline);
      commands.bind_descriptor_table(0, table);
      commands.push_constants(COUNT);
      commands.dispatch((COUNT + 255) / 256);
    }));

    Vec<f32> doubled(COUNT);
    AU_TRY_DISCARD(device.read_buffer_into(result, writable_bytes_of(doubled)));
    for (u32 i = 0; i < COUNT; ++i)
    {
      if (doubled[i] != values[i] * 2)
        return fail("{} * 2 is not {}", values[i], doubled[i]);
    }
    auxid::get_thread_logger().info("all {} numbers are right", COUNT);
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
