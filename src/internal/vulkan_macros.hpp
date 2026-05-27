// IAGHI: IA Graphics Hardware Interface
//
// Copyright (C) 2026 I-A-S (ias@iasoft.dev)
// Copyright (C) 2026 IASoft (PVT) LTD (contact@iasoft.dev)
//
// This source code is licensed under the PolyForm Noncommercial License 1.0.0.
// A copy of this license is included in the LICENSE file at the root of this project,
// and is also available at <https://polyformproject.org/licenses/noncommercial/1.0.0>.

#pragma once

namespace ghi
{
  [[nodiscard]] inline auto vk_check(VkResult result, const char *description) -> au::Result<void>
  {
    if (result == VK_SUCCESS)
      return {};
    return au::fail("'{}' failed with code {}", description, static_cast<au::u64>(result));
  }
} // namespace ghi

#define VK_CALL(call, description)                                                                                     \
  do                                                                                                                   \
  {                                                                                                                    \
    const VkResult _iaghi_vk_r = (call);                                                                               \
    if (_iaghi_vk_r != VK_SUCCESS)                                                                                     \
      return au::fail("'{}' failed with code {}", (description), static_cast<au::u64>(_iaghi_vk_r));                   \
  } while (0)

#define VK_ENUM_CALL(call, result, ...)                                                                                \
  do                                                                                                                   \
  {                                                                                                                    \
    au::u32 __count;                                                                                                   \
    call(__VA_ARGS__, &__count, nullptr);                                                                              \
    result.resize(__count);                                                                                            \
    call(__VA_ARGS__, &__count, result.data());                                                                        \
  } while (0)
