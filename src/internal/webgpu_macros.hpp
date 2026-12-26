// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the Apache License, Version 2.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://www.apache.org/licenses/LICENSE-2.0>.

#pragma once

#include <auxid/validator.hpp>

AU_PROFILE(trusted, "only the backend for WebGPU uses it, with texts that are written there");

namespace iaghi::backend
{
  [[nodiscard]] inline auto wgpu_sv(const char *s) noexcept -> WGPUStringView
  {
    return WGPUStringView{s, s ? WGPU_STRLEN : 0u};
  }

  [[nodiscard]] inline auto wgpu_sv(au::StringView sv) noexcept -> WGPUStringView
  {
    return WGPUStringView{sv.data(), sv.size()};
  }

  [[nodiscard]] inline auto wgpu_sv_to_au(WGPUStringView sv) noexcept -> au::StringView
  {
    if (!sv.data)
      return au::StringView{};
    if (sv.length == WGPU_STRLEN)
      return au::StringView{sv.data, au::compiler::strlen(sv.data)};
    return au::StringView{sv.data, sv.length};
  }
} // namespace iaghi::backend
