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
  template<typename E> [[nodiscard]] constexpr auto has_flag(E flags, E flag) -> bool
  {
    return static_cast<u32>(flags & flag) != 0;
  }

  struct BufferRecord
  {
    backend::Buffer handle{};
    u64 size{0};
    BufferUsage usage{BufferUsage::Vertex};
    bool is_cpu_visible{false};

    [[nodiscard]] inline auto is_frame_bound() const -> bool
    {
      return has_flag(usage, BufferUsage::FrameBoundUniform | BufferUsage::FrameBoundStorage);
    }
  };

  struct ImageRecord
  {
    backend::Image handle{};
    u32 width{1};
    u32 height{1};
    u32 depth{1};
    u32 layer_count{1};
    u32 mip_level_count{1};
    Format format{Format::Undefined};
    ImageUsage usage{ImageUsage::Sampled};
  };

  struct SamplerRecord
  {
    backend::Sampler handle{};
  };

  struct ShaderRecord
  {
    backend::Shader handle{};
    ShaderStage stage{ShaderStage::Vertex};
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
      gpu::destroy(device, handle);
    }

    [[nodiscard]] inline auto find(u32 binding) const -> Option<BindingLayoutEntry>
    {
      for (const auto &entry : entries)
      {
        if (entry.binding == binding)
          return entry;
      }
      return nullopt;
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

  using SharedLayout = Arc<LayoutRecord>;

  struct TableRecord
  {
    backend::DescriptorTable handle;
    SharedLayout layout;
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
    std::variant<BufferRecord, ImageRecord, SamplerRecord, ShaderRecord, SharedLayout, TableRecord, PipelineRecord>
        thing;
  };

  struct DeviceState
  {
    inline explicit DeviceState(backend::Device device) : device(device)
    {
    }

    DeviceState(const DeviceState &) = delete;
    auto operator=(const DeviceState &) -> DeviceState & = delete;
    ~DeviceState();

    // Keeps what was taken out until the GPU is done with it. False if there was nothing.
    template<typename Record> auto free_later(Option<Record> record) -> bool
    {
      if (!record.has_value())
        return false;
      gone.push_back(Gone{.frame_number = frame_number, .thing = std::move(record).unwrap()});
      ++destroy_count;
      return true;
    }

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

  // What a device shares with its frame. A moved one has none, and stops the program here.
  [[nodiscard]] inline auto use(std::shared_ptr<DeviceState> &AU_IN(state) state) -> DeviceState &AU_IN(state)
  {
    if (!state)
      panic("this Device or Frame was moved away");
    // SAFETY: a device and its frame are for one thread, and no function here keeps this while it calls another.
    AU_UNSAFE return *state;
  }

  [[nodiscard]] inline auto look_at(const std::shared_ptr<DeviceState> &AU_IN(state) state)
      -> const DeviceState &AU_IN(state)
  {
    if (!state)
      panic("this Device or Frame was moved away");
    return *state;
  }

  template<typename Record, typename Kind> [[nodiscard]] auto to_key(Id<Kind> id) -> typename SlotMap<Record>::Key
  {
    const u64 packed = id.value - 1;
    return {static_cast<u32>(packed), static_cast<u32>(packed >> 32)};
  }

  template<typename Kind, typename Record>
  [[nodiscard]] auto find_record(const SlotMap<Record> &AU_IN(records) records, Id<Kind> id)
      -> Option<Ref<Record>> AU_IN(records)
  {
    if (id.is_none())
      return nullopt;
    return records.get(to_key<Record>(id));
  }

  // Most records are small, and a copy leaves the device free to change.
  template<typename Kind, typename Record>
  [[nodiscard]] auto copy_record(const SlotMap<Record> &records, Id<Kind> id) -> Option<Record>
  {
    if (const auto found = find_record(records, id))
      return Record(found->get());
    return nullopt;
  }

  template<typename Kind, typename Record>
  [[nodiscard]] auto take_out(SlotMap<Record> &records, Id<Kind> id) -> Option<Record>
  {
    auto record = copy_record(records, id);
    if (record.has_value())
      records.erase(to_key<Record>(id));
    return record;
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
