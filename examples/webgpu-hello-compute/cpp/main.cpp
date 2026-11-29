// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

#include <cstdio>
#include <cstring>

#include <auxid/macros.hpp>

#include <emscripten.h>

import auxid;
import iaghi;

namespace ghi
{
  constexpr const char *COMPUTE_SHADER_WGSL = R"wgsl(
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

  struct ComputeParams
  {
    u32 num_elements;
    f32 scale;
    u32 pad0;
    u32 pad1;
  };

  String g_status_text;

  auto run_compute() -> Result<String>
  {
    auto &logger = auxid::get_thread_logger();

    const InitInfo init_info{
        .app_name = "IAGHI WebGPU Hello Compute",
        .validation_enabled = true,
        .surface_width = 1,
        .surface_height = 1,
        .surface_creation_callback = nullptr,
        .surface_creation_callback_user_data = nullptr,
    };

    // Synchronous device creation works on WebGPU when linked with -sASYNCIFY or -sJSPI.
    AU_TRY_VAR(const device, create_device(init_info));

    constexpr u32 num_elements = 1024;
    constexpr f32 scale = 2.0f;
    constexpr usize buffer_size = num_elements * sizeof(f32);

    Vec<f32> initial_data(num_elements);
    for (u32 i = 0; i < num_elements; ++i)
      initial_data[i] = static_cast<f32>(i);

    const BufferDesc params_desc{
        .size_bytes = sizeof(ComputeParams),
        .usage = EBufferUsage::StaticUniform,
        .cpu_visible = true,
        .debug_name = "compute_params",
    };
    const BufferDesc input_desc{
        .size_bytes = buffer_size,
        .usage = EBufferUsage::StaticStorage | EBufferUsage::TransferDst,
        .cpu_visible = true,
        .debug_name = "input_buffer",
    };
    const BufferDesc output_desc{
        .size_bytes = buffer_size,
        .usage = EBufferUsage::StaticStorage | EBufferUsage::TransferSrc,
        .cpu_visible = true,
        .debug_name = "output_buffer",
    };

    Buffer params_buffer{};
    Buffer input_buffer{};
    Buffer output_buffer{};
    AU_TRY_DISCARD(create_buffers(device, span_from({params_desc, input_desc, output_desc}),
                                  span_from({&params_buffer, &input_buffer, &output_buffer})));

    const ComputeParams params{num_elements, scale, 0u, 0u};
    if (void *ptr = map_buffer(device, params_buffer))
    {
      std::memcpy(ptr, &params, sizeof(ComputeParams));
      unmap_buffer(device, params_buffer);
    }

    if (void *ptr = map_buffer(device, input_buffer))
    {
      std::memcpy(ptr, initial_data.data(), buffer_size);
      unmap_buffer(device, input_buffer);
    }

    const BindingLayoutEntry layout_entries[3] = {
        {
            .binding = 0,
            .count = 1,
            .visibility = EShaderStage::Compute,
            .type = EDescriptorType::UniformBuffer,
        },
        {
            .binding = 1,
            .count = 1,
            .visibility = EShaderStage::Compute,
            .type = EDescriptorType::StorageBuffer,
            .read_only = true,
        },
        {
            .binding = 2,
            .count = 1,
            .visibility = EShaderStage::Compute,
            .type = EDescriptorType::StorageBuffer,
            .read_only = false,
        },
    };

    BindingLayout binding_layout{};
    AU_TRY_DISCARD(create_binding_layouts(device, span_from({Span<const BindingLayoutEntry>(layout_entries)}),
                                          span_from({&binding_layout})));

    DescriptorTable descriptor_table{};
    AU_TRY_DISCARD(create_descriptor_tables(device, false, binding_layout, span_from({&descriptor_table})));

    const DescriptorUpdate updates[3] = {
        {.table = descriptor_table, .binding = 0, .array_element = 0, .buffer = params_buffer},
        {.table = descriptor_table, .binding = 1, .array_element = 0, .buffer = input_buffer},
        {.table = descriptor_table, .binding = 2, .array_element = 0, .buffer = output_buffer},
    };
    update_descriptor_tables(device, Span<const DescriptorUpdate>(updates));

    AU_TRY_VAR(const compute_shader,
               create_shader_from_wgsl(device, COMPUTE_SHADER_WGSL, EShaderStage::Compute, "cs_main"));

    const ComputePipelineDesc pipe_desc{
        .compute_shader = compute_shader,
        .binding_layouts = Span<const BindingLayout>(&binding_layout, 1),
    };
    AU_TRY_VAR(const pipeline, create_compute_pipeline(device, pipe_desc));

    const CommandBuffer cmd = begin_frame(device);
    cmd_begin_pipeline(cmd, pipeline);
    cmd_bind_descriptor_table(cmd, 0, pipeline, descriptor_table, {});
    cmd_dispatch(cmd, (num_elements + 63u) / 64u, 1, 1);
    cmd_end_pipeline(cmd, pipeline);
    end_frame(device);

    wait_idle(device);
    invalidate_buffer(device, output_buffer);

    const auto *output_data = static_cast<const f32 *>(map_buffer(device, output_buffer));
    if (!output_data)
      return fail("Failed to map output buffer after compute dispatch");

    u32 mismatches = 0;
    for (u32 i = 0; i < num_elements; ++i)
    {
      const f32 expected = initial_data[i] * scale;
      if (output_data[i] != expected)
        ++mismatches;
    }

    const f32 sample_0 = output_data[0];
    const f32 sample_63 = output_data[63];
    const f32 sample_last = output_data[num_elements - 1];

    unmap_buffer(device, output_buffer);

    destroy_pipeline(device, pipeline);
    destroy_shaders(device, span_from({compute_shader}));
    destroy_binding_layouts(device, span_from({binding_layout}));
    destroy_buffers(device, span_from({params_buffer, input_buffer, output_buffer}));
    destroy_device(device);

    if (mismatches > 0)
      return fail("Compute verification failed with {} mismatches", mismatches);

    char buf[256];
    std::snprintf(buf, sizeof(buf), "PASS: %u/%u elements verified on WebGPU compute ([0]=%.1f, [63]=%.1f, [1023]=%.1f)",
                  num_elements, num_elements, sample_0, sample_63, sample_last);
    String summary(buf);
    logger.info("{}", summary);
    return summary;
  }
} // namespace ghi

extern "C"
{
  EMSCRIPTEN_KEEPALIVE auto iaghi_compute_run() -> const char *
  {
    auto res = ghi::run_compute();
    if (!res)
    {
      ghi::g_status_text = au::String("ERROR: ");
      ghi::g_status_text.append(res.error().describe());
      au::auxid::get_thread_logger().error("{}", ghi::g_status_text);
    }
    else
    {
      ghi::g_status_text = std::move(res.unwrap());
    }
    return ghi::g_status_text.c_str();
  }
}

int main()
{
  au::auxid::initialize_main_thread();
  return 0;
}
