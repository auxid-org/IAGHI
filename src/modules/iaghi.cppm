// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

module;

#include <concepts>
#include <memory>
#include <ranges>
#include <type_traits>
#include <utility>

#include <auxid/macros.hpp>
#include <auxid/validator.hpp>

export module iaghi;

import auxid;
export import iaghi.types;

namespace iaghi
{
  struct DeviceState;
} // namespace iaghi

export namespace iaghi
{
  using namespace au;

  // -----------------------------------------------------------------------------
  // Ids
  // -----------------------------------------------------------------------------

  // What a device makes is known by an id, which is a number and can be copied. The device ends everything that is left
  // when it goes, and destroy_...() ends one thing earlier. An id from before that is an error wherever it is used, and
  // never means something newer. An id with the value 0 is none.
  template<typename Kind> struct Id
  {
    u64 value{0};

    [[nodiscard]] constexpr auto is_none() const -> bool
    {
      return value == 0;
    }

    [[nodiscard]] constexpr auto operator==(const Id &other) const -> bool = default;
  };

  using Buffer = Id<struct BufferKind>;
  using Image = Id<struct ImageKind>;
  using Sampler = Id<struct SamplerKind>;
  using Shader = Id<struct ShaderKind>;
  using Pipeline = Id<struct PipelineKind>;
  using BindingLayout = Id<struct BindingLayoutKind>;
  using DescriptorTable = Id<struct DescriptorTableKind>;

  // -----------------------------------------------------------------------------
  // Options
  // -----------------------------------------------------------------------------

  // Makes what a window is drawn on. `instance` is a VkInstance or WGPUInstance, and the result a VkSurfaceKHR or
  // WGPUSurface, or null if it failed. The device owns it afterwards.
  using CreateSurface = auto (*)(void *instance, void *user_data) -> void *;

  struct AU_TRUSTED("only Device::create() and create_async() use it, and only before they return") SurfaceOptions
  {
    CreateSurface create{nullptr};
    // `create` gets it back.
    void *user_data{nullptr};
  };

  struct AU_LIFETIME(a) DeviceOptions
  {
    StringView AU_IN(a) app_name{"IAGHI"};
    // Turns on the checks of the driver, which are slow. What they find is logged.
    bool has_validation{false};
    // Of the window, or of the picture if there is none.
    u32 width{1280};
    u32 height{720};
    // Without one it draws off-screen, and read_screen_into() gives the picture.
    SurfaceOptions surface{};
    // How much of each kind can be in all descriptor tables together.
    u32 max_uniform_buffer_count{1000};
    u32 max_storage_buffer_count{1000};
    u32 max_sampled_image_count{1000};
    u32 max_storage_image_count{1000};
    u32 max_sampler_count{1000};
  };

  struct AU_LIFETIME(a) BufferOptions
  {
    // In bytes. For a frame-bound buffer, of the part for one frame.
    u64 size{0};
    BufferUsage usage{BufferUsage::Vertex};
    // Whether the CPU can write it without a copy on the GPU, and read it.
    bool is_cpu_visible{false};
    // What is in it at the start. Can be shorter than the buffer.
    Span<const u8> AU_IN(a) data{};
    // For debuggers.
    StringView AU_IN(a) name{};
  };

  struct AU_LIFETIME(a) ImageOptions
  {
    u32 width{1};
    u32 height{1};
    // Only for ImageType::Image3D.
    u32 depth{1};
    // 6 for a cube, and any number for an array.
    u32 layer_count{1};
    u32 mip_level_count{1};
    Format format{Format::R8G8B8A8Unorm};
    ImageType type{ImageType::Image2D};
    ImageUsage usage{ImageUsage::Sampled | ImageUsage::TransferSrc | ImageUsage::TransferDst};
    // For debuggers.
    StringView AU_IN(a) name{};
  };

  struct AU_LIFETIME(a) SamplerOptions
  {
    // Mixes texels that are next to each other, and otherwise takes the nearest.
    bool is_linear{true};
    // Outside of 0 to 1, the image starts again. Otherwise its edge goes on.
    bool is_repeating{true};
    // For debuggers.
    StringView AU_IN(a) name{};
  };

  struct DescriptorTableOptions
  {
    // Has a copy for each frame, which frame-bound buffers need.
    bool is_frame_bound{false};
  };

  // Puts something in one place of a table. The layout says which of the members it needs.
  struct DescriptorUpdate
  {
    u32 binding{0};
    u32 array_element{0};
    Buffer buffer{};
    // The part of the buffer in bytes. A range of 0 goes to the end.
    u64 buffer_offset{0};
    u64 buffer_range{0};
    Image image{};
    Sampler sampler{};
  };

  struct AU_LIFETIME(a) GraphicsPipelineOptions
  {
    Shader vertex_shader{};
    Shader fragment_shader{};
    // Of what it draws on. If they are not set, those of the screen.
    Span<const Format> AU_IN(a) color_formats{};
    // Of the depth image of the pass. It must also be set if there is one and this pipeline has no depth test. If it is
    // not set, a pipeline for the screen with a depth test gets that of the screen.
    Format depth_format{Format::Undefined};
    // Also writes to the depth image.
    bool has_depth_test{true};
    CullMode cull_mode{CullMode::Back};
    BlendMode blend_mode{BlendMode::Alpha};
    PolygonMode polygon_mode{PolygonMode::Fill};
    PrimitiveType primitive_type{PrimitiveType::TriangleList};
    // The place in the list is the `set` in the shader.
    Span<const BindingLayout> AU_IN(a) binding_layouts{};
    Span<const VertexBinding> AU_IN(a) vertex_bindings{};
    Span<const VertexAttribute> AU_IN(a) vertex_attributes{};
    Span<const PushConstantRange> AU_IN(a) push_constant_ranges{};
  };

  struct AU_LIFETIME(a) ComputePipelineOptions
  {
    Shader compute_shader{};
    Span<const BindingLayout> AU_IN(a) binding_layouts{};
    Span<const PushConstantRange> AU_IN(a) push_constant_ranges{};
  };

  // -----------------------------------------------------------------------------
  // Recording
  // -----------------------------------------------------------------------------

  struct ColorAttachment
  {
    // None is the screen.
    Image image{};
    f32 clear_color[4]{0.0f, 0.0f, 0.0f, 1.0f};
    // Otherwise it starts with what is in the image.
    bool is_cleared{true};
    bool is_stored{true};
  };

  struct DepthAttachment
  {
    // None is the depth image of the screen.
    Image image{};
    f32 clear_depth{1.0f};
    bool is_cleared{true};
    bool is_stored{false};
  };

  struct AU_LIFETIME(a) RenderPassOptions
  {
    // 0 is the size of the screen.
    u32 width{0};
    u32 height{0};
    Span<const ColorAttachment> AU_IN(a) colors{};
    Option<DepthAttachment> depth{};
  };

  // In the barriers: up to the end.
  inline constexpr u32 ALL_THE_REST = ~0u;

  // Says that what comes before the barrier uses an image in one way, and what comes after it in another.
  struct ImageBarrier
  {
    Image image{};
    ResourceState before{ResourceState::Undefined};
    ResourceState after{ResourceState::GeneralRead};
    u32 first_mip_level{0};
    u32 mip_level_count{ALL_THE_REST};
    u32 first_layer{0};
    u32 layer_count{ALL_THE_REST};
  };

  // The same for all of a buffer.
  struct BufferBarrier
  {
    Buffer buffer{};
    ResourceState before{ResourceState::GeneralWrite};
    ResourceState after{ResourceState::GeneralRead};
  };

  enum class IndexType
  {
    U16,
    U32,
  };

  // Collects work for the GPU: a Frame, or what Device::execute() gives to its function.
  //
  // The functions return nothing, so that a frame reads like a list. After a mistake, such as an id that is gone, the
  // rest is ignored, and Frame::end() or Device::execute() returns the first error.
  class Commands
  {
public:
    Commands(const Commands &) = delete;
    auto operator=(const Commands &) -> Commands & = delete;

    // Drawing needs a render pass, and computing, copying and barriers must be outside of one. The viewport and the
    // scissor start as the whole area.
    auto begin_render_pass(const RenderPassOptions &options) -> void;
    auto end_render_pass() -> void;

    // Holds until the next one, or until the end of the pass. One for drawing must come after begin_render_pass().
    auto bind_pipeline(Pipeline pipeline) -> void;
    // `offsets` has a number for each binding with a dynamic offset, in the order of the bindings.
    auto bind_descriptor_table(u32 set_index, DescriptorTable table, Span<const u32> offsets = {}) -> void;
    auto bind_vertex_buffer(u32 binding, Buffer buffer, u64 offset = 0) -> void;
    auto bind_index_buffer(Buffer buffer, IndexType type, u64 offset = 0) -> void;
    auto push_constants(Span<const u8> bytes, u32 offset = 0) -> void;

    // For a number, or a struct that looks like the one in the shader.
    template<typename T>
      requires(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T> && !std::convertible_to<T, Span<const u8>>)
    auto push_constants(const T &value, u32 offset = 0) -> void
    {
      // SAFETY: the bytes of a value that can be copied like memory are there until the call returns.
      AU_UNSAFE push_constants(Span<const u8>(reinterpret_cast<const u8 *>(&value), sizeof(T)), offset);
    }

    auto set_viewport(f32 x, f32 y, f32 width, f32 height) -> void;
    auto set_scissor(i32 x, i32 y, i32 width, i32 height) -> void;

    auto draw(u32 vertex_count, u32 instance_count = 1, u32 first_vertex = 0, u32 first_instance = 0) -> void;
    // `base_vertex` is added to each index.
    auto draw_indexed(u32 index_count, u32 instance_count = 1, u32 first_index = 0, i32 base_vertex = 0,
                      u32 first_instance = 0) -> void;
    // The numbers are in a buffer, `stride` bytes from one draw to the next.
    auto draw_indirect(Buffer buffer, u64 offset, u32 draw_count, u32 stride) -> void;
    auto draw_indexed_indirect(Buffer buffer, u64 offset, u32 draw_count, u32 stride) -> void;
    auto dispatch(u32 group_count_x, u32 group_count_y = 1, u32 group_count_z = 1) -> void;

    // Ends the pipeline.
    auto copy_buffer(Buffer source, Buffer destination, u64 size, u64 source_offset = 0, u64 destination_offset = 0)
        -> void;
    auto barrier(Span<const BufferBarrier> buffers, Span<const ImageBarrier> images = {}) -> void;
    auto barrier(Span<const ImageBarrier> images) -> void;

    // The first mistake so far.
    [[nodiscard]] auto error() const -> const Option<Error> &AU_IN(self)
    {
      return m_error;
    }

protected:
    friend class Device;

    Commands(std::shared_ptr<DeviceState> state, u64 recording);
    Commands(Commands &&other) noexcept;
    ~Commands();

    // Ends what is open, so that the GPU can take the commands also after a mistake.
    auto close() -> Result<void>;

    std::shared_ptr<DeviceState> m_state;

private:
    auto stop(Unexpected<Error> error) -> void;
    auto stop(const Error &error) -> void;
    // Whether to go on: false after a mistake.
    auto can_draw(StringView what) -> bool;
    auto has_index_buffer() -> bool;
    auto is_outside_of_a_pass(StringView what) -> bool;
    auto draw_from(Buffer buffer, u64 offset, u32 draw_count, u32 stride, bool is_indexed) -> void;

    auto unbind_pipeline() -> void;

    // The handles of the backend, which spare a search for each draw. 0 is none.
    u64 m_recording;
    u64 m_bound_pipeline{0};
    Option<Error> m_error{};
    u32 m_table_count{0};
    u32 m_push_constant_size{0};
    bool m_is_compute{false};
    bool m_is_in_pass{false};
    bool m_has_index_buffer{false};
  };

  // One picture. Ends itself if nobody calls end(), and then logs what went wrong.
  class Frame : public Commands
  {
public:
    Frame(const Frame &) = delete;
    auto operator=(const Frame &) -> Frame & = delete;
    Frame(Frame &&other) noexcept = default;
    auto operator=(Frame &&) -> Frame & = delete;
    ~Frame();

    // Which copy of frame-bound things it uses, from 0 to Device::frame_count() - 1.
    [[nodiscard]] auto index() const -> u32;

    // Gives the commands to the GPU and shows the picture.
    [[nodiscard]] auto end() && -> Result<void>;

private:
    friend class Device;
    Frame(std::shared_ptr<DeviceState> state, u64 recording);
  };

  // -----------------------------------------------------------------------------
  // Device
  // -----------------------------------------------------------------------------

  struct Size
  {
    u32 width{0};
    u32 height{0};

    [[nodiscard]] constexpr auto operator==(const Size &) const -> bool = default;
  };

  // A GPU, and the window or picture that it draws on. For one thread at a time.
  class Device
  {
public:
    // Fails with Status::Unsupported on the web without -sASYNCIFY or -sJSPI: use create_async() there.
    [[nodiscard]] static auto create(const DeviceOptions &options = {}) -> Result<Device>;
    // Calls `on_done` now or later, once.
    static auto create_async(const DeviceOptions &options, Function<auto(Result<Device>)->void> on_done) -> void;

    Device(const Device &) = delete;
    auto operator=(const Device &) -> Device & = delete;
    Device(Device &&) noexcept;
    auto operator=(Device &&) noexcept -> Device &;
    // Waits for the GPU. A frame that is still there keeps the device until it ends.
    ~Device();

    // What is destroyed is freed when the GPU does not use it any more, so there is no need to wait. The result is
    // false if it was gone already.

    [[nodiscard]] auto create_buffer(const BufferOptions &options) -> Result<Buffer>;
    auto destroy_buffer(Buffer buffer) -> bool;
    // A frame-bound buffer has one part for each frame, and only the part of the frame that was begun can be written.
    // Writing a buffer that is not cpu-visible waits for the GPU, except on the web, where offset and size must then be
    // multiples of 4. Do not write what the GPU may be reading.
    [[nodiscard]] auto write_buffer(Buffer buffer, Span<const u8> bytes, u64 offset = 0) -> Result<void>;
    // Fills `out` from a cpu-visible buffer that is not frame-bound. On the web, it needs -sASYNCIFY or -sJSPI.
    [[nodiscard]] auto read_buffer_into(Buffer buffer, Span<u8> out, u64 offset = 0) -> Result<void>;

    [[nodiscard]] auto create_image(const ImageOptions &options) -> Result<Image>;
    auto destroy_image(Image image) -> bool;
    // Fills all layers, one after the other without gaps, and leaves the image ready for shaders to read. Of a format
    // with blocks, `texels` has every mip level of the first layer, then of the next. Of any other it has only the
    // first level, and `makes_mip_maps` fills the smaller ones.
    [[nodiscard]] auto upload_image(Image image, Span<const u8> texels, bool makes_mip_maps = false) -> Result<void>;

    [[nodiscard]] auto create_sampler(const SamplerOptions &options = {}) -> Result<Sampler>;
    auto destroy_sampler(Sampler sampler) -> bool;

    // For Vulkan. The function in it is called main. There is GLSL in iaghi.utils.
    [[nodiscard]] auto create_shader_from_spirv(Span<const u32> code, ShaderStage stage) -> Result<Shader>;
    // For WebGPU.
    [[nodiscard]] auto create_shader_from_wgsl(StringView code, ShaderStage stage, StringView entry_point = "main")
        -> Result<Shader>;
    // Pipelines that were made with it go on.
    auto destroy_shader(Shader shader) -> bool;

    [[nodiscard]] auto create_binding_layout(Span<const BindingLayoutEntry> entries) -> Result<BindingLayout>;
    // Tables and pipelines that were made with it go on.
    auto destroy_binding_layout(BindingLayout layout) -> bool;

    [[nodiscard]] auto create_descriptor_table(BindingLayout layout, const DescriptorTableOptions &options = {})
        -> Result<DescriptorTable>;
    auto destroy_descriptor_table(DescriptorTable table) -> bool;
    // Unless a binding is bindless, call wait_idle() before changing a table that a frame has used.
    [[nodiscard]] auto update_descriptor_table(DescriptorTable table, Span<const DescriptorUpdate> updates)
        -> Result<void>;

    [[nodiscard]] auto create_graphics_pipeline(const GraphicsPipelineOptions &options) -> Result<Pipeline>;
    [[nodiscard]] auto create_compute_pipeline(const ComputePipelineOptions &options) -> Result<Pipeline>;
    auto destroy_pipeline(Pipeline pipeline) -> bool;

    // Starts the next picture. There is none if the window cannot be drawn on just now, for example because its size
    // has changed. Then try again later. Only one frame can be open.
    [[nodiscard]] auto begin_frame() -> Result<Option<Frame>>;

    // Runs commands at once, without a frame, and waits for them. On the web without -sASYNCIFY or -sJSPI it does not
    // wait, but what comes later still sees what they did.
    template<typename F>
      requires std::invocable<F &, Commands &>
    [[nodiscard]] auto execute(F &&record) -> Result<void>
    {
      // SAFETY: the function gets the address of `record`, which is there until the call returns.
      AU_UNSAFE return execute_recorded(&record, [](void *function, Commands &commands) {
        (*static_cast<std::remove_reference_t<F> *>(function))(commands);
      });
    }

    // Waits until the GPU has done everything that it got.
    auto wait_idle() -> void;

    // After the size of the window has changed. No frame may be open.
    [[nodiscard]] auto resize(u32 width, u32 height) -> Result<void>;
    [[nodiscard]] auto screen_size() const -> Size;
    [[nodiscard]] auto screen_format() const -> Format;
    // Of the depth image that a DepthAttachment without an image means.
    [[nodiscard]] auto screen_depth_format() const -> Format;
    // How many frames there can be at the same time, and copies of frame-bound things.
    [[nodiscard]] auto frame_count() const -> u32;
    // Gives the last picture, in screen_format() and row by row. `out` needs width * height * 4 bytes. Without a window
    // this always works, and with one it depends on the system. On the web, it needs -sASYNCIFY or -sJSPI.
    [[nodiscard]] auto read_screen_into(Span<u8> out) -> Result<void>;

private:
    explicit Device(std::shared_ptr<DeviceState> state);
    AU_NEEDS_TRUSTED("`record` can take `function`")
    auto execute_recorded(void *function, auto (*record)(void *function, Commands &commands)->void) -> Result<void>;

    std::shared_ptr<DeviceState> m_state;
  };

  // The memory of a list, an array or a struct, for write_buffer(), upload_image() and BufferOptions::data.
  template<typename T>
    requires(std::is_trivially_copyable_v<T> && !std::is_pointer_v<T> && !std::ranges::range<T>)
  [[nodiscard]] auto bytes_of(const T &AU_IN(value) value) -> Span<const u8> AU_IN(value)
  {
    // SAFETY: these are the bytes of `value`, which can be copied like memory.
    AU_UNSAFE return Span<const u8>(reinterpret_cast<const u8 *>(&value), sizeof(T));
  }

  template<typename List>
    requires(std::ranges::contiguous_range<const List> &&
             std::is_trivially_copyable_v<std::ranges::range_value_t<const List>>)
  [[nodiscard]] auto bytes_of(const List &AU_IN(values) values) -> Span<const u8> AU_IN(values)
  {
    // SAFETY: the elements lie next to each other, and can be copied like memory.
    AU_UNSAFE return Span<const u8>(reinterpret_cast<const u8 *>(std::ranges::data(values)),
                                    std::ranges::size(values) * sizeof(std::ranges::range_value_t<const List>));
  }

  // The same for read_buffer_into() and read_screen_into().
  template<typename T>
    requires(std::is_trivially_copyable_v<T> && !std::is_const_v<T> && !std::is_pointer_v<T> && !std::ranges::range<T>)
  [[nodiscard]] auto writable_bytes_of(T &AU_IN(value) value) -> Span<u8> AU_IN(value)
  {
    // SAFETY: these are the bytes of `value`, which can be copied like memory.
    AU_UNSAFE return Span<u8>(reinterpret_cast<u8 *>(&value), sizeof(T));
  }

  template<typename List>
    requires(std::ranges::contiguous_range<List> && std::is_trivially_copyable_v<std::ranges::range_value_t<List>> &&
             !std::is_const_v<std::remove_reference_t<std::ranges::range_reference_t<List>>>)
  [[nodiscard]] auto writable_bytes_of(List &AU_IN(values) values) -> Span<u8> AU_IN(values)
  {
    // SAFETY: the elements lie next to each other, and can be copied like memory.
    AU_UNSAFE return Span<u8>(reinterpret_cast<u8 *>(std::ranges::data(values)),
                              std::ranges::size(values) * sizeof(std::ranges::range_value_t<List>));
  }
} // namespace iaghi
