// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.
#pragma once

// What a device keeps. Included after the imports of a module unit of iaghi. In a module, functions in a class are not
// inline by themselves.

namespace iaghi
{
#if defined(IAGHI_BACKEND_WEBGPU)
  using ActiveBackend = backend::WebGPUBackend;
#else
  using ActiveBackend = backend::VulkanBackend;
#endif
  static_assert(backend::IAGHI_BACKEND<ActiveBackend>);

  template<typename E> [[nodiscard]] constexpr auto has_flag(E flags, E flag) -> bool
  {
    return (flags & flag) != E{};
  }

  struct BufferRecord
  {
    backend::Buffer handle{};
    u64 size{0};
    BufferUsage usage{};
    bool is_cpu_visible{false};

    [[nodiscard]] inline auto is_frame_bound() const -> bool
    {
      return has_flag(usage, BufferUsage::FrameBoundUniform | BufferUsage::FrameBoundStorage);
    }
  };

  struct ImageRecord
  {
    backend::Image handle{};
    // Without the name, which ends with the call.
    ImageOptions options{};
  };

  struct SamplerRecord
  {
    backend::Sampler handle{};
  };

  struct ShaderRecord
  {
    backend::Shader handle{};
    ShaderStage stage{};
  };

  // Tables keep it when it is destroyed, because the backends need it for each update.
  struct LayoutRecord
  {
    inline LayoutRecord(backend::Device device, backend::BindingLayout handle, Vec<BindingLayoutEntry> entries)
        : device(device), handle(handle), entries(std::move(entries))
    {
    }

    LayoutRecord(const LayoutRecord &) = delete;
    auto operator=(const LayoutRecord &) -> LayoutRecord & = delete;

    inline ~LayoutRecord()
    {
      ActiveBackend::destroy_binding_layouts(device, Span<const backend::BindingLayout>(&handle, 1));
    }

    [[nodiscard]] inline auto find(u32 binding) const -> const BindingLayoutEntry *
    {
      for (const auto &entry : entries)
      {
        if (entry.binding == binding)
          return &entry;
      }
      return nullptr;
    }

    [[nodiscard]] inline auto dynamic_offset_count() const -> u32
    {
      u32 count = 0;
      for (const auto &entry : entries)
      {
        if (entry.type == BindingType::DynamicUniformBuffer || entry.type == BindingType::DynamicStorageBuffer)
          count += entry.count;
      }
      return count;
    }

    backend::Device device;
    backend::BindingLayout handle;
    Vec<BindingLayoutEntry> entries;
  };

  using SharedLayout = std::shared_ptr<const LayoutRecord>;

  struct TableRecord
  {
    backend::DescriptorTable handle{};
    SharedLayout layout{};
    bool is_frame_bound{false};
    // Without the bindless ones, which may be missing.
    Vec<DescriptorUpdate> contents{};
    // The value of DeviceState::destroy_count when all of it was last seen to be there. 0 is never.
    u64 checked_at{0};
  };

  struct PipelineRecord
  {
    backend::Pipeline handle{};
    bool is_compute{false};
    u32 table_count{0};
    u32 push_constant_size{0};
  };

  // Destroyed, but the GPU may still use it.
  struct Gone
  {
    u64 frame_number{0};
    Function<auto()->void> release;
  };

  struct DeviceState
  {
    inline explicit DeviceState(backend::Device device) : device(device)
    {
    }

    DeviceState(const DeviceState &) = delete;
    auto operator=(const DeviceState &) -> DeviceState & = delete;
    ~DeviceState();

    // Frees what was destroyed in a frame that the GPU has finished.
    auto free_gone(bool is_idle) -> void;
    auto wait_idle() -> void;

    backend::Device device;

    SlotMap<BufferRecord> buffers{};
    SlotMap<ImageRecord> images{};
    SlotMap<SamplerRecord> samplers{};
    SlotMap<ShaderRecord> shaders{};
    SlotMap<SharedLayout> layouts{};
    SlotMap<TableRecord> tables{};
    SlotMap<PipelineRecord> pipelines{};

    Vec<Gone> gone{};
    // Of the frame that is open, or was last.
    u64 frame_number{0};
    // Starts at 1, so that a new table is checked.
    u64 destroy_count{1};
    bool is_frame_open{false};
    bool has_picture{false};

    backend::Buffer staging_buffer{};
    u64 staging_size{0};
  };

  template<typename Kind, typename Record>
  [[nodiscard]] auto find_record(SlotMap<Record> &records, Id<Kind> id) -> Record *
  {
    if (id.is_none())
      return nullptr;
    const u64 packed = id.value - 1;
    return records.find({static_cast<u32>(packed), static_cast<u32>(packed >> 32)});
  }

  template<typename Kind, typename Record>
  [[nodiscard]] auto add_record(SlotMap<Record> &records, Record record) -> Id<Kind>
  {
    const auto key = records.insert(std::move(record));
    return Id<Kind>{((static_cast<u64>(key.gen) << 32) | key.idx) + 1};
  }

  template<typename Kind> [[nodiscard]] auto no_such(StringView kind, Id<Kind> id) -> Unexpected<Error>
  {
    if (id.is_none())
      return fail(Status::InvalidArgument, "there is no {} here", kind);
    return fail(Status::NotFound, "this {} was destroyed, or belongs to another device", kind);
  }
} // namespace iaghi
